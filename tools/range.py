#!/usr/bin/env python3
"""Shooting range test page driven by the Wii Lightgun UDP stream.

Run on a PC named by udp_host, then open http://<that PC>:8080/ on the screen
you aim at. The page only reads the stream.
"""

import json
import socket
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

UDP_PORT = 5566
HTTP_PORT = 8080

state = {"x": 0.5, "y": 0.5, "b": 0, "on": 0, "shots": 0, "offs": 0, "alts": 0}
changed = threading.Condition()

PAGE = """<!doctype html>
<meta charset="utf-8"><title>Wii Lightgun range</title>
<style>html,body{margin:0;height:100%;overflow:hidden;background:#101820}canvas{display:block}</style>
<canvas id="c"></canvas>
<script>
var c = document.getElementById('c'), g = c.getContext('2d');
var s = null, last = null, marks = [], target = null, score = 0, misses = 0, ammo = 6;
var fit = {ax: 1, bx: 0, ay: 1, by: 0}, align = null;
var SPOTS = [[0.2, 0.2], [0.8, 0.8]];
function size() { c.width = innerWidth; c.height = innerHeight; }
onresize = size; size();
function spawn() {
  target = {x: 0.1 + Math.random() * 0.8, y: 0.18 + Math.random() * 0.72, born: Date.now()};
}
function radius() { return Math.min(c.width, c.height) * 0.07; }
function pos() { return [(s.x * fit.ax + fit.bx) * c.width, (s.y * fit.ay + fit.by) * c.height]; }
function shoot() {
  if (align) {
    align.push([s.x, s.y]);
    if (align.length === 2) {
      var a = align[0], b = align[1];
      if (Math.abs(b[0] - a[0]) > 0.2 && Math.abs(b[1] - a[1]) > 0.2) {
        fit.ax = (SPOTS[1][0] - SPOTS[0][0]) / (b[0] - a[0]);
        fit.ay = (SPOTS[1][1] - SPOTS[0][1]) / (b[1] - a[1]);
        fit.bx = SPOTS[0][0] - a[0] * fit.ax;
        fit.by = SPOTS[0][1] - a[1] * fit.ay;
      }
      align = null; spawn();
    }
    return;
  }
  if (!ammo) return;
  ammo--;
  var p = pos();
  marks.push({x: p[0] / c.width, y: p[1] / c.height, t: Date.now()});
  var dx = p[0] - target.x * c.width, dy = p[1] - target.y * c.height;
  if (dx * dx + dy * dy <= radius() * radius()) { score++; spawn(); } else { misses++; }
}
var es = new EventSource('/events');
es.onmessage = function (e) {
  s = JSON.parse(e.data);
  if (last) {
    if (s.offs > last.offs) ammo = 6;
    if (s.alts > last.alts) { align = []; marks = []; }
    for (var i = last.shots; i < s.shots; i++) shoot();
  }
  last = s;
};
function ring(x, y, r, colour) {
  g.beginPath(); g.arc(x, y, r, 0, 7); g.fillStyle = colour; g.fill();
}
function draw() {
  var w = c.width, h = c.height, r = radius();
  g.clearRect(0, 0, w, h);
  g.strokeStyle = '#345'; g.lineWidth = 4; g.strokeRect(2, 2, w - 4, h - 4);
  if (align) {
    var spot = SPOTS[align.length];
    ring(spot[0] * w, spot[1] * h, r * 0.5, '#ffd23f'); ring(spot[0] * w, spot[1] * h, r * 0.12, '#000');
  } else if (target) {
    ring(target.x * w, target.y * h, r, '#e8553d');
    ring(target.x * w, target.y * h, r * 0.66, '#f5f1e8');
    ring(target.x * w, target.y * h, r * 0.33, '#e8553d');
  }
  marks = marks.filter(function (m) { return Date.now() - m.t < 3000; });
  marks.forEach(function (m) { ring(m.x * w, m.y * h, 6, '#ffd23f'); });
  g.fillStyle = '#fff'; g.font = Math.round(h * 0.04) + 'px sans-serif';
  g.fillText('hits ' + score + '   misses ' + misses + '   ammo ' + ammo, w * 0.03, h * 0.07);
  g.font = Math.round(h * 0.03) + 'px sans-serif';
  g.fillText(align ? 'shoot the yellow dot' : !s ? 'waiting for the Wiimote stream' :
             !ammo ? 'shoot off screen to reload' : 'B shoots, A lines up the page', w * 0.03, h * 0.12);
  if (s && s.on) {
    var p = pos();
    g.strokeStyle = '#3df58a'; g.lineWidth = 3; g.beginPath();
    g.moveTo(p[0] - 20, p[1]); g.lineTo(p[0] + 20, p[1]);
    g.moveTo(p[0], p[1] - 20); g.lineTo(p[0], p[1] + 20); g.stroke();
  }
  requestAnimationFrame(draw);
}
spawn(); draw();
</script>
"""


def apply_packet(packet):
    """Fold one GM1 datagram into the state, counting button presses."""
    parts = packet.split()
    if len(parts) != 5 or parts[0] != b"GM1":
        return False
    x, y, buttons, on_screen = (int(p) for p in parts[1:])
    pressed = buttons & ~state["b"]
    # With the gun profile an off-screen trigger arrives as the right button.
    if pressed & 1 and on_screen:
        state["shots"] += 1
    elif pressed & 3 and not on_screen:
        state["offs"] += 1
    elif pressed & 2:
        state["alts"] += 1
    state.update(x=x / 65535, y=y / 65535, b=buttons, on=on_screen)
    return True


def listen():
    """Receive the stream forever and wake the page connections."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("0.0.0.0", UDP_PORT))
    while True:
        with_data = sock.recv(64)
        with changed:
            if apply_packet(with_data):
                changed.notify_all()


class Handler(BaseHTTPRequestHandler):
    """Serves the page and a server-sent event stream of the state."""

    def do_GET(self):
        """Answer / with the page and /events with the live state."""
        if self.path == "/events":
            return self.events()
        body = PAGE.encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def events(self):
        """Push the state at up to 60 Hz until the page goes away."""
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        try:
            while True:
                with changed:
                    changed.wait(timeout=1.0)
                    data = json.dumps(state)
                self.wfile.write(f"data: {data}\n\n".encode())
                time.sleep(1 / 60)
        except OSError:
            pass

    def log_message(self, fmt, *args):
        """Log page loads only."""
        if "/events" not in self.path:
            sys.stderr.write(f"{self.address_string()} {fmt % args}\n")


def main():
    """Start the stream listener and the web server."""
    threading.Thread(target=listen, daemon=True).start()
    print(f"range on http://0.0.0.0:{HTTP_PORT}/, stream on udp/{UDP_PORT}", flush=True)
    ThreadingHTTPServer(("0.0.0.0", HTTP_PORT), Handler).serve_forever()


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
