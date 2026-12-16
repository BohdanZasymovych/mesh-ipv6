# Test 1, run 2: indoors, behind walls

Date: 2026-12-12, 18:20–18:46. The same calibration as in [run 1](run1_outdoor-open-field.md), but inside a building, with walls between the boards. The run is **not finished**: most points were measured once or twice instead of three times.

## Conditions

| | |
|---|---|
| Y (carried) | board 3, reflashed from `ot-sed` to `ot-node`, on the laptop; Extended MAC `1a532640e240156e` |
| X (stays in place) | board 5, `ot-node`, USB serial `7DD922FB0953619A`; ML-EID `fd6d:1436:1a71:e26f:b541:f27e:58e8:c613`, Extended MAC `8aa3d567f003d38c` |
| TX power, channel | 0 dBm on both (default), channel 25 |
| Other boards | boards 1 and 2 were off or out of range: X was the only neighbour of Y |
| Power | X from a wall socket, Y from the laptop |
| Place | TODO: building, rooms, wall material, height of the boards, open or closed doors |

## Method

- Distance counted in steps from X, one step is about 0.7 m: $d \approx 0.7 \cdot N_{steps}$ m, accuracy roughly $\pm 10\%$.
- At each point, one run of [measure.sh](measure.sh) on Y: 5 warm-up pings, MAC counters reset, 100 pings of 16 bytes every 0.2 s, then the counters and tables.
- Data: [results.csv](results.csv), matched by time. Some labels there have typos, the table below has the corrected distances.
- RSSI describes X → Y, the MAC retries describe Y → X.

## Measurements

| Time | Distance | Walls | Ping loss | Avg RSSI, dBm | RTT avg, ms | TxRetry / TxTotal | Link |
|---|---|---|---|---|---|---|---|
| 18:26 | 5 steps, 3.5 m | 0 | 0 % | $-78$ | 12.8 | 1 / 102 | clean |
| 18:20 | 5 steps, 3.5 m | 1 | 84 % | — | 26.6 | 131 / 32 | lost during the run |
| 18:30 | 5 steps, 3.5 m | 1 | 0 % | $-86$ | 13.2 | 4 / 103 | works |
| 18:24 | 10 steps, 7 m | 1 | 1 % | $-87$ | 14.7 | 42 / 102 | unstable |
| 18:34 | 10 steps, 7 m (to be confirmed) | 1 | 0 % | $-89$ | 13.2 | 10 / 102 | works, weak |
| 18:38 | 15 steps, 10.5 m | 1 | 0 % | $-82$ | 12.7 | 2 / 102 | works |
| 18:46 | 15 steps, 10.5 m | 1 | 21 % | — | 12.7 | 61 / 87 | unstable |
| 18:40 | 20 steps, 14 m | 2 | 100 % (not a measured loss) | — | — | 0 / 7 | no link |

RSSI is empty when X was not in the neighbour table of Y: the link was lost, or Y was a child of X (a parent is not listed there).

Two rows need care:

- **18:34:** the label says 10 steps in `results.csv` but `1 5кроків` in the raw log, so the distance may have been 15 steps.
- **18:40:** Y sent no unicast frames during the 100 pings (`TxUnicast` 0), so 100 % is not a measured loss rate. The row is kept because the link itself was gone: Y had not heard X for 33 s at the end of the run.

### Excluded points

Both show 100 % loss in `results.csv`, but Y sent no pings over the radio (`TxUnicast` 0), and the cause was not the distance.

| Time | Point | Why |
|---|---|---|
| 18:32 | 1 wall, TODO: distance (label `2,1 5кроків`) | X was still a neighbour at $-87$ dBm, heard 6 s before. Y did not get an answer to its address query for the ML-EID of X |
| 18:43 | 15 steps, 1 wall | The boards had not reconnected yet after the link loss at 20 steps |

## Conclusions

- **$d_{ok}$ without walls is at least 3.5 m.** This is the only point without a wall, so the real limit is not known.
- **No $d_{ok}$ behind one wall.** At each of the three distances one run had no loss and another one did (84 %, 1 %, 21 %). Neighbouring routers should not be placed this way at 0 dBm.
- **$d_{max}$ may be about 14 m behind two walls.** This is a guess, not a measured value. A check right after the run gave 0 replies out of 40, and Y had not heard X for 82 s. It was measured once, and a power loss of X at that moment is not ruled out.
- **Walls matter more than distance here.** With one wall, 10.5 m was once better ($-82$ dBm) than 3.5 m ($-86$ dBm). Outdoors (run 1) the link was clean up to 19.6 m and lost at 56 m.
- **One wall took about 8 dB** at 3.5 m ($-78$ against $-86$ dBm). This is a rough value from one pair of points: fading alone gives several dB.
- **Ping hides a weak link.** At 10 steps only 1 % of the pings were lost, but there were 42 MAC retries per 102 frames.
- **Losses come in bursts.** At 18:46 the first 21 pings in a row were lost, the other 79 all arrived.

For the next tests, as a starting point at 0 dBm: keep neighbouring routers in one room or in line of sight, and put M and A behind at least two walls, more than 14 m apart. Check the placement with `ot router table` before each test.

## Limits of this run

- One or two runs per point. No loss in 100 pings only means that the real loss is below about 3 % (95 % confidence, $p_{max} \approx 3/n$), and less surely when losses come in bursts.
- Distance and the number of walls changed together at the last point, so their effects cannot be separated.
- Moving the laptop or the boards by a few centimetres changes the RSSI, and the position was not fixed.

## To finish

1. 5 steps without a wall, two more times; 10 steps without a wall, three times.
2. 20 steps behind two walls, two more times, checking that X still has power.
3. Before each point wait until Y is `router` or `leader`, not `child`, so that the RSSI is recorded.
4. Fill in the TODOs above.
