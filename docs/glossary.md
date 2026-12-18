# **Glossary**

Short definitions. Each term links to the file that explains it.

| Term | Meaning |
|---|---|
| **802.15.4** | IEEE standard for low-rate, low-power wireless networks; defines the physical and MAC layers: [01](theory/01-radio-802154-6lowpan.md) |
| **6LoWPAN** | Adaptation layer between the MAC and IPv6 that compresses headers, fragments packets and supports mesh-under routing: [01](theory/01-radio-802154-6lowpan.md#6lowpan) |
| **PHY** | Physical layer: the radio, its modulation and channels; the lowest layer of 802.15.4: [01](theory/01-radio-802154-6lowpan.md#the-radio-phy) |
| **O-QPSK** | Offset Quadrature Phase-Shift Keying, the modulation of the 2.4 GHz 802.15.4 radio: [01](theory/01-radio-802154-6lowpan.md) |
| **Symbol** | 4-bit value; each byte is sent as two symbols, and each symbol is spread into 32 chips: [01](theory/01-radio-802154-6lowpan.md#how-data-is-carried-by-the-802154-radio) |
| **Chip** | One bit of the 32-bit spreading sequence that represents a symbol; sent as a phase change of the carrier: [01](theory/01-radio-802154-6lowpan.md#how-data-is-carried-by-the-802154-radio) |
| **RSSI** | Received Signal Strength Indicator: power of a received frame, in dBm: [01](theory/01-radio-802154-6lowpan.md#connection-quality) |
| **Link margin** | How far the averaged RSSI is above the noise floor, in dB: [01](theory/01-radio-802154-6lowpan.md#connection-quality) |
| **Noise floor** | Signal power on the channel when nobody is transmitting; OpenThread usually takes a constant instead: [01](theory/01-radio-802154-6lowpan.md#connection-quality) |
| **Link quality** | Rating of a link from $0$ (no link) to $3$ (best), derived from the link margin: [04](theory/04-mle-and-routing.md#link-quality-link-cost-and-path-cost) |
| **Link cost** | Cost of one link ($1$, $2$, $4$ or $\infty$), derived from link quality; a path's cost is the sum of its link costs: [04](theory/04-mle-and-routing.md) |
| **EUI-64** | 64-bit factory-assigned address of a device; Thread does not use it as the MAC address: [01](theory/01-radio-802154-6lowpan.md#addressing) |
| **Extended address** | Random 64-bit MAC address of a Thread device, replaced after a factory reset: [01](theory/01-radio-802154-6lowpan.md#addressing) |
| **Short address** | 16-bit address of a device, used in most frames after attaching; in Thread it is the RLOC16: [01](theory/01-radio-802154-6lowpan.md#addressing) |
| **RLOC16** | 16-bit routing locator, the short address of a device in the mesh: [02](theory/02-ipv6-addressing.md#rloc-layout) |
| **PAN ID** | 16-bit Personal Area Network Identifier; frames with another PAN ID are ignored: [01](theory/01-radio-802154-6lowpan.md#addressing) |
| **PPDU** | PHY Protocol Data Unit: the full packet on the air, with preamble, start-of-packet delimiter, PHY header and PSDU: [01](theory/01-radio-802154-6lowpan.md#frame-structure-and-payload-budget) |
| **PSDU** | PHY Service Data Unit: the MAC frame inside a PPDU, at most 127 bytes: [01](theory/01-radio-802154-6lowpan.md#frame-structure-and-payload-budget) |
| **MHR / MFR** | MAC Header and MAC Footer of a frame; the footer holds the FCS: [01](theory/01-radio-802154-6lowpan.md#frame-structure-and-payload-budget) |
| **Frame Control** | 2-byte MAC header field: frame type, addressing modes, and flags such as security and ACK request: [01](theory/01-radio-802154-6lowpan.md#frame-structure-and-payload-budget) |
| **ACK** | Short frame that a receiver sends back at once, with the same Sequence Number, if the frame passed its FCS: [01](theory/01-radio-802154-6lowpan.md#acknowledgments-and-retransmissions) |
| **Sequence Number** | 1-byte MAC frame counter used to detect duplicates and to match ACKs: [01](theory/01-radio-802154-6lowpan.md#frame-structure-and-payload-budget) |
| **Auxiliary Security Header** | 6-byte header of a secured frame, holding the Frame Counter and the Key Index: [01](theory/01-radio-802154-6lowpan.md#802154-frames-key-k_textmac) |
| **FCS** | Frame Check Sequence: 16-bit CRC over a frame; a frame that fails it is not accepted: [01](theory/01-radio-802154-6lowpan.md#frame-structure-and-payload-budget) |
| **AES-128-CCM** | Cipher that encrypts a frame's payload and computes its MIC; used for MAC security: [01](theory/01-radio-802154-6lowpan.md#802154-frames-key-k_textmac) |
| **MIC** | Message Integrity Code: 4-byte tag over a secured frame's header and payload, so forged or changed frames are detected: [01](theory/01-radio-802154-6lowpan.md#802154-frames-key-k_textmac) |
| **Frame Counter** | Counter in each secured frame; a receiver drops a frame whose counter is not newer (replay protection): [01](theory/01-radio-802154-6lowpan.md#802154-frames-key-k_textmac) |
| **Key Index** | Field that tells which key encrypted a frame (the low bits of the KeySequence): [01](theory/01-radio-802154-6lowpan.md#802154-frames-key-k_textmac) |
| **KeySequence** | Counter that is incremented periodically (every 672 h by default); a new key pair is derived from it: [01](theory/01-radio-802154-6lowpan.md#key-rotation-and-pskc) |
| **MLE** | Mesh Link Establishment, the Thread control protocol (UDP port 19788) for attaching, link quality, advertisements and router promotion: [04](theory/04-mle-and-routing.md) |
| **Network Key** | 128-bit key of the network; the MAC and MLE keys are derived from it: [06](theory/06-network-setup.md) |
| **Matter** | Common application-layer standard for smart home devices, over IPv6: [07](theory/07-application-layer.md) |
| **CASE** | Matter session set up with operational certificates; end-to-end encryption: [07](theory/07-application-layer.md) |
| **MeshCoP** | Mesh Commissioning Protocol: secure joining of a new device over the Thread radio: [06](theory/06-network-setup.md) |
| **PSKc** | Key derived from a passphrase that authenticates a Commissioner: [06](theory/06-network-setup.md) |
| **CSMA-CA** | Carrier Sense Multiple Access with Collision Avoidance: wait a random time, check that the channel is free, then send: [01](theory/01-radio-802154-6lowpan.md#channel-access) |
| **CCA** | Clear Channel Assessment: the radio listens before sending to see whether the channel is free: [01](theory/01-radio-802154-6lowpan.md#channel-access) |
| **Fragmentation** | Splitting a packet that is larger than one 802.15.4 frame into fragments, reassembled at the destination: [01](theory/01-radio-802154-6lowpan.md#fragmentation-and-reassembly) |
| **Mesh-under** | Routing inside the mesh at Layer 2, using the 6LoWPAN Mesh Header and RLOC16 addresses: [01](theory/01-radio-802154-6lowpan.md#routing-l2-mesh-under-vs-l3-route-over) |
| **Route-over** | Routing at Layer 3 (IPv6), used when a packet leaves the mesh: the Border Router decompresses it and forwards it with IPv6 routing: [01](theory/01-radio-802154-6lowpan.md#routing-l2-mesh-under-vs-l3-route-over) |
| **IPHC** | IP Header Compression: replaces the 40-byte IPv6 header with a 2-byte dispatch header: [01](theory/01-radio-802154-6lowpan.md#ip-header-compression-iphc) |
| **Mesh Header** | 6LoWPAN header for mesh-under routing: Originator Address, Final Destination Address and Hops Left: [01](theory/01-radio-802154-6lowpan.md#the-6lowpan-mesh-header) |
| **Border Router** | Connects a Thread network to Wi-Fi/Ethernet: prefix, forwarding, NAT64, SRP server, Border Agent: [07](theory/07-application-layer.md) |
| **Leader** | The router that assigns Router IDs and owns the Network Data of a partition: [04](theory/04-mle-and-routing.md) |
| **FTD** | Full Thread Device: radio always on, can be a router: [03](theory/03-roles.md#two-device-types) |
| **MTD** | Minimal Thread Device: never routes, only has a parent, may sleep: [03](theory/03-roles.md#two-device-types) |
| **Router** | FTD that forwards packets for others and keeps routes to all other routers; at most 32 per partition: [03](theory/03-roles.md#roles) |
| **REED** | Router-Eligible End Device: a child that can be promoted to a router when the network needs one: [03](theory/03-roles.md#roles) |
| **FED** | Full End Device: an FTD child that never becomes a router: [03](theory/03-roles.md#roles) |
| **MED** | Minimal End Device: an MTD child with the radio always on: [03](theory/03-roles.md#roles) |
| **SED** | Sleepy End Device: sleeps and polls its parent for messages: [05](theory/05-sleepy-devices.md#polling-sed) |
| **SSED** | Synchronized Sleepy End Device: sleeps and wakes on a schedule shared with its parent (CSL): [05](theory/05-sleepy-devices.md#csl-ssed) |
| **Parent / child** | An end device is attached to one router, its parent, which forwards its traffic and holds messages while it sleeps: [03](theory/03-roles.md#parent-and-child) |
| **Indirect transmission** | The parent keeps messages for a sleepy child and sends them only when the child can receive: [05](theory/05-sleepy-devices.md#indirect-transmission) |
| **Data Request (poll)** | Short frame from a SED asking its parent whether messages are waiting: [05](theory/05-sleepy-devices.md#polling-sed) |
| **CSL** | Coordinated Sampled Listening: the child wakes at an agreed interval and the parent sends exactly then: [05](theory/05-sleepy-devices.md#csl-ssed) |
| **Duty cycle** | Part of time the radio is on; sets the power use of a sleepy device: [05](theory/05-sleepy-devices.md#duty-cycle-and-power) |
| **Child timeout** | Time after which a parent removes a child it has not heard from: [05](theory/05-sleepy-devices.md#child-timeout) |
| **Partition** | A set of Thread devices that reach each other and share one Leader: [04](theory/04-mle-and-routing.md) |
| **Network Data** | Partition-wide data owned by the Leader: prefixes, external routes, 6LoWPAN contexts, services: [04](theory/04-mle-and-routing.md) |
| **Operational Dataset** | The parameters shared by every device of a network: channel, PAN ID, XPAN ID, name, mesh-local prefix, Network Key, PSKc: [06](theory/06-network-setup.md) |
| **PSKd** | Per-device joining passphrase used by a Joiner in MeshCoP: [06](theory/06-network-setup.md) |
| **Fabric** | A Matter family of devices with one owner and one root certificate: [07](theory/07-application-layer.md) |
| **OMR prefix** | Off-Mesh Routable prefix published by a Border Router, reachable from outside Thread: [07](theory/07-application-layer.md) |
| **NAT64** | Translation between IPv6 and IPv4, done by the Border Router: [07](theory/07-application-layer.md) |
| **SRP** | Service Registration Protocol: a device registers its DNS-SD records on a server: [07](theory/07-application-layer.md) |
| **DNS-SD** | DNS Service Discovery: DNS records (PTR, SRV, TXT, AAAA) that describe a service: [07](theory/07-application-layer.md) |
| **RCP** | Radio Co-Processor: the chip is only the radio, the Thread stack runs on a host: [07](theory/07-application-layer.md) |
