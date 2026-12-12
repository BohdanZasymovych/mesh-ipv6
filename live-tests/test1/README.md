# Test 1: distance calibration

Not for the report: it tells how to place the boards in the other tests. It gives two distances:

- **d_ok**: the longest distance where ping has no loss. Neighbouring routers (each hop) are placed no farther apart.
- **d_max**: the distance where the boards stop hearing each other. Routers that must not hear each other directly (M and A) are placed farther apart, with a margin.

## Setup

| Board | Role | Power |
|---|---|---|
| 2 (`ot-node`) | X: stays where M will stand | power bank |
| 1 (`ot-node monitor`) | Y: carried with the laptop, sends the pings | laptop USB, shell on `…Thread_Monitor…-if00` |

`ot txpower` is not saved in flash: a board moved from the laptop to a power bank restarts at the default 0 dBm. Do the first pass at 0 dBm.

## Steps

1. On X, while it is still on the laptop: `ot ipaddr mleid`. Then move X to the power bank.
2. On Y: `ot state` shows `router` or `leader`, then `ot ping <ML-EID X> 16 1000 0.5` (`ot ping stop` to stop).
3. Walk slowly along the route where the boards will stand. Every few metres and after each wall, stop for 15–20 s and check the replies and `ot neighbor table` (Avg RSSI).
4. Note the last point without loss (d_ok, with its RSSI) and the point where the replies stop (d_max). Walk back and check that d_ok is loss-free again.

## Script

`measure.sh TARGET LABEL [COUNT]` runs one point from the laptop. `TARGET` is the ML-EID of X (`ot ipaddr mleid` on X), always given explicitly: other people's boards may be nearby. The script sends a few warm-up pings, resets the MAC counters, pings X `COUNT` times (default 100, every 0.2 s), then reads `ot counters mac`, `ot eidcache`, `ot neighbor table` and `ot router table`. It prints a summary (target, its RLOC16 and Extended MAC, loss, MAC retries, RSSI) and appends everything to `raw.log` (ignored by git). The main numbers, with the role and TX power of Y, are added as one row to `results.csv`. Check that the Extended MAC matches `ot extaddr` on X. Close `picocom` on the Y shell port first.

```bash
live-tests/test1/measure.sh fd6d:1436:1a71:e26f:f144:4839:6eec:d1de "12 steps"
```

## Results

Every measured point with its raw output: [measurements.md](measurements.md). The summary below comes from it.

X position:

Route (rooms, doors, walls):

| Date | TX power | d_ok (no loss) | RSSI at d_ok, dBm | d_max (no replies) | Between the boards |
|---|---|---|---|---|---|
| | 0 dBm | | | | |
