# monitor: topology monitor UI

Shows the Thread mesh as a graph in the browser. The data comes from one `ot-node` board built as the monitor: it sends one JSON line per fact on its second USB serial port (see [ot-node](../ot-node/README.md#topology-monitor)).

## Run

Once: [build and flash](../README.md#building-and-flashing) one board as `ot-node monitor`, and [add it to the network](../README.md#add-a-node). Then, with the board plugged in:

```bash
scripts/monitor.sh                      # finds /dev/serial/by-id/*Thread_Monitor*-if02
scripts/monitor.sh --record mesh.jsonl  # also save everything received
scripts/monitor.sh --replay mesh.jsonl  # no board: play back a recording (--speed 5 for faster)
```

Open http://localhost:8000. Needs Python 3 and pyserial (`sudo apt install python3-serial`) for live mode.

| Option | Default | Description |
|---|---|---|
| `--port PORT` | auto | serial port of the board's data interface |
| `--record FILE` | off | append every received line to FILE |
| `--replay FILE` | off | play back a recording instead of reading the board |
| `--speed N` | 1 | replay speed factor |
| `--expire N` | 3 | forget a node after N sweeps without an answer |
| `--host`, `--http-port` | 127.0.0.1, 8000 | where the page is served |

## Recording a GIF

**● Record GIF** in the top right records the graph as an animated GIF, for example to show how the network forms after power-on. Click it again (**■ Stop and save**) to download the file (`topology_<start time>.gif`) to the browser's download folder.

- One frame per page update (once a second); the speed selector next to the button sets how much faster than real time the GIF plays (default 10×).
- Each frame shows the time since the start of the recording, the clock time and the number of routers and children.
- Only the changed part of each frame is stored, so a long recording stays small.
- Keep the tab visible while recording: browsers update hidden tabs less often, and frames would be missing.
- The data comes from the board only once per diagnostic sweep (`CONFIG_OT_NODE_MONITOR_SWEEP_INTERVAL_SEC`, 30 s by default), so the GIF shows changes with that resolution; the monitor board's own role changes at once.

## What the page shows

| Element | Meaning |
|---|---|
| Graph | Routers (filled) on a circle, the leader darker, each router's children (white) next to it. The monitor board has a ring around it |
| Links | Router–router links come from each router's route table (LQ > 0 means a direct radio link), parent–child links from the parents' child tables |
| Link colour | Link quality of the weaker direction: green 3, amber 2, red 1 |
| Link tooltip | Each direction separately ("A → B" = how well B hears A). Both ends of a router link report both directions; if they disagree, both values are shown with who reported them. A child link has only one direction in the data: how well the parent hears the child |
| RSSI (dBm) | Only on the monitor's own links: the other routers report link quality, not signal strength |
| Dashed node | Did not answer the sweep; known only because others report it (a parent's child table, a router's route table). The page does not guess why |
| Role | Leader and Router come from the RLOC16 and the leader ID; a child's type comes from its mode flags |
| Mode | R (receiver on when idle), D (full Thread device), N (full network data). The node's own (Mode TLV in its answer) or, if it did not answer, its parent's child table entry; the tooltip says which. Whether a child sleeps is shown only from this (no `r` = receiver off when idle). REED/FED and SED/SSED are named together, because router eligibility and CSL are not in the reported data |
| IPv6 addresses (node tooltip) | From each node's IPv6 Address List: ML-EID (stable mesh address), OMR / global (from the Border Router's prefix, reachable from the laptop), RLOC, ALOC (e.g. the leader's) and link-local. For nodes that do not answer, only the RLOC, computed from the mesh-local prefix |
| Nodes table and events | Role, RLOC16, extended address, time since the last answer; nodes appearing, leaving, changing role |

![Monitor page](../assets/monitor_ui.png)

## How it works

- `monitor.py` reads the port in a thread, skips lines that are not valid JSON, and reconnects when the board is unplugged.
- Nodes are identified by their extended address: the RLOC16 changes when a child becomes a router.
- A `hello` line (sent each time the port is opened) clears the view. A node that misses `--expire` sweeps in a row is removed.
- The page asks `/state` once a second and redraws. `index.html` is read on every request, so edits show up after a reload.
