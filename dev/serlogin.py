#!/usr/bin/env python3
"""Run one command on the Arch serial getty (/dev/ttyACM0), logging in as root
if needed (ALARM default password unless D2S_ROOTPW is set)."""
import os, sys, termios, time, select
dev = os.environ.get("D2S_TTY", "/dev/ttyACM0")
pw = os.environ.get("D2S_ROOTPW", "root").encode()
cmd = " ".join(sys.argv[1:])
fd = os.open(dev, os.O_RDWR | os.O_NOCTTY)
a = termios.tcgetattr(fd); a[0] = 0; a[1] = 0; a[3] = 0
termios.tcsetattr(fd, termios.TCSANOW, a)
def rd(t, until=None):
    out = b""; end = time.time() + t
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.2)
        if r:
            out += os.read(fd, 65536)
            if until and until in out: break
    return out
os.write(fd, b"\x03\r"); s = rd(3, b"login: ")
if b"Password:" in s[-40:]:
    os.write(fd, b"\r"); s = rd(5, b"login: ")
if b"login: " in s[-60:]:
    os.write(fd, b"root\r"); rd(3, b"Password: ")
    os.write(fd, pw + b"\r"); s = rd(6, b"# ")
os.write(fd, f"stty -echo; export TERM=dumb PAGER=cat SYSTEMD_PAGER=cat; echo __S_''START__; {cmd}; echo __S_''END__\r".encode())
buf = rd(int(os.environ.get("D2S_WAIT", "120")), b"\n__S_END__")
txt = buf.decode(errors="replace").replace("\r", "").split("\n")
s = txt.index("__S_START__") + 1 if "__S_START__" in txt else 0
e = txt.index("__S_END__", s) if "__S_END__" in txt[s:] else len(txt)
print("\n".join(txt[s:e]))
