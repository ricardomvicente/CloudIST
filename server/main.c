#include <dirent.h>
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

typedef struct {
    int req_fd;
    int resp_fd;
    unsigned int client_id;
} Session;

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

    if(pthread_mutex_init(&buffer->mutex, NULL) != 0) {
        free(buffer->items);
        return 1;
    }

    if(pthread_cond_init(&buffer->not_full, NULL) != 0) {
        pthread_mutex_destroy(&buffer->mutex);
        free(buffer->items);
        return 1;
    }
    
    if(pthread_cond_init(&buffer->not_empty, NULL) != 0) {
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
    buffer->items = NULL; // Dangling pointer
}

static void buffer_insert(ConnectionBuffer *buffer, const ConnectRequest *req) {
    pthread_mutex_lock(&buffer->mutex);
    
    while(buffer->count == buffer->capacity && !buffer->closed) {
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

    while(buffer->count == 0 && !buffer->closed) {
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


/* @deprecated
 * Runs every command of a .conf file.
static int process_file(int fd, DataCenter *dc) {
  while(1){
        switch (get_next_command(fd)){
            case CMD_DEFINE: {
                VMType vmtype;

                if (parse_define(fd, &vmtype) != 0) {
                    fprintf(stderr, "Invalid define command. See H (help) for
usage.\n"); continue;
                }

                if(datacenter_define_VM(dc, &vmtype) != 0){
                    fprintf(stderr, "Failed to define VM.\n");
                    continue;
                }

                printf("VM successfully defined!\n");

                break;
            }

            case CMD_RESERVE: {
                Reservation reservation = {0};

                size_t num_items = parse_reserve(fd, &reservation,
MAX_RESERVATIONS_ITEMS);

                if (num_items == 0) {
                    fprintf(stderr, "Invalid reserve command. See H (help) for
usage.\n"); continue;
                }

                if (datacenter_reserve(dc, &reservation) != 0) {
                    fprintf(stderr, "Failed to reserve VMs.\n");
                    continue;
                }

                printf("Reservation made successfully!\n");

                break;
            }

            case CMD_EXECUTE:
                char id[MAX_STRING_SIZE];

                if(parse_execute(fd, id) != 0){
                    fprintf(stderr, "Invalid execute command. See H (help) for
usage.\n"); continue;
                }

                if (datacenter_execute(dc, id) != 0) {
                    fprintf(stderr, "Failed to execute reservation.\n");
                    continue;
                }

                printf("Finished reservation execution!\n");

                break;

            case CMD_LIST:
                if (datacenter_list(dc) != 0) {
                    fprintf(stderr, "Failed to list VMs.\n");
                    continue;
                }

                break;

            case CMD_WAIT:
                unsigned int delay;

                if(parse_wait(fd, &delay) != 0){
                    fprintf(stderr, "Invalid wait command. See H (help) for
usage.\n"); continue;
                }

                datacenter_wait(delay);
                break;

            case CMD_INVALID:
                fprintf(stderr, "Invalid Command. See H (help) for usage.\n");
                break;

            case CMD_HELP:
                printf(
                    "Spaces between arguments are allowed, but not after command
end.\n" "Available commands:\n" " D <VM_TYPE_ID> <INPUT_FOLDER>
<EXECUTABLE_PATH> <RAM_NEEDED> <DISK_NEEDED> <VCPU_NEEDED_COUNT>\n" " R
<RESERVATION_ID> [<VM_TYPE_ID> <COUNT> <SERVER_ID>]+\n" " A <RESERVATION_ID>\n"
                    " L\n"
                    " E <DELAY_MS>\n"
                    " H\n"
                );
                break;

            case CMD_EMPTY:
                break;

            case EOC:
                return 0;
        }
    }
}
*/

/* @deprecated Arguments shared by the worker threads.
typedef struct {
    DataCenter *dc;
    const char *input_dir;
    struct dirent **namelist;
    int num_files;
    int *next_file;
    pthread_mutex_t *lock_file;
} worker_args_t;
*/
/* @deprecated
 * Worker thread: processes the next .conf file until there are none left.
static void *worker_thread_fn(void *arg){
    worker_args_t const *args = (worker_args_t const *) arg;

    while(1) {
        pthread_mutex_lock(args->lock_file);
        int i = (*args->next_file)++;
        pthread_mutex_unlock(args->lock_file);

        if(i >= args->num_files) break;

        char filepath[MAX_PATH_SIZE];

        if (path_join(filepath, sizeof(filepath), args->input_dir,
args->namelist[i]->d_name) != 0) { continue;
        }

        int fd = open(filepath, O_RDONLY);
        if (fd < 0) {
                perror("open error");
                fprintf(stderr, "Failed to open configuration file: %s\n",
filepath); continue;
        }

        process_file(fd, args->dc);

        if (close(fd) < 0) {
                perror("close error");
        }
    }

    return NULL;
}
*/
static int handle_connect(DataCenter *dc, ConnectRequest *connect_req,
                          Session *session) {
    session->client_id = connect_req->client_id;

    session->req_fd = open(connect_req->req_pipe_path, O_RDONLY);
    if (session->req_fd == -1) {
        perror("open error");
        return 1;
    }

    session->resp_fd = open(connect_req->resp_pipe_path, O_WRONLY);
    if (session->resp_fd == -1) {
        perror("open error");
        close(session->req_fd);
        return 1;
    }

    ConnectResponse connect_resp;
    memset(&connect_resp, 0, sizeof(connect_resp));
    connect_resp.result = 0;
    connect_resp.num_servers = dc->num_servers;
    connect_resp.ram = dc->servers[0].total.ram;
    connect_resp.disk = dc->servers[0].total.disk;
    connect_resp.cpus = dc->servers[0].total.cpu;

    if (write_all(session->resp_fd, &connect_resp, sizeof(connect_resp)) != 0) {
        close(session->req_fd);
        close(session->resp_fd);
        return 1;
    }

    return 0;
}

static int handle_define(DataCenter *dc, Session *session) {
    VMType vm_type;
    if (read_all(session->req_fd, &vm_type, sizeof(VMType)) !=
        (ssize_t)sizeof(VMType)) {
        perror("read error");
        return 1;
    }

    char result = (char)datacenter_define_VM(dc, &vm_type);

    if (write_all(session->resp_fd, &result, sizeof(char)) != 0) {
        perror("write error");
        return 1;
    }

    return 0;
}

static int handle_reserve(DataCenter *dc, Session *session) {
    ReserveHeader header;
    if (read_all(session->req_fd, &header, sizeof(header)) !=
        (ssize_t)(sizeof(header))) {
        perror("read error");
        return 1;
    }
    header.reservation_id[MAX_STRING_SIZE - 1] = '\0';

    int valid = (header.items_count > 0 &&
                 header.items_count <= MAX_RESERVATIONS_ITEMS);

    Reservation res;
    memset(&res, 0, sizeof(res));
    if (valid) {
        strncpy(res.id, header.reservation_id, MAX_STRING_SIZE - 1);
        res.items_count = header.items_count;
    }
    // Lê do pipe quer seja válido ou não (de
    // modo a avançar até ao fim do pipe e estar pronto
    // para o próximo comando, sem interromper a sessão)
    for (size_t i = 0; i < header.items_count; i++) {
        ReserveItem item;
        if (read_all(session->req_fd, &item, sizeof(item)) !=
            (ssize_t)sizeof(item)) {
            perror("read error");
            return 1;
        }
        if (valid) { // Se for válido, insere o item da reserva
            item.vm_type_id[MAX_STRING_SIZE - 1] = '\0';
            strncpy(res.items[i].vm_type_id, item.vm_type_id,
                    MAX_STRING_SIZE - 1);
            res.items[i].amount = item.amount;
            res.items[i].server_id = item.server_id;
        }
    }

    char result = 1;
    if (valid) {
        result = (char)datacenter_reserve(dc, &res, session->client_id);
    }

    if (write_all(session->resp_fd, &result, sizeof(char)) != 0) {
        perror("write error");
        return 1;
    }
    return 0;
}

static int handle_run(DataCenter *dc, Session *session) {
    char reservation_id[MAX_STRING_SIZE];
    if (read_all(session->req_fd, reservation_id, sizeof(reservation_id)) !=
        (ssize_t)sizeof(reservation_id)) {
        perror("read error");
        return 1;
    }

    reservation_id[MAX_STRING_SIZE - 1] = '\0';

    char result = (char)datacenter_execute(dc, reservation_id);

    if (write_all(session->resp_fd, &result, sizeof(char)) != 0) {
        perror("write error");
        return 1;
    }

    return 0;
}

static int handle_list(DataCenter *dc, Session *session) {
    size_t max_vms = dc->num_servers * MAX_HOSTED_VMS;
    VMInfo *vms = malloc(
        max_vms * sizeof(VMInfo)); // TODO Evita ter de fazer wrlock pq tinha de
                                   // ser exclusivo (ngm mexer para listar
                                   // tudo)e deixa a secção crítica o mais curta
                                   // possível, mas usa mais memória
    ListHeader header;
    memset(&header, 0, sizeof(header));

    if (vms == NULL) {
        fprintf(stderr, "Failed to allocate memory for VM list.\n");
        header.result = 1;
        header.num_vms = 0;
        if (write_all(session->resp_fd, &header, sizeof(header)) != 0) {
            perror("write error");
            return 1;
        }
        return 0;
    }

    size_t num_vms = 0;
    header.result = (char)datacenter_list(dc, vms, max_vms, &num_vms);
    if (header.result == 0) {
        header.num_vms = num_vms;
    } else {
        header.num_vms = 0;
    }

    if (write_all(session->resp_fd, &header, sizeof(header)) != 0) {
        perror("write error");
        free(vms);
        return 1;
    }

    for (size_t i = 0; i < header.num_vms; i++) {
        if (write_all(session->resp_fd, &vms[i], sizeof(VMInfo)) != 0) {
            perror("write error");
            free(vms);
            return 1;
        }
    }

    free(vms);
    return 0;
}

static void handle_session(DataCenter *dc, ConnectRequest *connect_req) {
    Session session;

    if (handle_connect(dc, connect_req, &session) != 0) {
        return;
    }

    char opcode;
    while (read_all(session.req_fd, &opcode, 1) == 1) {
        int error = 0;

        if (opcode == DISCONNECT) {
            break;
        }

        switch (opcode) {
        case DEFINE:
            error = handle_define(dc, &session);
            break;
        case RESERVE:
            error = handle_reserve(dc, &session);
            break;
        case EXE:
            error = handle_run(dc, &session);
            break;
        case LIST:
            error = handle_list(dc, &session);
            break;
        default:
            fprintf(stderr, "Unknown opcode %d.\n", opcode);
            break;
        }

        if (error) {
            break;
        }
    }

    datacenter_disconnect(dc, session.client_id);

    if (close(session.req_fd) == -1) {
        perror("close error");
    }
    if (close(session.resp_fd) == -1) {
        perror("close error");
    }
}


static void *worker_thread_fn(void *arg) {
    worker_args_t const *args = (worker_args_t const *) arg;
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

    if (signal(SIGPIPE, SIG_IGN) ==
        SIG_ERR) { // O SIGPIPE por default mata o processo
        perror("signal error");
        datacenter_destroy(&dc);
        return 1;
    }
    /* @deprecated
    struct dirent **namelist = NULL;

    int num_files = get_conf_files(input_dir, &namelist);
    if(num_files < 0) {
        fprintf(stderr, "Failed to read input directory: %s\n", input_dir);
        datacenter_destroy(&dc);
        return 1;
    }
    */
    pthread_t waiter_tid;
    if (pthread_create(&waiter_tid, NULL, waiter_thread_fn, (void *)&dc) != 0) {
        fprintf(stderr, "Failed to create waiter thread.\n");
        // free_conf_files(namelist, num_files); @deprecated
        datacenter_destroy(&dc);
        return 1;
    }

    /* Remove FIFO de registo se já existir de uma execução anterior */
    if (unlink(register_fifo_name) != 0 &&
        errno != ENOENT) { // ENOENT = No such file or directory
        perror("unlink error");
        stop_waiter(&dc);
        pthread_join(waiter_tid, NULL);
        datacenter_destroy(&dc);
        return 1;
    }

    /* Cria o FIFO de registo */
    if (mkfifo(register_fifo_name, 0666) != 0) {
        perror("mkfifo error");
        stop_waiter(&dc);
        pthread_join(waiter_tid, NULL);
        datacenter_destroy(&dc);
        return 1;
    }

    ConnectionBuffer buffer;
    if (buffer_init(&buffer, max_clients) != 0) {
        unlink(register_fifo_name);
        stop_waiter(&dc);
        pthread_join(waiter_tid, NULL);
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
        datacenter_destroy(&dc);
        return 1;
    }

    for (size_t created = 0; created < max_clients; created++) {
        if (pthread_create(&worker_tids[created], NULL, worker_thread_fn, (void *)&worker_args) != 0) {
            fprintf(stderr, "Failed to creat worker thread.\n");
            buffer_close(&buffer);

            for (size_t i = 0; i < created; i++) {
                pthread_join(worker_tids[i], NULL);
            }

            free(worker_tids);
            buffer_destroy(&buffer);
            unlink(register_fifo_name);
            stop_waiter(&dc);
            pthread_join(waiter_tid, NULL);
            datacenter_destroy(&dc);
            return 1;
        }
    }




    /* Abre para leitura (bloqueia até um cliente abrir para escrita) */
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

    /* @deprecated
    int next_file = 0;
    pthread_mutex_t lock_file;

    if(pthread_mutex_init(&lock_file, NULL) != 0) {
        fprintf(stderr, "Failed to initialize lock.\n");
        stop_waiter(&dc);
        pthread_join(waiter_tid, NULL);
        free_conf_files(namelist, num_files);
        datacenter_destroy(&dc);
        return 1;
    }

    worker_args_t args;
    args.dc = &dc;
    args.input_dir = input_dir;
    args.namelist = namelist;
    args.num_files = num_files;
    args.next_file = &next_file;
    args.lock_file = &lock_file;

    pthread_t *worker_tids = malloc(max_threads * sizeof(pthread_t));
    size_t created = 0;

    if(worker_tids == NULL) {
        fprintf(stderr, "Failed to allocate worker threads.\n");
    }
    else {
        for(created = 0; created < max_threads; created++) {
            if(pthread_create(&worker_tids[created], NULL, worker_thread_fn,
    (void *)&args) != 0) { fprintf(stderr, "Failed to create worker thread.\n");
                break;
            }
        }
    }

    // No thread created: main processes the files itself
    if(created == 0) {
        worker_thread_fn((void*)&args);
    }

    for(size_t t = 0; t < created; t++) {
        if(pthread_join(worker_tids[t], NULL) != 0) {
            fprintf(stderr, "Failed to join worker thread.\n");
        }
    }

    free(worker_tids);

    pthread_mutex_destroy(&lock_file);
    */
    // All files processed: the waiter ends once no VMs are left
    stop_waiter(&dc);
    if (pthread_join(waiter_tid, NULL) != 0) {
        fprintf(stderr, "Failed to join waiter thread.\n");
    }

    // free_conf_files(namelist, num_files); @deprecated
    datacenter_destroy(&dc);

    return 0;
}