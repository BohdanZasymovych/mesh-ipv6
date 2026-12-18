# **Application layer**


## **CoAP**

TODO.

## **Services**

TODO.

## **Border Router**

A **Border Router (BR)** connects a Thread network to another IP network (Wi-Fi or Ethernet). Without one, Thread devices can reach only each other. A network may have **several Border Routers** for redundancy.

```
Wi-Fi / Ethernet (laptop, phone, internet)
        │
   Border Router      one device, two interfaces
        │
Thread mesh (802.15.4)
```

### **Prefix**

The mesh-local `fd…` prefix ([06](06-network-setup.md#the-operational-dataset)) is internal and meaningless outside Thread. So the BR:

- picks an **OMR prefix** (Off-Mesh Routable), for example `fd12:…::/64`, or takes a global prefix from the home router;
- publishes it in the **Network Data** ([04](04-mle-and-routing.md#network-data)); every device sees it and forms one more address from it;
- sends **Router Advertisements** on Wi-Fi/Ethernet saying "the Thread prefix is reached through me", so hosts there know where to send packets.

### **Forwarding**

The BR is an ordinary IPv6 **router** between its two interfaces, not a bridge: each side has its own prefix. A packet from Wi-Fi to an OMR address is forwarded into Thread; a packet from Thread to an outside address goes out on Wi-Fi/Ethernet.

### **NAT64**

Thread devices are **IPv6-only**, while much of the internet is still IPv4. The BR publishes a NAT64 prefix (usually `64:ff9b::/96`) in the Network Data. To reach the IPv4 address `a.b.c.d`, a device sends to `64:ff9b::a.b.c.d`, and the BR translates the packet between IPv6 and IPv4. This project does not need NAT64, since all traffic stays inside the network.

### **SRP server**

Thread devices **register** their name, service and IPv6 address on the BR's SRP server ([SRP and DNS-SD](#srp-and-dns-sd)). The BR's **Advertising Proxy** republishes these records on Wi-Fi/Ethernet with ordinary **mDNS**, so a laptop finds a Thread device the same way it finds a Wi-Fi one.

### **Border Agent**

The Border Agent is the entry point for an outside **Commissioner** ([MeshCoP](06-network-setup.md#2-meshcop)). The BR advertises `_meshcop._udp` (with network name and XPAN ID) on Wi-Fi/Ethernet; a phone app connects to it over **DTLS with the PSKc**, and the Border Agent relays its messages into the Thread network.

### **RCP**

Two ways to split the work between the radio chip and a host:

| | **RCP** (Radio Co-Processor) | **SoC / NCP** |
|---|---|---|
| On the radio chip | only the radio and the lowest part of the MAC | the whole Thread stack |
| Thread stack | on the host (laptop, Raspberry Pi) | on the chip |
| Link to the host | **Spinel** over USB/UART | Spinel (NCP) or no host |

Border Routers usually use an RCP: the stack on a powerful host is easier to update and to integrate with Linux networking.

**In this project** an nRF52840 board with `ot-rcp` is only the radio; `otbr-agent` in Docker on the laptop runs the whole stack and creates the `wpan0` interface ([border-router.md](../border-router.md)).

## **SRP and DNS-SD**

### **The problem**

A controller knows **what** it wants (for example "plug, node 1") but not its **IPv6 address and port**, and the address can change (after a reset, or a new parent). It needs to find devices by name.

### **Why not mDNS**

On Wi-Fi this is usually done with **mDNS**: the query is multicast, and each device answers for itself. On Thread this is bad:

- multicast floods the whole mesh and loads the radio channel;
- a **sleepy device** does not hear the query while asleep, so it cannot answer.

### **The idea: a directory**

One device keeps a **directory**: the **SRP server** (on the Border Router, or in this project also on the ESP).

- **SRP** (Service Registration Protocol): a device **writes itself** into the directory.
- **DNS**: a controller **looks a device up** in the directory.
- **DNS-SD** (DNS Service Discovery): the **format** of the entries.

After registering, the device may sleep; the server answers for it.

### **What an entry holds (DNS-SD)**

| Record | Question | Example (our plug) |
|---|---|---|
| **PTR** | which instances of a service type exist? | `_matter._tcp` $\rightarrow$ `ABCD1234-0001._matter._tcp` |
| **SRV** | which host and port? | $\rightarrow$ `plug.local`, port `5540` |
| **TXT** | extra parameters | for example sleep intervals |
| **AAAA** | the host's IPv6 address | $\rightarrow$ `fd12:…:1` |

A **service** is a program on a device that waits for network requests (a web server, a printer, the Matter plug), reached by address, port and protocol. The **service type** (`_matter._tcp`) says what it does; the **instance** (`ABCD1234-0001`) is one concrete device of that type. In Matter the instance name is `<fabric>-<node ID>`, so a controller knows the name to look up.

### **Registering (SRP)**

1. The device finds the SRP server in the **Network Data**, where the server announced itself.
2. It sends one unicast **DNS Update** with all its records.
3. The update is **signed with the device's key**: the first device to register a name owns it, and nobody else can overwrite it with another address.
4. The server accepts the records for a **lease** (a few hours). The device must refresh them before the lease ends, also when its address changes.

### **Looking up (DNS)**

- **Inside Thread:** the controller sends an ordinary unicast DNS query to the server and gets the address and port.
- **From Wi-Fi:** the Border Router's **Advertising Proxy** republishes the records with mDNS (see [SRP server](#srp-server)).

### **In this project**

- On the ESP the server is started with `srp server enable`; `srp server host` lists the registered devices.
- **Server not running:** the plug has nowhere to register, the ESP cannot find it, and commissioning stops at `Lookup started`.
- **Stale record after a reset:** the plug rejoins with a new address, but the old record lives until its lease ends. The controller finds the old address and CASE times out ([border-router.md](../border-router.md#remove-reset-and-re-add-the-plug)).

## **Matter over Thread**

**Matter** is a **common application language** for smart home devices: sockets, lamps and sensors from different vendors understand the same commands. That is why our ESP can control an IKEA socket without IKEA knowing anything about it.

Matter defines only **what** is said; the network below delivers it. On Thread, Matter messages are ordinary IPv6 packets (UDP, port 5540).

### **Data model**

Every Matter device is described the same way:

- **Node**: the device. The plug is node 1.
- **Endpoint**: one function of the device. Endpoint 1 of the plug is the socket.
- **Cluster**: a standard set of features. **On/Off** is cluster 6.
- **Command**: an action: `Off` = 0, `On` = 1, `Toggle` = 2.
- **Attribute**: readable state: `OnOff` = 0.

So `invoke 1 1 6 1` means node 1, endpoint 1, cluster On/Off, command On.

### **Fabric**

A **fabric** is a family of devices with one owner. The owner (here the ESP) holds a root certificate and gives each of its devices an **operational certificate**. A device accepts commands only from holders of a certificate of the same fabric. A device can belong to several fabrics (for example Apple Home and Google Home at once).

### **From a new plug to "turn on"**

1. **Commissioning, once, over Bluetooth** ([06](06-network-setup.md#3-matter-commissioning)): PASE with the setup code from the QR code, device attestation, operational certificate, Thread dataset. The plug joins Thread.
2. **Discovery:** the plug registers with SRP; the controller looks up its address with DNS ([SRP and DNS-SD](#srp-and-dns-sd)).
3. **CASE:** controller and plug show each other their operational certificates and agree on session keys. From then on everything is encrypted **end-to-end**: Thread routers forward the packets but cannot read them.
4. **Command:** the controller sends `On/Off` over Thread; the plug switches and replies.

### **Two ways to control the plug in this project**

Through the **Border Router** (laptop), when the controller is outside Thread:

```
laptop (chip-tool) → wpan0 → RCP board → Thread → plug
```

Directly from the **ESP**, which is itself a Thread node (controller and SRP server), so no Border Router is needed:

```
ESP (controller + SRP server) → Thread → plug
```

A Border Router is needed only when the controller is **outside** Thread (a laptop or a phone on Wi-Fi).


## **Sources**

- [Border Router](https://openthread.io/guides/border-router), OpenThread: prefixes, NAT64, SRP, Border Agent, RCP.
- [RFC 6762: Multicast DNS](https://datatracker.ietf.org/doc/html/rfc6762), IETF
- [RFC 6763: DNS-Based Service Discovery](https://datatracker.ietf.org/doc/html/rfc6763), IETF
- [RFC 9665: Service Registration Protocol for DNS-Based Service Discovery](https://datatracker.ietf.org/doc/html/rfc9665), IETF
- [Matter Core Specification](https://csa-iot.org/developer-resource/specifications-download-request/), Connectivity Standards Alliance: data model, commissioning, CASE.
