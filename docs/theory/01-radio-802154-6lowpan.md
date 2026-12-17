# **Radio (802.15.4) and 6LoWPAN**


## **What is IEEE 802.15.4**

IEEE 802.15.4 is a standard for low-rate wireless personal area networks (LR-WPAN): small, low-power, low-cost radios with short range. It defines only the two lowest layers, which are the physical layer (PHY) and the media access control layer (MAC). Everything above, such as routing, addressing beyond one hop, and applications, is left to protocols built on top of it, for example Thread, Zigbee and WirelessHART.

## **The radio (PHY)**

802.15.4 defines several frequency bands; Thread uses only the 2.4 GHz one (2400–2483.5 MHz). It has 16 channels (numbered 11 to 26) 5 MHz apart. A Thread network uses one channel at a time, chosen at network formation. It changes only through a network-wide channel change.

### **How data is carried by the 802.15.4 radio**

Data is transmitted using phase modulation of a 2.4 GHz carrier wave (the standard calls it O-QPSK with half-sine pulse shaping).

1. **Bytes $\rightarrow$ symbols.** Each byte is split into two 4-bit chunks called **symbols** (16 possible values, $0$–$15$).
2. **Symbols $\rightarrow$ chips (spreading).** Each symbol is replaced by a fixed 32-chip sequence defined by the standard (a chip is one bit of that sequence), e.g. $0 \rightarrow$ `11011001110000110101001000101110`.
3. **Chips $\rightarrow$ phase changes.** The chips control how the phase of the wave changes: for every chip the phase turns by $+90^\circ$ or $-90^\circ$.
4. **Reception (despreading).** The receiver detects the direction of each phase turn, rebuilds the 32-chip sequence, and compares it with all 16 known sequences. The best match gives the 4-bit symbol, and two symbols are joined back into a byte.

Because 4 bits are sent as 32 chips, the symbol is still decoded correctly even if several chips are received wrong. The cost is speed: $2\,\text{Mchip/s}$ carries only $250\,\text{kbit/s}$ of data.

### **Connection quality**

To measure connection quality, Thread uses **RSSI** (Received Signal Strength Indicator), expressed in dBm, a logarithmic scale of power relative to 1 milliwatt. The radio measures it for every received frame. To keep a single RSSI value per neighbour, Thread combines the measurements of successive frames with an exponential moving average.

The averaged RSSI is then turned into the link margin using the following formula:

$$
\text{margin} = \text{RSSI} - \text{noise floor} \quad [\text{dB}]
$$

In OpenThread the noise floor is usually not measured: it is a constant set to the receiver sensitivity, $-100$ dBm by default in our Zephyr build. It can be estimated by measuring the signal power on the channel while nobody is transmitting.

The link margin determines the link quality, which is used for routing (see [Link quality, link cost and path cost](04-mle-and-routing.md#link-quality-link-cost-and-path-cost)).

## **The frame (MAC)**

### **Addressing**

Thread does not use the factory-assigned address (EUI-64) as the MAC address, to avoid device tracking. Instead, each device generates a random 64-bit **extended address**. It is kept across reboots and replaced after a factory reset.

After attaching, a device also gets a 16-bit **short address**, the [RLOC16](04-mle-and-routing.md#rloc16-and-reaching-children), which most frames use because it takes less space. The extended address is used when there is no short address yet, for example during attaching.

Each network also has a 16-bit **PAN ID** (Personal Area Network Identifier), shared by all its devices. A device ignores frames with another PAN ID, so several networks can use the same channel without processing each other's traffic. They still share airtime. The broadcast value `0xFFFF` is accepted by everyone.

### **Frame structure and payload budget**

![IEEE 802.15.4 frame structure](../images/IEEE_802154_data_frame_structure.png)

#### **1. PHY Layer: The PPDU**

The full packet transmitted over the air is called the **PHY protocol data unit (PPDU)**. It consists of a fixed 6-byte physical overhead followed by the payload:

- **Preamble (4 bytes, `0x00 0x00 0x00 0x00`):** A sequence of known bits that allows the receiver's radio to synchronize its clock with the incoming signal.
- **Start-of-packet delimiter (1 byte, `0xA7`):** Marks the exact end of the preamble and the start of the frame data.
- **PHY header (1 byte):** Specifies the length of the upcoming payload.
- **PHY service data unit / PSDU (≤ 127 bytes):** The PHY payload that carries the complete MAC frame from the layer above.

#### **2. MAC Sublayer: The L2 Frame**

Inside that ≤ 127-byte PSDU sits the Layer 2 MAC frame, divided into three main sections: the **MHR** (MAC Header), the **MAC Payload**, and the **MFR** (MAC Footer).

**MAC Header:**
- **Frame Control (2 bytes):** Defines the frame type, addressing modes, and flags (such as whether security or an ACK is requested).
- **Sequence Number (1 byte):** A counter used to track frames, detect duplicates, and match acknowledgments.
- **Addressing Fields (4–20 bytes):** Contains the PAN ID(s) and the source/destination addresses (16-bit short or 64-bit extended). May be absent for ACK frames.
- **Auxiliary Security Header (0–14 bytes):** Optional metadata for encryption and replay protection.

**MAC Payload:**
- Contains the actual data passed down from higher layers.

**MAC Footer:**
- **FCS / Frame Check Sequence (2 bytes):** A 16-bit CRC checksum calculated over the frame to detect bit errors.

### **Link-layer security**

#### **802.15.4 frames (key $K_{\text{MAC}}$)**

Almost every data frame is protected at the MAC layer with **AES-128-CCM**, which gives:

- **encryption** of the payload, so outsiders cannot read it;
- a 4-byte **MIC** (Message Integrity Code) over header and payload, so a frame cannot be forged or changed.

Each frame gets an **Auxiliary Security Header** of 6 bytes, holding the **Frame Counter** (replay protection) and the **Key Index** (which key encrypted it, the low bits of the KeySequence). Security therefore costs $6 + 4 = 10$ bytes of the 127-byte frame.

MLE messages are not MAC-protected; they are encrypted at the MLE layer with $K_{\text{MLE}}$ ([04](04-mle-and-routing.md#mle-security)).

#### **Hop-by-hop, not end-to-end**

$K_{\text{MAC}}$ is **one key for the whole network**, and it protects only one hop: every router on the path decrypts the frame and encrypts it again for the next hop. Consequences:

- **Anyone with the Network Key reads all traffic of the network.** This is why our sniffer needs the Network Key for Wireshark to decrypt the frames.
- **Thread gives no end-to-end security.** Protecting data even from the network's own routers is the application's job, for example DTLS/CoAPS or a Matter CASE session.

#### **What is not encrypted**

- **ACK frames**, which are short and carry only the sequence number.
- **Discovery** and **Joiner** traffic, from devices that have no key yet. The Joiner is protected by its own DTLS session instead (see [MeshCoP](06-network-setup.md#2-meshcop)).

#### **Key rotation and PSKc**

The **KeySequence** is incremented periodically (by default every $672$ h, i.e. 28 days) and a new key pair is derived from it. A device receiving a frame with a newer Key Index switches to the new keys. The Network Key itself does not change.

The **PSKc** does not encrypt any traffic. It only lets a **Commissioner** prove it may manage the network.

### **Channel access**

All devices on a channel share one medium. To avoid collisions, Thread uses **unslotted CSMA-CA** (Carrier Sense Multiple Access with Collision Avoidance): wait a random time, check that the channel is free, then send.

1. **Random backoff.** Before transmitting, the device waits a random number of backoff periods of $320\,\mu\text{s}$ each:

    $$
    \text{wait} = \text{random}(0 \dots 2^{BE}-1) \times 320\,\mu\text{s}
    $$

    The backoff exponent $BE$ starts at $3$, so the first wait is $0$ to $7$ periods, or $0$ to $2.2$ ms.

2. **CCA (Clear Channel Assessment).** The radio listens for $128\,\mu\text{s}$ ($8$ symbols). If the measured energy is below a threshold, the channel counts as free.
3. **Free channel.** The device transmits the frame.
4. **Busy channel.** $BE$ goes up by $1$ (at most to $5$) and the device returns to step 1. The range of possible waits roughly doubles until $BE = 5$: $0$ to $31$ periods, about $10$ ms.
5. **Give up.** If the channel is still busy after $4$ retries ($5$ checks in total), the MAC reports a channel access failure to the upper layer.

The random wait makes it unlikely that two devices that want to transmit at the same time actually do so. Collisions can still happen, for example when two senders cannot hear each other but the node they want to send to can hear both. These are handled by acknowledgments and retransmissions.

### **Acknowledgments and retransmissions**

Wireless links are prone to noise and collisions, so Layer 2 uses **Acknowledgments (ACKs)** and **Retransmissions** to make each hop reliable:

- **Requesting an ACK:** When sending a unicast frame, the sender sets the **ACK Request (AR)** bit to `1` in the **Frame Control** header (broadcasts never request ACKs).
- **Sending the ACK:** If the receiver gets a valid frame (passes FCS), it immediately sends back an ACK frame carrying the exact same **Sequence Number** as the received frame. The immediate acknowledgment skips the CSMA/CA channel access sequence and replies right away before other nodes are allowed to transmit.
- **Retransmissions:** If the sender does not receive the matching ACK within a short timeout, it assumes the frame was lost, backs off briefly (CSMA/CA), and retransmits the exact same frame. After hitting the retry limit, the sender gives up and reports a transmission failure for that hop.

## **6LoWPAN**

Plain IPv6 headers would waste much of an IEEE 802.15.4 frame, which is strictly capped at 127 bytes (leaving only ~80–106 bytes for payload after MAC overhead, security, and FCS). To bridge this gap, Thread uses **6LoWPAN**, an adaptation layer between Layer 2 and Layer 3 that handles **header compression**, **fragmentation**, and **mesh-under/route-over addressing**.

### **Header compression**

Compression relies on two standards: IPHC (IP Header Compression) for the 40-byte IPv6 header and NHC (Next Header Compression) for the 8-byte UDP header.

#### **IP Header Compression (IPHC)**

IPHC replaces the 40-byte IPv6 header with a compact **2-byte dispatch header** that indicates which fields were omitted or shortened:

- **Fixed & derivable fields:** Predictable fields (Version, Traffic Class, Flow Label, and Payload Length) are dropped and reconstructed from defaults or the PHY frame length. Common **Hop Limit** values (`1`, `64`, `255`) are encoded in just 2 bits.
- **Addresses (biggest savings):**
  - **Interface IDs (last 64 bits):** Omitted and rebuilt directly from the sender/receiver MAC addresses already present in the Layer 2 header.
  - **Prefixes (first 64 bits):** Instead of carrying a full 8-byte prefix, shared prefixes (like Thread's Mesh-Local prefix) are referenced using a short **4-bit Context ID** pointing to the receiver's shared prefix table.

#### **Fragmentation and Reassembly**

If an IPv6 packet is still larger than the available 802.15.4 payload space after header compression, 6LoWPAN splits it into multiple smaller L2 frames:

- **First fragment (4 bytes):** Contains the total uncompressed packet size (`datagram_size`) and a 16-bit identifier (`datagram_tag`) to group all fragments of the same packet.
- **Subsequent fragments (5 bytes):** Include the same `datagram_size` and `datagram_tag`, plus a 1-byte `datagram_offset` (in 8-byte units) so the receiver can place each piece in the right position.
- **Reassembly:** The receiver buffers fragments matching the same sender, tag, and size until all bytes arrive, then passes the full IPv6 packet up to Layer 3. If any fragment is lost or times out, the entire packet is dropped.

Fragmentation is costly because every fragment repeats full PHY, MAC, and security overhead—increasing latency, congestion, battery drain, and RAM usage—while losing even a single fragment causes the entire IPv6 packet to be dropped and retransmitted from scratch.

## **Routing: L2 (Mesh-Under) vs. L3 (Route-Over)**

- **L2 (Mesh-Under) — Inside the Thread mesh:** Intermediate routers forward packets using the 6LoWPAN **Mesh Header** and 16-bit **RLOC16** addresses without decompressing IPv6 or decrementing the Hop Limit. Fragments are only reassembled at the final destination.
- **L3 (Route-Over) — Crossing out of/into the mesh:** Handled at the **Border Router**, which reassembles fragments, decompresses the IPv6 header, decrements the Hop Limit, and forwards the packet using standard IPv6 routing (e.g., to Wi-Fi/Ethernet).

### **The 6LoWPAN Mesh Header**

Because a standard 802.15.4 MAC header only stores the current hop's source and destination addresses, multi-hop forwarding inside the mesh requires a small extra header inserted inside the MAC payload (typically 5 bytes in Thread):

- **Dispatch & Control (1 byte):** Identifies it as a Mesh Header, specifies address lengths (16-bit short vs. 64-bit extended), and carries a 4-bit **Hops Left** counter (decremented at each hop to prevent loops).
- **Originator Address (2 bytes):** The **RLOC16** of the device that originally created the packet.
- **Final Destination Address (2 bytes):** The **RLOC16** of the final target device inside the mesh.

As a packet hops across routers, the 802.15.4 MAC addresses change on every link while the Mesh Header stays constant (aside from decrementing *Hops Left*).

## **Sources**

- [IEEE 802.15.4](https://en.wikipedia.org/wiki/IEEE_802.15.4), Wikipedia
- [IEEE 802.15.4 data frame structure](https://www.researchgate.net/figure/EEE-802154-data-frame-structure_fig1_315993987), ResearchGate
- [RFC 4944: Transmission of IPv6 Packets over IEEE 802.15.4 Networks](https://datatracker.ietf.org/doc/html/rfc4944)
- [RFC 6282: Compression Format for IPv6 Datagrams over IEEE 802.15.4-Based Networks](https://datatracker.ietf.org/doc/html/rfc6282)