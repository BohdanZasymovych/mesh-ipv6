# common: code shared by the firmware apps

| File | Description | Kconfig |
|---|---|---|
| `autostart.c/.h` | `thread_autostart(setup)`: run the app's setup (may be `NULL`), store the dataset built into the image (if it differs from the stored one), then start Thread if a network is stored. Needs `CONFIG_OPENTHREAD_MANUAL_START` | always built; `CONFIG_MESH_DATASET_HEX` (set by `scripts/build.sh` from `thread.dataset`) |
| `led.c/.h` | `led_blink(n)`: blink LED0 n times (P0.15) without blocking | `CONFIG_MESH_LED` (default y) |
| `low_power.c/.h` | suspend the console and unused RAM once attached as a child (from the Nordic CLI sample) | `CONFIG_MESH_LOW_POWER` |
| `fwinfo.c` | `fwinfo` shell command: firmware type, git version, build time, board, Zephyr and OpenThread versions, flash used, whether a dataset is built in. The git version is read by CMake in `common.cmake` | built when `CONFIG_SHELL=y`; `CONFIG_MESH_FW_TYPE` (set by each app) |
| `update.c/.h` | parse the [heartbeat JSON](../docs/protocol.md#fields) and [track every sender](../docs/protocol.md#tracking-senders) | `CONFIG_MESH_UPDATE`, `CONFIG_MESH_UPDATE_MAX_SENDERS` (default 8) |

Used by `ot-node`, `ot-sed` and `ot-ssed`. To use it in an app:

- `Kconfig`: `rsource "../common/Kconfig"`
- `CMakeLists.txt`: `include(${CMAKE_CURRENT_SOURCE_DIR}/../common/common.cmake)`
- `prj.conf`: enable the parts the app needs, e.g. `CONFIG_MESH_UPDATE=y`, and set `CONFIG_MESH_FW_TYPE="<name>"` for `fwinfo`
