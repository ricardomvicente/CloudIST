#define MAX_STRING_SIZE 40
#define MAX_PATH_SIZE 1024

#define MAX_VM_TYPES           128
#define MAX_VM_ID_STRING       MAX_STRING_SIZE + 4 // 4 = "_" + 3 digits
#define MAX_HOSTED_VMS         128

#define MAX_RESERVATIONS       256
#define MAX_RESERVATIONS_ITEMS 32
#define MAX_RESERVATION_VMS    128

#define VM_BASE_DIR            "/tmp/CloudIST-117850" // Root of the VM folders
#define COPY_BUFFER_SIZE       4096            // Bytes per read() when copying

#define VM_REFRESH_MS          10             // Waiter pause when no VM is running

#define MAX_PIPE_PATH_LENGTH   40

#define KILL_DELAY             2            // Time between SIGTERM and SIGKILL in seconds