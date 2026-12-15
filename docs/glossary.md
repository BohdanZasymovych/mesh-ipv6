# Glossary

Short definitions. Each term links to the file that explains it.

| Term | Meaning |
|---|---|
| **802.15.4** | IEEE standard for low-rate, low-power wireless networks; defines the physical and MAC layers: [01](theory/01-radio-802154-6lowpan.md) |
| **O-QPSK** | Offset Quadrature Phase-Shift Keying, the modulation of the 2.4 GHz 802.15.4 radio: [01](theory/01-radio-802154-6lowpan.md) |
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
