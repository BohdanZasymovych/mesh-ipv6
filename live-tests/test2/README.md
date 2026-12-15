# Test 2: relay failure in the diamond

Four routers in a diamond: board 1 (start, Leader, the only shell) hears boards 2 and 3; boards 2 and 3 hear board 5
(end); board 1 does not hear board 5. Board 1 pings board 5 once per second, and the relay in use (Next Hop in
`ot router table` on board 1) is powered off. The convergence time is the gap in the replies.

Setup: TX power -20 dBm, indoors. Addresses: [ip-number.md](ip-number.md).

## How to run

1. On board 1, ping boards 2, 3 and 5 once each (`ot ping <ML-EID> 16 1 1`, one at a time, wait for `Done`),
   then `ot eidcache` (ML-EID → RLOC16) and `ot router table`.
2. Check the diamond: boards 2 and 3 `Link = 1`, board 5 `Link = 0`.
3. The relay is the router whose ID equals Next Hop in board 5's row.
4. `picocom -b 115200 --logfile <runN_failure.log> /dev/ttyACM0`, then
   `ot ping async <board 5 ML-EID> 16 120 1` (`async`, otherwise `ot router table` is ignored during the ping).
5. After about 20 s power off the relay; run `ot router table` a few times during the gap.

The moment of power-off is read from the relay's `Age` in the router table (seconds since board 1 last heard it).

## Results

| Run | Relay powered off | Lost in a row | Outage |
|---|---|---|---|
| [1](run1.md) | board 3 | 22 | about 22 s |
| [2](run2.md) | board 2 | 23 | about 23 s |
| [3](run3.md) | board 3 | 22 | about 22 s |

**Convergence time after a relay failure, with traffic at 1 packet/s: about 22-23 s**, very repeatable.

- The mesh repairs itself with no action; after the gap the RTT is the same as before (one relay).
- In runs 2 and 3, board 5 drops out of board 1's router table within seconds of the power-off and comes back
  later (in run 2 with a new router ID, `0xf400` → `0x5000`). So recovery is not only a next-hop change on board 1.
- The powered-off relay stays in board 1's table with `Link = 1` for a long time (57 s and more): board 1 sends it
  nothing after the reroute, so only the MLE timeouts remove it.
- Expected from the 4-failed-frames rule alone: about 8 s. Where the other 14 s go is open; finding it needs a
  shell on board 5.
