#include "datacenter.h"
#include "datacenter_utils.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <signal.h>

/**
 * Adds a VM type. Must be called with dc->lock in write mode.
 */
static int define_VM_locked(DataCenter *dc, VMType *type) {
    if (VMType_exists(dc, type->id) != NULL) {
        fprintf(stderr, "VM type with id %s already exists.\n", type->id);
        return 1;
    }

    if (!file_exists(type->exec_path)) {
        fprintf(stderr, "Invalid executable path.\n");
        return 1;
    }

    if (!path_exists(type->input_folder)) {
        fprintf(stderr, "Invalid input folder.\n");
        return 1;
    }

    if (dc->num_vm_types >= MAX_VM_TYPES) {
        fprintf(stderr, "Maximum of VM types reached.\n");
        return 1;
    }

    dc->vm_types[dc->num_vm_types++] = *type;

    return 0;
}

void datacenter_init(DataCenter *dc) {
    dc->servers = NULL;
    dc->num_servers = 0;

    dc->num_vm_types = 0;

    dc->num_reservations = 0;

    dc->configured = 0;

    dc->local_cores = 0;
}

void datacenter_destroy(DataCenter *dc) {
    for (size_t i = 0; i < dc->num_servers; i++) {
        for (size_t j = 0; j < dc->servers[i].num_hosted_vms; j++) {
            free(dc->servers[i].hosted_vms[j]);
        }
        pthread_mutex_destroy(&dc->servers[i].lock);
    }
    free(dc->servers);

    if (dc->configured) {
        pthread_rwlock_destroy(&dc->lock);
        pthread_mutex_destroy(&dc->res_lock);
        pthread_mutex_destroy(&dc->timeout_lock);
        pthread_cond_destroy(&dc->timeout_cond);
    }
}

int datacenter_configure(DataCenter *dc, size_t num_servers, Resources *resources, size_t local_cores) {
    if (dc->configured) {
        fprintf(stderr, "Data Center is already configured!\n");
        return 1;
    }

    if (num_servers == 0 || resources->ram == 0 || resources->disk == 0 ||
        resources->cpu <= 0.0 || local_cores == 0) {
        fprintf(stderr, "Invalid configuration values.\n");
        return 1;
    }

    dc->servers = (Server *)malloc(num_servers * sizeof(Server));

    if (dc->servers == NULL) {
        fprintf(stderr, "Failed to allocate memory for servers.\n");
        return 1;
    }

    for (size_t i = 0; i < num_servers; i++) {
        dc->servers[i].id = i + 1;
        dc->servers[i].total = *resources;
        dc->servers[i].available = *resources;
        dc->servers[i].num_hosted_vms = 0;

        if (pthread_mutex_init(&dc->servers[i].lock, NULL) != 0) {
            fprintf(stderr, "Failed to initialize server lock.\n");
            for (size_t j = 0; j < i; j++) {
                pthread_mutex_destroy(&dc->servers[j].lock);
            }
            free(dc->servers);
            dc->servers = NULL;
            return 1;
        }
    }

    if (pthread_rwlock_init(&dc->lock, NULL) != 0) {
        fprintf(stderr, "Failed to initialize datacenter lock.\n");
        for (size_t i = 0; i < num_servers; i++) {
            pthread_mutex_destroy(&dc->servers[i].lock);
        }
        free(dc->servers);
        dc->servers = NULL;
        return 1;
    }

    if (pthread_mutex_init(&dc->res_lock, NULL) != 0) {
        fprintf(stderr, "Failed to initialize reservations lock.\n");
        pthread_rwlock_destroy(&dc->lock);
        for (size_t i = 0; i < num_servers; i++) {
            pthread_mutex_destroy(&dc->servers[i].lock);
        }
        free(dc->servers);
        dc->servers = NULL;
        return 1;
    }

    if (pthread_mutex_init(&dc->timeout_lock, NULL) != 0 ||
        pthread_cond_init(&dc->timeout_cond, NULL) != 0) {
        fprintf(stderr, "Failed to initialize timeout lock.\n");

        pthread_mutex_destroy(&dc->res_lock);
        pthread_rwlock_destroy(&dc->lock);

        for (size_t i = 0; i < num_servers; i++) {
            pthread_mutex_destroy(&dc->servers[i].lock);
        }

        free(dc->servers);
        dc->servers = NULL;
        return 1;
    }


    dc->num_servers = num_servers;
    dc->local_cores = local_cores;
    dc->stop_waiter = 0;
    dc->configured = 1;
    dc->num_timeouts = 0;
    dc->stop_timeouts = 0;

    return 0;
}

int datacenter_define_VM(DataCenter *dc, VMType *type) {
    if (!dc->configured) {
        fprintf(stderr, "Data Center needs to be configured!\n");
        return 1;
    }

    pthread_rwlock_wrlock(&dc->lock);
    int result = define_VM_locked(dc, type);
    pthread_rwlock_unlock(&dc->lock);

    return result;
}

int datacenter_reserve(DataCenter *dc, Reservation *reservation,
                       unsigned int client_id) {
    reservation->client_id = client_id;
    // Read mode: several R can run at the same time, each server has its own
    // lock
    pthread_rwlock_rdlock(&dc->lock);
    reservation_lock_servers(dc, reservation);

    int result = 0;

    if (reservation_validate(dc, reservation) != 0) {
        result = 1;
    } else if (reservation_commit(dc, reservation) != 0) {
        result = 1;
    } else if (reservation_insert(dc, reservation) != 0) {
        result = 1;
    }

    reservation_unlock_servers(dc, reservation);
    pthread_rwlock_unlock(&dc->lock);

    return result;
}

int datacenter_execute(DataCenter *dc, const char *reservation_id) {
    if (!dc->configured) {
        fprintf(stderr, "Data Center needs to be configured!\n");
        return 1;
    }

    pthread_rwlock_rdlock(&dc->lock);
    pthread_mutex_lock(&dc->res_lock);

    Reservation *res = find_pending_reservation(dc, reservation_id);
    if (!res) {
        pthread_mutex_unlock(&dc->res_lock);
        pthread_rwlock_unlock(&dc->lock);
        return 1;
    }

    res->state = RES_STATE_RUNNING;
    // Copy the reservation.
    // After unlocking, the array can move (memmove when a reservation finishes)
    Reservation local = *res;

    pthread_mutex_unlock(&dc->res_lock);
    pthread_rwlock_unlock(&dc->lock);

    size_t launched = 0;
    int failed = prepare_vm_dirs(&local);

    if (failed == 0) {
        failed = spawn_all_vms(dc, &local, &launched);
    }

    release_failed_vms(dc, &local, launched);
    timeout_add(dc, local.id);

    // VMs that failed to launch have no process, so the waiter never sees them:
    // if the launched ones already ended, the reservation must end here.
    reservation_try_finish(dc, local.id);

    return failed;
}

void *waiter_thread_fn(void *arg) {
    DataCenter *dc = (DataCenter *)arg;

    while (1) {
        int status;
        pid_t pid = wait(&status);

        if (pid > 0) {
            vm_terminated(dc, pid, status);
        }
        // No children: end if main asked to, otherwise try again later
        else if (errno == ECHILD) {
            pthread_rwlock_rdlock(&dc->lock);
            int stop = dc->stop_waiter;
            pthread_rwlock_unlock(&dc->lock);

            if (stop)
                break;

            datacenter_wait(VM_REFRESH_MS);
        } else if (errno != EINTR) {
            perror("wait error");
            datacenter_wait(VM_REFRESH_MS);
        }
    }

    return NULL;
}

void stop_waiter(DataCenter *dc) {
    pthread_rwlock_wrlock(&dc->lock);
    dc->stop_waiter = 1;
    pthread_rwlock_unlock(&dc->lock);
}

int datacenter_list(DataCenter *dc, VMInfo *vms, size_t max_vms,
                    size_t *num_vms) {
    if (!dc->configured) {
        fprintf(stderr, "Data Center needs to be configured!\n");
        return 1;
    }
    // Write mode so the state does not change while collecting the VMs
    pthread_rwlock_wrlock(&dc->lock);

    size_t count = 0;
    for (size_t i = 0; i < dc->num_servers; i++) {
        Server server = dc->servers[i];

        for (size_t j = 0; j < server.num_hosted_vms && count < max_vms; j++) {
            VM *vm = server.hosted_vms[j];
            VMInfo *info = &vms[count++];

            memset(info, 0, sizeof(VMInfo));
            strncpy(info->vm_id, vm->id, MAX_VM_ID_STRING - 1);
            strncpy(info->vm_type_id, vm->type->id, MAX_STRING_SIZE - 1);
            info->client_id = (int)vm->client_id;
            info->server_id = server.id;
            info->vm_state = (char)vm->state;
        }
    }

    *num_vms = count;

    pthread_rwlock_unlock(&dc->lock);
    return 0;
}
/* @deprecated
int datacenter_list(DataCenter *dc) {
    if (!dc->configured) {
        fprintf(stderr, "Data Center needs to be configured!\n");
        return 1;
    }
    // Write mode so the state does not change while listing;
    // stdout/stderr locked so the output of other threads is not mixed with
the
    // listing
    pthread_rwlock_wrlock(&dc->lock);
    flockfile(stdout);
    flockfile(stderr);

    printf("=================================== DATA CENTER STATUS "
           "===================================\n");
    printf("\n[ PHYSICAL SERVERS ] (%zu total)\n", dc->num_servers);
    printf("-------------------------------------------------------------------"
           "-----------------------\n");

    for (size_t i = 0; i < dc->num_servers; i++) {
        Server server = dc->servers[i];

        Resources used = server.total;
        resources_sub(&used, server.available);

        printf(" Server #%zu\n", server.id);
        printf("   ├─ Resources Total     : %6.2f vCPUs | %3zu GB RAM | %3zu
" "GB Disk\n", server.total.cpu, server.total.ram, server.total.disk);
        printf("   ├─ Resources Used      : %6.2f vCPUs | %3zu GB RAM | %3zu
" "GB Disk\n", used.cpu, used.ram, used.disk); printf("   ├─ Resources
Available : %6.2f vCPUs | %3zu GB RAM | %3zu " "GB Disk\n",
               server.available.cpu, server.available.ram,
               server.available.disk);
        printf("   └─ Hosted VMs (%zu):\n", server.num_hosted_vms);

        if (server.num_hosted_vms == 0) {
            printf("        (None)\n");
        } else {
            for (size_t j = 0; j < server.num_hosted_vms; j++) {
                VM *vm = server.hosted_vms[j];
                const char *prefix =
                    (j == server.num_hosted_vms - 1) ? "└──" : "├──";

                printf("        %s VM ID : %-16s | Type: %-10s | State:
%-10s", prefix, vm->id, vm->type ? vm->type->id : "Unknown",
                       vm_state_to_string(vm->state));

                if (vm->state == VM_STATE_RUNNING) {
                    printf(" | PID: %d", (int)vm->pid);
                }
                printf("\n");
            }
        }
        printf("\n");
    }

    printf("[ DEFINED VM TYPES ] (%zu registered)\n", dc->num_vm_types);
    printf("-------------------------------------------------------------------"
           "-----------------------\n");
    if (dc->num_vm_types == 0) {
        printf(" (None)\n\n");
    } else {
        for (size_t i = 0; i < dc->num_vm_types; i++) {
            VMType vt = dc->vm_types[i];
            printf("  * Type ID: %-12s | Requirements: %.2f vCPU, %zu GB
RAM, "
                   "%zu GB Disk\n",
                   vt.id, vt.required.cpu, vt.required.ram,
vt.required.disk); printf("    ├─ Executable : %s\n", vt.exec_path);
            printf("    └─ Input Dir  : %s\n\n", vt.input_folder);
        }
        printf("\n");
    }

    printf("[ RESERVATIONS ] (%zu total)\n", dc->num_reservations);
    printf("-------------------------------------------------------------------"
           "-----------------------\n");
    if (dc->num_reservations == 0) {
        printf(" (None)\n\n");
    } else {
        for (size_t i = 0; i < dc->num_reservations; i++) {
            Reservation res = dc->reservations[i];
            printf("  * Reservation ID: %-12s | State: %-8s | Total VMs:
%zu\n", res.id, res_state_to_string(res.state), res.num_vms);

            printf("    ├─ Requested Pairs:\n");
            for (size_t k = 0; k < res.items_count; k++) {
                printf("    │    • %-12s : %zu unit(s)\n",
                       res.items[k].vm_type_id, res.items[k].amount);
            }

            printf("    └─ Allocated VMs:\n");
            if (res.num_vms == 0) {
                printf("         (None)\n");
            } else {
                for (size_t k = 0; k < res.num_vms; k++) {
                    VM *vm = res.vms[k];
                    const char *prefix = (k == res.num_vms - 1) ? "└──" :
"├──"; printf("         %s ID: %-15s | Host Server: #%zu\n", prefix, vm->id,
vm->server->id);
                }
            }
            printf("\n");
        }
    }

    printf("================================================================---"
           "-----------------------\n\n");

    funlockfile(stderr);
    funlockfile(stdout);
    pthread_rwlock_unlock(&dc->lock);

    return 0;
}
*/
void datacenter_wait(unsigned int delay_ms) {
    struct timespec delay =
        (struct timespec){delay_ms / 1000, (delay_ms % 1000) * 1000000};
    nanosleep(&delay, NULL);
}

void datacenter_disconnect(DataCenter *dc, unsigned int client_id) {
    if (!dc->configured) {
        return;
    }

    pthread_mutex_lock(&dc->timeout_lock);
    for (size_t i = 0; i < dc->num_timeouts; i++) {
        if (dc->timeouts[i].client_id == client_id) {
            dc->timeouts[i].client_pid = 0;
        }
    }
    pthread_mutex_unlock(&dc->timeout_lock);

    pthread_rwlock_wrlock(&dc->lock);

    size_t i = 0;

    while (i < dc->num_reservations) {
        Reservation *res = &dc->reservations[i];

        if (res->client_id == client_id && res->state == RES_STATE_PENDING) {
            for (size_t j = 0; j < res->num_vms; j++) {
                VM *vm = res->vms[j];
                Server *server = vm->server;

                pthread_mutex_lock(&server->lock);
                resources_add(&server->available, vm->type->required);
                server_remove_vm(server, vm);
                pthread_mutex_unlock(&server->lock);

                free(vm);
            }

            memmove(&dc->reservations[i], &dc->reservations[i + 1],
                    (dc->num_reservations - i - 1) * sizeof(Reservation));

            dc->num_reservations--;
        } else {
            i++;
        }
    }

    pthread_rwlock_unlock(&dc->lock);
}

static void process_timeouts(DataCenter *dc, struct timespec now) {
    size_t i = 0;
    while (i < dc->num_timeouts) {
        Timeout *t = &dc->timeouts[i];


        if (compare_time(now, t->when)) {
            i++;
        }
        else if (!t->sigterm_sent) {
            for (size_t j = 0; j < t->num_pids; j++) {
                pid_t group = -t->pids[j];
                kill(group, SIGTERM);
            }

            t->sigterm_sent = 1;
            t->when.tv_sec += KILL_DELAY;
            i++;
        }
        else {
            for (size_t j = 0; j < t->num_pids; j++) {
                pid_t group = -t->pids[j];
                if (kill(group, 0) == 0) {   // 0 - ainda tem processos vivos
                    kill(group, SIGKILL);
                }
            }

            if (t->client_pid > 0) {
                kill(t->client_pid, SIGUSR1);
            }

            dc->num_timeouts--;
            dc->timeouts[i] = dc->timeouts[dc->num_timeouts];
        }
    }
}

void *timeout_thread_fn(void *arg) {
    DataCenter *dc = (DataCenter *) arg;

    pthread_mutex_lock(&dc->timeout_lock);

    while (!dc->stop_timeouts) {
        if (dc->num_timeouts == 0) {
            pthread_cond_wait(&dc->timeout_cond, &dc->timeout_lock);
            continue;
        }

        struct timespec next = dc->timeouts[0].when;
        for (size_t i = 1; i < dc->num_timeouts; i++) {
            if (compare_time(dc->timeouts[i].when, next)) {
                next = dc->timeouts[i].when;
            }
        }

        if (pthread_cond_timedwait(&dc->timeout_cond, &dc->timeout_lock, &next) == ETIMEDOUT) {
            process_timeouts(dc, next);
        }
    }

    pthread_mutex_unlock(&dc->timeout_lock);
    return NULL;
}

void stop_timeouts(DataCenter *dc) {
    pthread_mutex_lock(&dc->timeout_lock);
    dc->stop_timeouts = 1;
    pthread_cond_signal(&dc->timeout_cond);
    pthread_mutex_unlock(&dc->timeout_lock);
}