# Test 1: measurements

Y = board 1 (`ot-node monitor`, on the laptop), X = board 2 (`ot-node`, on a power bank, ML-EID `fd6d:1436:1a71:e26f:f144:4839:6eec:d1de`, RLOC16 `0xa000` as a router). TX power 0 dBm on both (default).

At each point, on Y:

```
ot ping fd6d:1436:1a71:e26f:f144:4839:6eec:d1de 16 20 0.5
ot neighbor table
```

## Points

| # | Date | Point (place, what is between the boards) | Approx. distance | Loss | RTT min/avg/max, ms | Avg RSSI, dBm | X role |
|---|---|---|---|---|---|---|---|
| 1 | 2026-12-12 | TODO: place | a few metres | 0 % (20/20) | 12 / 14.65 / 30 | −77 (child), −76 (router) | router |

## Notes

- Point 1: right after moving to the power bank, X restarted and was a child of Y (`0x3c01`) for about 2 minutes, then became a router again (`0xa000`). The ping ran while X was a child; the RSSI barely changed after it became a router. Wait until `ot neighbor table` shows `Role R` before measuring.

## Raw output

### Point 1

```
uart:~$ ot ping fd6d:1436:1a71:e26f:f144:4839:6eec:d1de 16 20 0.5
24 bytes from fd6d:1436:1a71:e26f:f144:4839:6eec:d1de: icmp_seq=1 hlim=64 time=30ms
...
24 bytes from fd6d:1436:1a71:e26f:f144:4839:6eec:d1de: icmp_seq=20 hlim=64 time=16ms
20 packets transmitted, 20 packets received. Packet loss = 0.0%. Round-trip min/avg/max = 12/14.650/30 ms.

uart:~$ ot neighbor table      # X still a child
| Role | RLOC16 | Age | Avg RSSI | Last RSSI |R|D|N| Extended MAC     | Version |
|   C  | 0x3c01 |  37 |      -77 |       -77 |1|1|1| 6624519981ef099e |       5 |

uart:~$ ot neighbor table      # X a router again
| Role | RLOC16 | Age | Avg RSSI | Last RSSI |R|D|N| Extended MAC     | Version |
|   R  | 0xa000 |  12 |      -76 |       -76 |1|1|1| 6624519981ef099e |       5 |
```
