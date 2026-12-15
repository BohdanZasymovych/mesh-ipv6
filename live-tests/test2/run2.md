# Test 2, run 2: relay failure, board 2 powered off

Date: 2026-12-15. Same placement as [run 1](run1.md). Monitor stopped during the run.

Logs: [run2_failure.log](run2_failure.log). Topology before the run: [run2_topology.png](run2_topology.png).

## Before the failure

Board 3 was restarted after run 1 and got a new RLOC16: `0x9400` (router ID 37) instead of `0x1400`.

| Board | RLOC16 | Router ID |
|---|---|---|
| 1 | `0x0400` | 1 (Leader) |
| 2 | `0x3c00` | 15 |
| 3 | `0x9400` | 37 |
| 5 | `0xf400` | 61 |

Right after `Link = 1` appeared for board 3, `ot router table` on board 1 (at `icmp_seq` 133) showed:
board 5 (`0xf400`) Next Hop = 15, so the route was **1 → 2 → 5**, and board 2 was powered off.

## Result

Procedure: `ot ping async fd6d:1436:1a71:e26f:b541:f27e:58e8:c613 16 120 1` on board 1 (`icmp_seq` 123-242,
the numbering continues from earlier pings), board 2 powered off, `ot router table` several times during the gap.

Ping summary: 120 sent, 94 received, loss 21.6% (26 packets).

| What | Value |
|---|---|
| Board 2 powered off | about `icmp_seq` 162, from its `Age` in the router table (2 s at ~164, 21 s at ~186, 57 s at ~219) |
| Last reply before the gap | `icmp_seq=162` |
| First reply after the gap | `icmp_seq=186` |
| Lost in a row | 23 (`icmp_seq` 163-185) |
| **Outage (convergence time)** | **about 23 s** |
| Other losses | 3 single packets (one at 130, before the failure); the rest of the gaps in the log are broken lines |

The operator noted the power-off at "`icmp_seq` 20"; the router table ages put it at about the 40th packet of the
run (`icmp_seq` 162), which also matches the start of the gap. The table ages are used.

## What the router table shows

| Time (`icmp_seq`) | Board 2 `0x3c00` | Board 3 `0x9400` | Board 5 |
|---|---|---|---|
| 133 (before) | Link 1, Age 8 | Link 1, Age 8 | `0xf400`, Next Hop 15 (board 2) |
| ~164 (gap) | Link 1, LQ Out 0, Age 2 | Link 1 | **not in the table** |
| ~170 (gap) | Age 6 | Link 1 | not in the table |
| ~186 (pings back) | Age 21 | Link 1 | not in the table |
| ~219 | Age 57 | Link 1 | **`0x5000`** (router ID 20), Next Hop 37 (board 3) |

Board 5 kept its Extended MAC (`8aa3d567f003d38c`) but came back with a **new router ID** (20 instead of 61).
So it did not just switch the relay: it lost its router ID, re-attached (most likely first as a child of board 3,
which is why pings came back before `0x5000` appeared in the table) and then became a router again.
Board 2 was still listed with `Link = 1` 57 s after the power-off: with no traffic to it after the reroute, board 1
does not notice it is gone until the MLE timeouts.

## Comparison with run 1

| Run | Relay powered off | Outage |
|---|---|---|
| 1 | board 3 | about 22 s |
| 2 | board 2 | about 23 s |

Both runs give about 22-23 s at 1 packet/s, much more than the about 8 s that the 4-failed-frames rule alone would give.
The runs differ in how the network recovered: in run 1 board 5 kept its RLOC16 (`0xf400`) and only the next hop
changed; in run 2 board 5 lost its router ID and came back as `0x5000`. The outage was the same in both cases.
Why board 5 detached in run 2 is not clear from board 1's view alone.
