#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "api.h"
#include "filesystem.h"
#include "parser.h"

// TODO perguntar ao stor se é melhor assim ou com uma struct
static int req_pipe_fd = -1;
static int resp_pipe_fd = -1;
static char req_path[MAX_PIPE_PATH_LENGTH];
static char resp_path[MAX_PIPE_PATH_LENGTH];

void pretty_print_cloud_specs(size_t num_servers, size_t ram, size_t disk,
                              double cpus) {
    printf("╔══════════════════════════════════════════╗\n");
    printf("║         CloudIST - Connected!            ║\n");
    printf("╠══════════════════════════════════════════╣\n");
    printf("║                                          ║\n");
    printf("║  Servers       : %-24zu║\n", num_servers);
    printf("║  RAM / Server  : %-24zu║\n", ram);
    printf("║  Disk / Server : %-24zu║\n", disk);
    printf("║  CPUs / Server : %-24.2f║\n", cpus);
    printf("║                                          ║\n");
    printf("╚══════════════════════════════════════════╝\n");
    printf("\n");
}

char *convert_vm_state_to_string(VMState state) {
    switch (state) {
    case VM_STATE_RESERVED:
        return "RESERVED";
    case VM_STATE_RUNNING:
        return "RUNNING";
    case VM_STATE_TERMINATED:
        return "TERMINATED";
    default:
        return "UNKNOWN";
    }
}

void print_vm(char *vm_id, char *vm_type_id, size_t server_id, char vm_state) {
    printf("VM ID : %s | VM Type: %s | Server ID: %zu | State: %s\n", vm_id,
           vm_type_id, server_id,
           convert_vm_state_to_string((VMState)vm_state));
}

static void close_session(void) {
    if (req_pipe_fd != -1 && close(req_pipe_fd) == -1) {
        perror("close error");
    }
    if (resp_pipe_fd != -1 && close(resp_pipe_fd) == -1) {
        perror("close error");
    }
    req_pipe_fd = -1;
    resp_pipe_fd = -1;

    if (unlink(req_path) != 0 && errno != ENOENT) {
        perror("unlink error");
    }
    if (unlink(resp_path) != 0 && errno != ENOENT) {
        perror("unlink error");
    }
}

int cloudIst_connect(char const *req_pipe_path, char const *resp_pipe_path,
                     char const *server_pipe_path, unsigned int client_id) {

    if (req_pipe_path == NULL || resp_pipe_path == NULL ||
        server_pipe_path == NULL || req_pipe_path[0] == '\0' ||
        resp_pipe_path[0] == '\0' || server_pipe_path[0] == '\0' ||
        strlen(req_pipe_path) >= MAX_PIPE_PATH_LENGTH ||
        strlen(resp_pipe_path) >= MAX_PIPE_PATH_LENGTH) {
        fprintf(stderr, "Invalid pipe path.\n");
        return 1;
    }

    memset(req_path, 0, MAX_PIPE_PATH_LENGTH);
    memset(resp_path, 0, MAX_PIPE_PATH_LENGTH);
    strncpy(req_path, req_pipe_path, MAX_PIPE_PATH_LENGTH - 1);
    strncpy(resp_path, resp_pipe_path, MAX_PIPE_PATH_LENGTH - 1);

    if ((unlink(req_path) != 0 && errno != ENOENT) ||
        (unlink(resp_path) != 0 && errno != ENOENT)) {
        perror("unlink error");
        return 1;
    }

    if (mkfifo(req_path, 0666) != 0) {
        perror("mkfifo error");
        return 1;
    }

    if (mkfifo(resp_path, 0666) != 0) {
        perror("mkfifo error");
        close_session();
        return 1;
    }

    ConnectRequest req;
    memset(&req, 0, sizeof(req)); // TODO perguntar ao stor se é overkill (=
                                  // {0}) garante o padding
    req.opcode = (char)CONNECT;
    strcpy(req.req_pipe_path, req_path); // tamanho certo garantido antes
    strcpy(req.resp_pipe_path, resp_path);
    req.client_id = client_id;

    int server_fd = open(server_pipe_path, O_WRONLY);
    if (server_fd == -1) {
        perror("open error");
        close_session();
        return 1;
    }

    if (write_all(server_fd, &req, sizeof(req)) != 1) {
        close(server_fd);
        close_session();
        return 1;
    }

    if (close(server_fd) == -1) {
        perror("close error");
        close_session();
        return 1;
    }

    req_pipe_fd = open(req_path, O_WRONLY);
    if (req_pipe_fd == -1) {
        perror("open error");
        close_session();
        return 1;
    }

    resp_pipe_fd = open(resp_path, O_RDONLY);
    if (resp_pipe_fd == -1) {
        perror("open error");
        close_session();
        return 1;
    }

    ConnectResponse resp;
    if (read_all(resp_pipe_fd, &resp, sizeof(resp)) != 1) {
        fprintf(stderr, "Failed to receive connect response.\n");
        close_session();
        return 1;
    }

    if (resp.result != 0) {
        fprintf(stderr, "Server refused the connection.\n");
        close_session();
        return 1;
    }

    // Print server's specifications to stdout
    pretty_print_cloud_specs(resp.num_servers, resp.ram, resp.disk, resp.cpus);
    return 0;
}

int cloudIst_disconnect(void) {
    if (req_pipe_fd == -1 || resp_pipe_fd == -1) {
        fprintf(stderr, "Client is not connected!\n");
        return 1;
    }

    char opcode = (char)DISCONNECT;
    if (write_all(req_pipe_fd, &opcode, sizeof(char)) == -1) {
        perror("write error");
        close_session();
        return 1;
    }

    close_session();
    return 0;
}

int cloudIst_define(VMType vm_type) {
    if (req_pipe_fd == -1 || resp_pipe_fd == -1) {
        fprintf(stderr, "Client is not connected!\n");
        return 1;
    }

    char opcode = (char)DEFINE;

    VMType req_vm_type;
    memset(&req_vm_type, 0,
           sizeof(req_vm_type)); // TODO perguntar ao stor se é overkill (= {0})
                                 // garante o padding
    strcpy(req_vm_type.id, vm_type.id);
    strcpy(req_vm_type.input_folder, vm_type.input_folder);
    strcpy(req_vm_type.exec_path, vm_type.exec_path);
    req_vm_type.required.ram = vm_type.required.ram;
    req_vm_type.required.disk = vm_type.required.disk;
    req_vm_type.required.cpu = vm_type.required.cpu;

    if (write_all(req_pipe_fd, &opcode, sizeof(char)) == -1) {
        perror("write error");
        close_session();
        return 1;
    }

    if (write_all(req_pipe_fd, &req_vm_type, sizeof(VMType)) == -1) {
        perror("write error");
        close_session();
        return 1;
    }

    char resp_result;
    if (read_all(resp_pipe_fd, &resp_result, sizeof(char)) != 1) {
        perror("read error");
        close_session();
        return 1;
    }

    if (resp_result != 0) {
        return 1;
    }

    return 0;
}

int cloudIst_reserve(Reservation reservation) {
    if (req_pipe_fd == -1 || resp_pipe_fd == -1) {
        fprintf(stderr, "Client is not connected!\n");
        return 1;
    }
    if (reservation.items_count == 0 ||
        reservation.items_count > MAX_RESERVATIONS_ITEMS) {
        fprintf(stderr, "Invalid number of reservation items.\n");
        return 1;
    }

    char opcode = (char)RESERVE;
    if (write_all(req_pipe_fd, &opcode, sizeof(char)) != 1) {
        perror("write error");
        close_session();
        return 1;
    }

    ReserveHeader header;
    memset(&header, 0, sizeof(header));
    strncpy(header.reservation_id, reservation.id, MAX_STRING_SIZE - 1);
    header.items_count = reservation.items_count;

    if (write_all(req_pipe_fd, &header, sizeof(header)) != 1) {
        perror("write error");
        close_session();
        return 1;
    }

    for (size_t i = 0; i < reservation.items_count; i++) {
        ReserveItem item;
        memset(&item, 0, sizeof(item));
        strncpy(item.vm_type_id, reservation.items[i].vm_type_id,
                MAX_STRING_SIZE - 1);
        item.amount = reservation.items[i].amount;
        item.server_id = reservation.items[i].server_id;

        if (write_all(req_pipe_fd, &item, sizeof(item)) != 1) {
            perror("write error");
            close_session();
            return 1;
        }
    }

    char resp_result;
    if (read_all(resp_pipe_fd, &resp_result, sizeof(char)) != 1) {
        perror("read error");
        close_session();
        return 1;
    }

    if (resp_result != 0) {
        return 1;
    }

    return 0;
}

int cloudIst_run(char *reservation_id) {
    if (req_pipe_fd == -1 || resp_pipe_fd == -1) {
        fprintf(stderr, "Client is not connected!\n");
        return 1;
    }

    if (reservation_id == NULL || strlen(reservation_id) >= MAX_STRING_SIZE) {
        return 1;
    }

    char opcode = (char)EXE;
    if (write_all(req_pipe_fd, &opcode, sizeof(char)) == -1) {
        perror("write error");
        close_session();
        return 1;
    }

    char res_id[MAX_STRING_SIZE];
    memset(res_id, 0,
           sizeof(res_id)); // TODO VERIFICAR COM O STOR SE É OVER KILL (= {0})
    strncpy(res_id, reservation_id, MAX_STRING_SIZE - 1);

    if (write_all(req_pipe_fd, res_id, sizeof(res_id)) == -1) {
        perror("write error");
        close_session();
        return 1;
    }

    char resp_result;
    if (read_all(resp_pipe_fd, &resp_result, sizeof(char)) != 1) {
        perror("read error");
        close_session();
        return 1;
    }

    if (resp_result != 0) {
        return 1;
    }

    return 0;
}

int cloudIst_list_vms() {
    if (req_pipe_fd == -1 || resp_pipe_fd == -1) {
        fprintf(stderr, "Client is not connected!\n");
        return 1;
    }

    char opcode = (char)LIST;
    if (write_all(req_pipe_fd, &opcode, sizeof(char)) != 1) {
        perror("write error");
        close_session();
        return 1;
    }

    ListHeader header;
    if (read_all(resp_pipe_fd, &header, sizeof(header)) != 1) {
        perror("read error");
        close_session();
        return 1;
    }

    if (header.result != 0) {
        return 1;
    }

    for (size_t i = 0; i < header.num_vms; i++) {
        VMInfo vm;
        if (read_all(resp_pipe_fd, &vm, sizeof(vm)) != 1) {
            perror("read error");
            close_session();
            return 1;
        }
        vm.vm_id[MAX_VM_ID_STRING - 1] = '\0';
        vm.vm_type_id[MAX_STRING_SIZE - 1] = '\0';

        print_vm(vm.vm_id, vm.vm_type_id, vm.server_id, vm.vm_state);
    }

    return 0;
}

int send_command(ParsedCommand *cmd) {

    switch (cmd->type) {
    case CMD_DEFINE:
        if (cloudIst_define(cmd->data.vmtype)) {
            fprintf(stderr, "Error defining VM type %s\n", cmd->data.vmtype.id);
        } else {
            fprintf(stdout, "Defined VM %s\n", cmd->data.vmtype.id);
        }
        break;

    case CMD_RESERVE:
        if (cloudIst_reserve(cmd->data.reservation)) {
            fprintf(stderr, "Error making reservation %s\n",
                    cmd->data.reservation.id);
        } else {
            fprintf(stdout, "Reserved %s\n", cmd->data.reservation.id);
        }
        break;

    case CMD_EXECUTE:
        if (cloudIst_run(cmd->data.id)) {
            fprintf(stderr, "Failed to execute reservation %s.\n",
                    cmd->data.id);
        } else {
            printf("Running reservation %s\n", cmd->data.id);
        }
        break;

    case CMD_LIST:
        if (cloudIst_list_vms()) {
            fprintf(stderr, "Failed to list VMs.\n");
        } else {
            printf("show list\n"); // TODO isto está sem o \n. Devo acrescentar?
        }
        break;

    case CMD_WAIT:
        if (cmd->data.delay > 0) {
            printf("Waiting...\n");
            struct timespec delay = {
                .tv_sec = (time_t)(cmd->data.delay / 1000U),
                .tv_nsec = (long)(cmd->data.delay % 1000U) * 1000000L};
            nanosleep(&delay, NULL);
        }
        break;

    case CMD_EMPTY:
        break;

    case CMD_HELP:
        break;

    case CMD_INVALID:
        return 1;

    case EOC:
        return 1;
    }

    return 0;
}