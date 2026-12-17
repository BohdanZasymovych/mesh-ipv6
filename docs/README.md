# **Documentation**

Theory first, then the practical guides for this repository.

## **Overview**

```
                          Wi-Fi / Ethernet LAN
                                  │
   IKEA plug  ◀── Matter ──  laptop (Border Router + ot-rcp radio)
      │                              │
 ─────┴────────────── Thread mesh (802.15.4, IPv6) ──────────────
        │                │                  │                │
     ot-node          ot-node             ot-sed           ot-ssed
   router/leader   router + monitor    sensor (SED)    display (SSED)
```

`ot-sed` sends heartbeats over CoAP to a router, which pushes values to `ot-ssed`. One `ot-node` runs the topology monitor.

## **Theory**

Short background on how Thread and IPv6 work. Read in this order:

1. [Radio (802.15.4) and 6LoWPAN](theory/01-radio-802154-6lowpan.md): the radio and how IPv6 fits on it
2. [IPv6 addressing](theory/02-ipv6-addressing.md): link-local, mesh-local, RLOC, multicast
3. [Roles](theory/03-roles.md): Leader, Router, REED, end devices
4. [MLE, partitions and routing](theory/04-mle-and-routing.md): how links and routes are built
5. [Sleepy devices](theory/05-sleepy-devices.md): SED, SSED, polling and CSL
6. [Network setup](theory/06-network-setup.md): forming, joining
7. [Application layer](theory/07-application-layer.md): CoAP, services, Border Router, Matter

Unknown term? See the [glossary](glossary.md).

## **Guides for this project**

- [Border Router and IKEA plug](border-router.md)
- [Application protocol (CoAP messages)](protocol.md)
- [Testing the sleepy devices](testing.md)
- [Topology monitor firmware](https://github.com/BohdanZasymovych/mesh-ipv6/blob/main/ot-node/README.md) and [monitor UI](https://github.com/BohdanZasymovych/mesh-ipv6/blob/main/monitor/README.md)
- Build, flash and network setup: [main README](https://github.com/BohdanZasymovych/mesh-ipv6/blob/main/README.md)
