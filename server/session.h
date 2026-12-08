#ifndef SESSION__H
#define SESSION__H

#include "datacenter.h"
#include "protocol.h"

typedef struct {
    int req_fd;
    int resp_fd;
    unsigned int client_id;
    pid_t client_pid;
} Session;

/*TODO FAZER COMENTÁRIOS*/
void handle_session(DataCenter *dc, ConnectRequest *connect_req);

#endif