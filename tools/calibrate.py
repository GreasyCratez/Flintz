#!/usr/bin/env python3
"""calibrate.py - set the programs' Level so that they are about equally loud (kLevels in src/Flintz.cpp): builds the native
library, runs briefs/level_check.exe, moves each Level, and again. MIT, (c) 2026 GreasyCratez."""
import os, re, shutil, subprocess, sys
PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SDK = os.path.abspath(os.path.join(PROJ, "..", ".."))
SRC = os.path.join(PROJ, "src", "Flintz.cpp")
for turn in range(int(sys.argv[1]) if len(sys.argv) > 1 else 1):
    subprocess.check_call([sys.executable, os.path.join(SDK, "tools", "build.py"), PROJ, "--target", "native"], cwd=SDK, stdout=subprocess.DEVNULL)
    dll = shutil.copy(os.path.join(PROJ, "build", "native", "flintz.dll"), os.path.join(PROJ, "build", "levels.dll"))
    text = subprocess.run([os.path.join(SDK, "briefs", "level_check.exe"), dll], capture_output=True, text=True).stdout
    rows = [re.match(r"(.+?)\s+pluck\s+([+-][\d.]+) dB\s+pad\s+([+-][\d.]+) dB\s+peak\s+([\d.]+)", l) for l in text.splitlines()]
    rows = [r for r in rows if r and not r.group(1).startswith("(")]
    s = open(SRC, encoding="utf-8").read()
    m = re.search(r"kLevels\[kPrograms\] = \{([^}]*)\}", s)
    lv = [int(x) for x in m.group(1).split(",")]
    bad = 0
    for i, r in enumerate(rows):
        name, a, b, pk = r.group(1).strip(), float(r.group(2)), float(r.group(3)), float(r.group(4))
        if name == "Transparent":
            continue
        d = .5 - (max(a, b) + min(a, b)) / 2 if abs(a - b) < 5 else 2.0 - max(a, b)
        if pk > .85:
            d = min(d, -2.5)
        if a > 3.5 or b > 3.5 or a < -4.5 or b < -4.5 or pk >= .9:
            bad += 1
        if abs(d) > .8 or pk > .88:
            lv[i] = max(8, min(100, int(round(lv[i] * 10 ** (d / 40)))))
    print("turn %d: %d programs outside; %s" % (turn, bad, text.splitlines()[-1]))
    s = s[:m.start(1)] + ", ".join(map(str, lv)) + s[m.end(1):]
    open(SRC, "w", encoding="utf-8", newline="\n").write(s)
    if not bad and turn:
        break
