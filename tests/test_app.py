"""Runs the main program against the fake DolphinBar and checks the mouse stream."""

import os
import pathlib
import socket
import subprocess
import sys
import threading


def check_second_copy():
    """Fail unless a copy refuses to run while another one holds the control port."""
    other = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    other.bind(("127.0.0.1", 5567))  # a running copy that does not answer
    run = subprocess.run([sys.argv[1]], capture_output=True, text=True, timeout=30)
    assert run.returncode == 1 and "another copy" in run.stdout, run.stdout
    other.close()


def check_slow_takeover():
    """Fail unless a new copy waits for one that takes several seconds to quit."""
    other = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    other.bind(("127.0.0.1", 5567))
    release = threading.Timer(6, other.close)
    release.start()
    run = subprocess.run([sys.argv[1]], capture_output=True, text=True, timeout=30)
    release.join()
    assert run.returncode == 0 and "old copy quit after" in run.stdout, run.stdout


def check_idle():
    """Fail unless an idle Wiimote sleeps, wakes on a button and is switched off at exit."""
    config = pathlib.Path("config.ini")
    assert not config.exists(), "build/config.ini is in the way"
    config.write_text("idle_minutes = 0.01\n")
    try:
        run = subprocess.run([sys.argv[1]], capture_output=True, text=True, timeout=20,
                             env=dict(os.environ, GM_FAKE_IDLE="1"))
    finally:
        config.unlink()
    out = run.stdout
    order = ["setup #1", "camera off", "sleeping", "setup #2", "awake", "camera off", "stopped"]
    at = 0
    for text in order:
        at = out.find(text, at)
        assert at >= 0, (text, out)
        at += len(text)


def main():
    """Fail unless the app sets the Wiimote up, streams a click and quits on the combo."""
    check_second_copy()
    check_slow_takeover()
    check_idle()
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
    assert "setup #1" in out and "camera off" in out and "Wiimote 2 ready" in out and "stopped" in out, out
    assert any(s[3] == b"1" for s in states), "no left click in the stream"
    assert states[-1][3] == b"0", "button left held at exit"
    assert abs(int(states[0][1]) - 32768) < 700, states[0]
    print(f"app test OK ({len(states)} datagrams)")


if __name__ == "__main__":
    main()
