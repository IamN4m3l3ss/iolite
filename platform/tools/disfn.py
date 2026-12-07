#!/usr/bin/env python3
"""Disassemble a function from a raw arm64 Image given kallsyms addresses,
annotating adrp+add/ldr targets with the string found there.
usage: disfn.py IMAGE TEXT_ADDR START END"""
import re, subprocess, sys
img, text, start, end = sys.argv[1], int(sys.argv[2], 16), int(sys.argv[3], 16), int(sys.argv[4], 16)
data = open(img, "rb").read()
def cstr(addr):
    o = addr - text
    if not 0 <= o < len(data): return None
    s = data[o:o+80].split(b"\0")[0]
    return s.decode("ascii", "replace") if len(s) >= 2 and all(32 <= c < 127 or c in (9, 10) for c in s) else None
out = subprocess.run(["aarch64-linux-gnu-objdump", "-D", "-b", "binary", "-m", "aarch64",
                      f"--start-address={start:#x}", f"--stop-address={end:#x}",
                      f"--adjust-vma={text:#x}", img], capture_output=True, text=True).stdout
page = {}
for line in out.splitlines():
    m = re.match(r"\s*([0-9a-f]+):\s+[0-9a-f]{8}\s+(.*)", line)
    if not m: continue
    pc, ins = int(m.group(1), 16), m.group(2)
    note = ""
    a = re.match(r"adrp\s+(x\d+),\s*0x([0-9a-f]+)", ins)
    if a: page[a.group(1)] = int(a.group(2), 16)
    a = re.match(r"add\s+(x\d+),\s*(x\d+),\s*#0x([0-9a-f]+)", ins)
    if a and a.group(2) in page:
        t = page[a.group(2)] + int(a.group(3), 16); s = cstr(t)
        note = f"   ; {t:#x}" + (f' "{s}"' if s else "")
    print(f"{pc:x}: {ins}{note}")
