#include "datacenter_utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <math.h>

VMType *VMType_exists(DataCenter *dc, const char* type_id){
	for(size_t i = 0; i < dc->num_vm_types; i++){
		if(strncmp(type_id, dc->vm_types[i].id, MAX_STRING_SIZE) == 0){
			return &dc->vm_types[i];
		}
	}
	return NULL;
}

/**
 * Checks if a reservation with the given id already exists in the Data Center.
 * 
 * @param dc Pointer to Data Center.
 * @param reservation_id Id of the reservation being checked.
 * 
 * @return 1 if the reservation exists.
 * @return 0 if the reservation does not exist.
 */	
static int reservation_exists(DataCenter *dc, const char* reservation_id){
	for(size_t i = 0; i < dc->num_reservations; i++){
		if(strncmp(reservation_id, dc->reservations[i].id, MAX_STRING_SIZE) == 0){
			return 1;
		}
	}
	return 0;
}

int reservation_validate(DataCenter *dc, Reservation *reservation) {
	if(reservation_exists(dc, reservation->id)){
		fprintf(stderr, "Reservation with id %s already exists.\n", reservation->id);
		return 1;
	}

	Resources available[dc->num_servers];
	size_t hosted_count[dc->num_servers];
	size_t vms_count = 0;

	/* Copy current server resources and hosted_vms so we can simulate the allocation. */
	for (size_t i = 0; i < dc->num_servers; i++) {
		available[i] = dc->servers[i].available;
		hosted_count[i] = dc->servers[i].num_hosted_vms;
	}

	for (size_t i = 0; i < reservation->items_count; i++) {
		ReservationItem *item = &reservation->items[i];

		if (item->amount == 0) {
			fprintf(stderr, "Reservation item must request at least one VM.\n");
			return 1;
		}

		VMType *vm_type = VMType_exists(dc, item->vm_type_id);

		if(vm_type == NULL){
			fprintf(stderr, "VM of type %s does not exist\n", item->vm_type_id);
			return 1;
		}

		if (item->server_id == 0 || item->server_id > dc->num_servers) {
			fprintf(stderr, "Invalid server in reservation.\n");
			return 1;
		}

		for (size_t j = 0; j < item->amount; j++) {
			if(vms_count >= MAX_RESERVATION_VMS){
				fprintf(stderr, "Reached max of VMS for a reservation.\n");
				return 1;
			}
			
			if (hosted_count[item->server_id - 1] >= MAX_HOSTED_VMS) {
        fprintf(stderr,
                "Server \"%zu\" reached the maximum number of hosted VMs.\n",
                item->server_id);
        return 1;
    	}

			if (!resources_can_fit(available[item->server_id-1], vm_type->required)) {
				fprintf(stderr, "Server \"%zu\" does not have enough resources.\n", item->server_id);
				return 1;
			}

			resources_sub(&available[item->server_id-1], vm_type->required);
			hosted_count[item->server_id-1]++;
			vms_count++; // One VM "reserved"
		}

		// Attach vm_type to item for later use.
		item->vm_type = vm_type;
	}

	return 0;
}

/**
 * Rolls back the changes made by a reservation operation.
 * 
 * @param reservation Pointer to the reservation being rolled back.
 * @param initial_vms Number of VMs that existed before the operation.
 */
static void reservation_rollback(Reservation *reservation, size_t initial_vms){
	while (reservation->num_vms > initial_vms) {
		VM *vm = reservation->vms[reservation->num_vms - 1];

		Server *server = vm->server;

		// Restore resources
		resources_add(&server->available, vm->type->required);

		// Remove VM from server hosted list
		server->num_hosted_vms--;

		server->hosted_vms[server->num_hosted_vms] = NULL;

		// Remove VM from reservation
		reservation->num_vms--;

		reservation->vms[reservation->num_vms] = NULL;

		free(vm);
	}
}

int reservation_commit(DataCenter *dc, Reservation *reservation){
	// Keep track of how many vms existed before.
	size_t initial_vms = reservation->num_vms;

	for (size_t i = 0; i < reservation->items_count; i++) {
		ReservationItem *item = &reservation->items[i];
		Server *server = &dc->servers[item->server_id - 1];

		for (size_t j = 0; j < item->amount; j++) {
			VM *new_vm = calloc(1, sizeof(VM));
			if (new_vm == NULL) {
				fprintf(stderr, "Failed to allocate VM.\n");
				reservation_rollback(reservation, initial_vms);
				return 1;
			}

			snprintf(new_vm->id,
				MAX_VM_ID_STRING,
				"%s_%zu",
				reservation->id,
				reservation->num_vms + 1
			);

			new_vm->type = item->vm_type;
			new_vm->server = server;
			new_vm->state = VM_STATE_RESERVED;

			resources_sub(&server->available, item->vm_type->required);

			server->hosted_vms[server->num_hosted_vms++] = new_vm;
			reservation->vms[reservation->num_vms++] = new_vm;
		}
	}

	reservation->state = RES_STATE_PENDING;

	return 0;
}

Reservation *find_pending_reservation(DataCenter *dc, const char *reservation_id) {
	Reservation *res = NULL;

	for (size_t i = 0; i < dc->num_reservations; i++) {
		if (strcmp(dc->reservations[i].id, reservation_id) == 0) {
			res = &dc->reservations[i];
			break;
		}
	}

	if (!res) {
		fprintf(stderr, "Reservation ID %s not found.\n", reservation_id);
		return NULL;
	}

	if (res->state != RES_STATE_PENDING) {
		fprintf(stderr, "Reservation ID %s is not in a pending state.\n", reservation_id);
		return NULL;
	}

	return res;
}

void reservation_destroy(DataCenter *dc, Reservation *reservation) {
	// Free every VM belonging to the reservation.
	for (size_t i = 0; i < reservation->num_vms; i++) {
		VM *vm = reservation->vms[i];
		Server *server = vm->server;

		// Return the VM resources back to the hosting server.
		resources_add(&server->available, vm->type->required);

		// Remove the VM from the server's hosted VM list.
		for (size_t j = 0; j < server->num_hosted_vms; j++) {
			if (server->hosted_vms[j] == vm) {
				// Shift the remaining VMs one position to the left.
				memmove(&server->hosted_vms[j],
								&server->hosted_vms[j + 1],
								(server->num_hosted_vms - j - 1) * sizeof(VM *));

				server->num_hosted_vms--;
				break;
			}
		}

		free(vm);
		reservation->vms[i] = NULL;
	}

	reservation->num_vms = 0;

	// Find the reservation inside the Data Center reservation list.
	size_t idx;
	for (idx = 0; idx < dc->num_reservations; idx++) {
			if (&dc->reservations[idx] == reservation)
				break;
	}

	// Reservation not found (should never happen).
	if (idx == dc->num_reservations)
		return;

	// Remove the reservation by shifting the remaining ones.
	memmove(&dc->reservations[idx],
					&dc->reservations[idx + 1],
					(dc->num_reservations - idx - 1) * sizeof(Reservation));

	dc->num_reservations--;
}

static void server_remove_vm(Server *server, VM *vm) {
	for(size_t j = 0; j < server->num_hosted_vms; j++) {
		if(server->hosted_vms[j] == vm) {
			memmove(&server->hosted_vms[j],
				&server->hosted_vms[j + 1],
				(server->num_hosted_vms - j - 1) * sizeof(VM *));
			
			server->num_hosted_vms--;
			break;
		}
	}
}

static void reservation_try_finish_locked(DataCenter *dc, const char *reservation_id) {
	size_t idx;
	for (idx = 0; idx < dc->num_reservations; idx++) {
		if (strcmp(dc->reservations[idx].id, reservation_id) == 0)
			break;
	}

	if (idx == dc->num_reservations || dc->reservations[idx].state != RES_STATE_RUNNING)
		return;

	Reservation *res = &dc->reservations[idx];

	for (size_t i = 0; i < res->num_vms; i++) {
		if (res->vms[i]->state != VM_STATE_TERMINATED)
			return;
	}

	printf("Reservation %s finished!\n", res->id);

	for (size_t i = 0; i < res->num_vms; i++) {
		free(res->vms[i]);
		res->vms[i] = NULL;
	}

	memmove(&dc->reservations[idx],
					&dc->reservations[idx + 1],
					(dc->num_reservations - idx - 1) * sizeof(Reservation));

	dc->num_reservations--;
}

void reservation_try_finish(DataCenter *dc, const char *reservation_id) {
	pthread_rwlock_wrlock(&dc->lock);
	reservation_try_finish_locked(dc, reservation_id);
	pthread_rwlock_unlock(&dc->lock);
}

void reservation_release_unlaunched(DataCenter *dc, Reservation *res, size_t launched) {
	pthread_rwlock_wrlock(&dc->lock);

	for (size_t i = launched; i < res->num_vms; i++) {
		VM *vm = res->vms[i];

		resources_add(&vm->server->available, vm->type->required);
		server_remove_vm(vm->server, vm);
		vm->state = VM_STATE_TERMINATED;
	}

	pthread_rwlock_unlock(&dc->lock);
}

void vm_terminated(DataCenter *dc, pid_t pid, int status) {
	pthread_rwlock_wrlock(&dc->lock);

	VM *vm = NULL;
	char res_id[MAX_STRING_SIZE];

	for (size_t r = 0; r < dc->num_reservations && vm == NULL; r++) {
		Reservation *res = &dc->reservations[r];

		for (size_t i = 0; i < res->num_vms; i++) {
			if (res->vms[i]->state == VM_STATE_RUNNING && res->vms[i]->pid == pid) {
				vm = res->vms[i];
				strcpy(res_id, res->id);
				break;
			}
		}
	}

	if (vm == NULL) {
		fprintf(stderr, "Process %d is not a VM.\n", (int)pid);
		pthread_rwlock_unlock(&dc->lock);
		return;
	}

	if (WIFEXITED(status) && WEXITSTATUS(status) != 0) {
		fprintf(stderr, "VM %s exited with status %d.\n", vm->id, WEXITSTATUS(status));
	}

	resources_add(&vm->server->available, vm->type->required);
	server_remove_vm(vm->server, vm);
	vm->state = VM_STATE_TERMINATED;

	reservation_try_finish_locked(dc, res_id);

	pthread_rwlock_unlock(&dc->lock);
}

int prepare_vm_dirs(Reservation *res) {
	char res_path[MAX_PATH_SIZE];

	if (make_dir(VM_BASE_DIR) != 0 ||
		path_join(res_path, sizeof(res_path), VM_BASE_DIR, res->id) != 0 ||
		make_dir(res_path) != 0) {
		fprintf(stderr, "Failed to create folder of reservation %s.\n", res->id);
		return 1;
	}

	for (size_t i = 0; i < res->num_vms; i++) {
		VM *vm = res->vms[i];
		char vm_path[MAX_PATH_SIZE];

		if (path_join(vm_path, sizeof(vm_path), res_path, vm->id) != 0 ||
			copy_dir(vm->type->input_folder, vm_path) != 0) {
			fprintf(stderr, "Failed to copy inputs of VM %s.\n", vm->id);
			return 1;
		}
	}

	return 0;
}

static long calc_cpulimit(DataCenter *dc, VM *vm) {
	double req_vmcpu = vm->type->required.cpu;
	double dc_cores = (double) dc->local_cores; 
	double total_cpus = vm->server->total.cpu * (double) dc->num_servers;
	long max_limit = 100 * (long) dc->local_cores;
	
	long cpu_limit = lround(100 * req_vmcpu * dc_cores / total_cpus);
	
	if (cpu_limit < 1) cpu_limit = 1;
	if (cpu_limit > max_limit) cpu_limit = max_limit;

	return cpu_limit;
}

void spawn_vm_child(VM *vm, const char *vm_path, const char *exec_path, const char *limit_str) {
	struct rlimit lim;

	lim.rlim_cur = (rlim_t) vm->type->required.ram << 30;
	lim.rlim_max = lim.rlim_cur;
	if(setrlimit(RLIMIT_AS, &lim) == -1) {
		perror("setrlimit error");
		_exit(127);
	}

	lim.rlim_cur = (rlim_t) vm->type->required.disk << 30;
	lim.rlim_max = lim.rlim_cur;
	if(setrlimit(RLIMIT_FSIZE, &lim) == -1) {
		perror("setrlimit error");
		_exit(127);
	}

	if(chdir(vm_path) == -1) {
		perror("chdir error");
		_exit(127);
	}

	execlp("cpulimit", "cpulimit", "-q", "-f", "-l", limit_str, "--", exec_path, (char *)NULL);

	perror("execlp error");
	_exit(127);
}

int spawn_all_vms(DataCenter *dc, Reservation *res, size_t *launched) {
	for (size_t i = 0; i < res->num_vms; i++) {
		VM *vm = res->vms[i];
		char res_path[MAX_PATH_SIZE];
		char vm_path[MAX_PATH_SIZE];
		char exec_path[MAX_PATH_SIZE];
		char limit_str[MAX_PATH_SIZE];

		if (path_join(res_path, sizeof(res_path), VM_BASE_DIR, res->id) != 0 ||
			path_join(vm_path, sizeof(vm_path), res_path, vm->id) != 0) {
				fprintf(stderr, "Failed to build folder path of VM %s.\n", vm->id);
				return 1;
		}

		if (absolute_path(vm->type->exec_path, exec_path, sizeof(exec_path)) != 0) {
			fprintf(stderr, "Failed to resolve executable of VM %s.\n", vm->id);
			return 1;
		}

		snprintf(limit_str, sizeof(limit_str), "%ld", calc_cpulimit(dc, vm));

		fflush(stdout);

		pid_t pid = fork();

		switch(pid) {
			case -1:
				pthread_rwlock_unlock(&dc->lock);
				perror("fork error");
				return 1;
			
			case 0:
				spawn_vm_child(vm, vm_path, exec_path, limit_str);
				break;

			default:
				vm->pid = pid;
				vm->state = VM_STATE_RUNNING;
				pthread_rwlock_unlock(&dc->lock);
				(*launched)++;
				break;
		}
	}

	return 0;
}

void wait_for_all_vms(Reservation *res) {
	for (size_t i = 0; i < res->num_vms; i++) {
		VM *vm = res->vms[i];
		int status;

		if(vm->state != VM_STATE_RUNNING) continue;

		if(waitpid(vm->pid, &status, 0) == -1) {
			perror("waitpid error");
		}
		else if (WIFEXITED(status) && WEXITSTATUS(status) != 0) {
			fprintf(stderr, "VM %s exited with status %d.\n", vm->id, WEXITSTATUS(status));
		}

		vm->state = VM_STATE_TERMINATED;
	}
}

const char *vm_state_to_string(VMState state) {
    switch (state) {
        case VM_STATE_RESERVED:   return "RESERVED";
        case VM_STATE_RUNNING:    return "RUNNING";
        case VM_STATE_TERMINATED: return "TERMINATED";
        default:                  return "UNKNOWN";
    }
}

const char *res_state_to_string(ReservationState state) {
    switch (state) {
			case RES_STATE_PENDING:  return "PENDING";
			case RES_STATE_RUNNING:  return "RUNNING";
			case RES_STATE_FINISHED: return "FINISHED";
			default:                 return "UNKNOWN";
    }
}

