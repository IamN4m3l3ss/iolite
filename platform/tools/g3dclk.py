#!/usr/bin/env python3
"""g3dclk MHZ | switch : run the Mali from PLL_G3D at MHZ, or back on the 400 MHz switch clock.
GPU must be kept powered (power/control=on)."""
import mmap, os, struct, sys, time
fd = os.open("/dev/mem", os.O_RDWR | os.O_SYNC)
top = mmap.mmap(fd, 0x1000, offset=0x1a240000)
g3d = mmap.mmap(fd, 0x2000, offset=0x18400000)
rd = lambda m, o: struct.unpack_from("<I", m, o)[0]
def wr(m, o, v): struct.pack_into("<I", m, o, v)
def mux(sel_switch):
    v = rd(g3d, 0x1000)
    wr(g3d, 0x1000, (v | 1) if sel_switch else (v & ~1))
    for _ in range(1000):
        if not rd(g3d, 0x1000) & (1 << 16): return
        time.sleep(0.001)
    sys.exit("mux busy")
arg = sys.argv[1]
if arg == "switch":
    mux(True); print("gpu on switch clock (400 MHz)"); sys.exit()
target = float(arg)
P, S = 2, 1                      # Fout = 26*M/(P*2^S) = 6.5*M, VCO = 13*M
M = round(target / 6.5)
mux(True)                        # never retune the PLL under the GPU
c = rd(top, 0x140)
wr(top, 0x8, P * 150)
c = (c & ~((0x3ff << 16) | (0x3f << 8) | 7)) | (M << 16) | (P << 8) | S | (1 << 31)
wr(top, 0x140, c)
for _ in range(1000):
    if rd(top, 0x140) & (1 << 29): break
    time.sleep(0.001)
else:
    sys.exit("PLL did not lock (M=%d)" % M)
v = rd(g3d, 0x120)                # mout_cmu_g3d_bus_user: OSCCLK -> PLL_G3D
wr(g3d, 0x120, v | (1 << 4))
for _ in range(1000):
    if not rd(g3d, 0x120) & (1 << 7): break
    time.sleep(0.001)
else:
    sys.exit("bus user mux busy")
mux(False)
print("gpu on pll_g3d %.1f MHz (M=%d P=%d S=%d, vco %.0f)" % (26 * M / (P * 2 ** S), M, P, S, 13 * M))
