#ifndef DATACENTER_UTILS__H
#define DATACENTER_UTILS__H

#include "datacenter.h"

/**
 * Checks if a VMType with the given id exists.
 * 
 * @param dc Pointer to Data Center.
 * @param type_id Id of VM type being checked.
 * 
 * @return Pointer to VMType if it exists.
 * @return NULL if VMType does not exist.
 */
VMType *VMType_exists(DataCenter *dc, const char* type_id);

/**
 * Simulates the placement of every VM requested in the reservation using a
 * temporary copy of each server's available resources. The Data Center state
 * is left unchanged regardless of the outcome.
 *
 * Validation fails if any requested server does not have enough available
 * resources to host all the requested VMs assigned to it or if the request 
 * does not have valid parameters (VM types that do not exist, invalid server ids).
 *
 * @param dc Data Center where the reservation will be validated.
 * @param reservation Reservation to validate.
 *
 * @return 0 if the reservation can be fully allocated.
 * @return 1 otherwise.
 */
int reservation_validate(DataCenter *dc, Reservation *reservation);

/**
 * Creates all VMs requested by the reservation, assigns them to their
 * designated servers, updates the server resource availability, and stores
 * references to the created VMs in both the reservation and the corresponding
 * server hosted VM list.
 *
 * The reservation is expected to have already passed validation before this
 * function is called. If an error occurs during the commit process, the
 * function performs a rollback of the changes made by this operation.
 *
 * @param dc Data Center where the reservation will be committed.
 * @param reservation Reservation to allocate.
 *
 * @return 0 if the reservation was successfully committed
 * @return 1 if an error occurred and the changes were rolled back.
 */
int reservation_commit(DataCenter *dc, Reservation *reservation);

/**
 * Looks up a reservation by id and checks that it is pending.
 *
 * @param dc Pointer to a Data Center.
 * @param reservation_id ID of the reservation to look up.
 *
 * @return Pointer to the Reservation if found and RES_STATE_PENDING.
 * @return NULL if not found or not in RES_STATE_PENDING (error is printed).
 */
Reservation *find_pending_reservation(DataCenter *dc, const char *reservation_id);

/**
 * Removes a VM from the list of VMs hosted by a server.
 * Must be called with server->lock held.
 *
 * @param server Pointer to the Server.
 * @param vm Pointer to the VM to remove.
 */
void server_remove_vm(Server *server, VM *vm);

/**
 * Creates the folder of every VM of the reservation and copies into it the
 * input folder of its VM type.
 *
 * @param res Pointer to the Reservation.
 *
 * @return 0 on success.
 * @return 1 on error.
 */
int prepare_vm_dirs(Reservation *res);

/**
 * Runs in the child process after fork(): sets resource limits (RAM,
 * disk) and execs the VM's workload under cpulimit. Never returns
 * (either execs successfully or calls exit(1) on failure).
 *
 * @param vm Pointer to the VM being spawned.
 * @param vm_path Folder of the VM.
 * @param exec_path Absolute path of the executable.
 * @param limit_str CPU limit for cpulimit.
 */
void spawn_vm_child(VM *vm, const char *vm_path, const char *exec_path, const char *limit_str);

/**
 * Forks one child per VM in the reservation, calling spawn_vm_child()
 * in each child and recording the pid/state in the parent.
 *
 * @param dc Pointer to a Data Center.
 * @param res Pointer to the Reservation whose VMs should be spawned.
 * @param launched Number of VMs launched.
 *
 * @return 0 on success.
 * @return 1 if any fork() call fails.
 */
int spawn_all_vms(DataCenter *dc, Reservation *res, size_t *launched);

/**
 * Converts a VM state to a human-readable string. Used by datacenter_list().
 *
 * @param state The VMState to convert.
 *
 * @return Static, human-readable string describing the state.
 */
const char *vm_state_to_string(VMState state);

/**
 * Converts a reservation state to a human-readable string. Used by
 * datacenter_list().
 *
 * @param state The ReservationState to convert.
 *
 * @return Static, human-readable string describing the state.
 */
const char *res_state_to_string(ReservationState state);

/**
 * Releases the VMs of the reservation that were not launched, returning
 * their resources to the servers.
 *
 * @param dc Pointer to a Data Center.
 * @param res Pointer to the Reservation.
 * @param launched Number of VMs launched.
 */
void release_failed_vms(DataCenter *dc, Reservation *res, size_t launched);

/**
 * If every VM of the reservation has terminated, removes the reservation
 * and frees its VMs.
 *
 * @param dc Pointer to a Data Center.
 * @param reservation_id ID of the reservation.
 */
void reservation_try_finish(DataCenter *dc, const char *reservation_id);

/**
 * Destroys the VM whose process has terminated and tries to finish its
 * reservation.
 *
 * @param dc Pointer to a Data Center.
 * @param pid PID of the terminated process.
 * @param status Status returned by wait().
 */
void vm_terminated(DataCenter *dc, pid_t pid, int status);

/**
 * Locks the servers used by the reservation, by increasing id (avoids deadlock).
 *
 * @param dc Pointer to a Data Center.
 * @param reservation Pointer to the Reservation.
 */
void reservation_lock_servers(DataCenter *dc, Reservation *reservation);

/**
 * Unlocks the servers used by the reservation.
 *
 * @param dc Pointer to a Data Center.
 * @param reservation Pointer to the Reservation.
 */
void reservation_unlock_servers(DataCenter *dc, Reservation *reservation);

/**
 * Adds the reservation to the Data Center. On error, rolls back the commit.
 *
 * @param dc Pointer to a Data Center.
 * @param reservation Pointer to the Reservation.
 *
 * @return 0 on success.
 * @return 1 on error.
 */
int reservation_insert(DataCenter *dc, Reservation *reservation);

/**
 * Compares two absolute times.
 *
 * @param a First time.
 * @param b Second time.
 *
 * @return 1 if a is before b.
 * @return 0 otherwise.
 */
int compare_time(struct timespec a, struct timespec b);

/**
 * Creates the timeout of a reservation that was just started, with the pids
 * of its running VMs. Does nothing if the reservation no longer exists or
 * none of its VMs is running.
 *
 * @param dc Pointer to a Data Center.
 * @param reservation_id ID of the reservation.
 */
void timeout_add(DataCenter *dc, char *reservation_id);

/**
 * Removes a finished VM from its reservation's timeout; when no VMs are
 * left, removes the timeout. After SIGTERM the timeout is kept, so that the
 * timeout thread still sends SIGKILL and SIGUSR1. Must be called with res_lock held.
 *
 * @param dc Pointer to a Data Center.
 * @param pid PID of the VM that ended.
 */
void timeout_vm_ended(DataCenter *dc, pid_t pid);

#endif // DATACENTER_UTILS__H