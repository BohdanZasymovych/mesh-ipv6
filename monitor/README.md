# Topology monitor UI

Shows the Thread mesh as a graph in the browser. The data comes from one `ot-node` board built as the monitor: it sends one JSON line per fact on its second USB serial port (`ot-node/src/monitor.c`).

```
monitor board ──USB, port -if02──► monitor.py ──http://localhost:8000──► browser
```

## Run

Build and flash the monitor board (once):

```bash
scripts/build.sh ot-node -- -DEXTRA_CONF_FILE="extra_conf/monitor.conf;extra_conf/debug.conf" \
                            -DEXTRA_DTC_OVERLAY_FILE=extra_conf/monitor.overlay
scripts/flash.sh ot-node
```

Then, with the board plugged in and Thread started on it (`ot ifconfig up`, `ot thread start` in its shell):

```bash
scripts/monitor.sh                      # finds /dev/serial/by-id/*Thread_Monitor*-if02
scripts/monitor.sh --record mesh.jsonl  # also save everything received
scripts/monitor.sh --replay mesh.jsonl  # no board: play back a recording (--speed 5 for faster)
```

Open http://localhost:8000. Needs Python 3 and pyserial (`sudo apt install python3-serial`) for live mode.

| Option | Default | Meaning |
|---|---|---|
| `--port PORT` | auto | serial port of the board's data interface |
| `--record FILE` | off | append every received line to FILE |
| `--replay FILE` | off | play back a recording instead of reading the board |
| `--speed N` | 1 | replay speed factor |
| `--expire N` | 3 | forget a node after N sweeps without an answer |
| `--host`, `--http-port` | 127.0.0.1, 8000 | where the page is served |

## What the page shows

- **Graph:** routers (filled) on a circle, the leader darker, each router's children (white) next to it. The monitor board has a ring around it.
- **Links:** router–router links come from each router's route table (LQ > 0 means a direct radio link). Parent–child links come from the parents' child tables. Colour = link quality of the weaker direction: green 3, amber 2, red 1. The link tooltip shows each direction separately ("A → B" = how well B hears A); both ends of a router link report both directions, and if they disagree, both values are shown with who reported them. A child link has only one direction in the data: how well the parent hears the child.
- **RSSI** (dBm) is shown only on the monitor's own links: the other routers report link quality, not signal strength.
- **Dashed nodes** did not answer the sweep; they are known only because others report them (a parent's child table, a router's route table). The page does not guess why. Whether a child sleeps is shown only from its mode in the parent's child table (no `r` = receiver off when idle).
- **Role and mode** for every node. Leader and Router come from the RLOC16 and the leader ID; a child's type comes from its mode flags: R (receiver on when idle), D (full Thread device), N (full network data). The mode is the node's own (Mode TLV in its answer) or, if it did not answer, its parent's child table entry; the tooltip says which. REED/FED and SED/SSED are named together, because router eligibility and CSL are not in the reported data.
- **IPv6 addresses** in the node tooltip, from each node's IPv6 Address List: ML-EID (stable mesh address), OMR / global (from the Border Router's prefix, reachable from the laptop), RLOC, ALOC (e.g. the leader's) and link-local. For nodes that do not answer, only the RLOC is shown, computed from the mesh-local prefix.
- **Nodes table and events:** role, RLOC16, extended address, time since the last answer; nodes appearing, leaving, changing role.

## How it works

- `monitor.py` reads the port in a thread, skips lines that are not valid JSON, and reconnects when the board is unplugged.
- Nodes are identified by their extended address: the RLOC16 changes when a child becomes a router.
- A `hello` line (sent each time the port is opened) clears the view. A node that misses `--expire` sweeps in a row is removed.
- The page asks `/state` once a second and redraws. `index.html` is read on every request, so edits show up after a reload.
