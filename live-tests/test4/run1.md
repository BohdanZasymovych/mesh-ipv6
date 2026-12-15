# Test 4, run 1: Leader failure

Date: 2026-12-15, about 17:33-17:40. Same rooms as test 2, board 1 moved closer to board 2. TX power -20 dBm.
Monitor stopped during the run. Only board 1 has a shell.

Logs: [run1_failure.log](run1_failure.log). Topology before the run: [run1_topology.png](run1_topology.png).

## Making another board the Leader

OpenThread has no command to hand the Leader role to a chosen router: `ot state leader` starts a new partition and
needs a shell on that board, `ot leaderweight` only matters when partitions merge. Board 1 was the Leader, so
`ot thread stop` on board 1, wait about 3 min, `ot thread start`: the other routers form a new partition without it.
After a few such rounds **board 3 was the Leader**.

Before the run (`ot router table` and `ot ping` on board 1):

| Board | RLOC16 | Router ID | Link to board 1 |
|---|---|---|---|
| 1 | `0x0400` | 1 | - |
| 2 | `0x3c00` | 15 | 1 (LQ In 2, LQ Out 1), ping RTT 11-13 ms: direct |
| 3 | `0x9400` | 37, **Leader** | 1, but LQ Out 0 (board 3 does not hear board 1 well) |
| 5 | `0x9c00` | 39 | 0 |

Partition ID 1181367583, Leader Router ID 37.

The ping target is board 2: not the Leader and a direct link to board 1, so powering off board 3 does not break
the path. (An earlier attempt pinged through the Leader by mistake: board 1's link to the target was one-way,
so the traffic went through the Leader, and board 1 was cut off when it was powered off. That attempt was discarded.)

## Run

On board 1: `ot ping async <board 2 ML-EID> 16 400 1` (`icmp_seq` 1071-1470), board 3 powered off about 20 s
later, `ot leaderdata` every 10-15 s. The log ends at `icmp_seq` 1428 (picocom closed before the ping summary).

| `icmp_seq` (≈ s) | What happened |
|---|---|
| 1071 | ping starts; Leader = board 3 (ID 37), Partition 1181367583 |
| ~1091-1100 | board 3 powered off (time not written down; estimated from the start and the 120 s timeout) |
| 1159-1192 | **34 replies lost in a row** |
| 1220 | `ot leaderdata` still shows the old partition and Leader 37 |
| 1221-1223 | 3 replies lost |
| 1233 | **new partition**: Partition ID 1999182632, **Leader Router ID 15 = board 2** |
| 1423 | `ot router table`: router ID 37 (board 3) is gone; boards 1, 2, 5 keep their RLOC16 |

About 39 of 358 replies are missing (counted from the reply lines; no ping summary). 34 of them are the one gap,
the rest are single packets.

## Result

- **Time without a Leader: about 120-140 s.** The new partition appeared between `icmp_seq` 1220 and 1233,
  i.e. 120-140 s after the power-off. This matches the Thread rule: a router declares the Leader lost after
  `NetworkIdTimeout` = 120 s without fresh data from it, then starts a new partition.
- **The new Leader is board 2**, and the routers kept their RLOC16 (`0x0400`, `0x3c00`, `0x9c00`): unlike
  test 2, nobody re-attached with a new address. The dead Leader's router ID (37) was released.
- **Traffic between routers mostly kept going without a Leader**: routing does not need it. But there was one
  34 s gap (`icmp_seq` 1159-1192), about 60-100 s after the power-off and before the new partition. Its cause is
  not visible from board 1 (the target was a direct neighbour, so it is not a route change); it is an open question.
- Only a short loss (3 packets) at the moment the new partition was formed.

The exact moment of the power-off was not written down, so the 120-140 s is an estimate (±10 s).
