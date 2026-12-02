# common: code shared by the firmware apps

| File | | Kconfig |
|---|---|---|
| `autostart.c/.h` | `thread_autostart(setup)`: run the app's setup (may be `NULL`), then start Thread if a network is stored in flash. Needs `CONFIG_OPENTHREAD_MANUAL_START` | always built |
| `led.c/.h` | `led_blink(n)`: blink LED0 n times (P0.15) without blocking | `CONFIG_MESH_LED` (default y) |
| `low_power.c/.h` | suspend the console and unused RAM once attached as a child (from the Nordic CLI sample) | `CONFIG_MESH_LOW_POWER` |
| `update.c/.h` | parse the heartbeat JSON `{"id","boot","seq","up","v"}` and track every sender (gaps, restarts, duplicates) | `CONFIG_MESH_UPDATE`, `CONFIG_MESH_UPDATE_MAX_SENDERS` (default 8) |

Used by `ot-node`, `ot-sed` and `ot-ssed`. To use it in an app:

- `Kconfig`: `rsource "../common/Kconfig"`
- `CMakeLists.txt`: `include(${CMAKE_CURRENT_SOURCE_DIR}/../common/common.cmake)`
- `prj.conf`: enable the parts the app needs, e.g. `CONFIG_MESH_UPDATE=y`

`update.c` has no Zephyr or OpenThread dependency, so it can also be compiled and tested on the host.
