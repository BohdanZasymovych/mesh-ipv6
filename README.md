# IPv6 Mesh

A computer networks course project that builds an IPv6 mesh network (OpenThread over IEEE 802.15.4) on nRF52840 boards.

The project includes firmware for mesh nodes and for sleepy devices that send heartbeats or receive values over CoAP, a live topology monitor in the browser, and a laptop-based Thread Border Router that connects the mesh to the normal network and controls an IKEA GRILLPLATS Matter plug.

Sensor data flows through the mesh over CoAP:

```
ot-sed (SED) ── POST /hb ──> ot-router (stores, tracks) ── PUT /display ──> ot-ssed (SSED, CSL)
```

The sleepy end device sends a heartbeat (later a sensor value) to the storage router, which pushes every new value to the display node subscribed with `POST /sub`. Formats and test steps: [ot-router/README.md](ot-router/README.md).

## Repository layout

```
ot-node/        firmware for mesh nodes: OpenThread CLI over USB, optional topology monitor (see ot-node/README.md)
ot-rcp/         firmware for the Border Router radio (copy of the NCS coprocessor sample)
ot-sed/         Sleepy End Device: CoAP heartbeat to a router, GPIO trigger (based on ot-node)
ot-ssed/        Synchronized Sleepy End Device (CSL): display node, receives values pushed by the router
ot-router/      storage router (FTD): receives heartbeats, stores them, pushes them to subscribers
common/         code shared by the firmware apps: Thread autostart, LED, low power, heartbeat parser (see common/README.md)
monitor/        laptop UI for the topology reported by an ot-node monitor board (see monitor/README.md)
docker-compose.yml  OpenThread Border Router in Docker, uses an ot-rcp board
scripts/        build, flash, dataset, Border Router, Matter plug and sniffer helpers
docs/           theory/ (how Thread and IPv6 work), glossary.md, border-router.md (laptop as Border Router + IKEA Matter plug), protocol.md (CoAP messages), testing.md, sniffer.md (Wireshark capture of the radio traffic), experiments.md (results); start with docs/README.md
.env.example    per-machine settings, copy to .env
```

## Requirements

- Linux (tested on Pop!_OS 24.04, which is based on Ubuntu 24.04)
- [nRF Connect SDK](https://docs.nordicsemi.com/bundle/ncs-latest/page/nrf/installation.html) **v3.4.2**, installed with nRF Connect for VS Code or `nrfutil sdk-manager`. The scripts expect it in `~/ncs/v3.4.2`; set `NCS_DIR` in `.env` if it is somewhere else
- Your user in the `dialout` group (`uucp` on Arch) for serial access
- For the Border Router: see [docs/border-router.md](docs/border-router.md)

Check a laptop with `scripts/doctor.sh`. It lists what is missing and how to fix it.

## Building and flashing

Open a terminal in the NCS v3.4.2 toolchain environment, so that `west` works (in VS Code: Ctrl+Shift+P → **nRF Connect: Create Shell Terminal**), then from the repo root:

```bash
scripts/build.sh ot-node      # or ot-rcp, ot-sed, ot-ssed, ot-router
scripts/flash.sh ot-node      # then double-tap RST to GND when asked
scripts/build.sh --flash ot-node   # both steps in one command
```

Variant names after the app add files from its `extra_conf/` folder, e.g. `scripts/build.sh ot-node monitor`; flash with the same words (`scripts/flash.sh ot-node monitor`), or add `--flash` to build and flash in one go (`scripts/build.sh --flash ot-node monitor`). Each combination is built in its own folder, so variants do not overwrite each other. `scripts/build.sh --help` lists the variants of every app.

`flash.sh` waits for the `NICENANO` USB drive, copies `zephyr.uf2` to it and the board reboots into the new firmware. It finds the drive wherever the distro mounts it (`/media/$USER` on Ubuntu, `/run/media/$USER` on Fedora and Arch), and mounts it itself if the desktop does not. Keep only one board in bootloader mode at a time.

| App | Flash it to | Details |
|---|---|---|
| `ot-node` | every mesh board | [ot-node](ot-node/README.md): variants for the topology monitor and debug logs |
| `ot-rcp` | one board, the Border Router radio | [ot-rcp](ot-rcp/README.md) |
| `ot-sed` | a sleepy sensor node | [ot-sed](ot-sed/README.md) |
| `ot-ssed` | the CSL display node | [ot-ssed](ot-ssed/README.md) |
| `ot-router` | the storage router (one board) | [ot-router](ot-router/README.md): `debug` variant |

The messages between the nodes: [docs/protocol.md](docs/protocol.md). Testing the application nodes and the full chain: [docs/testing.md](docs/testing.md). Measurements and conclusions: [docs/experiments.md](docs/experiments.md).

<details>
<summary>Without the scripts</summary>

```bash
cd ~/ncs/v3.4.2
west build -p always -b promicro_nrf52840/nrf52840/uf2 -d <repo>/build/ot-node <repo>/ot-node
```

Short RST to GND twice quickly, a `NICENANO` drive appears. Copy `<repo>/build/ot-node/ot-node/zephyr/zephyr.uf2` onto it.
</details>

## Opening the board shell

The `ot-node` shell runs over USB serial. Open it with `picocom` or any other serial terminal:

```bash
ls -l /dev/serial/by-id/        # stable names, one per board
picocom /dev/ttyACM0            # or the /dev/serial/by-id/... path
```

*Use Ctrl-A, Ctrl-X to quit. Messages printed before you open the port are lost.*

The [`ot-rcp`](ot-rcp/README.md) board has no shell.

## Setting up the network

The whole team uses **one network**, described by `thread.dataset` in the repo root (not gitignored for simplicity). `scripts/build.sh` builds it into every `ot-node`, `ot-sed` and `ot-ssed` image. On first boot a board stores it and starts Thread by itself, so there is nothing to type, and any board can be flashed in any order: the first one to boot becomes the leader and the others attach to it.

**One person** creates the file and sends it to the others over a private channel (it is the network key):

```bash
scripts/dataset.sh new          # random network on THREAD_CHANNEL, no hardware needed
```

**Everyone else** puts the received file in the repo root, or runs `scripts/dataset.sh import <hex>`. Check with `scripts/dataset.sh show` that the network names match. Then build and flash as usual.

If the Border Router created the network first, `scripts/thread-form.sh` already saved it to `thread.dataset`, so use that file ([docs/border-router.md](docs/border-router.md)).

A board already on the same network keeps its stored copy. A board on a different one (older firmware, other team member's network) switches to the built-in network on the next boot, after a reflash. Boards built without `thread.dataset` print a warning and wait for a manual setup:

```
ot dataset set active <hex from thread.dataset>
ot ifconfig up
ot thread start
ot state
```

*`ot state` shows `child` first and `router` later. Get the ML-EID of a node with `ot ipaddr` (see [Reading `ot ipaddr`](#reading-ot-ipaddr)) and test with `ot ping <ML-EID>`. The settings are saved in flash, so after a reboot the node rejoins by itself.*

## Main commands

All OpenThread commands start with `ot`. Press Tab to complete commands.

| Command | What it does |
|---|---|
| `ot state` | Role of this node: `disabled`, `detached`, `child`, `router` or `leader` |
| `ot ipaddr` | IPv6 addresses of this node |
| `ot ping <addr>` | Ping another node |
| `fwinfo` | Which firmware the board runs (`node`, `sed`, `ssed`, ...), its git version, build time and flash use |
| `ot dataset active -x` | Print the network settings as hex (for joining) |
| `ot neighbor table` | Nodes within one radio hop |
| `ot router table` | Routers in the mesh |
| `ot rloc16` | Short 16-bit address of this node in the mesh |
| `ot factoryreset` | Erase the network settings and reboot |

### Reading `ot ipaddr`

| Address pattern | Name | Use |
|---|---|---|
| `fdxx:…:0:ff:fe00:fc00` | Leader ALOC | Anycast address of the current leader (only on the leader) |
| `fdxx:…:0:ff:fe00:XXXX` | RLOC | Routing address (`XXXX` = `ot rloc16`). Changes when the mesh layout changes |
| `fdxx:…:<random>` | ML-EID | Stable address of the node. **Use this one for pings and apps** |
| `fe80::…` | Link-local | Reaches neighbors one radio hop away only |

## Topology monitor

One `ot-node` board built as the monitor asks all routers for their tables and sends the topology to the laptop, which shows it as a live graph in the browser: roles, links with their quality, children and IPv6 addresses.

![Monitor page](assets/monitor_ui.png)

Setup and UI: [monitor](monitor/README.md). Firmware: [ot-node](ot-node/README.md#topology-monitor).

## Radio traffic in Wireshark

![Wireshark capture of the mesh](assets/network_traffic.png)

A second `ot-rcp` board used as a sniffer captures the 802.15.4 frames of the mesh ([docs/sniffer.md](docs/sniffer.md)). The capture shows one topology sweep:

- **Query:** the monitor (`0x7800`) multicasts a diagnostic query (`/d/dq`, `ff03::2`).
- **Answer:** router `0xe800` replies in two 6LoWPAN fragments (`/d/da`, `Len=124`), and the monitor acknowledges it (`Len=6`).
- **Red rows:** the router's repeats of the query (hop limit 63, MPL forwarding).
- **Other frames:** MLE advertisements of the two routers, polls (`Data Request`) of the sleepy children `0xe801` (every 3 s) and `0xe802` (about every 20 s), and 5-byte link-layer ACKs.

## Border Router and Matter plug

A laptop with one `ot-rcp` board becomes a Thread Border Router that connects the mesh to the normal network and controls an IKEA GRILLPLATS Matter plug over IPv6. Setup, scripts and troubleshooting: [docs/border-router.md](docs/border-router.md).
