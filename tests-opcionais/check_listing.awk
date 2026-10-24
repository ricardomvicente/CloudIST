# Checks every "L" listing found in the stdout of cloudIST.
#
# 1. No interleaving: between the "DATA CENTER STATUS" header and the closing
#    line of a listing there can only be lines of that listing (no output of
#    commands run by other threads).
# 2. Consistent state (no partial changes of other commands):
#    - for each server, Available = Total - sum of the requirements of the
#      VMs it hosts (vCPU, RAM and disk);
#    - every hosted VM belongs to a listed reservation, on the same server;
#    - every VM of a PENDING reservation is hosted on its server as RESERVED.
#
# Prints "VIOLATION ..." lines, then "BLOCKS <n>" and a summary of the last
# listing: "LAST reservations=<r> hosted=<h> clean=<0|1>" and one
# "USED <server> <vcpu> <ram> <disk>" line per server.

function trim(s) {
    gsub(/^[ \t]+|[ \t]+$/, "", s)
    return s
}

# Text after `key` up to the next "|" (or the end of the line).
function field(line, key,    i, rest, j) {
    i = index(line, key)
    if (i == 0) return ""
    rest = substr(line, i + length(key))
    j = index(rest, "|")
    if (j > 0) rest = substr(rest, 1, j - 1)
    return trim(rest)
}

# Numbers that appear after `key`, stored in arr[1..n].
function numbers(line, key, arr,    s, n, i, k, tmp) {
    s = substr(line, index(line, key) + length(key))
    n = split(s, tmp, /[^0-9.]+/)
    k = 0
    for (i = 1; i <= n; i++) {
        if (tmp[i] != "") arr[++k] = tmp[i]
    }
    return k
}

function violation(msg) {
    printf "VIOLATION listing %d (stdout line %d): %s\n", blocks, start_line, msg
    bad = 1
}

function start_block() {
    if (in_block) violation("a new listing started inside another one (interleaved output)")
    in_block = 1
    blocks++
    start_line = NR
    split("", server); split("", tcpu); split("", tram); split("", tdisk)
    split("", acpu); split("", aram); split("", adisk)
    split("", hv_server); split("", hv_type); split("", hv_state)
    split("", req_cpu); split("", req_ram); split("", req_disk)
    split("", rstate); split("", alloc_server); split("", alloc_res)
    cur_server = ""; cur_res = ""; nres = 0
}

function end_block(    k, vm, scpu, sram, sdisk, nhosted, clean) {
    in_block = 0
    nhosted = 0
    clean = 1
    split("", used_out)
    for (k in server) {
        scpu = 0; sram = 0; sdisk = 0
        for (vm in hv_server) {
            if (hv_server[vm] != k) continue
            if (!(hv_type[vm] in req_cpu)) {
                violation("VM " vm " has type " hv_type[vm] ", which is not listed")
                continue
            }
            scpu += req_cpu[hv_type[vm]]
            sram += req_ram[hv_type[vm]]
            sdisk += req_disk[hv_type[vm]]
        }
        if (tcpu[k] - scpu - acpu[k] > 0.005 || acpu[k] - (tcpu[k] - scpu) > 0.005)
            violation("server #" k ": available vCPUs " acpu[k] " != total " tcpu[k] " - hosted " scpu)
        if (tram[k] - sram != aram[k])
            violation("server #" k ": available RAM " aram[k] " != total " tram[k] " - hosted " sram)
        if (tdisk[k] - sdisk != adisk[k])
            violation("server #" k ": available disk " adisk[k] " != total " tdisk[k] " - hosted " sdisk)
        if (acpu[k] != tcpu[k] || aram[k] != tram[k] || adisk[k] != tdisk[k]) clean = 0
        used_out[k] = sprintf("USED %s %.2f %d %d", k, scpu, sram, sdisk)
    }
    for (vm in hv_server) {
        nhosted++
        if (!(vm in alloc_res))
            violation("VM " vm " is hosted on server #" hv_server[vm] " but no listed reservation has it")
        else if (alloc_server[vm] != hv_server[vm])
            violation("VM " vm " is hosted on server #" hv_server[vm] " but its reservation says #" alloc_server[vm])
    }
    for (vm in alloc_res) {
        if (rstate[alloc_res[vm]] != "PENDING") continue
        if (!(vm in hv_server))
            violation("VM " vm " of PENDING reservation " alloc_res[vm] " is not hosted on any server")
        else if (hv_server[vm] != alloc_server[vm])
            violation("VM " vm " of PENDING reservation " alloc_res[vm] " is on the wrong server")
        else if (hv_state[vm] != "RESERVED")
            violation("VM " vm " of PENDING reservation " alloc_res[vm] " has state " hv_state[vm])
    }
    last_res = nres
    last_hosted = nhosted
    last_clean = clean
    split("", last_used)
    for (k in used_out) last_used[k] = used_out[k]
}

/DATA CENTER STATUS/ { start_block(); next }

!in_block { next }

/^=+-+$/ { end_block(); next }

/^$/ || /^\[ PHYSICAL SERVERS \]/ || /^-+$/ || /^\[ DEFINED VM TYPES \]/ || /^\[ RESERVATIONS \]/ { next }

/^ Server #[0-9]+$/ {
    cur_server = substr($0, index($0, "#") + 1)
    server[cur_server] = 1
    next
}

/Resources Total +: / {
    numbers($0, ":", n); tcpu[cur_server] = n[1] + 0; tram[cur_server] = n[2] + 0; tdisk[cur_server] = n[3] + 0
    next
}

/Resources Available +: / {
    numbers($0, ":", n); acpu[cur_server] = n[1] + 0; aram[cur_server] = n[2] + 0; adisk[cur_server] = n[3] + 0
    next
}

/Resources Used +: / || /└─ Hosted VMs \([0-9]+\):$/ || /^ +\(None\)$/ { next }

/ VM ID : / {
    vm = field($0, "VM ID :")
    hv_server[vm] = cur_server
    hv_type[vm] = field($0, "Type:")
    hv_state[vm] = field($0, "State:")
    next
}

/^  \* Type ID: / {
    t = field($0, "Type ID:")
    numbers($0, "Requirements:", n)
    req_cpu[t] = n[1] + 0; req_ram[t] = n[2] + 0; req_disk[t] = n[3] + 0
    next
}

/├─ Executable : / || /└─ Input Dir  : / { next }

/^  \* Reservation ID: / {
    cur_res = field($0, "Reservation ID:")
    rstate[cur_res] = field($0, "State:")
    nres++
    next
}

/├─ Requested Pairs:$/ || /│    • / || /└─ Allocated VMs:$/ { next }

/ ID: .*\| Host Server: #[0-9]+$/ {
    vm = field($0, "ID:")
    alloc_res[vm] = cur_res
    alloc_server[vm] = substr($0, index($0, "Host Server: #") + 14)
    next
}

{
    violation("unexpected line inside the listing (interleaved output?): \"" $0 "\"")
}

END {
    if (in_block) violation("the listing never ends (interleaved or truncated output)")
    print "BLOCKS " blocks + 0
    if (blocks > 0) {
        print "LAST reservations=" last_res " hosted=" last_hosted " clean=" last_clean
        for (k in last_used) print last_used[k]
    }
    exit bad
}
