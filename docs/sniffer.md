# **Sniffing the radio traffic**

`wpan0` on the Border Router only shows packets that reach the laptop's IP layer. To see all the 802.15.4 frames of the mesh (MLE, CoAP between nodes, 6LoWPAN), use a **second board flashed with `ot-rcp`** as a sniffer (the Border Router's own RCP is busy while OTBR runs):

```bash
scripts/build.sh ot-rcp --flash   # on the spare board (double-tap RST)
scripts/sniffer.sh                # opens Wireshark live and also saves logs/sniffer-<time>.pcap
scripts/sniffer.sh --write mesh.pcap   # or save to a file only
```

The script uses `SNIFFER_DEVICE` from `.env` as the sniffer board, or else finds it (the `Thread_Co-Processor` that is not `RCP_DEVICE`) and installs `pyspinel` into `build/sniffer-venv` on the first run. Put the board close to the nodes you watch. Options: `scripts/sniffer.sh --help`.

## **Wireshark setup (once)**

The frames are encrypted with the network key, so set:

1. Edit, Preferences, Protocols, IEEE 802.15.4, Decryption Keys: add the output of `scripts/sniffer.sh --key` with key index 1 and key hash "Thread hash". The key is the network key: do not share or commit it.
2. Optional: Protocols, 6LoWPAN, Context 0: the mesh-local prefix (`Mesh Local Prefix` in `docker exec otbr ot-ctl dataset active`), so addresses show in full and UDP checksums verify.

Wireshark remembers both. Do not use Reload (Ctrl+R) in the live window: it breaks the pipe and stops the sniffer. Reload from the saved file instead.

## **Reading the capture**

- Red rows with `ff03::2` as destination are not errors: Wireshark's rule "IPv6 hop limit low or unexpected" marks multicast packets with hop limit 63, which are copies forwarded by a router.
- `Decryption error` warnings come from the sleepy children's polls: Wireshark does not know their extended addresses, because they joined before the capture started.
- The monitor board's sweep is a multicast `/d/dq` (diagnostic query) to `ff03::2`, repeated by the routers (MPL). Each router answers with a unicast `/d/da` (diagnostic answer, 6LoWPAN fragments), which the monitor acknowledges. Set Analyze, Decode As, UDP port 61631 to CoAP to see them.
