#!/usr/bin/env python3
"""Run one command on the phone's ACM serial shell (/dev/ttyACM0)."""
import os, sys, termios, time, select
dev = os.environ.get("D2S_TTY", "/dev/ttyACM0")
cmd = " ".join(sys.argv[1:])
fd = os.open(dev, os.O_RDWR | os.O_NOCTTY)
a = termios.tcgetattr(fd)
a[0] = 0; a[1] = 0; a[3] = 0  # raw-ish: no echo/canon on our side
termios.tcsetattr(fd, termios.TCSANOW, a)
def drain(t):
    out = b""; end = time.time() + t
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.2)
        if r: out += os.read(fd, 65536)
    return out
os.write(fd, b"\n"); drain(0.5)
os.write(fd, f"stty -echo; echo __S_''START__; {cmd}; echo __S_''END__\n".encode())
buf = b""; t0 = time.time()
while time.time() - t0 < 60:
    buf += drain(0.5)
    if b"\n__S_END__" in buf.replace(b"\r", b""): break
txt = buf.decode(errors="replace").replace("\r", "").split("\n")
s = txt.index("__S_START__") + 1 if "__S_START__" in txt else 0
e = txt.index("__S_END__", s) if "__S_END__" in txt[s:] else len(txt)
print("\n".join(txt[s:e]))
