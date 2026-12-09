#include <errno.h>
#include <fcntl.h> // O_RDONLY
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "constants.h"
#include "datacenter.h"
#include "filesystem.h"
#include "parser.h"
#include "protocol.h"
#include "session.h"

typedef struct {
    ConnectRequest *items;
    size_t capacity;
    size_t prod_idx;
    size_t cons_idx;
    size_t count;
    int closed;
    pthread_mutex_t mutex;
    pthread_cond_t not_full;
    pthread_cond_t not_empty;
} ConnectionBuffer;

typedef struct {
    DataCenter *dc;
    ConnectionBuffer *buffer;
} worker_args_t;

static int buffer_init(ConnectionBuffer *buffer, size_t capacity) {
    buffer->items = malloc(capacity * sizeof(ConnectRequest));

    if (buffer->items == NULL) {
        fprintf(stderr, "Failed to allocate connection buffer.\n");
        return 1;
    }

    buffer->capacity = capacity;
    buffer->cons_idx = 0;
    buffer->prod_idx = 0;
    buffer->count = 0;
    buffer->closed = 0;

    if (pthread_mutex_init(&buffer->mutex, NULL) != 0) {
        free(buffer->items);
        return 1;
    }

    if (pthread_cond_init(&buffer->not_full, NULL) != 0) {
        pthread_mutex_destroy(&buffer->mutex);
        free(buffer->items);
        return 1;
    }

    if (pthread_cond_init(&buffer->not_empty, NULL) != 0) {
        pthread_mutex_destroy(&buffer->mutex);
        pthread_cond_destroy(&buffer->not_full);
        free(buffer->items);
        return 1;
    }

    return 0;
}

static void buffer_destroy(ConnectionBuffer *buffer) {
    pthread_mutex_destroy(&buffer->mutex);
    pthread_cond_destroy(&buffer->not_full);
    pthread_cond_destroy(&buffer->not_empty);
    free(buffer->items);
    buffer->items = NULL; // Avoid a dangling pointer
}

static void buffer_insert(ConnectionBuffer *buffer, const ConnectRequest *req) {
    pthread_mutex_lock(&buffer->mutex);

    while (buffer->count == buffer->capacity && !buffer->closed) {
        pthread_cond_wait(&buffer->not_full, &buffer->mutex);
    }

    if (!buffer->closed) {
        buffer->items[buffer->prod_idx] = *req;
        buffer->prod_idx = (buffer->prod_idx + 1) % buffer->capacity;
        buffer->count++;
        pthread_cond_signal(&buffer->not_empty);
    }

    pthread_mutex_unlock(&buffer->mutex);
}

static int buffer_get(ConnectionBuffer *buffer, ConnectRequest *req) {
    pthread_mutex_lock(&buffer->mutex);

    while (buffer->count == 0 && !buffer->closed) {
        pthread_cond_wait(&buffer->not_empty, &buffer->mutex);
    }

    if (buffer->count == 0 && buffer->closed) {
        pthread_mutex_unlock(&buffer->mutex);
        return 1;
    }

    *req = buffer->items[buffer->cons_idx];
    buffer->cons_idx = (buffer->cons_idx + 1) % buffer->capacity;
    buffer->count--;

    pthread_cond_signal(&buffer->not_full);

    pthread_mutex_unlock(&buffer->mutex);

    return 0;
}

static void buffer_close(ConnectionBuffer *buffer) {
    pthread_mutex_lock(&buffer->mutex);
    buffer->closed = 1;
    pthread_cond_broadcast(&buffer->not_empty);
    pthread_cond_broadcast(&buffer->not_full);
    pthread_mutex_unlock(&buffer->mutex);
}

static void *worker_thread_fn(void *arg) {
    worker_args_t const *args = (worker_args_t const *)arg;
    ConnectRequest connect_req;

    while (buffer_get(args->buffer, &connect_req) == 0) {
        handle_session(args->dc, &connect_req);
    }

    return NULL;
}

int main(int argc, char **argv) {
    DataCenter dc;
    datacenter_init(&dc);

    if (argc != 8) {
        fprintf(stderr,
                "Usage: %s <servers> <ram> <disk> <cpus> <local-cores> "
                "<max_clients> <register-FIFO-name>\n",
                argv[0]);
        return 1;
    }

    size_t servers;
    size_t ram;
    size_t disk;
    double cpu;
    size_t local_cores;
    size_t max_clients;
    char *register_fifo_name = argv[7];

    if (parse_size_t_arg(argv[1], &servers) != 0 ||
        parse_size_t_arg(argv[2], &ram) != 0 ||
        parse_size_t_arg(argv[3], &disk) != 0 ||
        parse_double_arg(argv[4], &cpu) != 0 ||
        parse_size_t_arg(argv[5], &local_cores) != 0 ||
        parse_size_t_arg(argv[6], &max_clients) != 0 || max_clients == 0 ||
        register_fifo_name[0] == '\0' ||
        strlen(register_fifo_name) >= MAX_PIPE_PATH_LENGTH) {
        fprintf(stderr, "Invalid command line arguments.\n");
        return 1;
    }

    Resources resources = {.ram = ram, .disk = disk, .cpu = cpu};

    if (datacenter_configure(&dc, servers, &resources, local_cores) != 0) {
        fprintf(stderr, "Failed to configure Data Center.\n");
        return 1;
    }

    // By default SIGPIPE kills the process
    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        perror("signal error");
        datacenter_destroy(&dc);
        return 1;
    }

    pthread_t waiter_tid;
    if (pthread_create(&waiter_tid, NULL, waiter_thread_fn, (void *)&dc) != 0) {
        fprintf(stderr, "Failed to create waiter thread.\n");
        datacenter_destroy(&dc);
        return 1;
    }

    pthread_t timeout_tid;
    if (pthread_create(&timeout_tid, NULL, timeout_thread_fn, (void *)&dc) !=
        0) {
        fprintf(stderr, "Failed to create timeout thread.\n");
        stop_waiter(&dc);
        pthread_join(waiter_tid, NULL);
        datacenter_destroy(&dc);
        return 1;
    }

    /* Remove the registration FIFO if it was left by a previous run */
    if (unlink(register_fifo_name) != 0 &&
        errno != ENOENT) { // ENOENT = No such file or directory
        perror("unlink error");
        stop_waiter(&dc);
        pthread_join(waiter_tid, NULL);
        stop_timeouts(&dc);
        pthread_join(timeout_tid, NULL);
        datacenter_destroy(&dc);
        return 1;
    }

    /* Create the registration FIFO */
    if (mkfifo(register_fifo_name, 0666) != 0) {
        perror("mkfifo error");
        stop_waiter(&dc);
        pthread_join(waiter_tid, NULL);
        stop_timeouts(&dc);
        pthread_join(timeout_tid, NULL);
        datacenter_destroy(&dc);
        return 1;
    }

    ConnectionBuffer buffer;
    if (buffer_init(&buffer, max_clients) != 0) {
        unlink(register_fifo_name);
        stop_waiter(&dc);
        pthread_join(waiter_tid, NULL);
        stop_timeouts(&dc);
        pthread_join(timeout_tid, NULL);
        datacenter_destroy(&dc);
        return 1;
    }

    worker_args_t worker_args;
    worker_args.dc = &dc;
    worker_args.buffer = &buffer;

    pthread_t *worker_tids = malloc(max_clients * sizeof(pthread_t));
    if (worker_tids == NULL) {
        fprintf(stderr, "Failed to allocate worker threads.\n");
        buffer_destroy(&buffer);
        unlink(register_fifo_name);
        stop_waiter(&dc);
        pthread_join(waiter_tid, NULL);
        stop_timeouts(&dc);
        pthread_join(timeout_tid, NULL);
        datacenter_destroy(&dc);
        return 1;
    }

    for (size_t created = 0; created < max_clients; created++) {
        if (pthread_create(&worker_tids[created], NULL, worker_thread_fn,
                           (void *)&worker_args) != 0) {
            fprintf(stderr, "Failed to create worker thread.\n");
            buffer_close(&buffer);

            for (size_t i = 0; i < created; i++) {
                pthread_join(worker_tids[i], NULL);
            }

            free(worker_tids);
            buffer_destroy(&buffer);
            unlink(register_fifo_name);
            stop_waiter(&dc);
            pthread_join(waiter_tid, NULL);
            stop_timeouts(&dc);
            pthread_join(timeout_tid, NULL);
            datacenter_destroy(&dc);
            return 1;
        }
    }

    /* Open for reading (blocks until a client opens it for writing) */
    while (1) {
        int reg_fd = open(register_fifo_name, O_RDONLY);
        if (reg_fd == -1) {
            perror("open error");
            break;
        }

        ConnectRequest connect_req;
        ssize_t bytes_read;
        while ((bytes_read =
                    read_all(reg_fd, &connect_req, sizeof(connect_req))) > 0) {
            if (bytes_read != (ssize_t)sizeof(connect_req) ||
                connect_req.opcode != CONNECT) {
                fprintf(stderr, "Invalid connect request.\n");
                continue;
            }

            buffer_insert(&buffer, &connect_req);
        }

        if (close(reg_fd) == -1) {
            perror("close error");
        }

        if (bytes_read < 0) {
            break;
        }
    }

    unlink(register_fifo_name);

    buffer_close(&buffer);
    for (size_t i = 0; i < max_clients; i++) {
        if (pthread_join(worker_tids[i], NULL) != 0) {
            fprintf(stderr, "Failed to join worker thread.\n");
        }
    }

    free(worker_tids);
    buffer_destroy(&buffer);

    // The waiter ends once no VMs are left, then the timeout thread is stopped
    stop_waiter(&dc);
    if (pthread_join(waiter_tid, NULL) != 0) {
        fprintf(stderr, "Failed to join waiter thread.\n");
    }

    stop_timeouts(&dc);
    pthread_join(timeout_tid, NULL);

    datacenter_destroy(&dc);

    return 0;
}