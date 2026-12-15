# Radio (802.15.4) and 6LoWPAN


## What is IEEE 802.15.4

IEEE 802.15.4 is a standard for low-rate wireless personal area networks (LR-WPAN): small, low-power, low-cost radios with short range. It defines only the two lowest layers, which are the physical layer (PHY) and the media access control layer (MAC). Everything above, such as routing, addressing beyond one hop, and applications, is left to protocols built on top of it, for example Thread, Zigbee and WirelessHART.

## The radio (PHY)

802.15.4 defines several frequency bands; Thread uses only the 2.4 GHz one (2400–2483.5 MHz). It has 16 channels (numbered 11 to 26) 5 MHz apart. A Thread network uses one channel at a time, chosen at network formation. It changes only through a network-wide channel change.

### How data is carried by the 802.15.4 radio

Data is transmitted using phase modulation of a 2.4 GHz carrier wave (the standard calls it O-QPSK with half-sine pulse shaping).

1. **Bytes $\rightarrow$ symbols.** Each byte is split into two 4-bit chunks called **symbols** (16 possible values, $0$–$15$).
2. **Symbols $\rightarrow$ chips (spreading).** Each symbol is replaced by a fixed 32-chip sequence defined by the standard (a chip is one bit of that sequence), e.g. $0 \rightarrow$ `11011001110000110101001000101110`.
3. **Chips $\rightarrow$ phase changes.** The chips control how the phase of the wave changes: for every chip the phase turns by $+90^\circ$ or $-90^\circ$.
4. **Reception (despreading).** The receiver detects the direction of each phase turn, rebuilds the 32-chip sequence, and compares it with all 16 known sequences. The best match gives the 4-bit symbol, and two symbols are joined back into a byte.

Because 4 bits are sent as 32 chips, the symbol is still decoded correctly even if several chips are received wrong. The cost is speed: $2\,\text{Mchip/s}$ carries only $250\,\text{kbit/s}$ of data.

### Connection quality

To measure connection quality, Thread uses **RSSI** (Received Signal Strength Indicator), expressed in dBm, a logarithmic scale of power relative to 1 milliwatt. The radio measures it for every received frame. To keep a single RSSI value per neighbour, Thread combines the measurements of successive frames with an exponential moving average.

The averaged RSSI is then turned into the link margin using the following formula:

$$
\text{margin} = \text{RSSI} - \text{noise floor} \quad [\text{dB}]
$$

In OpenThread the noise floor is usually not measured: it is a constant set to the receiver sensitivity, $-100$ dBm by default in our Zephyr build. It can be estimated by measuring the signal power on the channel while nobody is transmitting.

The link margin determines the link quality, which is used for routing (see [Link quality, link cost and path cost](04-mle-and-routing.md#link-quality-link-cost-and-path-cost)).

## The frame (MAC)

### Addressing

Thread does not use the factory-assigned address (EUI-64) as the MAC address, to avoid device tracking. Instead, each device generates a random 64-bit **extended address**. It is kept across reboots and replaced after a factory reset.

After attaching, a device also gets a 16-bit **short address**, the [RLOC16](04-mle-and-routing.md#rloc16-and-reaching-children), which most frames use because it takes less space. The extended address is used when there is no short address yet, for example during attaching.

Each network also has a 16-bit **PAN ID** (Personal Area Network Identifier), shared by all its devices. A device ignores frames with another PAN ID, so several networks can use the same channel without processing each other's traffic. They still share airtime. The broadcast value `0xFFFF` is accepted by everyone.

### Frame structure and payload budget

### Link-layer security

### Channel access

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

The random wait makes it unlikely that two devices that want to transmit at the same time actually do so. Collisions can still happen, for example when two senders cannot hear each other but the node they want to send to can hear both. These are handled by acknowledgements and retransmissions.

### Acknowledgements and retransmissions


## The problem: IPv6 on 802.15.4


## 6LoWPAN

### Header compression

### Fragmentation and reassembly

### Cost of fragmentation

## Route-over and mesh-under


## Sources

https://en.wikipedia.org/wiki/IEEE_802.15.4