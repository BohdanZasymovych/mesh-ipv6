# ot-node: Thread mesh node

Firmware for the mesh boards: the OpenThread CLI in the Zephyr shell over USB, based on Nordic's CLI sample.

## Behaviour

- On boot the board stores the network built in from `thread.dataset` (see [README](../README.md#setting-up-the-network)) and starts Thread by itself, also when no program has the serial port open.
- A new or factory-reset board stays idle until it gets one: see [Setting up the network](../README.md#setting-up-the-network).

### Topology monitor

One board built with the `monitor` variant collects the topology; all other boards stay plain `ot-node`, they answer the monitor with standard OpenThread. The laptop UI is described in [monitor](../monitor/README.md).

The monitor board shows up twice in `/dev/serial/by-id/`: `…Thread_Monitor…-if00` is the shell, `…-if02` the data port.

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

`ff03::2` reaches only full Thread devices (routers and REED/FED children). Minimal end devices (MED, SED) do not get the sweep and are known only from their parent's child table.

## Build variants

[Build and flash](../README.md#building-and-flashing) as `ot-node`, adding the variant names.

| Variant | Adds |
|---|---|
| `monitor` | Topology monitor |
| `debug` | Zephyr logging on the shell port |

A variant is a file name in `extra_conf/`: the `.conf` and, if present, the `.overlay` of that name are added. Variants combine in any order (`scripts/build.sh ot-node monitor debug`), and each combination builds into its own folder (`build/ot-node-debug-monitor`, ...).

## Configuration

Radio TX power: `CONFIG_OPENTHREAD_DEFAULT_TX_POWER` in `prj.conf` (−20 dBm), applied on every boot. `ot txpower` changes it only until the next reboot.

Topology monitor options (defaults in `Kconfig`, `monitor.conf` overrides the intervals). Extra CMake arguments go after `--`, e.g. `scripts/build.sh ot-node monitor -- -DCONFIG_OT_NODE_MONITOR_SWEEP_INTERVAL_SEC=20`.

| Option | Default | `monitor.conf` | Description |
|---|---|---|---|
| `CONFIG_OT_NODE_MONITOR_INTERVAL_SEC` | 5 | 5 | poll interval, s |
| `CONFIG_OT_NODE_MONITOR_SWEEP_INTERVAL_SEC` | 30 | 10 | minimum time between sweeps, s |
| `CONFIG_OT_NODE_MONITOR_LINE_MAX` | 2048 | | longest JSON line, bytes |
| `CONFIG_OT_NODE_MONITOR_TX_BUF_SIZE` | 4096 | | data port send buffer, bytes |
| `CONFIG_OT_NODE_MONITOR_LOG_LEVEL_DBG` | off | | readable sweep dumps in the shell (needs the `debug` variant) |

## Shell commands

The standard OpenThread CLI: see [Main commands](../README.md#main-commands). In addition:

| Command | Description |
|---|---|
| `fwinfo` | Firmware type (`node`, or `node, monitor` with the monitor variant), git version, build time, board, Zephyr/OpenThread versions, flash used ([common](../common/README.md)) |
