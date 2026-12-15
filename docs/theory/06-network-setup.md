# Network setup: formation, security and joining


## The Operational Dataset

The **Operational Dataset** is the "passport" of a Thread network: a set of parameters that is the same on every device. A device without a dataset does not know which network to join.

| Field | What it is | Why |
|---|---|---|
| **Channel** | 11–26 | the 2.4 GHz channel the network uses ([01](01-radio-802154-6lowpan.md)) |
| **PAN ID** | 16-bit ID | the 802.15.4 MAC drops frames with another PAN ID |
| **Extended PAN ID (XPAN ID)** | 64-bit ID | unique network ID; 16-bit PAN IDs of nearby networks can collide |
| **Network Name** | up to 16 characters | human-readable name, like a Wi-Fi SSID |
| **Mesh-Local Prefix** | IPv6 `/64` prefix (`fd…`) | devices build their internal addresses (ML-EID, RLOC) from it ([02](02-ipv6-addressing.md)) |
| **Network Key** | 128-bit key | MAC and MLE keys are derived from it ([04](04-mle-and-routing.md#mle-security)) |
| **PSKc** | 128-bit key | derived from a passphrase; authenticates a Commissioner |

The **Active Timestamp** is the version of the dataset: when two datasets of the same network meet, the one with the newer timestamp wins.

## Forming a new network

1. A device generates a dataset with random PAN ID, XPAN ID, prefix and keys (`ot dataset init new`).
2. Optionally it runs an energy scan and picks the quietest channel.
3. It starts Thread (`ot thread start`) and tries to attach by sending a Parent Request.
4. Nobody answers, since the network does not exist yet, so it **becomes the Leader** of a new partition.

There is no special election at formation. It is the same rule as when a partition splits ([04](04-mle-and-routing.md#partitions)): a router-eligible device that finds no parent creates its own partition, and a single-router partition's router is its Leader. Later devices hear the Leader and attach to it as children, then become routers if needed.

**In this project** the dataset is the file `thread.dataset` in the repo root, created by `scripts/dataset.sh new`. `scripts/build.sh` builds it into every board image; on first boot a board stores it and starts Thread by itself. So boards can be flashed in any order: the first one to boot becomes the Leader and the others attach to it (see [README](https://github.com/BohdanZasymovych/mesh-ipv6/blob/main/README.md#setting-up-the-network)).

## Security

### 802.15.4 frames (key $K_{\text{MAC}}$)

Almost every data frame is protected at the MAC layer with **AES-128-CCM**, which gives:

- **encryption** of the payload, so outsiders cannot read it;
- a 4-byte **MIC** (Message Integrity Code) over header and payload, so a frame cannot be forged or changed.

Each frame gets an **Auxiliary Security Header** of 6 bytes, holding the **Frame Counter** (replay protection) and the **Key Index** (which key encrypted it, the low bits of the KeySequence). Security therefore costs $6 + 4 = 10$ bytes of the 127-byte frame.

MLE messages are not MAC-protected; they are encrypted at the MLE layer with $K_{\text{MLE}}$ ([04](04-mle-and-routing.md#mle-security)).

### Hop-by-hop, not end-to-end

$K_{\text{MAC}}$ is **one key for the whole network**, and it protects only one hop: every router on the path decrypts the frame and encrypts it again for the next hop. Consequences:

- **Anyone with the Network Key reads all traffic of the network.** This is why our sniffer needs the Network Key for Wireshark to decrypt the frames.
- **Thread gives no end-to-end security.** Protecting data even from the network's own routers is the application's job, for example DTLS/CoAPS or a Matter CASE session.

### What is not encrypted

- **ACK frames**, which are short and carry only the sequence number.
- **Discovery** and **Joiner** traffic, from devices that have no key yet. The Joiner is protected by its own DTLS session instead (see [MeshCoP](#2-meshcop)).

### Key rotation and PSKc

The **KeySequence** is incremented periodically (by default every $672$ h, i.e. 28 days) and a new key pair is derived from it. A device receiving a frame with a newer Key Index switches to the new keys. The Network Key itself does not change.

The **PSKc** does not encrypt any traffic. It only lets a **Commissioner** prove it may manage the network.

## Joining

All three ways come down to one thing: **deliver the dataset to the device**. With the dataset, the device joins with a normal MLE attach ([04](04-mle-and-routing.md#what-mle-does)).

### 1. Out-of-band dataset

The dataset is given to the device outside the Thread radio:

- **built into the firmware**, as in this project (`thread.dataset`);
- **manually**, with `ot dataset set active <hex>` in the shell.

Simple, but the dataset contains the **Network Key**: whoever has the hex has full access to the network, so it is shared only over a private channel.

### 2. MeshCoP

The **Mesh Commissioning Protocol** is the standard Thread way for a device without a key to join **over the radio**, securely.

| Role | Who | What it does |
|---|---|---|
| **Joiner** | the new device | knows only its **PSKd**, a joining passphrase printed on the device or in a QR code |
| **Joiner Router** | a router next to the Joiner | relays the Joiner's traffic into the network, since the Joiner has no key |
| **Border Agent** | on the Border Router | lets the Commissioner into the network from outside |
| **Commissioner** | phone app or Border Router | decides who may join; proves its right with the **PSKc** |

1. The Commissioner connects to the Border Agent (DTLS with the PSKc) and announces "expecting Joiner X".
2. The Joiner scans the channels (**MLE Discovery Request**) and finds the network expecting it.
3. Through the Joiner Router, Joiner and Commissioner set up a **DTLS session based on the PSKd**, proving both know the passphrase.
4. The Commissioner sends the Joiner the **dataset with the Network Key** inside that DTLS session.
5. The Joiner does a normal MLE attach.

The point: **the Network Key is never sent in the clear**; the user only types a per-device passphrase.

### 3. Matter commissioning

Matter skips MeshCoP and delivers the dataset **over BLE**:

1. The Commissioner (our ESP controller) connects to the device over **BLE**.
2. **PASE**: both sides prove they know the setup code from the QR code or label (the analogue of the PSKd).
3. **Attestation**: the device shows its manufacturer certificate, proving it is genuine.
4. The Commissioner issues the device an **operational certificate** for its Matter fabric.
5. The Commissioner sends the **Thread dataset**; the device joins Thread with an MLE attach.
6. From then on all communication goes **over IPv6 on Thread**, protected end-to-end by a **CASE** session.

This is how our ESP controller adds the IKEA GRILLPLATS socket: `matter esp device pair ... --thread <dataset> --transport ble` (see [esp-controller/README.md](https://github.com/BohdanZasymovych/mesh-ipv6/blob/main/esp-controller/README.md)).

### Comparison

| | Out-of-band | MeshCoP | Matter |
|---|---|---|---|
| How the dataset is delivered | firmware / shell | Thread radio, DTLS | BLE, PASE |
| What the user handles | the whole Network Key | the device's PSKd | the device's setup code |
| In this project | nRF52840 boards, ESP | not used | IKEA GRILLPLATS |


## Sources

- Thread Group, *Thread 1.3 Specification*: security and commissioning (MeshCoP) chapters.
- OpenThread, [Thread Primer](https://openthread.io/guides/thread-primer): Network Discovery and Formation, Thread Commissioning.
- OpenThread, [Operational Datasets](https://openthread.io/guides/thread-primer/network-discovery#operational_dataset).
- Connectivity Standards Alliance, *Matter Core Specification*, chapter 5 (Commissioning).
