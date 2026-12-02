# ot-sed: Thread Sleepy End Device

A Thread Sleepy End Device (MTD, radio off when idle, polls its parent every 3 s) that sends a heartbeat to a router over CoAP every 10 s, and right away when the trigger pin is pulled to GND. The trigger stands in for a future sensor.

Heartbeat: `POST coap://[<target>]:5683/hb`, confirmable (CON) or non-confirmable (NON), Content-Format JSON:

```json
{"id":"a1b2","boot":3,"seq":5,"up":123}
```

`id` is the last 4 hex digits of the board's EUI-64, `boot` counts board restarts (saved in flash), `seq` grows on every attempt and starts from 1 after a restart (gaps within one `boot` = lost packets), `up` is the uptime in seconds.

CON is retransmitted with growing pauses until acknowledged (tens of seconds), so during an outage several requests can pile up. For loss measurements use NON: one `seq` is exactly one transmission.

On boot the board starts Thread by itself if a network (active dataset) is stored in flash. The heartbeat runs while the role is `child` and stops when it detaches.

## Build and flash

```bash
scripts/build.sh ot-sed
scripts/flash.sh ot-sed
```

For real low-power runs (the USB console is suspended once attached, so the shell stops working):

```bash
scripts/build.sh ot-sed low_power
scripts/flash.sh ot-sed low_power
```

## Trigger pin

**P0.17** (Pro Micro D2): left pin row, 5th pin from the USB end, right below the two GND pins. Connect it to GND (a button or a wire) to send a heartbeat. Internal pull-up, active low, 50 ms debounce. Check the pad against the [nice!nano pinout](https://nicekeyboards.com/docs/nice-nano/pinout-schematic) before soldering.

## Configuration

Kconfig (set in `prj.conf` or with `-- -DCONFIG_...=` on `scripts/build.sh`):

| Option | Default | |
|---|---|---|
| `CONFIG_OPENTHREAD_POLL_PERIOD` | 3000 | Parent poll period, ms |
| `CONFIG_SED_HEARTBEAT_PERIOD_SEC` | 10 | Heartbeat period, s |
| `CONFIG_SED_HEARTBEAT_TARGET` | `""` | Default target (router ML-EID) |
| `CONFIG_SED_HEARTBEAT_CON` | y | CON heartbeats (n = NON) |
| `CONFIG_MESH_LED` | y | Blink LED0 on heartbeats ([common/](../common/README.md)) |
| `CONFIG_SED_TRIGGER_DEBOUNCE_MS` | 50 | Trigger debounce, ms |

Shell commands:

| Command | |
|---|---|
| `sed target <ipv6>` | Set the target (router ML-EID), saved in flash |
| `sed target` | Show the target |
| `sed period <seconds>` | Heartbeat period until reboot |
| `sed type [con\|non]` | Show or set CON/NON, saved in flash |
| `sed send` | Send one heartbeat now |
| `sed status` | Role, parent RLOC16, poll period, target, type, boot, seq, last result |

LED (P0.15): one blink = heartbeat acknowledged (CON) or sent (NON), three blinks = error (timeout, error response, not attached, no target).

## Test with an ot-node board as the router

On the **router** board (`ot-node` firmware):

```
ot dataset init new          # or: ot dataset set active <hex>, to use an existing network
ot dataset commit active
ot ifconfig up
ot thread start
ot state                     # wait for leader (or router)
ot dataset active -x         # copy the hex for the SED
ot ipaddr mleid              # copy the ML-EID: the heartbeat target
ot coap start
ot coap resource hb
```

On the **SED** board (`ot-sed` firmware), once:

```
ot dataset set active <hex from the router>
ot ifconfig up
ot thread start
sed target <router ML-EID>
```

After this the dataset and target are in flash: on the next boot the SED attaches and sends by itself.

Check:

- `sed status` on the SED: role `child`, a parent RLOC16, poll period 3000 ms
- Router, every 10 s: `coap request from <SED address> POST with payload: 7b2269...` (the JSON as hex bytes). The shell prompt `uart:~$` may appear in the middle of the hex: drop it and decode with `echo <hex> | xxd -r -p`
- SED log: `Heartbeat N: response 2.04` (2.04 Changed, the CLI's reply). With `sed type non` the router gets the request but sends no `coap response`
- Connect P0.17 to GND: the SED logs `Trigger: sending a heartbeat now` and the router gets one extra request (one per press, holding does not repeat)
- Power off the router: the SED logs `no response (ResponseTimeout)`, then `Thread role: detached` and the heartbeat stops. Power it on again and run `ot coap start`, `ot coap resource hb` on it (`ot-node` rejoins the network by itself, but the CoAP resource is not saved): the SED reattaches and the heartbeat restarts
