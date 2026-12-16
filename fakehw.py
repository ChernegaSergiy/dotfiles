#!/usr/bin/env python3
"""Fake hardware for the screenshot session.

Writes the files the patched slstatus and dwm-greeter read under /tmp/fakesys,
once per 0.25 s, from the values in /tmp/fakesys/scene.json:

  rx, tx    network speed in bytes per second
  cpu       CPU load in percent
  ram       used RAM in GiB
  bat       battery capacity in percent
  status    battery status, e.g. "Discharging"
"""
import json, os, random, time

ROOT = "/tmp/fakesys"
NET = ROOT + "/sys/class/net/wlo1/statistics"
BAT = ROOT + "/sys/class/power_supply/BAT0"
PROC = ROOT + "/proc"
TOTAL_KB = 16163916  # a 16 GB laptop: MemTotal shows as 15G

for d in (NET, BAT, PROC):
    os.makedirs(d, exist_ok=True)

def put(path, text):
    tmp = path + ".tmp"
    with open(tmp, "w") as f:
        f.write(text)
    os.replace(tmp, path)

rx = 7_312_455_120
tx = 912_337_004
busy = 1_000_000
idle = 9_000_000
last = time.monotonic()
while True:
    try:
        with open(ROOT + "/scene.json") as f:
            s = json.load(f)
    except (OSError, ValueError):
        s = {}
    now = time.monotonic()
    dt = now - last
    last = now
    # a little jitter so neighbouring seconds differ, as on a real link
    rx += int(s.get("rx", 1500) * dt * random.uniform(0.97, 1.03))
    tx += int(s.get("tx", 600) * dt * random.uniform(0.97, 1.03))
    ticks = 100 * 8 * dt  # 8 CPUs, 100 ticks per second each
    cpu = s.get("cpu", 4) / 100
    busy += int(ticks * cpu)
    idle += int(ticks * (1 - cpu))
    put(NET + "/rx_bytes", f"{rx}\n")
    put(NET + "/tx_bytes", f"{tx}\n")
    put(PROC + "/stat", f"cpu  {busy} 0 0 {idle} 0 0 0 0 0 0\n")
    used_kb = int(s.get("ram", 2.4) * 1048576)
    free_kb = TOTAL_KB - used_kb - 1_500_000
    put(PROC + "/meminfo",
        f"MemTotal:       {TOTAL_KB} kB\n"
        f"MemFree:        {free_kb} kB\n"
        f"MemAvailable:   {free_kb + 1_500_000} kB\n"
        f"Buffers:        200000 kB\n"
        f"Cached:         1500000 kB\n"
        f"SwapCached:          0 kB\n"
        f"Shmem:          200000 kB\n"
        f"SReclaimable:        0 kB\n")
    put(BAT + "/capacity", f"{s.get('bat', 80)}\n")
    put(BAT + "/status", s.get("status", "Discharging") + "\n")
    time.sleep(0.25)

