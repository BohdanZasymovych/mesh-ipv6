# ot-ssed: Synchronized Sleepy End Device (display node)

A Thread Synchronized Sleepy End Device (SSED) that shows the values a router pushes to it.

## Behaviour

- Minimal Thread Device with the radio off when idle, using CSL (Coordinated Sampled Listening) to receive data from its parent with low latency.
- On boot it stores the network built in from `thread.dataset` (see [README](../README.md#setting-up-the-network)) and starts Thread by itself.
- While the role is `child`, it runs a CoAP server and keeps a subscription at the router: [protocol.md](../docs/protocol.md#subscription-ot-ssed--router).
- It tracks every sender and counts missed updates: [protocol.md](../docs/protocol.md#tracking-senders).
- For now the value is shown in the log (`DISPLAY ...` lines); a real display only has to implement `src/display.h`.

### CSL and polling

- **Polling** (what `ot-sed` does): the child wakes up every poll period and asks its parent for queued data. Data for the child waits at the parent until the next poll, so the delay is up to one poll period.
- **CSL:** the child wakes up for a few milliseconds every CSL period (500 ms) to listen, and the parent knows when. The parent sends the frame exactly in that window, so data arrives within one CSL period without the child asking.

The SSED still polls (every 30 s) as a keep-alive. While CSL is active, OpenThread also polls at least once per CSL timeout (20 s in NCS) to keep the parent synchronized, so the effective poll period is a bit under 20 s (`ssed status` shows the configured 30 s).

CSL needs a parent that is a CSL transmitter: a Thread 1.2+ FTD. Our `ot-node` (Nordic FTD library, Thread 1.4) already is one.

## Build variants

[Build and flash](../README.md#building-and-flashing) as `ot-ssed`.

| Variant | Adds |
|---|---|
| `low_power` | For real low-power runs: the USB console is suspended once attached, so the shell stops working |

## Hardware

| Pin | Function |
|---|---|
| P0.15 (LED) | One blink: update received. Three blinks: subscription failed |

## Configuration

Kconfig options, set in `prj.conf` or with `-- -DCONFIG_...=` on `scripts/build.sh`:

| Option | Default | Description |
|---|---|---|
| `CONFIG_SSED_CSL_PERIOD_MS` | 500 | CSL period, ms (10–10000, rounded down to 160 µs) |
| `CONFIG_SSED_POLL_PERIOD_MS` | 30000 | Keep-alive poll period, ms |
| `CONFIG_SSED_TARGET` | `""` | Default router address (ML-EID) |
| `CONFIG_SSED_SUB_PERIOD_SEC` | 300 | Re-subscribe period, s |
| `CONFIG_SSED_STALE_SEC` | 60 | Show "stale" after this long without updates, s |
| `CONFIG_MESH_UPDATE_MAX_SENDERS` | 8 | Senders tracked, the oldest is forgotten ([common](../common/README.md)) |
| `CONFIG_MESH_CHILD_TIMEOUT_SEC` | 60 | Child timeout, s: how long the parent waits before it drops this node ([common](../common/README.md)) |
| `CONFIG_MESH_LED` | y | Blink the LED ([common](../common/README.md)) |

## Shell commands

| Command | Description |
|---|---|
| `ssed target <ipv6>` | Set the router address (ML-EID), saved in flash; subscribes right away |
| `ssed target` | Show the router address |
| `ssed sub` | Subscribe now |
| `ssed csl <ms>` | Set the CSL period, saved in flash |
| `ssed csl` | Show the CSL period |
| `fwinfo` | Firmware type, git version, build time, board, Zephyr/OpenThread versions, flash used ([common](../common/README.md)) |
| `ssed status` | Role, parent RLOC16, CSL period and state, poll period, target, subscription, updates received and missed, last update and its age |

## Test

See [testing.md](../docs/testing.md#ot-ssed).
