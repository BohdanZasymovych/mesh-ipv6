# Test 2, run 3: relay failure, board 3 powered off

Date: 2026-12-15. Same placement as [run 1](run1.md). Monitor stopped during the run.

Logs: [run3_failure.log](run3_failure.log). Topology before the run: [run3_topology.png](run3_topology.png).

## Before the failure

| Board | RLOC16 | Router ID | Link to board 1 |
|---|---|---|---|
| 1 | `0x0400` | 1 (Leader) | - |
| 2 | `0x3c00` | 15 | 1 |
| 3 | `0x9400` | 37 | 1 |
| 5 | `0x5000` | 20 | 0 |

Board 5 kept the RLOC16 it got in run 2 (`0x5000`). Next Hop to board 5 = 37, so the route was **1 → 3 → 5**,
and board 3 was powered off.

## Result

Procedure: `ot ping async fd6d:1436:1a71:e26f:b541:f27e:58e8:c613 16 120 1` on board 1 (`icmp_seq` from 246),
board 3 powered off, `ot router table` several times during the gap.
The log ends at `icmp_seq` 310 (picocom was closed before the ping finished), so there is no ping summary and no
router table after the recovery.

| What | Value |
|---|---|
| Board 3 powered off | about `icmp_seq` 272-276 (its `Age`: 3, 7, 10 s during the gap, 22 s at about 298) |
| Last reply before the gap | `icmp_seq=271` |
| First reply after the gap | `icmp_seq=294` |
| Lost in a row | 22 (`icmp_seq` 272-293) |
| **Outage (convergence time)** | **about 22 s** |
| Other losses | none before the gap; 299 after it (possibly a broken line) |

## What the router table shows

| Time | Board 2 `0x3c00` | Board 3 `0x9400` | Board 5 |
|---|---|---|---|
| before (~263) | Link 1, Age 0 | Link 1, Age 2 | `0x5000`, Next Hop 37 (board 3) |
| gap | Link 1 | Link 1, LQ Out 0, Age 3 → 7 → 10 | **not in the table** |
| ~298 (pings back) | Link 1, Age 8 | Age 22 | not in the table |

As in run 2, board 5 drops out of board 1's router table within a few seconds of the power-off, and pings come back
before it shows up again. Whether it kept `0x5000` or got a new router ID is not in the log.
