"""Runs the probe's tests side by side, then the CPU alone.   python tools/probe_all.py [test ...]"""
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

root = Path(__file__).resolve().parents[1]
for d in ("build/demos", "build/tmp"):
    (root / d).mkdir(parents=True, exist_ok=True)
tests = sys.argv[1:] or ["tune", "pull", "clicks", "alias", "lift", "order", "loop", "feedback", "blocks", "rates", "coupling", "screen", "parts", "bank", "stress", "state"]


def run(name):
    t = time.time()
    r = subprocess.run([str(root / "build/probe.exe"), name], cwd=root, capture_output=True, text=True, encoding="utf-8", errors="replace")
    return name, r.returncode, r.stdout + r.stderr, time.time() - t


bad = 0
with ThreadPoolExecutor(3) as pool:
    for name, code, text, secs in pool.map(run, tests):
        print("== %s: %s in %.0f s" % (name, "ok" if code == 0 else "FAILED", secs))
        print("\n".join(line for line in text.splitlines() if "all checks passed" not in line))
        bad += code != 0
if not sys.argv[1:]:
    print(run("speed")[2])                                 # alone, or the numbers mean nothing
print("probe_all: %s" % ("PASS" if not bad else "%d FAILED" % bad))
sys.exit(bad)
