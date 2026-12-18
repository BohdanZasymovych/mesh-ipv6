# **IPv6 Addressing in Thread**

## **IPv6 Address Basics: Structure and Notation**

An IPv6 address is **128 bits** long (16 bytes), split into two main parts:

* **Network Prefix (first 64 bits):** Identifies the network or subnet (e.g., link-local, mesh-local, or global).
* **Interface Identifier / IID (last 64 bits):** Identifies the specific device or role on that network. How the IID is chosen is explained in [Interface Identifiers](#interface-identifiers-iid).

### **Writing and Shortening Rules**

Addresses are written as **eight 16-bit groups** of 4 hexadecimal digits, separated by colons (`:`). To keep them readable, two compression rules apply ([RFC 5952](https://datatracker.ietf.org/doc/html/rfc5952)):

1. **Omit leading zeros:** Remove leading zeros inside any 16-bit group (`00ff` → `ff`, `0000` → `0`).
2. **Collapse consecutive zero groups (`::`):** Replace a run of two or more all-zero groups with a double colon `::` (**can only be used once** per address to avoid ambiguity).

**Example:**

* Full: `fd00:00db:8000:0000:0000:00ff:fe00:1400`
* Shortened: `fd00:db:8000::ff:fe00:1400`

### **Prefix Notation (CIDR)**

Subnets are written as `<address>/<prefix-length>`, where the number after `/` indicates how many leading bits belong to the network prefix (e.g., `fe80::/64` means the first 64 bits are fixed to `fe80:0000:0000:0000`).

## **Interface Identifiers (IID)**

The IID is the lower 64 bits of an address. Thread does not use one rule for all addresses; the source depends on the address type:

* **Link-local and OMR (SLAAC):** derived from the 64-bit IEEE 802.15.4 **extended address** (link-local) or chosen randomly (SLAAC).
* **ML-EID:** random, chosen by the device itself.
* **RLOC and ALOC:** not random; the IID is the fixed pattern `0000:00ff:fe00:XXXX`, where `XXXX` is the RLOC16 or the anycast ID.

### **From the extended address to the link-local IID**

The extended address is a random 64-bit value, but the IPv6 stack expects the layout of a modified EUI-64 identifier ([RFC 4291](https://datatracker.ietf.org/doc/html/rfc4291), section 2.5.1). To get it, the **universal/local (U/L) bit**, the second-lowest bit of the first byte, is inverted:

$$
\text{IID} = \text{extended address} \oplus \text{0x0200000000000000}
$$

**Example:** extended address `a1b2:c3d4:e5f6:0718` has first byte `a1` = `1010 0001`. Inverting its U/L bit gives `a3`, so the IID is `a3b2:c3d4:e5f6:0718` and the link-local address is `fe80::a3b2:c3d4:e5f6:718`.

The extended address itself is described in [01](01-radio-802154-6lowpan.md#addressing).

## **Thread Unicast Address Types**

| Address Type | Prefix / Format | Scope | Purpose |
| --- | --- | --- | --- |
| **Link-Local** | `fe80::/64` + IID (from extended address, see above) | Single hop (local link) | Reaching immediate neighbors (e.g., MLE discovery, attaching, parent/child communication). Never forwarded across routers. See [MLE](04-mle-and-routing.md#what-mle-does). |
| **ML-EID** (Mesh-Local Endpoint Identifier) | Mesh-Local Prefix (`/64`) + random IID | Thread mesh | Stable, application-level identifier for a Thread device inside the mesh. Remains unchanged even if the device moves to a new parent or changes its topology position. |
| **RLOC** (Routing Locator) | Mesh-Local Prefix (`/64`) + `0000:00ff:fe00:` + `RLOC16` | Thread mesh | Identifies a device's current location in the mesh topology (Router ID + Child ID). Used for forwarding/routing packets inside the mesh; changes if the device reattaches or changes role. See [RLOC16](04-mle-and-routing.md#rloc16-and-reaching-children). |
| **ALOC** (Anycast Locator) | Mesh-Local Prefix (`/64`) + `0000:00ff:fe00:fcXX` | Thread mesh | Reaches *any* device performing a specific role (e.g., Leader, Commissioner, DHCPv6 Agent, DNS/SRP Server) without needing to know its current RLOC or ML-EID. |
| **Global (OMR)** (Off-Mesh Routable) | Global or ULA prefix advertised by a Border Router | Off-mesh (external IP networks / Internet) | Enables communication between Thread devices and external hosts outside the Thread mesh (e.g., Wi-Fi, Ethernet, or the Internet) via a Thread Border Router. See [Border Router](07-application-layer.md#border-router). |

## **Mesh-Local Prefix**

The **Mesh-Local Prefix** is the `/64` prefix that all internal addresses of a Thread network share (ML-EID, RLOC, ALOC). It is a **Unique Local Address** (ULA, [RFC 4193](https://datatracker.ietf.org/doc/html/rfc4193)):

* the first 8 bits are `fd`;
* the next 40 bits are a **Global ID**, chosen at random when the network is formed;
* the last 16 bits of the `/64` are zero.

**Example:** `fd12:3456:789a::/64`.

The prefix is created once, when the network is formed, and stored in the **Operational Dataset** ([06](06-network-setup.md#the-operational-dataset)). Every device gets it from the dataset, so all devices of one network agree on it. It changes only if the network's dataset is changed.

Because it is a ULA, the prefix is not routable on the Internet. Internal addresses therefore never leave the mesh. A device that needs to reach the outside uses an OMR address from the Border Router instead ([07](07-application-layer.md#prefix)).

## **RLOC Layout**

An **RLOC** (Routing Locator) is a 128-bit IPv6 address that encodes a device's current position in the Thread mesh topology:

```text
|  Mesh-Local Prefix (64 bits)  |  0000:00ff:fe00 (48 bits)  |  RLOC16 (16 bits)  |

```

The final 16 bits—the **RLOC16**—are split into three fields:

* **Router ID (top 6 bits):** Identifies the router itself (values `0`–`62`, up to 63 routers in a Thread partition; `63` is reserved for ALOCs).
* **Reserved (middle 1 bit):** Always set to `0`.
* **Child ID (bottom 9 bits):** Identifies an End Device or Sleepy End Device attached to that router (values `1`–`511`). For a router itself, the Child ID is always `0`.

```text
Bit:    0  1  2  3  4  5 | 6 | 7  8  9 10 11 12 13 14 15
      +------------------+---+---------------------------+
      |   Router ID (6)  | 0 |      Child ID (9)         |
      +------------------+---+---------------------------+

```

The RLOC16 is also the **short address** used in 802.15.4 frames and in the 6LoWPAN Mesh Header ([01](01-radio-802154-6lowpan.md#the-6lowpan-mesh-header)).

## **Multicast Addresses**

Thread uses **IPv6 multicast addresses** to send a single packet to a group of devices (e.g., all neighbors, all routers, or all devices in the mesh) without knowing their individual unicast addresses.

To avoid flooding low-power radios unnecessarily, Thread relies on **link-local** and **realm-local** scopes for internal traffic:

| Address | Scope | Targets | Typical Use |
| --- | --- | --- | --- |
| `ff02::1` | Link-Local | All nodes (single hop) | Discovering immediate neighbors, MLE Advertisements ([04](04-mle-and-routing.md#what-mle-does)) |
| `ff02::2` | Link-Local | All routers (single hop) | Communicating with neighboring routers |
| `ff03::1` | Realm-Local | All nodes in the Thread mesh | Mesh-wide announcements (e.g., Network Data updates, see [Network Data](04-mle-and-routing.md#network-data)) |
| `ff03::2` | Realm-Local | All routers in the Thread mesh | Router-only mesh coordination |

## **How Nodes Get Their Addresses**

A Thread device automatically configures most of its IPv6 addresses without manual setup, acquiring them in stages as it attaches to the network and learns the network's prefixes:

1. **Link-Local Address (self-generated before attaching).** As soon as the radio interface starts, the node builds its link-local address (`fe80::/64`) from its extended address, as described in [Interface Identifiers](#from-the-extended-address-to-the-link-local-iid).

2. **ML-EID (self-generated after commissioning).** Once the node joins the network and receives the shared **Mesh-Local Prefix**, it generates a random 64-bit IID to form its topology-independent **Mesh-Local Endpoint Identifier (ML-EID)**.

3. **RLOC (assigned by Parent Router or Leader).** During the **MLE attach** handshake ([04](04-mle-and-routing.md#what-mle-does)), the node receives its 16-bit **RLOC16** and combines it with the Mesh-Local Prefix and `0000:00ff:fe00:`:

    * **As an End Device (Child):** Its **Parent Router** assigns it a unique Child ID (combined with the parent's Router ID).
    * **When promoted to a Router:** The **Leader** assigns it a new Router ID (with Child ID `0`).

4. **ALOC (assigned by role).** A node automatically configures an Anycast Locator (`...::ff:fe00:fcXX`) whenever it takes on a specific network role, such as the Leader using `0xfc00`, or a node acting as a DHCPv6 Agent. The full list of `fcXX` values is in the Thread specification.

5. **Global / OMR addresses (via Network Data from a Border Router).** If a **Thread Border Router** advertises an external prefix (Global or ULA) in the Thread **Network Data** ([04](04-mle-and-routing.md#network-data)), nodes configure an address using one of two standard IPv6 methods:

    * **SLAAC (Stateless Address Autoconfiguration, [RFC 4862](https://datatracker.ietf.org/doc/html/rfc4862)):** Most common in Thread. The node picks its own random 64-bit IID and combines it with the advertised prefix.
    * **DHCPv6 (Stateful, [RFC 8415](https://datatracker.ietf.org/doc/html/rfc8415)):** The node requests a leased address from a **DHCPv6 Server** (typically reached via a DHCPv6 Agent ALOC on the Border Router).

## **Sources**

- [Thread 1.3.0 Features White Paper](https://www.threadgroup.org/Portals/0/documents/support/Thread1.3.0WhitePaper_07192022_3990_1.pdf), Thread Group: overview of the Thread 1.3 release. The full [Thread 1.3 Specification](https://www.threadgroup.org/ThreadSpec) (request form) contains addressing (Mesh-Local Prefix, RLOC, ALOC, ML-EID) and multicast chapters.
- [Thread Primer](https://openthread.io/guides/thread-primer), OpenThread: addressing overview.
- [RFC 4291: IP Version 6 Addressing Architecture](https://datatracker.ietf.org/doc/html/rfc4291), IETF: address structure, IIDs and the modified EUI-64 format.
- [RFC 5952: A Recommendation for IPv6 Address Text Representation](https://datatracker.ietf.org/doc/html/rfc5952), IETF: writing and shortening rules.
- [RFC 4193: Unique Local IPv6 Unicast Addresses](https://datatracker.ietf.org/doc/html/rfc4193), IETF: the `fd00::/8` ULA format.
- [RFC 4862: IPv6 Stateless Address Autoconfiguration](https://datatracker.ietf.org/doc/html/rfc4862), IETF: SLAAC.
- [RFC 8415: Dynamic Host Configuration Protocol for IPv6 (DHCPv6)](https://datatracker.ietf.org/doc/html/rfc8415), IETF: stateful address assignment.
