# **MLE, partitions and routing**


## **What is MLE**

**MLE (Mesh Link Establishment)** is the control protocol of Thread. It carries no user data; it organises the mesh: who is whose neighbour, who is whose parent, and how routes are spread.

802.15.4 only delivers a frame one radio hop, and 6LoWPAN only compresses IPv6 into it. Neither answers how a device joins the network, how good each link is, which devices act as routers, or how routers exchange routes. MLE does all of this.

MLE messages are plain **UDP datagrams on port 19788** over IPv6/6LoWPAN. They are sent to link-local (`fe80::/64`) or link-local multicast (`ff02::1`, `ff02::2`) addresses, so MLE always talks only to direct neighbours, never across several hops.

### **MLE security**

MLE messages are sent **without MAC-layer security** and are encrypted at the MLE layer instead (same AES-CCM).

The reason is replay protection. MAC security drops a frame whose frame counter is not greater than the last one stored for that neighbour. A device that is just attaching, or has rebooted, is not a neighbour yet: nobody has its counter stored, and it knows nobody else's. So MLE uses:

- **challenge–response**: a request carries a random Challenge, and the reply must echo it back as Response. This proves the reply is fresh without knowing any counters.
- **counter exchange**: during attach both sides send their MAC and MLE frame counters. After that they are real neighbours, and ordinary data uses MAC security.

Both keys come from the one **Network Key**:

$$
\text{HMAC-SHA256}(\text{NetworkKey},\ \text{KeySequence} \,\|\, \text{"Thread"}) = \underbrace{K_{\text{MLE}}}_{\text{first 128 bits}} \,\|\, \underbrace{K_{\text{MAC}}}_{\text{last 128 bits}}
$$

Key rotation increments the KeySequence and derives a new pair. A device without the Network Key at all must first go through commissioning; its few Discovery messages are not encrypted.

### **What MLE does**

1. **Attaching.** A new end device (for example our SED sensor) finds a parent:

    ```
    Child                            Routers in range
      |-- Parent Request (multicast) -->|
      |<-- Parent Response (each) ------|   link quality in each reply
      |   (child picks the best parent) |
      |-- Child ID Request ------------>|   only to the chosen parent
      |<-- Child ID Response -----------|   parent assigns its RLOC16
    ```

    After this the child talks only to its parent.

2. **Measuring link quality** of every received message, in both directions (see below).
3. **Advertisements.** Routers periodically multicast MLE Advertisements: "I am alive", the leader and partition data, and their route table. The interval follows the **Trickle** algorithm: rare when the network is stable, frequent after a change.
4. **Router promotion.** A REED (router-eligible end device) can become a router when there are too few. It asks the Leader for a Router ID, then sets up two-way links with neighbouring routers using MLE **Link Request / Link Accept**.

## **Link quality, link cost and path cost**

The **link margin** is how far the averaged RSSI of the received frames is above the noise floor (see [Connection quality](01-radio-802154-6lowpan.md#connection-quality)). The margin is mapped to a **link quality** $LQ \in \{0,1,2,3\}$ and then to a **link cost**:

| Link margin | $LQ$ | Link cost |
|---|---|---|
| $> 20$ dB | 3 | 1 |
| $> 10$ dB | 2 | 2 |
| $> 2$ dB | 1 | 4 |
| $\le 2$ dB | 0 | $\infty$ (no link) |

A router measures only the incoming direction itself. It learns the outgoing direction from the neighbour's Advertisement, which says how well the neighbour hears it. The link counts as good as its worse direction:

$$
LQ = \min(LQ_{\text{in}},\ LQ_{\text{out}})
$$

The **path cost** is the sum of its link costs, and the cheapest path wins:

$$
C_{\text{path}} = \sum_{i} c_i
$$

Example: two good hops cost $1 + 1 = 2$, a single poor direct link costs $4$, so Thread prefers the detour through another router.

## **Routing between routers**

Thread uses **distance-vector** routing, as in RIP. Each router's Advertisement lists, for every router $X$ in the network, its cost $C_N(X)$ to reach $X$. A router picks, over all neighbours $N$:

$$
C(X) = \min_{N} \big( c(\text{self} \to N) + C_N(X) \big)
$$

The neighbour giving the minimum is the **next hop** to $X$ (Bellman-Ford).

- There are at most 32 active routers, so every router keeps a route to **every** other router and the table stays small.
- A cost of $16$ means infinity: the route is dead.

### **RLOC16 and reaching children**

Every device has a 16-bit short address, the **RLOC16** (routing locator):

```
 15        10   9   8                 0
+------------+---+--------------------+
| Router ID  | 0 |     Child ID       |
|  (6 bits)  |   |     (9 bits)       |
+------------+---+--------------------+
```

- A router has Child ID $= 0$, for example `0x0400` is router 1.
- Its children share the upper bits and have Child ID $\neq 0$, for example `0x0401` is the first child of router 1.

There are **no routes to end devices**. To deliver to `0x0401`, a router takes the Router ID (1) from the address, forwards along its route table to router 1, and router 1 hands the packet to its child. The parent is the post box of its children.

When a child changes parent, its RLOC16 changes too. That is why stable addressing uses other IPv6 addresses (the ML-EID, see [02](02-ipv6-addressing.md)).

## **Partitions**

A **partition** is a set of Thread devices that can reach each other and share one **Leader**. Normally the whole network is one partition.

The Leader is an ordinary router with extra duties: it assigns Router IDs and owns the Network Data. Each partition has a random 32-bit **Partition ID**; it is carried with the Leader's ID in every Advertisement, so every router knows which partition it belongs to.

### **Split**

If routers lose connectivity to the Leader (for example a router in the middle of a chain is switched off):

1. Their routes to the Leader die (cost $\infty$).
2. After about $120$ s they try to reattach to someone who still reaches the Leader.
3. If nobody does, one router **declares itself Leader** of a new partition with a new Partition ID, and the others join it.

Now two independent partitions exist with the same Network Key and PAN ID.

### **Losing the Leader**

There is no ping to the Leader and no vote. Each router only watches whether it still has a **route to the Leader**:

1. The Leader's direct neighbours stop hearing its Advertisements. After the neighbour timeout (on the order of $100$ s) they mark the link dead, and the cost to the Leader becomes $\infty$.
2. Farther routers never heard the Leader directly; they learn the infinite cost from their neighbours' Advertisements (distance-vector).
3. Each router keeps a **leader age**: the time since it last got confirmation that the Leader is reachable. With no route, it is no longer reset, and once

    $$
    \text{leader age} \ge \text{NETWORK\_ID\_TIMEOUT} = 120\ \text{s}
    $$

    the router considers the Leader lost and follows the split procedure above: try to reattach, and if nobody reaches the Leader, become Leader itself.

Routers time out at different moments (each last heard the Leader at a different time, plus random jitter), so usually the first new Leader's Advertisements arrive before the others give up, and they attach to it. If two routers do become Leaders, the resulting partitions merge as described below.

The new Leader rebuilds state: rejoining routers ask for their previous Router ID and get it if free, so RLOC16s mostly stay the same; servers (Border Router, our Thread service) see the new Leader and register their Network Data again.

So a new Leader appears only minutes after the old one disappears:

$$
t \approx t_{\text{neighbour timeout}} + 120\ \text{s} + t_{\text{attach}}
$$

The exact values depend on the OpenThread version and are worth measuring ([testing](../testing.md)). End devices (our SED and SSED) do not watch the Leader, only their parent, so losing the Leader does not affect them while their parent is alive.

### **Merge**

When connectivity returns, a router hears an Advertisement with a **different Partition ID**. The partitions are compared in order:

1. higher **weighting** (usually 64 in both);
2. a partition with more than one router beats a single-router one;
3. higher **Partition ID**.

Devices of the weaker partition **reattach** to the stronger one (first as children, then become routers again if needed). One Leader remains, so the network heals itself.

## **Network Data**

**Network Data** is the shared notice board of a partition, owned by the Leader and copied to every device. It holds **on-mesh prefixes** (for example a global prefix from the Border Router, used to form addresses), **external routes** ("to reach the internet, go via router X"), **6LoWPAN contexts** (prefixes compressed to a short context ID), and **services** (this is how our router announces the Thread service that stores sensor data, and how the SSED display finds it). A device offering something registers it with the Leader, which merges it and increments the **Data Version**; routers see the new version in Advertisements and fetch the data through MLE. Sleepy devices receive only the **stable** subset, which has its own version, so they wake up less.


## **Sources**

- [Thread 1.3.0 Features White Paper](https://www.threadgroup.org/Portals/0/documents/support/Thread1.3.0WhitePaper_07192022_3990_1.pdf), Thread Group: overview of the Thread 1.3 release. The full [Thread 1.3 Specification](https://www.threadgroup.org/ThreadSpec) (request form) contains chapter 4 (MLE) and chapter 5 (Network Layer).
- [Thread Primer](https://openthread.io/guides/thread-primer), OpenThread: Node Roles and Types, Router Selection, Network Discovery and Formation, Network Data.
- [RFC 6206: The Trickle Algorithm](https://datatracker.ietf.org/doc/html/rfc6206), IETF
