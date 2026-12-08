#!/usr/bin/env python3
"""gpu-probe: GPU load per process at a fine time step, for finding what a
spike is (run as root on the phone; needs panfrost profiling on).

    gpu-probe.py [SECONDS=60] [STEP_MS=100] > log

Each line: seconds, GPU clock (MHz), total busy %, then the busiest
processes as name:busy%. Busy = the busier of the fragment and
vertex/tiler engines over the step (they overlap), from drm-engine-* in
/proc/PID/fdinfo of every DRM fd. A high % at a low clock is the
governor not having ramped yet, not necessarily much work.
"""
import glob, os, sys, time

secs = float(sys.argv[1]) if len(sys.argv) > 1 else 60
step = (float(sys.argv[2]) if len(sys.argv) > 2 else 100) / 1000

freq_files = glob.glob("/sys/class/devfreq/*gpu*/cur_freq")

def comm(pid):
    try:
        return open(f"/proc/{pid}/comm").read().strip()
    except OSError:
        return "?"

def drm_fds():
    out = []
    for pid in os.listdir("/proc"):
        if not pid.isdigit():
            continue
        try:
            for fd in os.listdir(f"/proc/{pid}/fd"):
                try:
                    if os.readlink(f"/proc/{pid}/fd/{fd}").startswith("/dev/dri/"):
                        out.append((pid, f"/proc/{pid}/fdinfo/{fd}"))
                except OSError:
                    pass
        except OSError:
            pass
    return out

def sample(fds):
    clients = {}        # client id -> (pid, {engine: ns})
    for pid, path in fds:
        try:
            txt = open(path).read()
        except OSError:
            continue
        if "drm-driver:\tpanfrost" not in txt and "drm-driver: panfrost" not in txt:
            continue
        cid, eng = None, {}
        for line in txt.splitlines():
            k, _, v = line.partition(":")
            v = v.strip()
            if k == "drm-client-id":
                cid = v
            elif k.startswith("drm-engine-"):
                eng[k[11:]] = int(v.split()[0])
        if cid and cid not in clients:
            clients[cid] = (pid, eng)
    return clients

fds, fds_t = drm_fds(), time.monotonic()
prev, prev_t = sample(fds), time.monotonic()
t0 = prev_t
names = {}
while time.monotonic() - t0 < secs:
    time.sleep(step)
    if time.monotonic() - fds_t > 2:
        fds, fds_t = drm_fds(), time.monotonic()
    cur, now = sample(fds), time.monotonic()
    dt = (now - prev_t) * 1e9
    per = {}
    tot_f = tot_v = 0
    for cid, (pid, eng) in cur.items():
        if cid not in prev:
            continue
        old = prev[cid][1]
        f = eng.get("fragment", 0) - old.get("fragment", 0)
        v = eng.get("vertex-tiler", 0) - old.get("vertex-tiler", 0)
        tot_f += f
        tot_v += v
        name = names.setdefault(pid, comm(pid))
        per[name] = per.get(name, 0) + max(f, v) / dt * 100
    try:
        mhz = int(open(freq_files[0]).read()) / 1e6 if freq_files else -1
    except OSError:
        mhz = -1
    top = sorted(per.items(), key=lambda x: -x[1])[:4]
    print(f"{now - t0:7.2f} {mhz:5.0f} {max(tot_f, tot_v) / dt * 100:5.1f} "
          + " ".join(f"{n}:{p:.1f}" for n, p in top if p >= 0.5), flush=True)
    prev, prev_t = cur, now
