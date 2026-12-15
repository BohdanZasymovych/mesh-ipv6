# Glossary

Short definitions. Each term links to the file that explains it.

| Term | Meaning |
|---|---|
| **802.15.4** | IEEE standard for low-rate, low-power wireless networks; defines the physical and MAC layers: [01](theory/01-radio-802154-6lowpan.md) |
| **O-QPSK** | Offset Quadrature Phase-Shift Keying, the modulation of the 2.4 GHz 802.15.4 radio: [01](theory/01-radio-802154-6lowpan.md) |
| **RSSI** | Received Signal Strength Indicator: power of a received frame, in dBm: [01](theory/01-radio-802154-6lowpan.md#connection-quality) |
| **Noise floor** | Signal power on the channel when nobody is transmitting; OpenThread usually takes a constant instead: [01](theory/01-radio-802154-6lowpan.md#connection-quality) |
| **Link margin** | How far the averaged RSSI is above the noise floor, in dB: [01](theory/01-radio-802154-6lowpan.md#connection-quality) |
| **Link quality** | Rating of a link from $0$ (no link) to $3$ (best), derived from the link margin: [04](theory/04-mle-and-routing.md#link-quality-link-cost-and-path-cost) |
| **EUI-64** | 64-bit factory-assigned address of a device; Thread does not use it as the MAC address: [01](theory/01-radio-802154-6lowpan.md#addressing) |
| **Extended address** | Random 64-bit MAC address of a Thread device, replaced after a factory reset: [01](theory/01-radio-802154-6lowpan.md#addressing) |
| **PAN ID** | 16-bit Personal Area Network Identifier; frames with another PAN ID are ignored: [01](theory/01-radio-802154-6lowpan.md#addressing) |
| **CSMA-CA** | Carrier Sense Multiple Access with Collision Avoidance: wait a random time, check that the channel is free, then send: [01](theory/01-radio-802154-6lowpan.md#channel-access) |
| **CCA** | Clear Channel Assessment: the radio listens before sending to see whether the channel is free: [01](theory/01-radio-802154-6lowpan.md#channel-access) |
| **MLE** | Mesh Link Establishment, the Thread control protocol (UDP port 19788) for attaching, link quality, advertisements and router promotion: [04](theory/04-mle-and-routing.md) |
| **Link cost** | Cost of one link ($1$, $2$, $4$ or $\infty$), derived from link quality; a path's cost is the sum of its link costs: [04](theory/04-mle-and-routing.md) |
| **RLOC16** | 16-bit routing locator: Router ID (6 bits) and Child ID (9 bits): [04](theory/04-mle-and-routing.md) |
| **Leader** | The router that assigns Router IDs and owns the Network Data of a partition: [04](theory/04-mle-and-routing.md) |
| **Partition** | A set of Thread devices that reach each other and share one Leader: [04](theory/04-mle-and-routing.md) |
| **Network Data** | Partition-wide data owned by the Leader: prefixes, external routes, 6LoWPAN contexts, services: [04](theory/04-mle-and-routing.md) |
| **Operational Dataset** | The parameters shared by every device of a network: channel, PAN ID, XPAN ID, name, mesh-local prefix, Network Key, PSKc: [06](theory/06-network-setup.md) |
| **Network Key** | 128-bit key of the network; the MAC and MLE keys are derived from it: [06](theory/06-network-setup.md) |
| **PSKc** | Key derived from a passphrase that authenticates a Commissioner: [06](theory/06-network-setup.md) |
| **MeshCoP** | Mesh Commissioning Protocol: secure joining of a new device over the Thread radio: [06](theory/06-network-setup.md) |
| **PSKd** | Per-device joining passphrase used by a Joiner in MeshCoP: [06](theory/06-network-setup.md) |
| **Border Router** | Connects a Thread network to Wi-Fi/Ethernet: prefix, forwarding, NAT64, SRP server, Border Agent: [07](theory/07-application-layer.md) |
| **OMR prefix** | Off-Mesh Routable prefix published by a Border Router, reachable from outside Thread: [07](theory/07-application-layer.md) |
| **NAT64** | Translation between IPv6 and IPv4, done by the Border Router: [07](theory/07-application-layer.md) |
| **RCP** | Radio Co-Processor: the chip is only the radio, the Thread stack runs on a host: [07](theory/07-application-layer.md) |
| **SRP** | Service Registration Protocol: a device registers its DNS-SD records on a server: [07](theory/07-application-layer.md) |
| **DNS-SD** | DNS Service Discovery: DNS records (PTR, SRV, TXT, AAAA) that describe a service: [07](theory/07-application-layer.md) |
| **Matter** | Common application-layer standard for smart home devices, over IPv6: [07](theory/07-application-layer.md) |
| **Fabric** | A Matter family of devices with one owner and one root certificate: [07](theory/07-application-layer.md) |
| **CASE** | Matter session set up with operational certificates; end-to-end encryption: [07](theory/07-application-layer.md) |
