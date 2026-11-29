# ot-node: Thread mesh node

Firmware for the mesh boards: the OpenThread CLI in the Zephyr shell over USB, a copy of Nordic's CLI sample (`README.rst` is Nordic's original documentation). Shell usage and network setup: [main README](../README.md#opening-the-board-shell).

Thread does not start by itself (`CONFIG_OPENTHREAD_MANUAL_START`): after every boot or flash, run `ot ifconfig up` and `ot thread start`. The network settings stay in flash.

## Build variants

```bash
scripts/build.sh ot-node                  # plain node
scripts/build.sh ot-node debug            # + Zephyr logs in the shell
scripts/build.sh ot-node monitor debug    # variants combine; order does not matter
scripts/flash.sh ot-node debug            # flash with the same words as the build
```

A variant is a file name in `extra_conf/`: the `.conf` and, if present, the `.overlay` of that name are added. Each combination builds into its own folder (`build/ot-node-debug-monitor`, ...). Extra CMake arguments still go after `--`, e.g. `scripts/build.sh ot-node monitor -- -DCONFIG_OT_NODE_MONITOR_SWEEP_INTERVAL_SEC=20`.

| Variant | Adds |
|---|---|
| `monitor` | topology monitor (below) |
| `debug` | Zephyr logging on the shell port |
| `l2_logging` | verbose 802.15.4 / IPv6 packet logs |
| `low_power`, `multiprotocol`, `tcat`, `tcp` | Nordic sample options, unused here |

## Topology monitor

Build one board as the monitor; all other boards stay plain `ot-node`, they answer the monitor with standard OpenThread.

```bash
scripts/build.sh ot-node monitor
scripts/flash.sh ot-node monitor
```

Add `debug` (`scripts/build.sh ot-node monitor debug`) for Zephyr logs in the shell; readable sweep dumps also need `-- -DCONFIG_OT_NODE_MONITOR_LOG_LEVEL_DBG=y`. The board shows up twice in `/dev/serial/by-id/`: `…Thread_Monitor…-if00` is the shell, `…-if02` the data port. `scripts/monitor.sh` reads the data port and shows the topology in the browser: [monitor/README.md](../monitor/README.md).

What it does (`src/monitor.c`):

- Every poll, and right away on Thread state changes: reads its own role, addresses and neighbors (RSSI).
- Every sweep: sends a Network Diagnostic request to all routers (`ff03::2`) for their extended address, RLOC16, mode, route table, child table and IPv6 addresses.
- Sends everything as one JSON object per line on the data port, only while a program has the port open. Lines are dropped whole, never cut.

| JSON line | When | Contents |
|---|---|---|
| `hello` | port opened | firmware name, intervals |
| `self` | every poll | the monitor's role, RLOC16, partition, leader, neighbors with RSSI |
| `sweep` | sweep sent | sweep number |
| `node` | each answer | ext, RLOC16, type, mode, routes, children, IPv6 addresses |

Options (defaults in `Kconfig`, `monitor.conf` overrides the intervals):

| Option | Default | `monitor.conf` | |
|---|---|---|---|
| `CONFIG_OT_NODE_MONITOR_INTERVAL_SEC` | 5 | 5 | poll interval, s |
| `CONFIG_OT_NODE_MONITOR_SWEEP_INTERVAL_SEC` | 30 | 10 | minimum time between sweeps, s |
| `CONFIG_OT_NODE_MONITOR_LINE_MAX` | 2048 | | longest JSON line, bytes |
| `CONFIG_OT_NODE_MONITOR_TX_BUF_SIZE` | 4096 | | data port send buffer, bytes |
| `CONFIG_OT_NODE_MONITOR_LOG_LEVEL_DBG` | off | | readable sweep dumps in the shell (needs the `debug` variant) |

`ff03::2` reaches only full Thread devices (routers and REED/FED children). Minimal end devices (MED, SED) do not get the sweep and are known only from their parent's child table.
