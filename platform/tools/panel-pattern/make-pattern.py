#!/usr/bin/env python3
"""Panel test pattern (1440x3040): camera-hole bands, top-right corner grid,
curved-edge columns, RGB/white bars, grey ramp. Writes NAME.png and NAME.bgra.
Show it: stop iolite-wm, copy NAME.bgra to the phone, run fbsplash NAME.bgra
(see docs/BRINGUP.md, "Panel check"). usage: make-pattern.py NAME"""
import sys
from PIL import Image, ImageDraw, ImageFont
W, H = 1440, 3040
F = "/usr/share/fonts/TTF/JetBrainsMonoNerdFontMono-Bold.ttf"
f20, f28, f60 = (ImageFont.truetype(F, n) for n in (20, 28, 60))
im = Image.new("RGB", (W, H), (16, 16, 20))
d = ImageDraw.Draw(im)

# camera: 10 px bands across the middle third, alternating, label every 20 px
for y in range(0, 300, 10):
    c = (230, 160, 40) if (y // 10) % 2 else (40, 110, 230)
    d.rectangle([480, y, 960, y + 9], fill=c)
    if y % 20 == 0:
        d.text((470, y + 5), str(y), font=f20, fill=(240, 240, 240), anchor="rm")
d.text((720, 320), "camera: last band it hides?", font=f28, fill=(200, 200, 200), anchor="mm")

# top-right corner: 20 px grid, x 1160..1440, y 0..420, label every 40
for y in range(0, 420, 20):
    for x in range(1160, 1440, 20):
        c = (200, 200, 200) if ((x // 20) + (y // 20)) % 2 else (60, 160, 90)
        d.rectangle([x, y, x + 19, y + 19], fill=c)
for i, x in enumerate(range(1160, 1440, 40)):
    d.line([x, 420, x, 428 + (i % 2) * 24], fill=(240, 240, 240), width=2)
    d.text((x + 3, 430 + (i % 2) * 24), str(x), font=f20, fill=(240, 240, 240), anchor="la")
for y in range(0, 420, 40):
    d.text((1150, y + 10), str(y), font=f20, fill=(240, 240, 240), anchor="rm")
d.text((1440 - 8, 500), "corner: where does the damage end?", font=f28, fill=(200, 200, 200), anchor="ra")

# curved edges: 10 px columns on both sides at mid height, label every 20 px
for x in range(0, 100, 10):
    c = (230, 160, 40) if (x // 10) % 2 else (40, 110, 230)
    d.rectangle([x, 900, x + 9, 1200], fill=c)
    d.rectangle([W - 1 - x - 9, 900, W - 1 - x, 1200], fill=c)
    if x % 20 == 0:
        dy = (x // 20) % 2 * 26
        d.line([x, 1200, x, 1212 + dy], fill=(240, 240, 240), width=2)
        d.line([W - 1 - x, 1200, W - 1 - x, 1212 + dy], fill=(240, 240, 240), width=2)
        d.text((x + 2, 1214 + dy), str(x), font=f20, fill=(240, 240, 240), anchor="la")
        d.text((W - 1 - x - 2, 1214 + dy), str(x), font=f20, fill=(240, 240, 240), anchor="ra")
d.text((720, 1050), "edges: from which column\ndoes it bend/darken?", font=f28, fill=(200, 200, 200), anchor="mm", align="center")

# colour bars
for i, (name, c) in enumerate([("RED", (255, 0, 0)), ("GREEN", (0, 255, 0)), ("BLUE", (0, 0, 255)), ("WHITE", (255, 255, 255))]):
    y = 1400 + i * 260
    d.rectangle([120, y, 1320, y + 220], fill=c)
    d.text((720, y + 110), name, font=f60, fill=(0, 0, 0) if name in ("GREEN", "WHITE") else (255, 255, 255), anchor="mm")
# grey ramp
for i in range(32):
    v = i * 255 // 31
    d.rectangle([120 + i * 37.5, 2480, 120 + (i + 1) * 37.5, 2620], fill=(v, v, v))
d.text((720, 2660), "grey ramp: 32 steps, black to white", font=f28, fill=(200, 200, 200), anchor="mm")

im.save(sys.argv[1] + ".png")
r, g, b = im.split()
open(sys.argv[1] + ".bgra", "wb").write(im.convert("RGBA").tobytes("raw", "BGRA"))  # bytes B,G,R,A
