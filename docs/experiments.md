# **Experiments and results**

What we measured on the hardware, how, and what we learned. The setup and commands for each test are in [testing.md](testing.md); the message formats in [protocol.md](protocol.md).

Hardware: nRF52840 boards (nice!nano) with NCS v3.4.2, OpenThread 1.4 (Nordic libraries). Unless noted, the boards were on a desk within a metre of each other and powered over USB.

| Board | Firmware | Thread role |
|---|---|---|
| Router | `ot-router` (or a plain `ot-node` in the early tests) | leader, parent of both sleepy devices |
| SED | `ot-sed` | child, radio off when idle, polls its parent every 3 s, heartbeat every 10 s |
| SSED | `ot-ssed` | child, CSL receiver with a 500 ms period |

Times in the tables come from the router log: every heartbeat line carries the router's uptime, e.g. `HB id=6d2d boot=4 seq=65 ... rx_ms=617872`, so intervals and outages are differences of `rx_ms`.

## **1. SED heartbeat, with an `ot-node` board as the router**

**What:** the SED sends a CoAP heartbeat that the router receives, and the extra paths (manual send, GPIO trigger, period change) work.

**How:** the router ran `ot coap resource hb` and printed every request; the payload (printed as hex) was decoded with `echo <hex> | xxd -r -p`. An extra heartbeat shows up as an uptime value `up` that is off the 10 s grid.

| Test | Result |
|---|---|
| Periodic heartbeat | every 10 s, `seq` 17 to 58 without a gap, every CON answered `2.04` |
| `sed send` | one extra request: `up=1138` between 1136 and 1146; the 10 s schedule did not shift |
| GPIO trigger (P0.17 to GND) | one extra request per press (`up=1731` between 1726 and 1736); holding the pin does not repeat |
| `sed period 3` | the next heartbeat came 3 s after the command, then every 3 s (`up` 1911, 1914, 1917, ...) |
| SED reboot | attaches and sends by itself; target restored from flash; period back to 10 s (not saved) |

**Conclusion:** the SED heartbeat, the trigger and the runtime settings behave as designed; one `seq` per attempt makes gaps visible at the receiver.

## **2. Losing the parent: SED, CON and NON**

**What:** what a sleepy device notices when its router disappears.

**How:** the router was unplugged while the SED sent CON, then NON heartbeats.

| | CON | NON |
|---|---|---|
| SED log | `no response (ResponseTimeout)` about 80 s after the router went off | every heartbeat reported `sent` |
| LED | three blinks (error) | one blink per heartbeat, even with no router |
| Role | `detached` after its data polls got no answer; heartbeat stopped | same |

The heartbeat stops because the SED is no longer a `child` (link layer: polls to the parent get no MAC acknowledgement), not because of CoAP. With NON the application never learns about the loss; losses are visible only at the receiver, as gaps in `seq`.

The ~80 s matches CoAP retransmission in OpenThread: initial timeout $T_0$ is 2 s times a random factor in $[1, 1.5]$, doubled for each of 4 retransmissions, so the request is given up after

$$T_0\,(1 + 2 + 4 + 8 + 16) = 31\,T_0 \in [62, 93]\ \text{s}.$$

**Conclusion:** CON detects a dead receiver but only after 1 to 1.5 minutes; NON is blind to it. For loss measurements NON is the cleaner choice (one `seq` = one transmission), for "is the link alive" CON.

## **3. SSED on its own**

**What:** the SSED shell, settings and CSL period handling, with no router.

| Test | Result |
|---|---|
| `ssed status` without a network | `disabled`, CSL `disabled, parent does not support CSL` |
| `ssed csl 503` | `502.880 ms`: the period is rounded down to a multiple of $160\ \mu\text{s}$ (10 symbols of 802.15.4) |
| `ssed csl 5` | rejected: the range is 10 to 10000 ms |
| Reboot | target and CSL period restored from flash |
| No data for 60 s | `DISPLAY stale: no data for 60 s` |

## **4. Full chain: SED → router → SSED**

**What:** the publish/subscribe flow through the storage router.

**How:** `ot-router`, `ot-sed` and `ot-ssed`; the SED and SSED targets set to the router's ML-EID.

| Measurement | Result |
|---|---|
| SSED subscription (`POST /sub` → `2.01`) | answered in 0.3 to 0.4 s |
| Delivery | one `HB` and one `PUSH` on the router and one `DISPLAY` on the SSED per heartbeat; 0 missed (72 and 110 heartbeats in two runs) |
| SSED CSL state | `enabled, parent supports CSL`: `ot-router` acts as CSL transmitter |
| SSED effective poll period | 19000 ms although 30000 ms is configured: with CSL active, OpenThread polls once per CSL timeout (20 s) minus 1 s |
| `2.04` reaching the SED | 0.1 to 2.7 s after the request: the router holds it until the SED's next data poll (every 3 s) |
| Subscription renewal | every 300 s, logged as `SUB refresh` (same address and port, no duplicate subscriber) |

**Conclusion:** the SED and the SSED never talk to each other; the router stores and republishes, which decouples the sensor from the display.

## **5. Recovery after a restart**

**What:** how long each failure interrupts the data flow, and whether everything recovers without commands.

**How:** unplug and plug in one board; the outage is the gap in `rx_ms` between heartbeats on the router.

| Board restarted | Recovery | Time |
|---|---|---|
| SED | rejoins; router logs `ev=new_boot`, `boot` +1, `seq` from 1 (a restart, not 92 lost packets) | 12.4 s between heartbeats ($760845 - 748421$ ms) |
| SSED | rejoins and subscribes again (`SUB refresh`); with NON pushes the router kept logging `sent` while it was off | |
| Router | restarts Thread from flash, becomes leader again; the SED and SSED reattach, the SSED resubscribes (`SUB add`); stored data starts empty (RAM only) | leader after 33.3 to 34.0 s, first heartbeat at 37.8 to 39.3 s, subscription at 45.5 to 46.4 s (router uptime) |

The router needs about 34 s because, before forming a partition of its own, it tries to attach to an existing one; the sleepy devices cannot be routers, so it waits for the search to end. During the router outage one CON heartbeat was lost for good (`ResponseTimeout` on the SED), and three older CON retransmissions arrived after a newer heartbeat: the router logged them as `ev=old` (acknowledged, not stored, not pushed).

**Conclusion:** every board recovers on its own; the single router is the weak point (about 40 s without data). A second router should shorten this, since the children could reattach to it (not tested yet).

## **6. Latency: polling (SED) vs CSL (SSED)**

**What:** how long the router waits before a frame reaches a sleepy device.

**How:** from the router, `ot ping <ML-EID> 16 10 1` (10 pings, 1 s apart) to the SED and to the SSED with different CSL periods (`ssed csl <ms>`).

| Target | Mechanism | Period | Round trip avg | min / max | Loss |
|---|---|---|---|---|---|
| SSED | CSL | 100 ms | 120 ms | 108 / 211 | 0 % |
| SSED | CSL | 500 ms | 328 ms | 276 / 779 | 0 % |
| SSED | CSL | 2000 ms | 1359 ms | 859 / 1857 | 0 % |
| SED | data poll | 3000 ms | 1142 / 1375 ms (two runs) | 94 / 2518 | 0 % |

The round trip is almost entirely the wait for the sleepy device: the reply goes straight back, because the router's receiver is always on. Radio transmission and processing add about 10 ms.

The values were not random because the pings were sent exactly 1 s apart:

- CSL 100 ms and 500 ms: 1 s is a whole number of periods, so every ping hit the same point of the cycle (about 110 ms and 277 ms). The outliers are exactly one period longer ($211 = 111 + 100$, $779 = 277 + 500$): the ping just missed a window, once while the router was sending a push.
- CSL 2000 ms: half a period per second, so the values alternate between about 860 and 1855 ms.
- SED, polling every 3 s: each ping lands 1 s closer to the next poll, so the wait cycles through about 2250, 1250, 250 ms.

With pings at random times the expected wait is half the period: $T_{\text{wait}} \approx T/2$, i.e. about 50, 250 and 1000 ms for CSL and 1500 ms for the SED.

**Conclusion:** CSL delivers to a sleeping device within one CSL period, without the device asking. At 500 ms the SSED answers about 3.5 times faster than the SED that polls every 3 s, and it polls far less often (every 19 s). The CSL period is a direct trade-off: latency is proportional to $T_{\text{CSL}}$, while the number of receive windows, and with it the energy, is proportional to $1/T_{\text{CSL}}$. At 2000 ms the SSED is no faster than the SED.

## **7. Confirmable pushes and a dead subscriber**

**What:** whether the router notices a subscriber that is gone.

**How:** `router push con` on the router, then the SSED unplugged and plugged in again.

| Time (router) | Event |
|---|---|
| 16:17 | push type CON, SSED off |
| 17:32 | `seq=101 ... ResponseTimeout`, 75 s after it was sent |
| 17:53 | `seq=102 ... ResponseTimeout` (85 s) |
| 18:06 | `seq=103 ... ResponseTimeout` (88 s) and `SUB drop ... reason=3_failures` |
| 18:12 to 18:46 | `PUSH to=- ... ResponseTimeout`: pushes sent before the drop; they no longer count against anyone |
| 18:40 | SSED back: `SUB add` (not `refresh`, the router had forgotten it) |
| 18:47 | `result=ack code=2.04` 95 ms after the push |

While the SSED was off, `router status` showed `children: 1`: the router had also removed it from its child table. Late timeouts of pushes to the old subscriber (`to=-`) did not affect the new one, which got its acknowledgements.

**Conclusion:** CON lets the router clean up dead subscribers, but slowly: about 75 to 90 s per message and about 2 minutes to drop a subscriber. With NON (the default) it would keep pushing into the void until the 900 s subscription timeout.

## **Problems found while testing**

| Problem | Effect | Fix |
|---|---|---|
| `CONFIG_LOG` was off in `ot-sed` and `ot-ssed` (copied from `ot-node`) | no `LOG_*` line was printed, including the SSED's `DISPLAY` lines | enabled in both (PR #7) |
| `scripts/flash.sh` exited silently when the drive was not mounted yet | the script never waited for the bootloader | fixed; it also mounts the drive itself on desktops that do not (COSMIC on Pop!_OS) |
| `ot factoryreset` erases only the OpenThread settings | app settings (`sed target`, `boot`, `ssed csl`) survive it, so `boot` keeps counting | documented; set the target again after joining another network |
| Link mode and the ML-EID's interface identifier survive flashing | a board that ran a sleepy firmware stays sleepy unless the new firmware sets its mode | `ot-node` and `ot-router` set the full-device mode on boot |
| The Zephyr shell removes double quotes | `ot coap post ... '{"id":...}'` arrives as `{id:...}` | wrap JSON in single quotes |
| OpenThread CLI prints payloads in pieces | the prompt `uart:~$` can appear inside a hex payload | drop it before decoding |
| A wire touched to GND bounces | several triggers per touch (up to 3 within a second) | expected; a real button with the 50 ms debounce gives one |

## **Not measured yet**

- Loss over distance and through walls (with NON heartbeats)
- Energy use with the `low_power` variants on battery
- Several SEDs at once, and a second router (faster recovery, multi-hop)
- The topology monitor together with the storage router
