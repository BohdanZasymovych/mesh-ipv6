# esp-controller: Matter controller on ESP32-C6

An ESP32-C6 that joins the team's Thread network (`thread.dataset`, the same one the nRF boards are built with), commissions the IKEA GRILLPLATS plug by itself and switches it on and off. No Border Router, no chip-tool: the laptop is only a serial terminal.

```
ESP32-C6: Matter controller + commissioner, Thread router, SRP server
   │  BLE: commissioning (PASE, certificates, Thread dataset)
   │  Thread: CASE session and On/Off commands
   ▼
GRILLPLATS plug
```

| Role | Who |
|---|---|
| Matter fabric admin (root CA, issues the plug's certificate) | ESP32-C6 |
| Thread network | the nRF boards; the ESP joins as one more router |
| SRP server (where the plug registers its IPv6 address) | ESP32-C6 |

Based on esp-matter `examples/controller`, changed for the ESP32-C6: no PSRAM, Thread on the SoC's own 802.15.4 radio (the example supports Thread only as an ESP32-S3 + ESP32-H2 Border Router), OpenThread CLI in the console, SRP and DNS-SD servers (`main/ot_custom_config.h`), IKEA's PAA root certificate in `paa_cert/`.

On boot `main/thread_autostart.cpp` does what `common/autostart.c` does on the nRF boards, plus two ESP-specific steps:

1. Stores the dataset built in from `thread.dataset` (read by `main/CMakeLists.txt` at build time), unless the ESP is already on that network (compared by extended PAN ID).
2. Sets a low parent priority, so the sleepy nodes pick the nRF routers as parents. OpenThread cannot forbid children completely (the child limit is at least 1).
3. Starts Thread and enables the SRP server.

## Setup (once per laptop)

ESP-IDF v6.0.2 and esp-matter in `~/esp` (about 5 GB):

```bash
mkdir -p ~/esp && cd ~/esp
export IDF_TOOLS_PATH=$HOME/esp/.espressif

git clone -b v6.0.2 --depth 1 --recursive --shallow-submodules https://github.com/espressif/esp-idf.git
(cd esp-idf && ./install.sh esp32c6)

git clone --depth 1 https://github.com/espressif/esp-matter.git
cd esp-matter
git submodule update --init --depth 1
(cd connectedhomeip/connectedhomeip && ./scripts/checkout_submodules.py --platform esp32 --shallow)
(source ../esp-idf/export.sh && python3 -m pip install -r requirements.txt)
```

The full `esp-matter/install.sh` also runs the CHIP bootstrap, which downloads 4+ GB (ARM toolchain, clang, ZAP) that an ESP32 build does not use. Only two things from it are needed:

1. `gn` in `~/esp/bin`: the `gn/gn/linux-amd64` package from Chrome Infra CIPD, the version in `connectedhomeip/scripts/setup/environment.json`.
2. `connectedhomeip/connectedhomeip/build_overrides/pigweed_environment.gni`, normally written by the bootstrap:

   ```gn
   declare_args() {
     pw_env_setup_CIPD_PYTHON = "//.environment/cipd/packages/python"
     pw_env_setup_CIPD_PIGWEED = "//.environment/cipd/packages/pigweed"
     pw_env_setup_CIPD_ARM = "//.environment/cipd/packages/arm"
     pw_env_setup_VIRTUAL_ENV = "//.environment/pigweed-venv"
     pw_env_setup_PACKAGE_ROOT = "//.environment/packages"
   }
   ```

Then apply the CHIP fix from this folder. Without it the ESP crashes at the end of BLE commissioning: a delayed BLE acknowledgement is sent after the plug has left BLE for Thread, on a connection that no longer exists.

```bash
git -C ~/esp/esp-matter/connectedhomeip/connectedhomeip apply <repo>/esp-controller/chip-ble-null-peer.patch
```

## Build and flash

The ESP32-C6 board is on `/dev/ttyUSB0` (USB-UART bridge).

```bash
bash -c 'export IDF_TOOLS_PATH=$HOME/esp/.espressif PATH=$HOME/esp/bin:$PATH
         source ~/esp/esp-idf/export.sh >/dev/null; source ~/esp/esp-matter/export.sh >/dev/null
         cd <repo>/esp-controller && idf.py build && idf.py -p /dev/ttyUSB0 flash monitor'
```

The first build takes 10-20 minutes. Quit the console with Ctrl+]. Add `erase-flash` before `flash` to start from scratch: a new fabric and no saved devices (the plug must be commissioned again); the built-in network is stored again on boot.

## Use

All commands in the ESP console.

### 1. Check the network

Nothing to type: after boot the log shows `Thread started from the stored dataset, SRP server enabled`. A few seconds later:

```
matter esp ot_cli state                     # router (child for a moment first) or leader
matter esp ot_cli router table              # the nRF routers and the ESP
matter esp ot_cli srp server state          # running
```

On an `ot-node` board, `ot router table` lists the ESP too.

To use another network without rebuilding: `matter esp ot_cli dataset set active <hex>`, then reboot. The built-in dataset replaces it again only after a rebuild with a different `thread.dataset`.

### 2. Commission the plug (once)

The plug must be in pairing mode: reset (hold ON/OFF 10 s), then it waits 15 minutes; press ON/OFF once to start the window again. `<setup-code>` is the `MT:...` code from the QR code inside the plug's socket. `<dataset>` is the content of `thread.dataset`: the plug gets the network from the ESP over BLE.

```
matter esp device pair 1 <setup-code> --thread <dataset> --transport ble
```

Takes about a minute. Done when the log shows `Commissioning complete for node ID 0x0000000000000001: success` and the plug stops blinking. The plug is saved as node 1 and joins the mesh as a router; `matter esp ot_cli srp server host` shows its address.

The plug keeps the network it was commissioned with. After `thread.dataset` changes, reset the plug and commission it again.

### 3. Switch the plug

Node 1, endpoint 1, On/Off cluster (6):

```
matter esp controller invoke 1 1 6 1 -- {}  # on
matter esp controller invoke 1 1 6 0 -- {}  # off
matter esp controller invoke 1 1 6 2 -- {}  # toggle
matter esp controller read attr 1 1 6 0     # current state
```

## Useful commands

| Command | What it does |
|---|---|
| `matter esp device list` | Commissioned devices |
| `matter esp device remove 1` | Remove the plug from the ESP's fabric |
| `matter esp ot_cli srp server host` | Devices registered on the ESP (the plug should be here) |
| `matter esp ot_cli state` | Thread role |
| `matter esp diagnostics mem-dump` | Free heap |
| `matter esp factoryreset` | Erase the fabric, the Thread network and the saved devices |

## Troubleshooting

| Symptom | Fix |
|---|---|
| `Invoke failed: 0x3` | Nothing commissioned as node 1 yet, see step 2 |
| Log: `Starting Thread failed` or `Built-in dataset rejected` | `thread.dataset` is missing or broken: `scripts/dataset.sh`, then rebuild |
| Commissioning stops at `Lookup started`, then timeout | SRP server not running (`srp server state`), or the plug did not join Thread |
| Commands time out after `thread.dataset` changed | The plug is still on the old network: reset and commission it again |
| `Guru Meditation ... peer_svc_find_uuid` | The CHIP fix is not applied, see Setup |
| `Failed Device Attestation` | The vendor's PAA certificate is missing in `paa_cert/` (file names must be short: SPIFFS limit) |
