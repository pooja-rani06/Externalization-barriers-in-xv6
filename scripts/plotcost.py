import re, sys
pat = re.compile(r"COST kb=(\d+) out_ticks=(\d+) out_reps=(\d+) in_ticks=(\d+) in_reps=(\d+) in_bytes=(\d+) want=(\d+) leak=(\d+) xbfail=(\d+)")
rows = []
for line in open(sys.argv[1] if len(sys.argv) > 1 else "evidence/costtest_raw.log"):
    m = pat.search(line)
    if m:
        rows.append(tuple(map(int, m.groups())))
if not rows:
    sys.exit("no COST lines found")
print("kb   out_t/op  in_t/op  accepted%  leak")
for kb, o, orp, i, irp, b, want, lk, xf in rows:
    print(f"{kb:3d} {o/orp:9.2f} {i/irp:8.2f} {100*b/want:8.0f}%  {lk}")
try:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
except ImportError:
    sys.exit("matplotlib missing (table above is still valid)")
kb = [r[0] for r in rows]
fig, ax = plt.subplots(2, 1, figsize=(7, 7), sharex=True)
ax[0].plot(kb, [r[1] / r[2] for r in rows], "o-", label="outside")
ax[0].plot(kb, [r[3] / r[4] for r in rows], "s-", label="inside speculation (xbegin+write+xabort)")
ax[0].set_ylabel("ticks per write (1 tick ~ 0.1 s)"); ax[0].legend(); ax[0].grid(True)
ax[1].plot(kb, [100 * r[5] / r[6] for r in rows], "s-", color="C1")
ax[1].set_ylabel("% of bytes accepted inside (min over reps)")
ax[1].set_xlabel("file size (KB)"); ax[1].grid(True)
fig.suptitle("Write cost vs size, inside vs outside a speculation")
fig.savefig("evidence/cost_graph.png", dpi=150)
print("saved evidence/cost_graph.png")
