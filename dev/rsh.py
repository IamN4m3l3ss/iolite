#!/usr/bin/env python3
"""Run one shell command on the d2s bring-up initramfs via its busybox telnetd
(172.16.42.1:23, no auth) and print the output.  Usage: rsh.py 'dmesg | tail'"""
import socket, sys, time

HOST, PORT = "172.16.42.1", 23
IAC, DONT, DO, WONT, WILL, SB, SE = 255, 254, 253, 252, 251, 250, 240
MARK = "__D2S_DONE__"


def strip_iac(sock, data):
    out, i = bytearray(), 0
    while i < len(data):
        b = data[i]
        if b == IAC and i + 1 < len(data):
            cmd = data[i + 1]
            if cmd in (DO, DONT, WILL, WONT) and i + 2 < len(data):
                opt = data[i + 2]
                sock.sendall(bytes([IAC, WONT if cmd in (DO, DONT) else DONT, opt]))
                i += 3
                continue
            if cmd == SB:
                j = data.find(bytes([IAC, SE]), i)
                i = len(data) if j < 0 else j + 2
                continue
            i += 2
            continue
        out.append(b)
        i += 1
    return bytes(out)


def main():
    cmd = " ".join(sys.argv[1:]) or "uname -a"
    timeout = 120
    s = socket.create_connection((HOST, PORT), timeout=10)
    s.settimeout(1.0)
    time.sleep(0.5)
    try:
        strip_iac(s, s.recv(65536))
    except socket.timeout:
        pass
    s.sendall(f"stty -echo 2>/dev/null; PS1=''; echo __D2S_''START__; {cmd}; echo; echo __D2S_''DONE__\n".encode())
    buf, t0 = b"", time.time()
    while time.time() - t0 < timeout:
        try:
            chunk = s.recv(65536)
        except socket.timeout:
            continue
        if not chunk:
            break
        buf += strip_iac(s, chunk)
        if ("\n" + MARK + "\r\n").encode() in buf or buf.rstrip().endswith(("\n" + MARK).encode()):
            break
    s.close()
    text = buf.decode(errors="replace").replace("\r", "")
    lines = text.split("\n")
    # keep only what the command printed: between exact marker lines
    try:
        start = lines.index("__D2S_START__") + 1
    except ValueError:
        start = 0
    end = lines.index(MARK, start) if MARK in lines[start:] else len(lines)
    print("\n".join(lines[start:end]).strip("\n"))


if __name__ == "__main__":
    main()
