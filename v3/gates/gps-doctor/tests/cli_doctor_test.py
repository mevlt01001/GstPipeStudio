#!/usr/bin/env python3
# cli_doctor_test.py – gps-doctor: the check, a report with nothing private in
# it, and the usage.
# SPDX-License-Identifier: MIT
import json
import os
import subprocess
import sys
import tempfile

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
    with tempfile.TemporaryDirectory(prefix="gps-v3-doctor-") as tmp:
        env = {**os.environ, "GPS_USER_DIR": os.path.join(tmp, "user")}

        print("-- check")
        code, d = run("check", env=env)
        check(code == (0 if d.get("ready") else 1) and d["ok"] and d["minimum"] == "1.20" and d["app"] and
              d["system"] and d["arch"], f"check: {code} {d}")
        check(not d["ready"] or (d["gstreamer"].startswith("1.") and "GStreamer" in d["text"]), f"ready: {d}")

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
