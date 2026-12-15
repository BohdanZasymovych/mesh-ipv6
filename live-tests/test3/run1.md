# Test 3, run 1: a router moves away and back

Date: 2026-12-15, about 17:48-17:57. Same rooms as tests 2 and 4. TX power -20 dBm. Monitor stopped.

Logs: [run1_move.log](run1_move.log).

## Setup

- Board 1 (`0x0400`) stays in place and pings; the only shell.
- Board 5 (`0x9c00`, ext MAC `8aa3d567f003d38c`) is carried: from next to board 1 (direct link, RTT 14-17 ms)
  to its place in the diamond, where board 1 does not hear it, and back.
- Board 2 (`0x3c00`, the Leader after test 4) stays between them as the only relay. Board 3 is off.

The route is read from the RTT (`hlim` is always 64 inside the mesh): about 11-15 ms direct, about 24-30 ms through
board 2. The router table confirms it: when board 5 is away, its row shows `LQ Out 0`, a growing `Age` and
Next Hop 15 (board 2), while `Link` stays 1 until the neighbour entry expires (about 100 s).

## Procedure

`ot ping async <board 5 ML-EID> 16 900 1` on board 1 (`icmp_seq` from 1481), board 5 carried away and back several
times in one run, staying 1-2 min at each end. The operator timed each switch to the longer path on a phone and
noted that the switch back was always immediate. The log ends at `icmp_seq` 1939 (picocom closed before the end).

## Switches seen in the log

Moving away (direct → through board 2). "Outage" is from the last direct reply to the first reply through board 2;
the operator's own timing is in the last column.

| # | `icmp_seq` | Outage in the log | Operator |
|---|---|---|---|
| 1 | 1502 → 1509 | 7 s (6 lost) | - |
| 2 | ~1659 → 1671 | 12 s, flapping between direct and relay | 12 s |
| 3 | 1700 → 1761 | **61 s** (60 lost) | 62 s |
| 4 | ~1790 → 1803 | about 13 s, flapping | 13 s |
| 5 | 1844 → 1851 | 7 s (6 lost) | 8.5 s |
| 6 | 1877 → 1885 | 8 s (7 lost) | 8 s |

Moving back (through board 2 → direct): at `icmp_seq` 1639, 1696, 1833, 1869 and others the RTT drops from about
25 ms to about 13 ms from one reply to the next, with **no lost packets**.

While the route goes through board 2, single packets are lost now and then (both links are weak at -20 dBm).
Some lines in the log are broken by the shell prompt, so the total loss is not counted.

## Result

- **Switching to the longer path takes about 7-13 s** (median about 8 s over 5 switches), with one outlier of
  61 s. During this time the packets are lost: board 1 keeps sending on the direct link until it gives it up.
- **Switching back to the shorter path is immediate** (< 1 s, no loss).
- The asymmetry follows from how OpenThread treats links. A better link is used as soon as one MLE advertisement
  from it is heard. A worse link is given up only after 4 frames in a row without an ACK
  (`kFailedRouterTransmissions`), or when the neighbour times out; while the link still works now and then, the
  failure counter is reset by each success and the route stays on the bad link. This is the likely cause of the
  flapping in switches 2 and 4 and of the 61 s outlier (board 5 at the edge of board 1's range for a long time),
  but it was not checked directly.
