# **Application protocol: heartbeat and display**

CoAP messages between the application nodes, all on UDP port 5683 with Content-Format JSON.

```
ot-sed ──POST /hb──▶ ot-router (storage service) ──PUT /display──▶ ot-ssed
                                                  ◀──POST /sub────
```

The router side is [ot-router](../ot-router/README.md). Each end can also be tested against a plain `ot-node` board: see [testing.md](testing.md).

## **Heartbeat: `ot-sed` → router**

`POST coap://[<target>]:5683/hb`, confirmable (CON) or non-confirmable (NON):

```json
{"id":"a1b2","boot":3,"seq":5,"up":123}
```

CON is retransmitted with growing pauses until acknowledged (tens of seconds), so during an outage several requests can pile up. For loss measurements use NON: one `seq` is exactly one transmission.

`ot-router` also accepts `PUT`. It replies to CON with `2.04 Changed`, also for a duplicate, `4.00 Bad Request` if the payload cannot be parsed, and `4.13` if it is 128 bytes or longer. Nothing to NON.

## **Subscription: `ot-ssed` → router**

Confirmable `POST coap://[<router>]:5683/sub`:

```json
{"uri":"display"}
```

The router replies with any 2.xx code and remembers the request's source address (the SSED's ML-EID) and port (5683) as a subscriber. The SSED subscribes after every attach and renews every 300 s, so the router must treat a repeated subscription from the same address as an update, not a new subscriber. If the router does not answer, the SSED retries after 5, 10, 20... s (up to 300 s).

`ot-router` replies `2.01 Created` for a new subscriber, `2.04 Changed` for a refresh from the same address and port, `5.03 Service Unavailable` when its table is full (4 subscribers) and `4.00` for a bad payload. An empty payload means `{"uri":"display"}`. It forgets a subscriber that has not renewed for 900 s. `DELETE /sub` removes the caller (`2.02 Deleted`).

## **Update: router → `ot-ssed`**

`PUT` (or `POST`) `coap://[<ssed>]:5683/display`, CON or NON:

```json
{"id":"a1b2","boot":3,"seq":17,"up":340,"v":22}
```

The SSED replies `2.04 Changed` to CON and nothing to NON. The whole payload must be shorter than 128 bytes.

`ot-router` sends one update to every subscriber after every new heartbeat, not after a duplicate. It is `PUT /<uri>` from the subscription, NON by default (`router push con` for CON). The payload is rebuilt from the stored fields: `id`, `boot`, `seq`, and `up` and `v` if the heartbeat had them; other fields are dropped. With CON, a subscriber is dropped after 3 timeouts in a row; it subscribes again by itself.

## **Reading the data: `GET /hb`**

`GET coap://[<router>]:5683/hb` returns the latest update and counters of every sender, `GET .../hb?id=a1b2` the history of one sender, newest first (`4.04` for an unknown id). The response stays under 512 bytes: entries that do not fit are left out and `"truncated":true` is set.

```json
{"senders":[{"id":"a1b2","boot":1,"seq":17,"up":340,"age_s":3,"rx":17,"missed":1,"dup":0,"reboots":0}],"truncated":false}
{"id":"a1b2","rx":17,"missed":1,"dup":0,"reboots":0,"history":[{"boot":1,"seq":17,"up":340,"age_s":3}],"truncated":false}
```

`rx` counts stored updates, `missed` the gaps in `seq` within one `boot`, `dup` the duplicates or reordered updates (not stored), `reboots` the changes of `boot`, `age_s` the seconds since the update arrived.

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
