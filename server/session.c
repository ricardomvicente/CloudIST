#include "session.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "constants.h"
#include "filesystem.h"

static int handle_connect(DataCenter *dc, ConnectRequest *connect_req, Session *session) {
    session->client_id = connect_req->client_id;
    session->client_pid = connect_req->client_pid;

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
        
        res.timeout = header.timeout;
        res.client_pid = session->client_pid;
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

void handle_session(DataCenter *dc, ConnectRequest *connect_req) {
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
