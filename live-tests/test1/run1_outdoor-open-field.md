# Test 1, run 1: outdoors, open field, walking away

Date: 2026-12-12, 17:57–18:17. Outdoors in an open field, line of sight, both boards about 1 m above the ground. TX power 0 dBm on both (default), channel 25.

| Board | Role |
|---|---|
| Y = board 1 (`ot-node monitor`) | on the laptop, sends the pings, all counters are read here |
| X = board 2 (`ot-node`) | on a power bank, ML-EID `fd6d:1436:1a71:e26f:f144:4839:6eec:d1de`, RLOC16 `0xa000`, Extended MAC `6624519981ef099e` (checked at every point) |

An earlier attempt at this place was discarded: a 2.4 GHz device was working next to the boards.

## Method

- Distance counted in steps between the boards (4, 8, … 80 steps), one step is about 0.7 m: $d \approx 0.7 \cdot N_{steps}$ m, accuracy roughly $\pm 10\%$.
- At each point, one run of [measure.sh](measure.sh) on Y: 5 warm-up pings, MAC counters reset, 100 pings of 16 bytes every 0.2 s, then `ot counters mac`, `ot eidcache`, `ot neighbor table`, `ot router table`.
- Raw output: [raw.log](raw.log), entries from `=== 4 steps | 2026-12-12 17:57:06` to `=== 80 steps | 2026-12-12 18:17:25`.
- MAC counters are those of Y, so they describe the Y → X direction; RSSI and LQ In describe X → Y, LQ Out describes Y → X.

## Points

| Distance, m | Avg RSSI, dBm | LQ in/out | Ping loss | RTT avg / max, ms | TxTotal | TxRetry | Retries per frame | Frames dropped |
|---|---|---|---|---|---|---|---|---|
| 2.8 | −63 | 3/3 | 0 % | 12.8 / 19 | 114 | 0 | 0.00 | 0 |
| 5.6 | −76 | — | — | — | — | — | — | — |
| 8.4 | −82 | 2/2 | 0 % | 12.6 / 16 | 114 | 0 | 0.00 | 0 |
| 11.2 | −83 | 2/2 | 0 % | 12.7 / 19 | 116 | 0 | 0.00 | 0 |
| 14.0 | −86 | 2/1 | 0 % | 12.7 / 17 | 114 | 0 | 0.00 | 0 |
| 16.8 | −82 | 2/2 | 0 % | 13.1 / 18 | 114 | 0 | 0.00 | 0 |
| 19.6 | −86 | 2/2 | 0 % | 12.7 / 17 | 114 | 1 | 0.01 | 0 |
| 22.4 | −91 | 1/1 | 0 % | 15.8 / 117 | 114 | 67 | 0.59 | 3 |
| 25.2 | −89 | 1/1 | 95 % | 12.8 / 13 | 29 | 60 | 2.07 | 4 |
| 28.0 | −88 | 2/1 | 0 % | 12.8 / 19 | 116 | 2 | 0.02 | 0 |
| 30.8 | −86 | 2/2 | 0 % | 13.2 / 19 | 115 | 0 | 0.00 | 0 |
| 33.6 | −83 | 2/2 | 0 % | 12.7 / 16 | 114 | 0 | 0.00 | 0 |
| 36.4 | −88 | 1/1 | 4 % | 16.7 / 113 | 115 | 111 | 0.97 | 4 |
| 39.2 | −88 | 2/1 | 2 % | 14.3 / 82 | 115 | 47 | 0.41 | 3 |
| 42.0 | −86 | 2/2 | 0 % | 13.3 / 30 | 114 | 1 | 0.01 | 0 |
| 44.8 | −86 | 2/2 | 6 % | 14.5 / 89 | 115 | 108 | 0.94 | 6 |
| 47.6 | −89 | 1/1 | 1 % | 15.7 / 79 | 114 | 68 | 0.60 | 1 |
| 50.4 | −91 | 1/1 | 74 % | 26.8 / 147 | 141 | 133 | 0.94 | 4 |
| 53.2 | −88 | 1/1 | 40 % | 12.8 / 18 | 136 | 0 | 0.00 | 0 |
| 56.0 | −91 (last heard) | 1/1 | 100 % | — | 17 | 0 | 0.00 | 0 |

Retries per frame $= \frac{TxRetry}{TxTotal}$; frames dropped = `TxDirectMaxRetryExpiry` (frames given up after all MAC retries).

## Result

- **$d_{ok} \approx 19.6$ m**: up to here the link is clean (no loss, almost no MAC retries).
- **Grey zone 22–53 m**: the link mostly works but is unstable: MAC retries of 40–100 %, short drops, occasional outages.
- **$d_{max} \approx 56$ m**: no replies at all.

For placing routers outdoors at 0 dBm and about 1 m height: neighbouring routers no farther than about 20 m apart, routers that must not hear each other farther than about 55 m (or lower the TX power).

## Analysis

**RSSI against distance.** Strong correlation with $\log_{10} d$: $r = -0.82$. A least-squares fit of the log-distance model gives

$$RSSI \approx -63.9 - 15.5 \cdot \log_{10} d \quad\Rightarrow\quad n \approx 1.55,$$

close to free space ($n = 2$). The residuals have a standard deviation of about 3.6 dB (fading, ground reflection, body). Between 10 and 50 m the model drops only about 11 dB, comparable to this noise, so the far part of the table looks flat although the trend is there.

**Loss against RSSI, not distance.** Loss and retries do not grow smoothly with distance; they follow the RSSI with a threshold:

- RSSI ≥ −86 dBm: clean link (one exception: 44.8 m at −86 dBm with 94 % retries);
- RSSI ≈ −88…−91 dBm: unstable, LQ drops to 1, retries 40–100 % and more, ping starts losing packets;
- below that: no link.

**Ping hides the link quality.** At 22.4 m ping had 0 % loss while 59 % of the frames needed a MAC retry: the MAC retransmissions hide the degradation until the link is almost gone.

**Drop at 25.2 m, clean again at 28–34 m.** A single bad spot with a good stretch behind it points to interference between the direct ray and the ray reflected from the ground (two-ray model). The last such null is at about $d \approx \frac{2 h^2}{\lambda}$ with $\lambda \approx 12.1$ cm, which is about 24 m for $h = 1.2$ m. A hypothesis: check it by repeating this point with the boards at 0.5 m and 1.5 m height; the drop should move.

## Notes

- 5.6 m: the main ping was interrupted, only the 5 warm-up pings and the RSSI are valid.
- 53.2 m: 40 % ping loss with no MAC retries on Y: Y's frames reached X, the replies X → Y were lost. The link is asymmetric at this distance; X's own retries are not visible from Y.
- 56.0 m: X was no longer in the EID cache; the RSSI is the last value in the neighbour table before the link was lost.
- One run of 100 pings per point: a single sample of a fading channel. Repeating the grey zone points would show how much they vary.
