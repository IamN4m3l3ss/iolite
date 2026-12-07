#!/usr/bin/env python3
"""Headless fbgrab client: receive N seconds of the stream, print frame stats,
save the last frame as grab.png. usage: grab.py [SECONDS]  (phone 172.16.42.1:9100)"""
import socket, struct, sys, time
from PIL import Image
s=socket.create_connection(("172.16.42.1",9100),timeout=10)
def rx(n):
    b=bytearray()
    while len(b)<n:
        c=s.recv(n-len(b))
        if not c: raise SystemExit("closed")
        b+=c
    return bytes(b)
h=rx(64); w,ht,fps,_=struct.unpack("<4H",h[8:16]); print(h[:6].decode(), w, ht, fps, h[16:64].split(b"\0")[0].decode())
fb=bytearray(w*ht*4); row=w*4; t=time.time(); frames=keep=rows=0
secs=float(sys.argv[1]) if len(sys.argv)>1 else 3
while time.time()-t<secs:
    (n,)=struct.unpack("<I",rx(4))
    if not n: keep+=1; continue
    d=rx(n*(4+row)); frames+=1; rows+=n
    for i in range(n):
        o=i*(4+row); (y,)=struct.unpack_from("<H",d,o); fb[y*row:(y+1)*row]=d[o+4:o+4+row]
print(f"{secs:.0f}s: {frames} frames ({rows} rows), {keep} keepalives")
Image.frombuffer("RGB",(w,ht),bytes(fb),"raw","BGRX",0,1).save("grab.png")
