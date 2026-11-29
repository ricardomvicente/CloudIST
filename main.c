#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h> 			// O_RDONLY
#include <dirent.h>
#include <pthread.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>

#include "parser.h"
#include "datacenter.h"
#include "filesystem.h"
#include "constants.h"

/**
 * Runs every command of a .conf file.
 */
static int process_file(int fd, DataCenter *dc) {
  while(1){
		switch (get_next_command(fd)){
			case CMD_DEFINE: {
				VMType vmtype;

				if (parse_define(fd, &vmtype) != 0) {
					fprintf(stderr, "Invalid define command. See H (help) for usage.\n");
					continue;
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

				size_t num_items = parse_reserve(fd, &reservation, MAX_RESERVATIONS_ITEMS);

				if (num_items == 0) {
					fprintf(stderr, "Invalid reserve command. See H (help) for usage.\n");
					continue;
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
					fprintf(stderr, "Invalid execute command. See H (help) for usage.\n");
					continue;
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
					fprintf(stderr, "Invalid wait command. See H (help) for usage.\n");
					continue;
				}

				datacenter_wait(delay);
				break;

			case CMD_INVALID:
				fprintf(stderr, "Invalid Command. See H (help) for usage.\n");
				break;

			case CMD_HELP:
				printf(
					"Spaces between arguments are allowed, but not after command end.\n"
					"Available commands:\n"
					" D <VM_TYPE_ID> <INPUT_FOLDER> <EXECUTABLE_PATH> <RAM_NEEDED> <DISK_NEEDED> <VCPU_NEEDED_COUNT>\n"
					" R <RESERVATION_ID> [<VM_TYPE_ID> <COUNT> <SERVER_ID>]+\n"
					" A <RESERVATION_ID>\n"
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

/* Arguments shared by the worker threads. */
typedef struct {
	DataCenter *dc;
	const char *input_dir;
	struct dirent **namelist;
	int num_files;
	int *next_file;
	pthread_mutex_t *lock_file;
} worker_args_t;

/**
 * Worker thread: processes the next .conf file until there are none left.
 */
static void *worker_thread_fn(void *arg){
	worker_args_t const *args = (worker_args_t const *) arg;

	while(1) {
		pthread_mutex_lock(args->lock_file);
		int i = (*args->next_file)++;
		pthread_mutex_unlock(args->lock_file);
		
		if(i >= args->num_files) break;
	
		char filepath[MAX_PATH_SIZE];

		if (path_join(filepath, sizeof(filepath), args->input_dir, args->namelist[i]->d_name) != 0) {
				continue;
		}

		int fd = open(filepath, O_RDONLY);
		if (fd < 0) {
				perror("open error");
				fprintf(stderr, "Failed to open configuration file: %s\n", filepath);
				continue;
		}

		process_file(fd, args->dc);

		if (close(fd) < 0) {
				perror("close error");
		}
	}

	return NULL;
}


int main(int argc, char **argv){
	DataCenter dc;
	datacenter_init(&dc);

	if (argc != 8) {
    fprintf(stderr, "Usage: %s <servers> <ram> <disk> <cpus> <local-cores> <max_clients> <register-FIFO-name>\n", argv[0]);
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
		register_fifo_name[0] == '\0' || strlen(register_fifo_name) >= MAX_PIPE_PATH_LENGTH) {
		fprintf(stderr, "Invalid command line arguments.\n");
		return 1;
	}
	
	Resources resources = {
    .ram = ram,
    .disk = disk,
    .cpu = cpu
	};

	if(datacenter_configure(&dc, servers, &resources, local_cores) != 0){
		fprintf(stderr, "Failed to configure Data Center.\n");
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
		free_conf_files(namelist, num_files);
		datacenter_destroy(&dc);
		return 1;
	}

	/* Remove FIFO de registo se já existir de uma execução anterior */
	if (unlink(register_fifo_name) != 0 && errno != ENOENT) { //ENOENT = No such file or directory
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

	/* Abre para leitura (bloqueia até um cliente abrir para escrita) */
	int reg_fd = open(register_fifo_name, O_RDONLY);
	if (reg_fd == -1) {
		perror("open register fifo error");
		unlink(register_fifo_name);
		stop_waiter(&dc);
		pthread_join(waiter_tid, NULL);
		datacenter_destroy(&dc);
		return 1;
	}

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
			if(pthread_create(&worker_tids[created], NULL, worker_thread_fn, (void *)&args) != 0) {
				fprintf(stderr, "Failed to create worker thread.\n");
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

	free_conf_files(namelist, num_files);
	datacenter_destroy(&dc);

	return 0;
}