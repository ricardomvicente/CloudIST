#ifndef DATACENTER__H
#define DATACENTER__H

#include <pthread.h>
#include <stdio.h>
#include <sys/types.h>

#include "constants.h"
#include "filesystem.h"
#include "protocol.h"
#include "resources.h"

typedef struct {
    pid_t pids[MAX_RESERVATION_VMS]; // Copied: the reservation may already be
                                     // gone after the SIGTERM
    size_t num_pids;

    unsigned int client_id;                // Client that made the reservation
    pid_t client_pid;                // Gets SIGUSR1 on timeout (0 if it disconnected)

    struct timespec when;            // Absolute time (CLOCK_REALTIME), 
                                     // needed by pthread_cond_timedwait() 

    int sigterm_sent;                // 1 once SIGTERM was sent
} Timeout;

typedef struct VMType {
    char id[MAX_STRING_SIZE];         // Id of VM type. eg: "V1"
    char input_folder[MAX_PATH_SIZE]; // Folder with input for executable
    char exec_path[MAX_PATH_SIZE];    // Path for executable
    Resources required;
} VMType;

typedef enum {
    VM_STATE_RESERVED, // placed on a Server, process not started yet (waiting for 'A' command)
    VM_STATE_RUNNING, // process launched (fork()/exec() called), `pid` is valid
    VM_STATE_TERMINATED // wait() called, process finished
} VMState;

typedef struct Server Server;

typedef struct VM {
    char id[MAX_VM_ID_STRING]; // VM id. eg: "R1_V1_1"
    VMType *type;              // VM type.
    Server *server;            // Server where the VM is placed.
    pid_t pid;                 // PID of executable file.
    VMState state;             // State of the VM.
    unsigned int client_id;    // Client that reserved the VM.
} VM;

typedef struct Server {
    size_t id;           // Server ID (1, 2, 3, ...)
    Resources total;     // Resources that Server has.
    Resources available; // Resources still available.

    VM *hosted_vms[MAX_HOSTED_VMS];
    size_t num_hosted_vms;

    pthread_mutex_t lock; // Protects available, hosted_vms and num_hosted_vms
} Server;

typedef enum {
    RES_STATE_PENDING, // Reserved via 'R', waiting for 'A'
    RES_STATE_RUNNING, // 'A' was called
    RES_STATE_FINISHED // All VMs in this reservation have terminated
} ReservationState;

typedef struct ReservationPair {
    char vm_type_id[MAX_STRING_SIZE]; // VM type. e.g: "V1"
    size_t amount;    // Amount of VMs with the given type being reserved.
    size_t server_id; // Server where each VM will be running on.

    VMType *vm_type; // Used for search optimization.
} ReservationItem;

typedef struct Reservation {
    char id[MAX_STRING_SIZE]; // id of reservation.

    size_t timeout; // timeout in seconds.

    ReservationItem items[MAX_RESERVATIONS_ITEMS]; // List of reservations items
    size_t items_count;

    VM *vms[MAX_RESERVATION_VMS]; // List of VMs in this reservation.
    size_t num_vms;               // Number of VMs in this reservation.
    ReservationState state;       // State of the reservation.
    unsigned int client_id;       // Client that made the reservation.

    pid_t client_pid; // Process id of the client.
} Reservation;

typedef struct DataCenter {
    Server *servers;    // List of Servers.
    size_t num_servers; // Number of Servers.

    VMType vm_types[MAX_VM_TYPES];
    size_t num_vm_types;

    Reservation reservations[MAX_RESERVATIONS];
    size_t num_reservations;
    pthread_mutex_t res_lock; // Protects reservations, num_reservations and the
                              // pid/state of the VMs

    int configured; // Whether the datacenter is configured or not.
    size_t
        local_cores; // Local cores given to CloudIST (used to compute CPULIMIT)

    pthread_rwlock_t
        lock; // Read: R, A, waiter, VM release | Write: D, L, stop_waiter, disconnect

    int stop_waiter; // Set to 1 by main (in write mode) to end the waiter thread

    Timeout timeouts[MAX_RESERVATIONS]; // Pending timeouts of running reservations
    size_t num_timeouts;
    int stop_timeouts; // Set to 1 by main to end the timeout thread
    pthread_mutex_t timeout_lock; // Protects timeouts, num_timeouts and stop_timeouts
    pthread_cond_t timeout_cond;  // Wakes the timeout thread (new timeout or stop)
} DataCenter;

/**
 * Initializes a Data Center.
 *
 * @param dc DataCenter being initialized.
 */
void datacenter_init(DataCenter *dc);

/**
 * Destroys a Data Center.
 *
 * @param dc DatacCenter being destroyed.
 */
void datacenter_destroy(DataCenter *dc);

/**
 * Configures a given Data Center.
 *
 * @param dc Pointer to Datacenter being configured.
 * @param resources Pointer to resources of every PC on the Datacenter.
 * @param local_cores Number of local cores.
 *
 * @return 0 on success.
 * @return 1 on error.
 */
int datacenter_configure(DataCenter *dc, size_t num_pcs, Resources *resources,
                         size_t local_cores);

/**
 * Defines a VM for the Data Center
 *
 * @param dc Pointer to a Data Center.
 * @param type Pointer to VM type.
 *
 * @return 0 on success.
 * @return 1 on error.
 */
int datacenter_define_VM(DataCenter *dc, struct VMType *type);

/**
 * Reserves a set of VMs for a given reservation.
 *
 * @param dc Pointer to a Data Center.
 * @param reservation Pointer to a Reservation.
 * @param client_id Client ID
 *
 * @return 0 on success.
 * @return 1 on error.
 */
int datacenter_reserve(DataCenter *dc, Reservation *reservation,
                       unsigned int client_id);

/**
 * Collects information about all VMs currently
 * allocated on the Data Center servers.
 *
 * @param dc Pointer to a Data Center.
 * @param vms Output array where VM information will be stored.
 * @param max_vms Maximum number of entries that fit in vms.
 * @param num_vms Output pointer where the number of collected VMs
 * will be stored
 *
 * @return 0 on success.
 * @return 1 on error.
 */
int datacenter_list(DataCenter *dc, VMInfo *vms, size_t max_vms,
                    size_t *num_vms);

/**
 * Executes a reservation, launching the VMs.
 *
 * @param dc Pointer to a Data Center.
 * @param reservation_id ID of the reservation to execute.
 *
 * @return 0 on success.
 * @return 1 on error.
 */
int datacenter_execute(DataCenter *dc, const char *reservation_id);

/**
 * Executes a delay command.
 *
 * @param delay_ms Delay in ms.
 */
void datacenter_wait(unsigned int delay_ms);

/**
 * Ends a client's session: removes its reservations that are not running
 * and stops sending it SIGUSR1 on timeouts.
 * Running reservations and VM types are kept.
 *
 * @param dc Pointer to a Data Center.
 * @param client_id ID of the client that disconnected.
 */
void datacenter_disconnect(DataCenter *dc, unsigned int client_id);

/**
 * Waits for any VM process to terminate and destroys it.
 * When there are no children, it ends if stop_waiter is set.
 *
 * @param arg Pointer to the Data Center.
 *
 * @return NULL.
 */
void *waiter_thread_fn(void *arg);

/**
 * Tells the waiter thread to end once no VMs are left running.
 *
 * @param dc Pointer to a Data Center.
 */
void stop_waiter(DataCenter *dc);

/**
 * Waits until the next timeout expires. Then sends SIGTERM to the VMs of the
 * reservation and, KILL_DELAY seconds later, SIGKILL to those still alive and
 * SIGUSR1 to the client. Ends when stop_timeouts is set.
 *
 * @param arg Pointer to the Data Center.
 *
 * @return NULL.
 */
void *timeout_thread_fn(void *arg);

/**
 * Tells the timeout thread to end.
 *
 * @param dc Pointer to a Data Center.
 */
void stop_timeouts(DataCenter *dc);

#endif // DATACENTER__H