# **Testing the sleepy devices**

Tests `ot-sed` and `ot-ssed` with an `ot-node` board acting as the router. Message formats: [protocol.md](protocol.md).

## **Router setup**

On the **router** board (`ot-node` firmware):

1. [Create a network](https://github.com/BohdanZasymovych/mesh-ipv6/blob/main/README.md#create-a-new-network-first-node), or [join an existing one](https://github.com/BohdanZasymovych/mesh-ipv6/blob/main/README.md#add-a-node).
2. Wait until `ot state` shows `leader` or `router`, then:

```
ot dataset active -x         # copy the hex for the device under test
ot ipaddr mleid              # copy the ML-EID: the router address
ot coap start
```

3. Add the CoAP resource of the test below. CoAP resources are not saved: add them again after the router restarts.

## **Device setup**

On the device under test, once: [join the network](https://github.com/BohdanZasymovych/mesh-ipv6/blob/main/README.md#add-a-node) with the hex from the router, then set the router address with the command of the test below. Both are saved in flash, so on the next boot the device attaches and works by itself.

## **ot-sed**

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

## **ot-ssed**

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
