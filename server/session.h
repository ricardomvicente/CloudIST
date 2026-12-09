#ifndef SESSION__H
#define SESSION__H

#include "datacenter.h"
#include "protocol.h"

typedef struct {
    int req_fd;             // Request pipe (client -> server)
    int resp_fd;            // Response pipe (server -> client)
    unsigned int client_id; // Client id sent in the connect request
    pid_t client_pid;       // Client pid, used to send SIGUSR1 on timeout
} Session;

/**
 * Handles a client session: opens the client's pipes and answers the connect
 * request, then reads and executes commands until the client disconnects
 * (or its request pipe is closed). On exit, removes the client's reservations
 * that are not running and closes the pipes.
 *
 * @param dc Pointer to a Data Center.
 * @param connect_req Connect request read from the registration FIFO.
 */
void handle_session(DataCenter *dc, ConnectRequest *connect_req);

#endif