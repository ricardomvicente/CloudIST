#ifndef PROTOCOL__H
#define PROTOCOL__H

#include <stddef.h>

#include "constants.h"

/* Tem de ser igual a client/api.h */
typedef enum {
        CONNECT = 1,
        DISCONNECT = 2,
        DEFINE = 3,
        RESERVE = 4,
        EXE = 5,
        LIST = 6,
        NOOP = 7
} Opcode;

typedef struct {
        char opcode;
        char req_pipe_path[MAX_PIPE_PATH_LENGTH];
        char resp_pipe_path[MAX_PIPE_PATH_LENGTH];
        unsigned int client_id;
} ConnectRequest;

typedef struct {
        char result;
        size_t num_servers;
        size_t ram;
        size_t disk;
        double cpus;
} ConnectResponse;

typedef struct {
    char reservation_id[MAX_STRING_SIZE];
    size_t items_count;
} ReserveHeader;

typedef struct {
    char vm_type_id[MAX_STRING_SIZE];
    size_t amount;
    size_t server_id;
} ReserveItem;

typedef struct {
    char result;
    size_t num_vms;
} ListHeader;

typedef struct {
    char vm_id[MAX_VM_ID_STRING];
    char vm_type_id[MAX_STRING_SIZE];
    int client_id;
    size_t server_id;
    char vm_state;
} VMInfo;

#endif // PROTOCOL__H