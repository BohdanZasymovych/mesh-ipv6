# **Thread device roles**

In a Thread mesh not every device does the same job. Some forward other devices' packets, some only send their own data, and some sleep most of the time. This page names the roles; later pages explain how they work ([04](04-mle-and-routing.md) for routing, [05](05-sleepy-devices.md) for sleeping).

## **Two device types**

The first split is by hardware capability:

- **FTD (Full Thread Device)**: its radio is always on and it can act as a router.
- **MTD (Minimal Thread Device)**: never routes and only talks to one **parent**. It needs less memory, and it can sleep.

## **Roles**

| Role | Type | Radio | Forwards packets for others? | Notes |
|---|---|---|---|---|
| **Router** | FTD | always on | yes | Forms the mesh backbone; keeps a route to every other router ([04](04-mle-and-routing.md#routing-between-routers)) |
| **Leader** | FTD | always on | yes | An ordinary router with extra duties: assigns Router IDs and owns the Network Data. One per partition |
| **REED** (Router-Eligible End Device) | FTD | always on | no | A child that *could* become a router and is waiting for the network to need one |
| **FED** (Full End Device) | FTD | always on | no | Like a REED, but never becomes a router |
| **MED** (Minimal End Device) | MTD | always on | no | A child with a simple radio; does not sleep |
| **SED** (Sleepy End Device) | MTD | off most of the time | no | Sleeps and **polls** its parent for messages |
| **SSED** (Synchronized Sleepy End Device) | MTD | off most of the time | no | Sleeps and wakes on a **schedule** agreed with its parent (CSL) |

Everything that is not a router is an **end device**. A **Border Router** is not a separate role: it is a router (or a REED) that also has a second network interface ([07](07-application-layer.md#border-router)).

## **Parent and child**

Every end device is attached to exactly one **parent**, a router, and is its **child**. All the child's traffic goes through the parent:

- the parent forwards the child's packets into the mesh;
- the parent receives packets for the child and hands them over (for a sleeping child it must keep them until the child is awake, see [05](05-sleepy-devices.md));
- the parent gives the child its short address, the [RLOC16](02-ipv6-addressing.md#rloc-layout).

A router can serve only a limited number of children, so a child may be refused and must pick another parent. A child that loses its parent runs the attach procedure again ([04](04-mle-and-routing.md#what-mle-does)).

Routers are neighbours of each other, not parent and child. A REED is a child until it is promoted.

## **Role changes**

Roles are not configured by hand; the network adapts:

- **Too few routers.** A REED becomes a router when the network needs more coverage. It asks the Leader for a Router ID ([04](04-mle-and-routing.md#what-mle-does)).
- **Too many routers.** A router can step back to REED when there are plenty of routers and it is not needed for connectivity.
- **Leader lost.** One of the routers becomes the new Leader ([04](04-mle-and-routing.md#losing-the-leader)).

At most **32 routers** are active in one partition, because every router keeps a route to every other one. Extra router-capable devices stay REEDs until a router disappears.

A device built as an MTD can never become a router. Whether a device is an FTD or an MTD, and whether it sleeps, is decided in firmware; the router or end-device role of an FTD is decided by the network.

## **Roles in this project**

| Device | Role |
|---|---|
| Sensor node (`ot-sed`) | SED |
| Display node (`ot-ssed`) | SSED |
| Node with the Thread service, sniffer node | router |
| Laptop Border Router | router with a Border Router function |


## **Sources**

- [Thread Primer](https://openthread.io/guides/thread-primer), OpenThread: Node Roles and Types, Router Selection.
- [Thread 1.3.0 Features White Paper](https://www.threadgroup.org/Portals/0/documents/support/Thread1.3.0WhitePaper_07192022_3990_1.pdf), Thread Group: overview of device types and roles. The full [Thread 1.3 Specification](https://www.threadgroup.org/ThreadSpec) (request form) covers the network layer in chapter 5.
