# Testing the application nodes

Tests `ot-sed` and `ot-ssed` with an `ot-node` board acting as the router, then `ot-router` and the full chain. Results of these tests: [experiments.md](experiments.md). Message formats: [protocol.md](protocol.md).

## Router setup

On the **router** board (`ot-node` firmware):

1. [Create a network](../README.md#create-a-new-network-first-node), or [join an existing one](../README.md#add-a-node).
2. Wait until `ot state` shows `leader` or `router`, then:

```
ot dataset active -x         # copy the hex for the device under test
ot ipaddr mleid              # copy the ML-EID: the router address
ot coap start
```

3. Add the CoAP resource of the test below. CoAP resources are not saved: add them again after the router restarts.

## Device setup

On the device under test, once: [join the network](../README.md#add-a-node) with the hex from the router, then set the router address with the command of the test below. Both are saved in flash, so on the next boot the device attaches and works by itself.

## ot-sed

| Step | Command |
|---|---|
| Router resource | `ot coap resource hb` |
| Router address, on the SED | `sed target <router ML-EID>` |

Check:

- `sed status` on the SED: role `child`, a parent RLOC16, poll period 3000 ms
- Router, every 10 s: `coap request from <SED address> POST with payload: 7b2269...` (the JSON as hex bytes). The shell prompt `uart:~$` may appear in the middle of the hex: drop it and decode with `echo <hex> | xxd -r -p`
- SED log: `Heartbeat N: response 2.04` (2.04 Changed, the CLI's reply). With `sed type non` the router gets the request but sends no `coap response`
- Connect P0.17 to GND: the SED logs `Trigger: sending a heartbeat now` and the router gets one extra request (one per press, holding does not repeat)
- Power off the router: the SED logs `no response (ResponseTimeout)`, then `Thread role: detached` and the heartbeat stops. Power it on again and run `ot coap start`, `ot coap resource hb` on it: the SED reattaches and the heartbeat restarts

## ot-ssed

| Step | Command |
|---|---|
| Router resource | `ot coap resource sub` |
| Router address, on the SSED | `ssed target <router ML-EID>` |

Also run `ot ipaddr mleid` on the SSED and copy its address.

Check:

- Router: `coap request from <SSED address> POST with payload: 7b2275726922...` (`{"uri":"display"}` as hex). SSED log: `Subscribed at [...]`
- `ssed status` on the SSED: role `child`, `csl: 500.000 ms, enabled, parent supports CSL`
- Push updates from the router. Wrap the JSON in single quotes, otherwise the shell removes the double quotes:

  ```
  ot coap put <SSED ML-EID> display con '{"id":"a1b2","boot":1,"seq":1,"up":10}'
  ot coap put <SSED ML-EID> display non-con '{"id":"a1b2","boot":1,"seq":3,"up":30,"v":22}'
  ```

  SSED log: `New sender a1b2`, `DISPLAY a1b2: v=- seq=1 boot=1`, then `missed 1 update(s)` and `DISPLAY a1b2: v=22 seq=3 boot=1`. The LED blinks once per update. `ssed status`: `2 received, 1 missed`. The router prints `coap response from ...` for the CON update only
- Send nothing for 60 s: SSED log `DISPLAY stale: ...`
- Latency: from the router, `ot ping <SSED ML-EID>` answers within about one CSL period (≤ 0.5 s); `ot ping <SED ML-EID>` to an `ot-sed` board only after its next poll (up to 3 s)

## ot-router

Flash `ot-router` to one board and a plain `ot-node` to another one as a fake client. Built with the same `thread.dataset`, both join the network by themselves. On the router, `router status` shows the role (`leader` or `router`) and the `ml-eid` to copy.

On the **fake client** (`ot-node`). Wrap JSON in single quotes, otherwise the shell removes the double quotes:

```
ot coap start
ot coap resource display
ot coap post <router ML-EID> sub con '{"uri":"display"}'
ot coap post <router ML-EID> hb con '{"id":"a1b2","boot":1,"seq":1,"up":10}'
ot coap post <router ML-EID> hb non-con '{"id":"a1b2","boot":1,"seq":3,"up":30}'
ot coap get <router ML-EID> hb
ot coap get <router ML-EID> hb?id=a1b2
```

Check:

- The client gets `coap response ... 2.01` for the subscription and `2.04` for the CON heartbeat
- The client prints two `coap request from <router> PUT with payload: 7b22...` (the pushed updates)
- Router log: `HB ... ev=first`, `HB ... seq=3 missed=1 ev=gap` and two `PUSH ... result=sent`. `router data`: `received=2 missed=1`
- `ot coap get` prints the JSON as hex bytes: decode with `echo <hex> | xxd -r -p`

## Full chain

`ot-router`, `ot-sed` and `ot-ssed`, all built with the same `thread.dataset`, so they join the network by themselves. Once, with the router's ML-EID from `router status`:

```
sed target <router ML-EID>       # on ot-sed
ssed target <router ML-EID>      # on ot-ssed
```

The targets are saved in flash. A board that was on another network keeps its old target: set it again.

Check:

- Router log: `SUB add` from the SSED, then one `HB` and one `PUSH` per SED heartbeat; `router status`: `children: 2`, `subscribers: 1`
- SSED log: a `DISPLAY` line for every heartbeat; `ssed status`: `csl: ... enabled, parent supports CSL`, `0 missed`
- Connect P0.17 of the SED to GND: an extra `HB` on the router and an extra `DISPLAY` on the SSED within a second
- Unplug and plug in any board: it rejoins by itself; the SSED subscribes again (`SUB refresh`). The router keeps its data in RAM only, so after its restart `router data` starts empty

From the laptop through the Border Router: `coap-client -m get coap://[<router OMR address>]/hb` (the router's address with the Border Router's prefix, `ot ipaddr` on the router).

## Sniffing the radio traffic

`wpan0` on the Border Router only shows packets that reach the laptop's IP layer. To see all the 802.15.4 frames of the mesh (MLE, CoAP between nodes, 6LoWPAN), use a **second board flashed with `ot-rcp`** as a sniffer (the Border Router's own RCP is busy):

```bash
scripts/build.sh ot-rcp --flash   # on the spare board (double-tap RST)
scripts/sniffer.sh                                   # opens Wireshark live and also saves logs/sniffer-<time>.pcap
scripts/sniffer.sh --write mesh.pcap                 # or save to a file
```

The script finds the sniffer board (the `Thread_Co-Processor` that is not `RCP_DEVICE`) and installs `pyspinel` into `build/sniffer-venv` on the first run. Put the board close to the nodes you watch. Options: `scripts/sniffer.sh --help`.

The frames are encrypted, so once in Wireshark: Edit, Preferences, Protocols, IEEE 802.15.4, Decryption Keys, add the output of `scripts/sniffer.sh --key` with key index 1 and key hash "Thread hash". Wireshark remembers it. Do not use Reload (Ctrl+R) in the live window, it breaks the pipe and stops the sniffer: reload from the saved file instead. The key is the network key: do not share or commit it.
