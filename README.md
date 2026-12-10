# CloudIST

Simulates a data center that rents virtual machines (VMs are processes).
The **server** (`server/`) manages servers, VM types and reservations; the
**client** (`client/`) sends commands to it through named pipes (FIFOs).

## Build

```sh
make -C server && make -C client
```

## Run

```sh
./server/cloudIST <SERVERS> <RAM> <DISK> <CPU> <LOCAL_CORES> <MAX_CLIENTS> <REGISTER_FIFO>
./client/client <ID> <REQ_FIFO> <RESP_FIFO> <REGISTER_FIFO> [file.conf]
```

Without `file.conf` the client reads from the keyboard. FIFO paths must have
fewer than 40 characters.

| Command | Meaning |
|---|---|
| `D <TYPE> <INPUTS_DIR> <EXEC_PATH> <RAM> <DISK> <VCPU>` | define a VM type |
| `R <ID> <TIMEOUT> [<TYPE> <COUNT> <SERVER>]+` | reserve VMs (`TIMEOUT` in s) |
| `A <ID>` | start a reservation |
| `L` | list all allocated VMs |
| `E <MS>` | wait (client only) |
| `H` / `Q` | help / disconnect and exit |

## How it works

- The main thread reads connections from the registration FIFO (opened
  `O_RDWR`) into a producer-consumer buffer; `MAX_CLIENTS` worker threads
  serve one client each.
- `A` copies the inputs to `/tmp/CloudIST-117850/<RES>/<VM>` and forks one
  process per VM (RAM/disk limited with `setrlimit`, no `cpulimit`). A waiter
  thread collects the VMs that end.
- A timeout thread sends `SIGTERM` when the `TIMEOUT` passes, `SIGKILL` 2 s
  later to the VMs still alive, and then `SIGUSR1` to the client, which
  prints an error and disconnects.
- On disconnect, reservations not started are deleted; running VMs and VM
  types stay.

## Example

```sh
mkdir -p /tmp/cloudist-demo/inputs
printf '#!/bin/bash\necho "VM in $(pwd)"\nsleep 1\n' > /tmp/cloudist-demo/quick.sh
printf '#!/bin/bash\nexec sleep 60\n' > /tmp/cloudist-demo/long.sh
printf '#!/bin/bash\ntrap "" TERM\nwhile true; do sleep 0.2; done\n' > /tmp/cloudist-demo/stubborn.sh
chmod +x /tmp/cloudist-demo/*.sh

# Terminal 1: server with MAX_CLIENTS = 2
./server/cloudIST 2 8 100 4 4 2 /tmp/cloudist.reg

# Terminals 2, 3 and 4: three clients
./client/client 1 /tmp/c1.req /tmp/c1.resp /tmp/cloudist.reg
./client/client 2 /tmp/c2.req /tmp/c2.resp /tmp/cloudist.reg
./client/client 3 /tmp/c3.req /tmp/c3.resp /tmp/cloudist.reg
```

Only two clients are served at a time: the third one only shows
`CloudIST - Connected!` after one of the others leaves.

In client 1:

```
D Quick /tmp/cloudist-demo/inputs /tmp/cloudist-demo/quick.sh 1 1 0.5
D Long /tmp/cloudist-demo/inputs /tmp/cloudist-demo/long.sh 1 1 1
D Stubborn /tmp/cloudist-demo/inputs /tmp/cloudist-demo/stubborn.sh 1 1 1
R R1 10 Quick 2 1
A R1
L
R R2 2 Long 1 1 Stubborn 1 2
A R2
L
```

- `R1`: the VMs print their folder in terminal 1 and, 1 s later, the server
  prints `Reservation R1 finished!`.
- `R2`: at 2 s `Long` ends with `SIGTERM`; `Stubborn` ignores it and gets
  `SIGKILL` at 4 s. Client 1 then prints `Reservation timed out.
  Exiting...` and leaves, and client 3 gets connected.
- In client 2, `L` shows the VMs of every client; a reservation made with
  `R` and never started disappears when its client leaves.

Cleanup: `rm -rf /tmp/cloudist-demo /tmp/CloudIST-117850 /tmp/cloudist.reg`.
