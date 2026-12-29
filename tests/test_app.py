"""Runs the main program against the fake DolphinBar and checks the mouse stream."""

import socket
import subprocess
import sys


def check_second_copy():
    """Fail unless a copy refuses to run while another one holds the control port."""
    other = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    other.bind(("127.0.0.1", 5567))  # a running copy that does not answer
    run = subprocess.run([sys.argv[1]], capture_output=True, text=True, timeout=20)
    assert run.returncode == 1 and "another copy" in run.stdout, run.stdout
    other.close()


def main():
    """Fail unless the app sets the Wiimote up, streams a click and quits on the combo."""
    check_second_copy()
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("127.0.0.1", 5566))
    sock.settimeout(0.2)
    app = subprocess.Popen([sys.argv[1]], stdout=subprocess.PIPE, text=True)
    states = []
    while app.poll() is None:
        try:
            states.append(sock.recv(64).split())
        except TimeoutError:
            pass
    out = app.stdout.read()
    assert app.returncode == 0, out
    assert "setup #1" in out and "Wiimote 2 ready" in out and "stopped" in out, out
    assert any(s[3] == b"1" for s in states), "no left click in the stream"
    assert states[-1][3] == b"0", "button left held at exit"
    assert abs(int(states[0][1]) - 32768) < 700, states[0]
    print(f"app test OK ({len(states)} datagrams)")


if __name__ == "__main__":
    main()
