# Test 1, run 1: outdoors, open field, walking away

Date: 2026-12-12. Outdoors in an open field, line of sight, both boards about 1 m above the ground. Y = board 1 (`ot-node monitor`, laptop), X = board 2 (`ot-node`, power bank, RLOC16 `0xa000`). TX power 0 dBm on both (default).

How distance was measured: counted in steps between the boards (4, 8, … 36 steps), one step is about 0.7 m, so $d \approx 0.7 \cdot N_{steps}$ m. The table gives metres; accuracy is roughly $\pm 10\%$.

At each point, on Y: `ot neighbor table`, then `ot ping <ML-EID X> 16 24 …` (24 pings).

## Points

| Distance, m | Avg RSSI, dBm | Last RSSI, dBm | Loss | RTT min/avg/max, ms | Notes |
|---|---|---|---|---|---|
| 2.8 | | | | |  |
| 5.6 | | | | |  |
| 8.4 | | | | |  |
| 11.2 | | | | |  |
| 14.0 | | | | |  |
| 16.8 | | | | |  |
| 19.6 | | | | |  |
| 22.4 | | | | |  |
| 25.2 | | | | | link lost |
| 19.6 | | | | | walking back: link back |

## Result

- Link lost between 22.4 and 25.2 m: $d_{max}$ at 0 dBm.
- On the way back the link returned only at 19.6 m, not at 22.4 m: closer than where it was lost.
- $d_{ok}$: TODO, the farthest point with 0 % loss.

## Route

Open field, line of sight, no obstacles; both boards about 1 m above the ground. TODO: where exactly, anything nearby (trees, buildings, cars).

## Raw output

TODO
