#!/usr/bin/env python3
"""Turns every Q-Linked parameter of the real library while keys are played (the shared qlink_check plays no notes).
Run after tools/build_all.py:  python tools/qlink_notes.py [parameter name or index ...]"""
import json, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
HERE = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(HERE.parents[1] / "tools"))
import build as sdk_build

exe = HERE / "build" / "qlink_notes.exe"
subprocess.run(sdk_build.find_zig(None) + ["c++", "-O2", "-std=c++17", "-I", str(HERE.parents[1] / "framework"),
               str(HERE / "tools" / "qlink_notes.cpp"), "-o", str(exe)], check=True)
params = json.loads((HERE / "build" / "params.json").read_text(encoding="utf8"))["params"]
by = {p["name"]: p for p in params}
used = {v for page in json.loads((HERE / "skins" / "Q-Links.json").read_text(encoding="utf8"))["Screen Mode Q-Links"]["map"]
        for v in page["Q-Links"].values() if v >= 0}

_LOOP = "needs a recorded gesture: tests/probe.cpp turns it with one"
ALLOW = {"Vibrato Delay": "the longest delays outlast the notes played here", "Loop": _LOOP, "Loop Length": _LOOP, "Loop Level": _LOOP, "Loop Shift": _LOOP}


def value(name, v):
    """'12=0.5' for a parameter: a number from 0 to 1, or the text of a choice."""
    p = by[name]
    return "%d=%.5f" % (p["index"], p["choices"].index(v) / (len(p["choices"]) - 1) if isinstance(v, str) else v)


def around(name):
    """What has to be set before this parameter can be heard."""
    m = re.match(r"Ghost ([123]) (Reach|Level|Pan)$", name)
    if m:
        return {"Ghost " + m[1]: "Interval"}
    if name in ("Vibrato Rate", "Vibrato Delay", "Human"):
        return dict([("Vibrato", 1.0)] + ([] if name == "Vibrato Delay" else [("Vibrato Delay", 0.0)]))
    for q, others in (("Echo ", {"Echo": 0.6}), ("Hall ", {"Hall": 0.7}), ("Shimmer", {"Hall": 0.7}), ("Vowel", {"Voice": 0.8}), ("Bias", {"Tube": 0.7}),
                      ("Cabinet Mix", {"Cabinet": "Radio"}), ("Pitch Hand", {"Volume Hand": 0.8}), ("Volume Hand", {"Pitch Hand": 0.5}), ("Scale", {"Pull": 1.0}), ("Key", {"Pull": 1.0}), ("Pull", {"Volume Hand": 0.8, "Pitch Hand": 0.52})):
        if name.startswith(q):
            return others
    if name in ("Low Note", "Range", "Field Curve"):
        return {"Volume Hand": 0.8, "Pitch Hand": 0.3}
    return {}


def job(p):
    r = subprocess.run([str(exe), str(HERE / "build" / "native" / "thereminz.dll"), str(p["index"])] +
                       [value(k, v) for k, v in around(p["name"]).items()], capture_output=True, text=True)
    return r.returncode, r.stdout.strip() or "LOOK  %s: no answer (exit %d)" % (p["name"], r.returncode)


todo = [p for p in params if p["index"] in used and (len(sys.argv) < 2 or p["name"] in sys.argv[1:] or str(p["index"]) in sys.argv[1:])]
look = 0
with ThreadPoolExecutor(3) as pool:
    for code, text in pool.map(job, todo):
        why = ALLOW.get(next((k for k in ALLOW if "  %s  " % k in text), "")) if "NOWHERE" not in text else None
        print(text + (" (allowed: %s)" % why if code and why else ""), flush=True)
        look += code != 0 and not why
print("qlink_notes: %d of %d to look at" % (look, len(todo)))
sys.exit(1 if look else 0)
