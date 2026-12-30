#!/usr/bin/env python3
"""Flintz: build and check everything with Akai's MPC Plugin SDK.   python tools/build_all.py

The 3D pages are baked separately (python tools/stomp3d/bake.py, and --page=lfo|env|more|drone; needs Blender);
tools/chassis*/ hold the results, so this needs only Pillow and numpy.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
SDK = os.path.abspath(os.environ.get("MPC_SDK") or os.path.join(PROJ, "..", ".."))


def step(title, cmd):
    print("== " + title, flush=True)
    if subprocess.call(cmd, cwd=SDK) != 0:
        sys.exit("FAILED: " + title)


py = sys.executable
build = [py, os.path.join(SDK, "tools", "build.py"), PROJ]
step("tests", [py, os.path.join(HERE, "run_tests.py")])
step("native build (parameter list for the skin)", build + ["--target", "native"])
step("skin", [py, os.path.join(HERE, "make_skin.py"), os.path.join(PROJ, "build", "params.json"), os.path.join(PROJ, "skins"),
              "--preview", os.path.join(PROJ, "docs", "skin-preview")])
step("native, arm32, arm64 + validator", build)
step("host simulator", [os.path.join(SDK, ".sdk-tools", "host_sim" + (".exe" if os.name == "nt" else "")), os.path.join(PROJ, "build", "native", "flintz.dll"), "test"])
