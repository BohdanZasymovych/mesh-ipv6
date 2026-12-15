# Test 2, run 1: relay failure in the diamond

Date: 2026-12-15. Indoors. TX power -20 dBm (`CONFIG_OPENTHREAD_DEFAULT_TX_POWER`), all boards are routers (`ot-node`).
All commands are run on board 1 (monitor); the other boards are not reachable by shell.
Raw shell output: [raw.log](raw.log) (picocom output is garbled in places because the shell redraws its prompt).

Placement: TODO (rooms, approximate distances, walls between boards).

## Topology before the failure

![Monitor view before the failure](run1_topology.png)

Links seen by the monitor (link quality, 3 = best):

| Link | LQ |
|---|---|
| 1-2 | 1 |
| 1-3 | 1 |
| 2-3 | 2 |
| 2-5 | 2 |
| 3-5 | 2 |
| 1-5 | none |

The diamond holds: board 1 does not hear board 5, both relays hear both ends. The relays also hear each other (2-3);
this does not change the test, because the path through a relay is still the only way from 1 to 5.

Boards:

| Board | Role | ML-EID | RLOC16 | Router ID | Extended MAC |
|---|---|---|---|---|---|
| 1 | start (shell, monitor) | `fd6d:1436:1a71:e26f:fb64:418c:613b:8889` | `0x0400` | 1 | `1ee6d96e08380b91` |
| 2 | relay | `fd6d:1436:1a71:e26f:f144:4839:6eec:d1de` | `0x3c00` | 15 | `6624519981ef099e` |
| 3 | relay | `fd6d:1436:1a71:e26f:7a83:910f:ac3:8ef4` | `0x1400` | 5 | `1a532640e240156e` |
| 5 | end | `fd6d:1436:1a71:e26f:b541:f27e:58e8:c613` | `0xf400` | 61 | `8aa3d567f003d38c` |

RLOC16 and router ID come from `ot eidcache` and `ot router table` on board 1. RLOC16 $= \text{ID} \times 1024$.
Board 1's own RLOC16 and Extended MAC come from the monitor's node list. Board 1 is also the **Leader**.

From `ot router table` on board 1:

- 1-2 and 1-3: direct links (`Link = 1`), both weak (`LQ In = LQ Out = 1`).
- 1-5: no direct link (`Link = 0`), so the diamond holds on board 1's side.
- Route to 5: Next Hop = 5, so packets go **1 → 3 → 5**. Board 2 is the backup path.

Ping from board 1 (16 bytes, 5 packets, 0% loss each):

| Target | hlim | RTT min / avg / max, ms |
|---|---|---|
| 2 | 64 | 11 / 12.6 / 14 |
| 3 | 64 | 10 / 14.8 / 21 |
| 5 | 64 | 25 / 44.2 / 107 |

The hop count is not visible in `hlim`: Thread forwards inside the mesh with the 6LoWPAN mesh header and does not
decrement the IPv6 hop limit. The relay shows up in the RTT instead (about 2× the direct one) and in Next Hop.
The first ping to 5 (107 ms) includes the address query.

## Notes before the failure

- Board 1 is the Leader. Turning off board 3 does not touch the Leader, so this test does not mix with test 4.
- Links 1-2 and 1-3 have LQ 1 (the weakest working level). They may drop without the relay failure;
  if pings to 2 fail during the test, the run is invalid. Moving board 1 slightly closer to 2 and 3 would make it safer.

## Failure

Raw log: [run1_failure.log](run1_failure.log) (picocom `--logfile`, monitor stopped).

Procedure: on board 1, `ot ping fd6d:1436:1a71:e26f:b541:f27e:58e8:c613 16 300 1` (1 packet per second to board 5),
board 3 (the relay in Next Hop) powered off during the ping, then `ot router table`.

Result from the ping summary: 300 sent, 277 received, loss 7.6% (23 packets).

| What | Value |
|---|---|
| Last reply before the gap | `icmp_seq=61` |
| First reply after the gap | `icmp_seq=84`, RTT 78 ms |
| Lost in a row | 22 (`icmp_seq` 62-83) |
| **Outage (convergence time)** | **about 22 s** (22-23 s at 1 packet/s) |
| Other losses | 1 packet, single; its position is lost in the garbled output |
| RTT before / after | median about 27 ms on both sides: still one relay |

The moment board 3 was powered off was not written down; it is taken as the first lost packet (`icmp_seq=62`).
Single "gaps" in `icmp_seq` elsewhere in the log are lines broken by the shell prompt, not losses: the ping summary
counts only 23 lost.

`ot router table` after the test:

- board 3 (`0x1400`) is gone from the router table;
- board 2 (`0x3c00`, ID 15): direct link, LQ In 2, LQ Out 1;
- board 5 (`0xf400`): Next Hop = 15, so the route is now **1 → 2 → 5**.

## Conclusions

- The mesh repaired itself without any action: after the relay failure the traffic moved to the backup relay,
  with no change in RTT.
- With traffic flowing (1 packet/s), the outage was about 22 s.
- OpenThread drops a router link after 4 frames in a row without an ACK (`kFailedRouterTransmissions = 4` in
  `mesh_forwarder.cpp`). At 1 packet/s this alone would give about 4 s on board 1, plus about 4 s on board 5 for the
  replies, so about 8 s. The rest of the 22 s is not explained yet; capturing `ot router table` on board 1 during
  the gap in the next run would show when board 1 switches to the new Next Hop.

## Next runs

- Repeat 3-5 times to get a spread, and write down the `icmp_seq` at the moment of power-off.
- Variant without traffic: power off the relay, wait, then start pinging. Then the failure is found only by MLE
  timeouts (neighbor age, router ID timeout), and the outage is expected to be much longer.
