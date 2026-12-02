# ot-router: storage router

A Thread router (FTD) that runs the data storage service of the project. It receives heartbeats from sleepy end devices, stores them, tracks every sender, and pushes each new value to its subscribers.

Data flow: `ot-sed` (SED) → `POST /hb` → **ot-router** → `PUT /display` → `ot-ssed` (SSED, CSL).

On boot the board starts Thread by itself if a network (active dataset) is stored in flash. It is router eligible and, after attaching as a child, asks for the router role right away (`otThreadBecomeRouter()`, which OpenThread marks as a testing/demo API) instead of waiting up to 120 s, so SEDs and SSEDs can use it as their parent. It is also a CSL transmitter (Nordic FTD library, Thread 1.4), which `ot-ssed` needs. The OpenThread CLI stays available in the shell (`ot ...`).

## Contract

The formats of [ot-sed](../ot-sed/README.md) and [ot-ssed](../ot-ssed/README.md#contract-with-the-router-provisional); the router implements them, the other apps are unchanged.

**Heartbeat, SED → router:** `POST` (or `PUT`) `coap://[<router ML-EID>]:5683/hb`, CON or NON, JSON:

```json
{"id":"a1b2","boot":3,"seq":17,"up":340,"v":22}
```

`id` (string, up to 8 chars), `boot`, `seq` required; `up`, `v` (number or string up to 15 chars) optional; unknown fields ignored; payload under 128 bytes. Reply to CON: `2.04 Changed` (also for a duplicate), `4.00` if the payload cannot be parsed. Nothing for NON.

**Subscription, SSED → router:** `POST coap://[<router>]:5683/sub`, JSON `{"uri":"display"}` (empty payload = `display`). The router stores the request's source address and port. Reply: `2.01 Created` for a new subscriber, `2.04 Changed` for a refresh from the same address and port, `5.03` if the table is full, `4.00` for a bad payload. `DELETE /sub` removes the caller (`2.02`). A subscriber that does not renew within 900 s is forgotten.

**Update, router → SSED:** after every new heartbeat (not a duplicate), `PUT coap://[<subscriber>]:<port>/<uri>` to every subscriber, NON by default (`router push con` for CON). The payload is the heartbeat in the same format: `id`, `boot`, `seq`, `up` and `v` if they were present, other fields dropped. With CON, a subscriber is dropped after 3 timeouts in a row (it subscribes again by itself).

**Reading the data:** `GET /hb` returns the latest update and counters of every sender, `GET /hb?id=a1b2` the history of one sender (newest first). The response stays under 512 bytes; entries that do not fit are left out and `"truncated":true` is set.

```json
{"senders":[{"id":"a1b2","boot":1,"seq":17,"up":340,"age_s":3,"rx":17,"missed":1,"dup":0,"reboots":0}],"truncated":false}
{"id":"a1b2","rx":17,"missed":1,"dup":0,"reboots":0,"history":[{"boot":1,"seq":17,"up":340,"age_s":3},...],"truncated":false}
```

`rx` counts stored updates, `missed` the gaps in `seq` within one `boot`, `dup` the duplicates or reordered updates (not stored), `reboots` the changes of `boot`, `age_s` the seconds since the update arrived.

## Log lines for experiments

One line per event on the shell port, at INFO level, without color codes. Zephyr's shell log backend prints each line whole, so typed commands do not split it:

```
<inf> storage_coap: HB id=a1b2 boot=1 seq=17 up=340 missed=0 ev=in_order type=NON rx_ms=123456 from=fdde:...
<inf> storage_coap: PUSH to=fdde:... id=a1b2 seq=17 type=NON result=sent
<inf> storage_coap: PUSH to=fdde:... id=a1b2 seq=17 type=CON result=ack code=2.04
<inf> storage_coap: SUB add addr=fdde:... port=5683 uri=display
<inf> ot_router: ROLE role=router rloc16=0x5c00 rx_ms=4567
```

`ev` is `first`, `in_order`, `gap`, `new_boot` or `old` (duplicate). `rx_ms` is the router's uptime in ms, so loss and outage duration can be computed from the log alone. `HB_BAD`, `SUB full`, `SUB expired`, `SUB drop` and `PUSH ... result=failed/ResponseTimeout` are logged as warnings.

## Build and flash

```bash
scripts/build.sh ot-router
scripts/flash.sh ot-router
```

`scripts/build.sh ot-router debug` adds debug logs (the raw payload of every heartbeat and push) and larger log buffers.

## Configuration

Kconfig (set in `prj.conf` or with `-- -DCONFIG_...=` on `scripts/build.sh`):

| Option | Default | |
|---|---|---|
| `CONFIG_ROUTER_STAY_ROUTER` | y | Router eligible, ask for the router role right after attaching |
| `CONFIG_ROUTER_HISTORY_LEN` | 16 | Updates stored per sender |
| `CONFIG_MESH_UPDATE_MAX_SENDERS` | 8 | Senders tracked, the oldest is forgotten ([common/](../common/README.md)) |
| `CONFIG_ROUTER_MAX_SUBS` | 4 | Subscribers |
| `CONFIG_ROUTER_SUB_TTL_SEC` | 900 | Forget a subscriber after this long without a renewal |
| `CONFIG_ROUTER_PUSH_CON` | n | Push as CON (n = NON) |
| `CONFIG_MESH_LED` | y | Blink LED0 ([common/](../common/README.md)) |

Shell commands:

| Command | |
|---|---|
| `router status` | Role, RLOC16, ML-EID, children, heartbeat counters, subscribers, push type and counters |
| `router data` | Latest update and counters of every sender |
| `router data <id>` | History of one sender, newest first |
| `router subs` | Subscribers: address, port, URI, last renewal, CON failures |
| `router push [con\|non]` | Show or set the push type (until reboot) |
| `router clear` | Clear stored data and counters (subscribers stay) |

Do not use `ot coap start/stop/resource` on the router: the CLI shares the CoAP server with the storage service.

LED (P0.15): one blink = heartbeat stored, three blinks = push failed.

## Test

### 1. With a plain ot-node board as a fake client

On the **router** (`ot-router`): create the network once, then read its address:

```
ot dataset init new
ot dataset commit active
ot ifconfig up
ot thread start
ot dataset active -x         # copy the hex for the other boards
router status                # role leader or router; copy the ml-eid
```

On the **fake client** (`ot-node`). Wrap JSON in single quotes, otherwise the shell removes the double quotes:

```
ot dataset set active <hex>
ot ifconfig up
ot thread start
ot coap start
ot coap resource display
ot coap post <router ML-EID> sub con '{"uri":"display"}'
ot coap post <router ML-EID> hb con '{"id":"a1b2","boot":1,"seq":1,"up":10}'
ot coap post <router ML-EID> hb non-con '{"id":"a1b2","boot":1,"seq":3,"up":30}'
ot coap get <router ML-EID> hb
ot coap get <router ML-EID> hb?id=a1b2
```

Expected:
- the client gets `coap response ... 2.01` for the subscription and `2.04` for the CON heartbeat
- the client prints two `coap request from <router> PUT with payload: 7b22...` (the pushed updates)
- the router logs `HB ... ev=first`, `HB ... seq=3 missed=1 ev=gap` and two `PUSH ... result=sent`; `router data` shows `received=2 missed=1`
- `ot coap get` prints the JSON as hex bytes; decode on the laptop with `echo <hex> | xxd -r -p`

### 2. Full chain

Router + `ot-sed` + `ot-ssed`, both joined with the router's dataset:

```
sed target <router ML-EID>       # on ot-sed
ssed target <router ML-EID>      # on ot-ssed
```

Expected: the router logs `SUB add` from the SSED and one `HB` + one `PUSH` per SED heartbeat; the SSED logs a `DISPLAY` line for every heartbeat; `ssed status` shows `csl: ... enabled, parent supports CSL` and `0 missed` (if the SSED's parent is this router); `router status` shows both boards in `children`.

### 3. Optional: from the laptop through the Border Router

```bash
coap-client -m get coap://[<router OMR address>]/hb
```

The OMR address is the router's address with the Border Router's off-mesh prefix (`ot ipaddr` on the router).
