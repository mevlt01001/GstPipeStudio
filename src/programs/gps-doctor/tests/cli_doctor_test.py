#!/usr/bin/env python3
# cli_doctor_test.py – gps-doctor: the check, a report with nothing private in
# it, and the usage.
# SPDX-License-Identifier: MIT
import json
import os
import subprocess
import sys
import tempfile

from clitest import at_terminal

PROGRAM = sys.argv[1]
failed = False


def check(cond, text):
    global failed
    if not cond:
        failed = True
        print("FAIL", text)


def run(*args, env=None):
    p = subprocess.run([PROGRAM, *args], capture_output=True, text=True, timeout=60, env=env)
    lines = p.stdout.splitlines()
    check(len(lines) == 1, f"{args}: one line, got {lines}")
    return p.returncode, json.loads(lines[-1]) if lines else {}


def main():
    with tempfile.TemporaryDirectory(prefix="gps-doctor-") as tmp:
        env = {**os.environ, "GPS_USER_DIR": os.path.join(tmp, "user")}

        print("-- check")
        code, d = run("check", env=env)
        check(code == (0 if d.get("ready") else 1) and d["ok"] and d["minimum"] == "1.20" and d["app"] and
              d["system"] and d["arch"], f"check: {code} {d}")
        check(not d["ready"] or (d["gstreamer"].startswith("1.") and "GStreamer" in d["text"]), f"ready: {d}")

        for part in d["missing"]:
            check(part["purpose"] and part["text"], f"what is missing says what it is for: {part}")
        check(bool(d["install"]) == any(p["command"] for p in d["missing"]), f"one command for all: {d}")
        # An empty registry: everything usual is missing, and named in one line.
        bare = {**env, "GST_PLUGIN_SYSTEM_PATH_1_0": "", "GST_PLUGIN_PATH_1_0": "", "GST_PLUGIN_PATH": "",
                "GST_REGISTRY_1_0": os.path.join(tmp, "none.reg"), "PATH": tmp}
        _, d = run("check", env=bare)
        check(d["ready"] and "sudo apt install gstreamer1.0-plugins-base gstreamer1.0-plugins-good" in d["install"] and
              d["install"].count("sudo") == 1 and "build-essential" in d["install"], f"nothing installed: {d}")

        print("-- check, for a person: words, and the command alone in its line")
        code, seen = at_terminal(PROGRAM, "check", env=bare)
        lines = seen.splitlines()
        check(code == 0 and lines[0] == f"✓ Pipelines can play here: {d['text']}." and lines[-1] == d["install"] and
              all(any(p["purpose"] in line for line in lines) for p in d["missing"]), f"in words: {code} {seen}")
        code, seen = at_terminal(PROGRAM, "check", "--json", env=bare)
        check(json.loads(seen) == d, f"--json in a terminal: {seen}")
        code, seen = at_terminal(PROGRAM, "chek", env=env)
        check(code == 2 and seen.startswith("gps-doctor check ") and seen.count("\n") == 1, f"a slip: {code} {seen}")

        print("-- report: nothing private")
        home = os.path.expanduser("~")
        log = os.path.join(tmp, "log.txt")
        with open(log, "w") as f:
            f.write(f"opened {home}/cams/a.conf\nsecond line\n")
        code, r = run("report", "--title", "Run fails", "--action", f"pressed Run in {home}/x", "--log", log, env=env)
        check(code == 0 and r["title"] == "Run fails" and r["url"].startswith("https://github.com/"), f"report: {r}")
        check(home not in r["body"] and "~/cams/a.conf" in r["body"] and "second line" in r["body"] and
              "pressed Run in ~/x" in r["body"], f"private: {r['body']}")
        code, r = run("report", "--log", os.path.join(tmp, "none"), env=env)
        check(code == 1 and "cannot read" in r["error"], f"no log: {r}")

        print("-- usage")
        for args in ([], ["what"], ["check", "x"], ["report", "--title"], ["report", "--what", "x"]):
            code, d = run(*args, env=env)
            check(code == 2 and "gps-doctor check" in d.get("error", ""), f"usage {args}: {d}")
    print("cli_doctor_test:", "FAILED" if failed else "passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
