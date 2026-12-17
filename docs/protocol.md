# **Application protocol: heartbeat and display**

CoAP messages between the application nodes, all on UDP port 5683 with Content-Format JSON.

```
ot-sed ──POST /hb──▶ router with the storage service ──PUT /display──▶ ot-ssed
                                                     ◀──POST /sub────
```

No firmware in this repository implements the router's storage service yet, so the `/sub` and `/display` contract is provisional. Each end can be tested against an `ot-node` board: see [testing.md](testing.md).

## **Heartbeat: `ot-sed` → router**

`POST coap://[<target>]:5683/hb`, confirmable (CON) or non-confirmable (NON):

```json
{"id":"a1b2","boot":3,"seq":5,"up":123}
```

CON is retransmitted with growing pauses until acknowledged (tens of seconds), so during an outage several requests can pile up. For loss measurements use NON: one `seq` is exactly one transmission.

## **Subscription: `ot-ssed` → router**

Confirmable `POST coap://[<router>]:5683/sub`:

```json
{"uri":"display"}
```

The router replies with any 2.xx code and remembers the request's source address (the SSED's ML-EID) and port (5683) as a subscriber. The SSED subscribes after every attach and renews every 300 s, so the router must treat a repeated subscription from the same address as an update, not a new subscriber. If the router does not answer, the SSED retries after 5, 10, 20... s (up to 300 s).

## **Update: router → `ot-ssed`**

`PUT` (or `POST`) `coap://[<ssed>]:5683/display`, CON or NON:

```json
{"id":"a1b2","boot":3,"seq":17,"up":340,"v":22}
```

The SSED replies `2.04 Changed` to CON and nothing to NON. The whole payload must be shorter than 128 bytes.

## **Fields**

Heartbeats and updates use the same fields. The heartbeat sends no `v` yet.

| Field | Type | Required in an update | Description |
|---|---|---|---|
| `id` | string, 1–8 chars | yes | The SED that sent the heartbeat: the last 4 hex digits of its EUI-64 |
| `boot` | integer | yes | The SED's restart counter, saved in flash |
| `seq` | integer | yes | The SED's heartbeat counter: grows on every attempt, starts from 1 after a restart |
| `up` | integer | no | The SED's uptime, s |
| `v` | number or string up to 15 chars | no | Sensor value |

Unknown fields are ignored; nested objects and arrays are not supported.

## **Tracking senders**

The receiver ([common/update.c](https://github.com/BohdanZasymovych/mesh-ipv6/blob/main/common/update.c)) tracks every `id`:

- `seq` jumps by more than 1 within the same `boot`: the skipped updates are counted as missed
- new `boot`: tracking for that sender is reset
- `seq` not newer than the last one: ignored as a duplicate
