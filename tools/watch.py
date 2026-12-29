#!/usr/bin/env python3
"""Prints the Wii Lightgun UDP mouse stream; set udp_host in config.ini to this machine."""

import socket
import sys


def main():
    """Listen on the given port (default 5566) and print each new state."""
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 5566
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("0.0.0.0", port))
    print(f"listening on udp/{port}, Ctrl+C to stop")
    last = None
    while True:
        parts = sock.recv(64).split()
        if len(parts) != 5 or parts[0] != b"GM1":
            continue
        x, y, buttons, on_screen = (int(p) for p in parts[1:])
        state = f"x={x / 65535:.3f} y={y / 65535:.3f} buttons={buttons} on_screen={on_screen}"
        if state != last:
            print(state, flush=True)
            last = state


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
