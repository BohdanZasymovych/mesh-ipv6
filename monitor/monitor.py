#!/usr/bin/env python3
"""Thread mesh topology monitor.

Reads the JSON lines the monitor board sends on its data port (see ot-node/src/monitor.c),
builds the topology and serves it as a web page.

    monitor.py                        find the board's data port automatically
    monitor.py --port /dev/ttyACM1    use this port
    monitor.py --record mesh.jsonl    also save every received line
    monitor.py --replay mesh.jsonl    no board: play back a recording

Then open http://localhost:8000
"""

import argparse
import glob
import ipaddress
import json
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

HERE = Path(__file__).resolve().parent

# The board's data port: second CDC ACM interface of the "Thread Monitor" USB device
PORT_GLOB = "/dev/serial/by-id/*Thread_Monitor*-if02"

# RLOC16 layout: bits 15..10 = router ID, bits 8..0 = child ID (0 for the router itself)
ROUTER_ID_SHIFT = 10
CHILD_ID_MASK = 0x01FF

MAX_EVENTS = 50

# Answers to a sweep arrive within milliseconds to a second. Only after this many seconds does
# a node that did not answer count as having missed the sweep (avoids flicker right after each request).
SWEEP_GRACE_S = 5

# The sweep is one unacknowledged multicast, so a single lost packet looks like a missed answer.
# A node counts as not answering only after this many completed sweeps in a row without an answer.
STALE_AFTER_SWEEPS = 2


# Interface identifier 0000:00ff:fe00:xxxx marks a Thread locator address (RLOC, or ALOC if xxxx >= 0xfc00)
LOCATOR_IID_PREFIX = 0x0000_00FF_FE00
ALOC16_FIRST = 0xFC00
ADDRESS_ORDER = ["ML-EID", "OMR / global", "RLOC", "RLOC (computed)", "ALOC", "link-local"]


def classify_ip6(addresses):
    """Label a node's addresses. Returns (list of {type, addr}, mesh-local /64 prefix as int or None).

    link-local      fe80::/10, only for direct neighbors
    RLOC            mesh-local prefix + 0:ff:fe00:<RLOC16>, changes with role/parent
    ALOC            the same form with 0xfc00..0xfcff: anycast, e.g. the leader's
    ML-EID          other address in the mesh-local /64: the node's stable mesh address
    OMR / global    anything else, e.g. from the Border Router's prefix: reachable from the laptop
    """
    parsed = []
    for text in addresses:
        try:
            parsed.append(ipaddress.IPv6Address(text))
        except ValueError:
            continue

    # The locator addresses tell which /64 is the mesh-local prefix
    mesh_local = next((int(ip) >> 64 for ip in parsed
                       if ((int(ip) & (2**64 - 1)) >> 16) == LOCATOR_IID_PREFIX), None)

    result = []
    for ip in parsed:
        iid, prefix = int(ip) & (2**64 - 1), int(ip) >> 64
        if ip.is_link_local:
            kind = "link-local"
        elif (iid >> 16) == LOCATOR_IID_PREFIX:
            kind = "ALOC" if (iid & 0xFFFF) >= ALOC16_FIRST else "RLOC"
        elif prefix == mesh_local:
            kind = "ML-EID"
        else:
            kind = "OMR / global"
        result.append({"type": kind, "addr": str(ip)})

    result.sort(key=lambda a: ADDRESS_ORDER.index(a["type"]))
    return result, mesh_local


def device_type(role, mode):
    """(short, long) name of the device type, from data only.

    Routers and the leader are known from the RLOC16 and the leader ID. For children the mode
    decides: r = receiver on when idle, d = full Thread device. Some types cannot be told apart
    from this data, so they are named together: REED/FED (router eligibility is not reported)
    and SED/SSED (the CSL schedule is not reported).
    """
    if role == "leader":
        return "Leader", "Leader"
    if role == "router":
        return "Router", "Router"
    if not mode:
        return "Child", "Child, mode unknown"
    rx_on, full = "r" in mode, "d" in mode
    if full and rx_on:
        return "REED/FED", "Router-eligible or Full End Device"
    if full:
        return "FTD child", "Full Thread Device child, rx off"
    if rx_on:
        return "MED", "Minimal End Device"
    return "SED/SSED", "Sleepy or Synchronized Sleepy End Device"


class Topology:
    """Latest state of the mesh, built from the board's lines. All access goes through the lock."""

    def __init__(self, expire_sweeps):
        self.lock = threading.Lock()
        self.expire_sweeps = expire_sweeps
        self.events = []
        self.status = {"source": "", "connected": False, "error": "", "last_line": None, "lines": 0, "bad_lines": 0}
        self._reset()

    def _reset(self):
        self.nodes = {}  # key (ext address, or "rloc:0x...." if the ext TLV was missing) -> latest "node" line
        self.monitor = {}  # latest "self" line: the monitor board's own state and RSSI to its neighbors
        self.hello = None
        self.seq = 0
        self.sweep_time = None  # when the current sweep was sent
        # RLOC16s of nodes that answered before and then expired. Others' tables keep listing them for a while
        # (OpenThread forgets a dead router after about a minute); they are not drawn again until they answer.
        self.gone = set()

    def _event(self, text):
        self.events.append({"time": time.time(), "text": text})
        del self.events[:-MAX_EVENTS]

    def set_source(self, source, connected, error=""):
        with self.lock:
            if connected != self.status["connected"]:
                self._event(f"{'connected to' if connected else 'disconnected from'} {source}")
            self.status.update(source=source, connected=connected, error=error)

    def bad_line(self):
        with self.lock:
            self.status["bad_lines"] += 1

    def handle(self, msg):
        with self.lock:
            self.status["last_line"] = time.time()
            self.status["lines"] += 1

            kind = msg.get("t")
            if kind == "hello":
                # Sent each time the port is opened: start from a clean view
                self._reset()
                self.hello = msg
            elif kind == "self":
                self._on_self(msg)
            elif kind == "sweep":
                self._on_sweep(msg)
            elif kind == "node":
                self._on_node(msg)

    def _on_self(self, msg):
        old = self.monitor.get("role")
        if old and old != msg.get("role"):
            self._event(f"monitor {old} -> {msg.get('role')}")
        self.monitor = msg

    def _on_sweep(self, msg):
        seq = msg.get("seq", 0)
        if seq < self.seq:
            # Sequence went back: the board restarted without us seeing its hello
            self.nodes = {}
        self.seq = seq
        self.sweep_time = time.time()

        # A node that missed several sweeps in a row is gone
        for key, node in list(self.nodes.items()):
            if self.seq - node["seq"] > self.expire_sweeps:
                del self.nodes[key]
                if node.get("rloc16"):
                    self.gone.add(node["rloc16"])
                self._event(f"{node.get('rloc16', key)} left (no answer for {self.expire_sweeps} sweeps)")

    def _on_node(self, msg):
        key = msg.get("ext") or f"rloc:{msg.get('rloc16', '?')}"
        old = self.nodes.get(key)
        role, rloc16 = msg.get("type", "?"), msg.get("rloc16", "?")

        if old is None:
            self._event(f"{rloc16} appeared ({role})")
        elif old.get("type") != role or old.get("rloc16") != rloc16:
            self._event(f"{old.get('rloc16')} is now {role} {rloc16}")
        elif old.get("stale"):
            self._event(f"{rloc16} answers again")

        self.gone.discard(rloc16)
        self.nodes[key] = {**msg, "seen": time.time()}

    def _completed_seq(self, now):
        """Newest sweep whose answers had time to arrive."""
        if self.sweep_time is not None and now - self.sweep_time < SWEEP_GRACE_S:
            return self.seq - 1
        return self.seq

    def _update_stale(self, now):
        """Mark nodes that missed STALE_AFTER_SWEEPS completed sweeps in a row; they stay (greyed) until --expire removes them."""
        completed = self._completed_seq(now)
        for n in self.nodes.values():
            missed = max(0, completed - n["seq"])
            if missed < STALE_AFTER_SWEEPS:
                missed = 0  # probably one lost multicast: wait for the next sweep
            if missed and not n.get("stale"):
                self._event(f"{n.get('rloc16', '?')} stopped answering")
            n["missed"], n["stale"] = missed, missed > 0

    def snapshot(self):
        """Everything the page needs: nodes, links between them, status and events."""
        with self.lock:
            now = time.time()
            self._update_stale(now)
            nodes, by_rloc = {}, {}
            leader_id = self.monitor.get("leader")
            monitor_ext = self.monitor.get("ext")
            mesh_local = None  # learnt from any node's addresses, used for nodes that did not answer

            for key, n in self.nodes.items():
                addresses, prefix = classify_ip6(n.get("ip6", []))
                mesh_local = mesh_local or prefix
                rloc = int(n["rloc16"], 16) if "rloc16" in n else None
                role = n.get("type", "?")
                if role == "router" and rloc is not None and rloc >> ROUTER_ID_SHIFT == leader_id:
                    role = "leader"
                nodes[key] = {
                    "key": key, "ext": n.get("ext"), "rloc16": n.get("rloc16"), "role": role,
                    "seen": n["seen"], "monitor": n.get("ext") == monitor_ext, "reported": True,
                    "missed": n.get("missed", 0), "addresses": addresses,
                    # The node's own Mode TLV; for children a parent's child table may fill it in below
                    "mode": n.get("mode"), "mode_source": "the node itself" if n.get("mode") else None,
                }
                if rloc is not None:
                    by_rloc[rloc] = key

            links = {}

            def add_link(a, b, kind):
                pair = tuple(sorted((a, b)))
                return links.setdefault(pair, {
                    "a": pair[0], "b": pair[1], "kind": kind, "rssi": None,
                    # Per direction (sender, receiver): how well the receiver hears the sender, {reporter: lq}
                    "dirs": {(pair[0], pair[1]): {}, (pair[1], pair[0]): {}},
                })

            def report_lq(link, sender, receiver, reporter, lq):
                """Record how well `receiver` hears `sender`, as reported by `reporter`. 0 means unknown: skipped."""
                if lq:
                    link["dirs"][(sender, receiver)][reporter] = lq

            def placeholder(rloc, role, mode=None):
                """A node that was mentioned by others (a parent's child table, a router's route table)
                but did not answer the sweep itself. Nothing is assumed about why."""
                key = f"rloc:0x{rloc:04x}"
                if f"0x{rloc:04x}" in self.gone:
                    return None
                # Its own address list is unknown; the RLOC can be computed from the mesh-local prefix
                addresses = []
                if mesh_local is not None:
                    rloc_addr = ipaddress.IPv6Address((mesh_local << 64) | (LOCATOR_IID_PREFIX << 16) | rloc)
                    addresses.append({"type": "RLOC (computed)", "addr": str(rloc_addr)})
                nodes.setdefault(key, {
                    "key": key, "ext": None, "rloc16": f"0x{rloc:04x}", "role": role, "seen": None,
                    "monitor": False, "reported": False, "missed": 0, "addresses": addresses,
                    "mode": mode, "mode_source": "its parent's child table" if mode else None,
                })
                by_rloc[rloc] = key
                return key

            for key, n in self.nodes.items():
                if n.get("type") != "router" or "rloc16" not in n:
                    continue  # a child's route list is only its copy of the routers, not its own links
                rloc = int(n["rloc16"], 16)

                # Router-router links: LQ > 0 only for direct radio neighbors
                for r in n.get("routes", []):
                    if not (r["lq_in"] or r["lq_out"]):
                        continue
                    other_rloc = r["id"] << ROUTER_ID_SHIFT
                    other = by_rloc.get(other_rloc) or placeholder(other_rloc, "router")
                    if other is None:
                        continue
                    link = add_link(key, other, "router")
                    # lq_in: how well this router hears the other one; lq_out: how well the other one hears it
                    # (the other router measures that and reports it back in its advertisements)
                    report_lq(link, other, key, key, r["lq_in"])
                    report_lq(link, key, other, key, r["lq_out"])

                # Parent-child links
                for c in n.get("children", []):
                    child_rloc = int(c["rloc16"], 16) if "rloc16" in c else (rloc | c["id"])
                    child = by_rloc.get(child_rloc) or placeholder(child_rloc, "child", c.get("mode"))
                    if child is None:
                        continue
                    # Prefer what the child said about itself; otherwise use its parent's entry
                    if not nodes[child]["mode"] and c.get("mode"):
                        nodes[child]["mode"], nodes[child]["mode_source"] = c["mode"], "its parent's child table"
                    # The child table has a single value: how well the parent hears the child
                    report_lq(add_link(key, child, "child"), child, key, key, c.get("lq", 0))

            # RSSI is only known for the monitor's own links (from its "self" line)
            monitor_key = monitor_ext if monitor_ext in nodes else None
            for nb in self.monitor.get("neighbors", []):
                other = nb.get("ext") if nb.get("ext") in nodes else by_rloc.get(int(nb["rloc16"], 16))
                # A neighbor of the monitor that did not answer: the monitor's neighbor table still knows its ext address
                if other and not nodes[other]["ext"]:
                    nodes[other]["ext"] = nb.get("ext")
                if monitor_key and other:
                    link = links.get(tuple(sorted((monitor_key, other))))
                    if link:
                        link["rssi"] = nb.get("avg_rssi")

            # Per link: both directions with every report, and one value for the colour (the weakest)
            for link in links.values():
                link["directions"] = [
                    {"from": sender, "to": receiver, "reports": [{"by": k, "lq": v} for k, v in by.items()]}
                    for (sender, receiver), by in link.pop("dirs").items()
                ]
                values = [r["lq"] for d in link["directions"] for r in d["reports"]]
                link["lq"] = min(values) if values else 0

            # Name each node's device type once all modes are known
            for v in nodes.values():
                v["type_short"], v["type_long"] = device_type(v["role"], v.get("mode"))

            return {
                "now": now,
                "expire": self.expire_sweeps,
                "status": dict(self.status),
                "hello": self.hello,
                "monitor": {k: v for k, v in self.monitor.items() if k != "neighbors"},
                "seq": self.seq,
                "nodes": list(nodes.values()),
                "links": list(links.values()),
                "events": list(reversed(self.events)),
            }


def feed(topo, line, record):
    """Parse one line and hand it to the topology. Lines that are not valid JSON are skipped."""
    line = line.strip()
    if not line:
        return
    try:
        msg = json.loads(line)
    except json.JSONDecodeError:
        # e.g. the rest of a line that was half-sent when the port was closed last time
        topo.bad_line()
        return
    if not isinstance(msg, dict) or "t" not in msg:
        topo.bad_line()
        return
    if record:
        record.write(json.dumps({"time": round(time.time(), 3), "msg": msg}) + "\n")
        record.flush()
    topo.handle(msg)


def read_serial(topo, port_arg, record):
    """Read the board's data port forever; wait for it to appear and reconnect after unplugging."""
    import serial  # pyserial; only needed for live mode

    while True:
        port = port_arg or next(iter(sorted(glob.glob(PORT_GLOB))), None)
        if not port:
            topo.set_source("monitor board", False, f"no port matching {PORT_GLOB}")
            time.sleep(2)
            continue
        try:
            # Opening the port sets DTR, which makes the board start sending (with a hello line)
            with serial.Serial(port, timeout=1) as ser:
                topo.set_source(port, True)
                buf = b""
                while True:
                    buf += ser.read(ser.in_waiting or 1)
                    *lines, buf = buf.split(b"\n")
                    for raw in lines:
                        feed(topo, raw.decode(errors="replace"), record)
        except (serial.SerialException, OSError) as err:
            topo.set_source(port, False, str(err))
            time.sleep(2)


def replay(topo, path, speed, record):
    """Play back a file recorded with --record. Plain JSON lines (without timestamps) also work."""
    topo.set_source(f"replay {path}", True)
    previous = None
    with open(path, encoding="utf-8") as f:
        for line in f:
            try:
                entry = json.loads(line)
            except json.JSONDecodeError:
                topo.bad_line()
                continue
            if "msg" in entry and "time" in entry:
                if previous is not None:
                    time.sleep(max(0.0, entry["time"] - previous) / speed)
                previous = entry["time"]
                entry = entry["msg"]
            else:
                time.sleep(0.05 / speed)
            feed(topo, json.dumps(entry), record)
    topo.set_source(f"replay {path} (finished)", False)


def make_handler(topo):
    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            if self.path in ("/", "/index.html"):
                # Read on every request, so edits to the page show up after a browser reload
                body, ctype = (HERE / "index.html").read_bytes(), "text/html; charset=utf-8"
            elif self.path == "/state":
                body, ctype = json.dumps(topo.snapshot()).encode(), "application/json"
            else:
                self.send_error(404)
                return
            self.send_response(200)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *args):
            pass  # one request per second from the page; keep the terminal quiet

    return Handler


def main():
    parser = argparse.ArgumentParser(description="Show the Thread mesh topology reported by the monitor board.")
    source = parser.add_mutually_exclusive_group()
    source.add_argument("--port", help=f"serial port of the board's data interface (default: {PORT_GLOB})")
    source.add_argument("--replay", metavar="FILE", help="play back a file recorded with --record instead")
    parser.add_argument("--speed", type=float, default=1.0, help="replay speed factor (default: 1)")
    parser.add_argument("--record", metavar="FILE", help="append every received line to FILE (JSON lines)")
    parser.add_argument("--expire", type=int, default=3,
                        help="forget a node after this many sweeps without an answer (default: 3)")
    parser.add_argument("--host", default="127.0.0.1", help="address to serve the page on (default: 127.0.0.1)")
    parser.add_argument("--http-port", type=int, default=8000, help="port to serve the page on (default: 8000)")
    args = parser.parse_args()
    if args.expire < 1:
        parser.error("--expire must be at least 1")

    topo = Topology(args.expire)
    record = open(args.record, "a", encoding="utf-8") if args.record else None

    if args.replay:
        reader = threading.Thread(target=replay, args=(topo, args.replay, args.speed, record), daemon=True)
    else:
        reader = threading.Thread(target=read_serial, args=(topo, args.port, record), daemon=True)
    reader.start()

    server = ThreadingHTTPServer((args.host, args.http_port), make_handler(topo))
    print(f"Thread monitor UI: http://{'localhost' if args.host == '127.0.0.1' else args.host}:{args.http_port}")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
        if record:
            record.close()


if __name__ == "__main__":
    main()
