# ot-sed: Sleepy End Device

A Thread Sleepy End Device that sends a heartbeat to a router over CoAP. A trigger pin stands in for a future sensor.

## Behaviour

- Minimal Thread Device with the radio off when idle; it polls its parent every 3 s.
- On boot it stores the network built in from `thread.dataset` (see [README](../README.md#setting-up-the-network)) and starts Thread by itself.
- While the role is `child`, it sends a heartbeat every 10 s, and right away when the trigger pin is pulled to GND. It stops when it detaches.
- Message format, CON and NON: [protocol.md](../docs/protocol.md#heartbeat-ot-sed--router).

## Build variants

[Build and flash](../README.md#building-and-flashing) as `ot-sed`.

| Variant | Adds |
|---|---|
| `low_power` | For real low-power runs: the USB console is suspended once attached, so the shell stops working |

## Hardware

| Pin | Function |
|---|---|
| P0.17 (Pro Micro D2) | Trigger: connect to GND (a button or a wire) to send a heartbeat. Internal pull-up, active low, 50 ms debounce |
| P0.15 (LED) | One blink: heartbeat acknowledged (CON) or sent (NON). Three blinks: error (timeout, error response, not attached, no target) |

P0.17 is in the left pin row, 5th pin from the USB end, right below the two GND pins. Check the pad against the [nice!nano pinout](https://nicekeyboards.com/docs/nice-nano/pinout-schematic) before soldering.

## Configuration

Kconfig options, set in `prj.conf` or with `-- -DCONFIG_...=` on `scripts/build.sh`:

| Option | Default | Description |
|---|---|---|
| `CONFIG_OPENTHREAD_POLL_PERIOD` | 3000 | Parent poll period, ms |
| `CONFIG_SED_HEARTBEAT_PERIOD_SEC` | 10 | Heartbeat period, s |
| `CONFIG_SED_HEARTBEAT_TARGET` | `""` | Default target (router ML-EID) |
| `CONFIG_SED_HEARTBEAT_CON` | y | CON heartbeats (n = NON) |
| `CONFIG_SED_TRIGGER_DEBOUNCE_MS` | 50 | Trigger debounce, ms |
| `CONFIG_MESH_CHILD_TIMEOUT_SEC` | 60 | Child timeout, s: how long the parent waits before it drops this node ([common](../common/README.md)) |
| `CONFIG_MESH_LED` | y | Blink the LED ([common](../common/README.md)) |

## Shell commands

| Command | Description |
|---|---|
| `sed target <ipv6>` | Set the target (router ML-EID), saved in flash |
| `sed target` | Show the target |
| `sed period <seconds>` | Heartbeat period until reboot |
| `sed type [con\|non]` | Show or set CON/NON, saved in flash |
| `sed send` | Send one heartbeat now |
| `fwinfo` | Firmware type, git version, build time, board, Zephyr/OpenThread versions, flash used ([common](../common/README.md)) |
| `sed status` | Role, parent RLOC16, poll period, target, type, boot, seq, last result |

## Test

See [testing.md](../docs/testing.md#ot-sed).
