#!/usr/bin/env python3
"""What the window can use, the command line can: an element of one's own, installed, is there for every program that
knows elements. And every program explains itself: --help and --version, by the name it was called."""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

BIN = sys.argv[1]
checks = failures = 0


def check(ok, what):
    global checks, failures
    checks += 1
    if not ok:
        failures += 1
        print(f"FAIL {what}")


def main():
    folder = tempfile.mkdtemp(prefix="gps-own-")
    env = {**os.environ, "GPS_USER_DIR": folder + "/user", "GST_REGISTRY_1_0": folder + "/registry.bin"}

    def run(program, *args):
        p = subprocess.run([os.path.join(BIN, program), *args], capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=100, env=env)
        lines = p.stdout.splitlines()
        return p.returncode, json.loads(lines[-1]) if lines else {}

    try:
        print("-- an element of one's own: made, installed")
        definition = os.path.join(folder, "own.json")
        with open(definition, "w") as f:
            json.dump({"id": "gpsown", "longName": "Own", "description": "A test's.",
                       "ports": [{"name": "sink", "capsPreset": "VideoRaw", "capsDetail": "RGBA"},
                                 {"name": "src", "direction": "Src", "capsPreset": "VideoRaw", "capsDetail": "RGBA"}]}, f)
        for args in (["new", definition], ["build", "gpsown"], ["install", "gpsown"]):
            code, d = run("gps-element", *args)
            check(code == 0 and d["status"] == "ok", f"{args}: {d.get('message')}")

        print("-- a value it keeps, and a function: played, each element its own")
        script = os.path.join(folder, "own.gps")
        with open(script, "w") as f:
            f.write("count = 0\n\ndef clear(p):\n    p.r = 0\n\ndef twice(x):\n    return x * 2\n\n"
                    "on frame(f):\n    count += 1\n    for p in f.pixels():\n        clear(p)\n"
                    "    print(\"twice\", twice(count))\n")
        for args in (["set-script", "gpsown", script], ["analyze", "gpsown"], ["build", "gpsown"], ["install", "gpsown"]):
            code, d = run("gps-element", *args)
            check(code == 0 and d["status"] == "ok", f"{args}: {d}")
        code, d = run("gps-element", "try", "gpsown")
        check(code == 0 and d["meanBefore"][0] > 0 and d["meanAfter"][0] == 0 and d["meanAfter"][1:] == d["meanBefore"][1:], f"try: {d}")
        two = os.path.join(folder, "two.conf")
        run("gps-import", "--output", two, "videotestsrc num-buffers=3 ! gpsown ! gpsown ! fakesink")
        p = subprocess.run([os.path.join(BIN, "gps-run"), two], capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60, env=env)
        said = [line for line in (p.stdout + p.stderr).splitlines() if line.startswith("twice ")]
        check(said == ["twice 2", "twice 2", "twice 4", "twice 4", "twice 6", "twice 6"], f"each keeps its own: {said}")

        print("-- what a detector found: only the persons' places turn black")
        with open(os.path.join(folder, "hide.json"), "w") as f:
            json.dump({"id": "gpshide", "longName": "Hide", "archetype": "VideoFilter",
                       "ports": [{"name": "sink", "direction": "Sink", "capsPreset": "VideoRaw", "capsDetail": "RGBA"},
                                 {"name": "src", "direction": "Src", "capsPreset": "VideoRaw", "capsDetail": "RGBA"}]}, f)
        hide = os.path.join(folder, "hide.gps")
        with open(hide, "w") as f:
            f.write("def black(p):\n    p.r = 0\n    p.g = 0\n    p.b = 0\n\n"
                    "on frame(f):\n    for o in f.objects():\n        if o.label == \"person\" and o.confidence > 0.5 and f.found == 3:\n"
                    "            for p in o.pixels():\n                black(p)\n")
        for args in (["new", f.name.replace("hide.gps", "hide.json")], ["set-script", "gpshide", hide], ["build", "gpshide"], ["install", "gpshide"]):
            code, d = run("gps-element", *args)
            check(code == 0 and d["status"] == "ok", f"{args}: {d}")
        code, d = run("gps-element", "try", "gpshide")
        # Two persons: 14% x 50% and 11% x 40% of the picture, some of it black already, or one before the other.
        check(code == 0 and 5 < d["changedPercent"] < 11.5 and "pretend detector" in d["summary"], f"try: {d}")
        check(all(after < before for before, after in zip(d["meanBefore"], d["meanAfter"])), f"darker: {d}")

        print("-- a mirror, and a list that remembers: the picture changes as written")
        with open(os.path.join(folder, "mirror.json"), "w") as f:
            json.dump({"id": "gpsmirror", "longName": "Mirror", "archetype": "VideoFilter",
                       "ports": [{"name": "sink", "direction": "Sink", "capsPreset": "VideoRaw", "capsDetail": "RGBA"},
                                 {"name": "src", "direction": "Src", "capsPreset": "VideoRaw", "capsDetail": "RGBA"}]}, f)
        mirror = os.path.join(folder, "mirror.gps")
        with open(mirror, "w") as f:
            f.write("seen = []\n\ndef keep(v, x):\n    v.append(x)\n    while len(v) > 3:\n        v.pop(0)\n\n"
                    "on frame(f):\n    for p in f.pixels():\n"
                    + "".join(f"        p.{c} = f.original(f.width - 1 - p.x, p.y).{c}\n" for c in "rgb")
                    + "    for i in range(5):\n        keep(seen, i)\n"
                    # Right only when the list holds 2, 3, 4 and says so in every way: then nothing more is changed.
                    "    if len(seen) != 3 or sum(seen) != 9 or seen[0] != 2 or seen[-1] != 4 or 1 in seen or 3 not in seen "
                    "or max(seen) != 4 or seen[9] != 0:\n"
                    "        for p in f.pixels():\n            p.r = 0\n")
        for args in (["new", mirror.replace(".gps", ".json")], ["set-script", "gpsmirror", mirror], ["build", "gpsmirror"], ["install", "gpsmirror"]):
            code, d = run("gps-element", *args)
            check(code == 0 and d["status"] == "ok", f"{args}: {d}")
        code, d = run("gps-element", "try", "gpsmirror")
        check(code == 0 and d["changedPercent"] > 50, f"try: {d}")  # other places,
        check(all(abs(a - b) < 0.001 for a, b in zip(d["meanBefore"], d["meanAfter"])), f"the same colours: {d}")

        print("-- in a pipeline: checked, played, measured, imported, listed, shipped")
        conf = os.path.join(folder, "p.conf")
        code, d = run("gps-import", "--output", conf, "videotestsrc num-buffers=3 ! gpsown ! fakesink")
        check(code == 0 and d["elements"] == 3, f"gps-import: {d}")
        code, d = run("gps-check", conf)
        check(d["status"] == "ok", f"gps-check: {d.get('message')}")
        code, d = run("gps-run", conf)
        check(code == 0 and d["status"] == "eos", f"gps-run: {d}")
        code, d = run("gps-monitor", conf)
        check(code == 0 and d["status"] == "eos", f"gps-monitor: {d}")
        code, d = run("gps-inspect", "element", "gpsown")
        check("error" not in d, f"gps-inspect element: {d.get('error')}")
        code, d = run("gps-inspect", "list", "--text", "gpsown")
        check([f["factory"] for f in d["elements"]] == ["gpsown"], f"gps-inspect list: {d}")
        code, d = run("gps-ship", conf, "own", os.path.join(folder, "out"))
        check(code == 0, f"gps-ship: {d.get('message')}")
        check(os.path.isfile(os.path.join(folder, "out/plugins/libgstgpsown.so")), "gps-ship takes it along")

        print("-- as a gst-launch command: with the line that makes GStreamer find it")
        p = subprocess.run([os.path.join(BIN, "gps-edit"), "launch", conf], capture_output=True, text=True, timeout=60, env=env)
        line = next((l for l in p.stderr.splitlines() if l.startswith("  export ")), "")
        check(p.returncode == 0 and "Your own elements in it: gpsown. " in p.stderr and line, f"launch: {p.stdout} {p.stderr}")
        for before, works in (("", False), (line, True)):
            typed = subprocess.run(["bash", "-c", before + "\n" + p.stdout], capture_output=True, text=True, timeout=60, env=env)
            check((typed.returncode == 0) == works, f"typed behind {before!r}: {typed.returncode} {typed.stderr[-300:]}")
        plain = os.path.join(folder, "plain.conf")
        run("gps-import", "--output", plain, "videotestsrc num-buffers=3 ! fakesink")
        p = subprocess.run([os.path.join(BIN, "gps-edit"), "launch", plain], capture_output=True, text=True, timeout=60, env=env)
        check(p.returncode == 0 and "export" not in p.stderr, f"none of one's own: {p.stderr}")

        print("-- --help and --version, by the name it was called")
        for program in ("check", "doctor", "edit", "element", "import", "inspect", "mcp", "monitor", "project", "run", "ship"):
            link = os.path.join(folder, f"gps-{program}-mine")
            os.symlink(os.path.join(os.path.realpath(BIN), f"gps-{program}"), link)
            p = subprocess.run([link, "--help"], capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=30, env=env)
            check(p.returncode == 0 and p.stdout.startswith(f"Usage: gps-{program}-mine ") and ("Exit: 0 " in p.stdout or program == "mcp") and not p.stderr
                  and max(map(len, p.stdout.splitlines())) <= 90, f"gps-{program} --help: {p.returncode} {p.stdout[:80]} {p.stderr[:80]}")
            p = subprocess.run([link, "--version"], capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=30, env=env)
            check(p.returncode == 0 and re.fullmatch(rf"gps-{program}-mine [0-9.]+ \(GStreamer 1[.][0-9.]+\)\n", p.stdout) and not p.stderr,
                  f"gps-{program} --version: {p.returncode} {p.stdout} {p.stderr[:80]}")
    finally:
        shutil.rmtree(folder)
    print(f"cli_own_test: {checks} checks, {failures} failures")
    sys.exit(1 if failures else 0)


main()
