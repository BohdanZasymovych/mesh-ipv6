# ot-ssed: Thread Synchronized Sleepy End Device (display node)

A Thread Synchronized Sleepy End Device (SSED): an MTD with the radio off when idle that uses **CSL** (Coordinated Sampled Listening) to receive data from its parent with low latency. It subscribes to the data storage service on a router and receives every new value the router pushes over CoAP. For now the value is shown in the log (`DISPLAY ...` lines); a real display only has to implement `src/display.h`.

Data flow: `ot-sed` (SED) → `POST /hb` → router with the storage service → `PUT /display` → `ot-ssed` (SSED).

On boot the board starts Thread by itself if a network (active dataset) is stored in flash. While the role is `child`, it runs a CoAP server and keeps a subscription at the router.

## CSL and polling

- **Polling** (what `ot-sed` does): the child wakes up every poll period and asks its parent for queued data. Data for the child waits at the parent until the next poll, so the delay is up to one poll period.
- **CSL**: the child wakes up for a few milliseconds every CSL period (500 ms) to listen, and the parent knows when. The parent sends the frame exactly in that window, so data arrives within one CSL period without the child asking.

The SSED still polls (every 30 s) as a keep-alive. While CSL is active, OpenThread also polls at least once per CSL timeout (20 s in NCS) to keep the parent synchronized, so the effective poll period is a bit under 20 s (`ssed status` shows the configured 30 s).

CSL needs a parent that is a CSL transmitter: a Thread 1.2+ FTD. Our `ot-node` (Nordic FTD library, Thread 1.4) already is one.

## Contract with the router (provisional)

**Subscription, SSED → router:** confirmable `POST coap://[<router>]:5683/sub`, Content-Format JSON:

```json
{"uri":"display"}
```

The router replies with any 2.xx code and remembers the request's source address (the SSED's ML-EID) and port (5683) as a subscriber. The SSED subscribes after every attach and renews every 300 s, so the router must treat a repeated subscription from the same address as an update, not a new subscriber. If the router does not answer, the SSED retries after 5, 10, 20... s (up to 300 s).

**Update, router → SSED:** `PUT` (or `POST`) `coap://[<ssed>]:5683/display`, CON or NON, Content-Format JSON:

```json
{"id":"a1b2","boot":3,"seq":17,"up":340,"v":22}
```

| Field | | |
|---|---|---|
| `id` | string, 1–8 chars, required | the SED that sent the heartbeat |
| `boot` | integer, required | the SED's boot counter |
| `seq` | integer, required | the SED's heartbeat counter |
| `up` | integer, optional | the SED's uptime, s |
| `v` | number or string up to 15 chars, optional | sensor value |

Unknown fields are ignored; nested objects and arrays are not supported. The whole payload must be shorter than 128 bytes. The SSED replies `2.04 Changed` to CON and nothing to NON.

The SSED tracks every `id`: if `seq` jumps by more than 1 within the same `boot`, the skipped updates are counted as missed; a new `boot` resets tracking for that sender; a `seq` that is not newer is ignored as a duplicate.

## Build and flash

```bash
scripts/build.sh ot-ssed
scripts/flash.sh ot-ssed
```

For real low-power runs (the USB console is suspended once attached, so the shell stops working):

```bash
scripts/build.sh ot-ssed low_power
scripts/flash.sh ot-ssed low_power
```

## Configuration

Kconfig (set in `prj.conf` or with `-- -DCONFIG_...=` on `scripts/build.sh`):

| Option | Default | |
|---|---|---|
| `CONFIG_SSED_CSL_PERIOD_MS` | 500 | CSL period, ms (10–10000, rounded down to 160 µs) |
| `CONFIG_SSED_POLL_PERIOD_MS` | 30000 | Keep-alive poll period, ms |
| `CONFIG_SSED_TARGET` | `""` | Default router address (ML-EID) |
| `CONFIG_SSED_SUB_PERIOD_SEC` | 300 | Re-subscribe period, s |
| `CONFIG_SSED_STALE_SEC` | 60 | Show "stale" after this long without updates, s |
| `CONFIG_MESH_UPDATE_MAX_SENDERS` | 8 | Senders tracked, the oldest is forgotten ([common/](../common/README.md)) |
| `CONFIG_MESH_LED` | y | Blink LED0 ([common/](../common/README.md)) |

Shell commands:

| Command | |
|---|---|
| `ssed target <ipv6>` | Set the router address (ML-EID), saved in flash; subscribes right away |
| `ssed target` | Show the router address |
| `ssed sub` | Subscribe now |
| `ssed csl <ms>` | Set the CSL period, saved in flash |
| `ssed csl` | Show the CSL period |
| `ssed status` | Role, parent RLOC16, CSL period and state, poll period, target, subscription, updates received and missed, last update and its age |

LED (P0.15): one blink = update received, three blinks = subscription failed.

## Test with an ot-node board as the router

On the **router** board (`ot-node` firmware):

```
ot dataset init new
ot dataset commit active
ot ifconfig up
ot thread start
ot state                     # wait for leader
ot dataset active -x         # copy the hex for the SSED
ot ipaddr mleid              # copy: the router address
ot coap start
ot coap resource sub         # to see the subscription arrive
```

On the **SSED** board (`ot-ssed` firmware), once:

```
ot dataset set active <hex from the router>
ot ifconfig up
ot thread start
ssed target <router ML-EID>
ot ipaddr mleid              # copy: the SSED address
```

Check:

- Router: `coap request from <SSED address> POST with payload: 7b2275726922...` (`{"uri":"display"}` as hex). SSED log: `Subscribed at [...]`
- `ssed status` on the SSED: role `child`, `csl: 500.000 ms, enabled, parent supports CSL`
- Push updates from the router. Wrap the JSON in single quotes, otherwise the shell removes the double quotes:

  ```
  ot coap put <SSED ML-EID> display con '{"id":"a1b2","boot":1,"seq":1,"up":10}'
  ot coap put <SSED ML-EID> display non-con '{"id":"a1b2","boot":1,"seq":3,"up":30,"v":22}'
  ```

  SSED log: `New sender a1b2`, `DISPLAY a1b2: v=- seq=1 boot=1`, then `missed 1 update(s)` and `DISPLAY a1b2: v=22 seq=3 boot=1`. The LED blinks once per update. `ssed status`: `2 received, 1 missed`. The router prints `coap response from ...` for the CON update only
- Send nothing for 60 s: SSED log `DISPLAY stale: ...`
- Latency: from the router, `ot ping <SSED ML-EID>` answers within about one CSL period (≤ 0.5 s); `ot ping <SED ML-EID>` to an `ot-sed` board only after its next poll (up to 3 s)
