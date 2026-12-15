# ot-router: storage router

A Thread router (FTD) that runs the data storage service of the project. It receives heartbeats from sleepy end devices, stores them, tracks every sender, and pushes each new value to its subscribers.

Data flow: `ot-sed` (SED) → `POST /hb` → **ot-router** → `PUT /display` → `ot-ssed` (SSED, CSL).

On boot it stores the network built in from `thread.dataset` (see [README](../README.md#setting-up-the-network)) and starts Thread by itself. It is router eligible and, after attaching as a child, asks for the router role right away (`otThreadBecomeRouter()`, which OpenThread marks as a testing/demo API) instead of waiting up to 120 s, so SEDs and SSEDs can use it as their parent. It is also a CSL transmitter (Nordic FTD library, Thread 1.4), which `ot-ssed` needs. The OpenThread CLI stays available in the shell (`ot ...`).

## Protocol

Message formats and reply codes, including `GET /hb` for reading the stored data: [docs/protocol.md](../docs/protocol.md). In short: `POST /hb` from SEDs is stored and answered `2.04`, `POST /sub` adds a subscriber (`2.01`) or refreshes one (`2.04`), and every new heartbeat is pushed as `PUT /display` (NON by default) to every subscriber.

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

See [testing.md](../docs/testing.md#ot-router), and [the full chain](../docs/testing.md#full-chain) with `ot-sed` and `ot-ssed`.
