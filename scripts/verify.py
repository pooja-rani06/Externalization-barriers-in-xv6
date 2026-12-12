#!/usr/bin/env python3
"""Clean-boot regression: runs every test on CPUS=1 and CPUS=3, N rounds."""
import re, subprocess, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "agent"))
from bridge import Xv6Bridge, BridgeError

WANT = re.compile(r"\(want ([^)]*)\)")
# name, command, timeout, min "(want" count, strict on 3 CPUs?
TESTS = [("spectest", "spectest", 60, 7, True),
         ("shadowtest", "shadowtest", 60, 8, False),
         ("outputtest", "outputtest", 60, 5, False),
         ("committest", "committest", 60, 14, False),
         ("commitbig", "commitbig", 180, 0, True),
         ("usertests", "usertests -q", 1500, 0, True)]

def bad_wants(out):
    bad = []
    for line in out.splitlines():
        pos = 0
        for m in WANT.finditer(line):
            seg, pos = line[pos:m.start()], m.end()
            w = m.group(1).split()[0].rstrip(":")
            toks = [t for t in re.split(r"[\s=:,]+", seg) if t]
            if w not in toks[-3:]:
                bad.append(line.strip())
    return bad

def check(name, out, cpus, minw, smp_strict):
    f = []
    if "panic" in out:
        f.append("kernel panic")
    if name == "outputtest" and "A-GHOST" in out:
        f.append("A-GHOST leaked to console")
    strict = cpus == 1 or smp_strict
    if name == "commitbig":
        rows = [l for l in out.splitlines() if l.startswith("CB ")]
        if len(rows) < 8 or any("ALL-OR-NOTHING" not in l for l in rows):
            f.append("commitbig rows missing or BAD")
    elif name == "usertests":
        if "ALL TESTS PASSED" not in out:
            f.append("usertests did not pass")
    elif strict:
        if len(WANT.findall(out)) < minw:
            f.append("too few result lines")
        f += ["mismatch: " + b for b in bad_wants(out)]
        if name == "outputtest" and "B-HELD" not in out:
            f.append("held console line never released")
    return f

def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 3
    summary, failed = [], 0
    for r in range(1, rounds + 1):
        for cpus in (1, 3):
            br = Xv6Bridge(ROOT, rawlog=f"/tmp/verify_r{r}_cpu{cpus}.log", cpus=cpus)
            try:
                br.start()
                for name, cmd, to, minw, ss in TESTS:
                    try:
                        out = br.run(cmd, timeout=to)
                        f = check(name, out, cpus, minw, ss)
                    except BridgeError as e:
                        f = ["bridge: " + str(e)[:120]]
                    line = f"round {r} cpus={cpus} {name:11s} " + ("PASS" if not f else "FAIL " + "; ".join(f))
                    failed += bool(f)
                    summary.append(line); print(line, flush=True)
            finally:
                br.stop()
        for args in ([], ["--approve"]):
            p = subprocess.run(["python3", "agent/agent.py", "demo"] + args, cwd=ROOT,
                               capture_output=True, text=True, timeout=600)
            ok = "ALL CHECKS PASSED" in p.stdout
            line = f"round {r} agent demo {' '.join(args):9s} " + ("PASS" if ok else "FAIL")
            failed += not ok
            summary.append(line); print(line, flush=True)
    verdict = "VERIFY: ALL PASSED" if not failed else f"VERIFY: {failed} FAILURES"
    print(verdict)
    (ROOT / "evidence").mkdir(exist_ok=True)
    (ROOT / "evidence" / "verify_summary.txt").write_text("\n".join(summary + [verdict]) + "\n")
    sys.exit(1 if failed else 0)

main()
