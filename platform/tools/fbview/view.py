#!/usr/bin/env python3
"""Live view of the d2s panel on the PC.

Connects to fbgrab on the phone (172.16.42.1:9100; served both in Arch and
in the flasher recovery) and keeps the window open across reboots, flashes
and unplugging: while the phone is away it shows the last frame dimmed with
a "waiting" banner and reconnects on its own.

usage: view.py [--host 172.16.42.1] [--port 9100] [--zoom 1.0]
"""
import argparse, queue, socket, struct, threading, time, tkinter as tk
from PIL import Image, ImageDraw, ImageEnhance, ImageTk

HDR = 64


def recv_exact(s, n):
    buf = bytearray()
    while len(buf) < n:
        chunk = s.recv(n - len(buf))
        if not chunk:
            raise ConnectionError("closed")
        buf += chunk
    return bytes(buf)


class Stream(threading.Thread):
    """Background reader: pushes ('frame', img, label) / ('down', why)."""

    def __init__(self, host, port, out):
        super().__init__(daemon=True)
        self.host, self.port, self.out = host, port, out

    def run(self):
        while True:
            try:
                self.session()
            except (OSError, ConnectionError, ValueError) as e:
                self.out.put(("down", str(e) or type(e).__name__))
            time.sleep(1)

    def session(self):
        s = socket.create_connection((self.host, self.port), timeout=3)
        s.settimeout(20)  # fbgrab sends a keepalive at least every second; GPU tests can starve it
        try:
            h = recv_exact(s, HDR)
            if h[:6] != b"IOLFB2":
                raise ValueError("not an fbgrab stream")
            w, ht, fps, _ = struct.unpack("<4H", h[8:16])
            label = h[16:64].split(b"\0")[0].decode(errors="replace")
            fb = bytearray(w * ht * 4)
            row = w * 4
            while True:
                (n,) = struct.unpack("<I", recv_exact(s, 4))
                if not n:
                    continue
                data = recv_exact(s, n * (4 + row))
                for i in range(n):
                    o = i * (4 + row)
                    (y,) = struct.unpack_from("<H", data, o)
                    fb[y * row:(y + 1) * row] = data[o + 4:o + 4 + row]
                img = Image.frombuffer("RGB", (w, ht), bytes(fb), "raw", "BGRX", 0, 1)
                self.out.put(("frame", img, label))
        finally:
            s.close()


class Viewer:
    def __init__(self, args):
        self.root = tk.Tk()
        self.root.title("iolite d2s - connecting")
        self.root.configure(bg="black")
        self.zoom = args.zoom
        self.label = tk.Label(self.root, bg="black", bd=0)
        self.label.pack()
        self.status = tk.Label(self.root, bg="black", fg="#8a909a", font=("DejaVu Sans Mono", 10))
        self.status.pack(fill="x")
        self.q = queue.Queue(maxsize=4)
        self.last = None
        self.up = False
        self.frames, self.t0 = 0, time.time()
        self.show_waiting("connecting to %s:%d" % (args.host, args.port))
        Stream(args.host, args.port, self.q).start()
        self.root.bind("<plus>", lambda e: self.rezoom(1.25))
        self.root.bind("<minus>", lambda e: self.rezoom(0.8))
        self.root.bind("q", lambda e: self.root.destroy())
        self.root.after(15, self.poll)

    def rezoom(self, f):
        self.zoom = max(0.3, min(3.0, self.zoom * f))
        if self.last:
            self.draw(self.last if self.up else self.dimmed(self.last, self.status.cget("text")))

    def scaled(self, img):
        if abs(self.zoom - 1.0) < 1e-3:
            return img
        return img.resize((int(img.width * self.zoom), int(img.height * self.zoom)), Image.BILINEAR)

    def draw(self, img):
        self.tkimg = ImageTk.PhotoImage(self.scaled(img))
        self.label.configure(image=self.tkimg)

    def dimmed(self, img, msg):
        im = ImageEnhance.Brightness(img).enhance(0.35).convert("RGB")
        d = ImageDraw.Draw(im)
        y = im.height // 2
        d.rectangle([0, y - 34, im.width, y + 34], fill=(20, 18, 40))
        d.text((im.width // 2, y - 10), "phone not connected", fill=(233, 230, 223), anchor="mm")
        d.text((im.width // 2, y + 12), "reconnecting...", fill=(138, 144, 154), anchor="mm")
        return im

    def show_waiting(self, msg):
        base = self.last or Image.new("RGB", (480, 1013), (0, 0, 0))
        self.draw(self.dimmed(base, msg))
        self.status.configure(text=msg)

    def poll(self):
        latest = None
        try:
            while True:
                latest = self.q.get_nowait()
                if latest[0] == "down":
                    break
        except queue.Empty:
            pass
        if latest and latest[0] == "frame":
            _, img, label = latest
            self.last, self.up = img, True
            self.draw(img)
            self.frames += 1
            dt = time.time() - self.t0
            if dt >= 1:
                mode = "flasher" if " 4.14" in label else "arch"
                self.root.title("iolite d2s - %s" % mode)
                self.status.configure(text="%s  ·  %.0f fps  ·  +/- zoom" % (label, self.frames / dt))
                self.frames, self.t0 = 0, time.time()
        elif latest and latest[0] == "down":
            if self.up or self.status.cget("text").startswith("connecting"):
                self.root.title("iolite d2s - waiting for phone")
            self.up = False
            self.show_waiting("waiting for phone (%s)" % latest[1])
        self.root.after(15, self.poll)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="172.16.42.1")
    ap.add_argument("--port", type=int, default=9100)
    ap.add_argument("--zoom", type=float, default=1.0)
    Viewer(ap.parse_args()).root.mainloop()


if __name__ == "__main__":
    main()
