# Boards

The number is written on the board. Check the firmware with `fwinfo`.

| # | Firmware | Role in the tests |
|---|---|---|
| 1 | `ot-node monitor` | M: receiver, topology monitor |
| 2 | `ot-node` | R1: parent of SED/SSED, far end |
| 3 | `ot-sed` | SED: heartbeat source (NON), parent R1 |
| 4 | `ot-ssed` | SSED: display node (CSL), parent R1 |
| 5 | `ot-rcp` | Border Router radio (not labeled on the board yet) |

Board 5 has no shell, so `picocom` does not work on it.
