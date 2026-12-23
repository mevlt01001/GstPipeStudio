#!/usr/bin/env python3
# cli_project_test.py – gps-project: a new project, a pipeline recorded and
# forgotten, the user's list, and the usage.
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


def main():
    with tempfile.TemporaryDirectory(prefix="gps-v3-project-") as tmp:
        env = {**os.environ, "GPS_USER_DIR": os.path.join(tmp, "user")}  # not the real user's folders

        def run(*args):
            p = subprocess.run([PROGRAM, *args], capture_output=True, text=True, timeout=30, env=env)
            lines = p.stdout.splitlines()
            check(len(lines) == 1, f"{args}: one line, got {lines} {p.stderr[-500:]}")
            return p.returncode, json.loads(lines[-1]) if lines else {}

        folder = os.path.join(tmp, "cams")
        print("-- new: the folder, its main pipeline, its file; remembered")
        code, made = run("new", folder)
        check(code == 0 and made["name"] == "cams" and made["confs"] == [{"file": "cams.conf", "templates": {}}] and
              os.path.exists(os.path.join(folder, "cams.conf")), f"new: {made}")
        code, again = run("new", folder)
        check(code == 1 and "already" in again["error"], f"not twice: {again}")
        code, listed = run("list")
        check(code == 0 and listed["projects"] == [os.path.join(folder, "cams.gpsproj")], f"list: {listed}")

        print("-- record: a pipeline and the templates it uses")
        os.makedirs(os.path.join(folder, "templates"))
        with open(os.path.join(folder, "templates", "rig.conf"), "w") as f:
            f.write("[gstpipestudio]\nversion=1\nname=rig\nrevision=3\n\n[element:v]\nfactory=videotestsrc\n")
        side = os.path.join(folder, "side.conf")
        with open(side, "w") as f:
            f.write("[gstpipestudio]\nversion=1\n\n[template:rig#1]\ntemplate=rig\n")
        code, recorded = run("record", side)
        confs = {c["file"]: c["templates"] for c in recorded.get("confs", [])}
        check(code == 0 and confs.get("side.conf") == {"rig": 3} and recorded["templates"] == {"rig": 3},
              f"record: {recorded}")
        code, using = run("using", "rig")
        check(code == 0 and using["projects"] == [os.path.join(folder, "cams.gpsproj")], f"using: {using}")
        code, shown = run("show", folder)
        check(code == 0 and shown == recorded, f"show: {shown}")

        print("-- forget, and what is not part of a project")
        code, left = run("forget", side)
        check(code == 0 and [c["file"] for c in left["confs"]] == ["cams.conf"], f"forget: {left}")
        code, none = run("forget", side)
        check(code == 1 and "not in its project" in none["error"], f"twice: {none}")
        alone = os.path.join(tmp, "alone.conf")
        open(alone, "w").write("[gstpipestudio]\nversion=1\n")
        code, outside = run("record", alone)
        check(code == 1 and "not part of a project" in outside["error"], f"outside: {outside}")

        print("-- add: one more pipeline; remove: to the trash")
        code, added = run("add", folder, "night")
        night = os.path.join(folder, "night.conf")
        check(code == 0 and night in added["pipelines"] and os.path.join(folder, "templates", "rig.conf") in added["copies"],
              f"add: {added}")
        code, bad = run("add", folder, "night")
        check(code == 1 and "already" in bad["error"], f"add twice: {bad}")
        code, left = run("remove", night)
        check(code == 0 and night not in left["pipelines"] and not os.path.exists(night), f"remove: {left}")

        print("-- usage")
        for args in ([], ["new"], ["what", folder], ["list", "x"]):
            code, d = run(*args)
            check(code == 2 and "gps-project new" in d.get("error", ""), f"usage {args}: {d}")
    print("cli_project_test:", "FAILED" if failed else "passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
