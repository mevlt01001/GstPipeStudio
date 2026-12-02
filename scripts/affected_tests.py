#!/usr/bin/env python3
"""affected_tests.py – the tests a change reaches, and nothing else.

A changed file belongs to the CMake targets that build it (a header to the targets of its module). Every target that
depends on one of those, directly or through others, is reached too; what they depend on is not. A test is reached
when it runs a reached target, covers one (the "covers:<target>" label of gps_test_covers) or runs a changed script.
A folder's CMakeLists.txt reaches the targets built from that folder; the top one, cmake/ and external/ reach all.
The governance checks always run: they take seconds and guard the rules this relies on.

    scripts/affected_tests.py [--build DIR] [--base REF] [--run] [-j N] [file ...]

Without files it takes the working tree's changes against --base (default HEAD), untracked files included.
The target graph comes from CMake's file API (it reconfigures the build once to ask for it), the tests from ctest.
"""
import argparse
import glob
import json
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EVERYTHING = re.compile(r"^CMakeLists\.txt$|^cmake/|^external/")  # changes every target can see
ALWAYS = re.compile(r"^governance\.")


def changed_files(base):
    git = ["git", "-C", ROOT]
    tracked = subprocess.run(git + ["diff", "--name-only", base], capture_output=True, text=True, check=True).stdout
    untracked = subprocess.run(git + ["ls-files", "--others", "--exclude-standard"], capture_output=True, text=True, check=True).stdout
    return sorted({f for f in (tracked + untracked).splitlines() if f})


def codemodel(build):
    query = os.path.join(build, ".cmake", "api", "v1", "query", "codemodel-v2")
    replies = os.path.join(build, ".cmake", "api", "v1", "reply")
    if not glob.glob(os.path.join(replies, "index-*.json")):
        os.makedirs(os.path.dirname(query), exist_ok=True)
        open(query, "a").close()
        subprocess.run(["cmake", build], capture_output=True, check=True)
    index = json.load(open(sorted(glob.glob(os.path.join(replies, "index-*.json")))[-1]))
    model = json.load(open(os.path.join(replies, index["reply"]["codemodel-v2"]["jsonFile"])))
    targets = {}
    for t in model["configurations"][0]["targets"]:
        data = json.load(open(os.path.join(replies, t["jsonFile"])))
        targets[data["id"]] = {
            "name": data["name"],
            "sources": {s["path"] for s in data.get("sources", [])},
            "deps": {d["id"] for d in data.get("dependencies", [])},
            "artifacts": {os.path.normpath(os.path.join(build, a["path"])) for a in data.get("artifacts", [])},
        }
    return targets


def tests(build):
    out = subprocess.run(["ctest", "--show-only=json-v1"], cwd=build, capture_output=True, text=True, check=True).stdout
    found = []
    for t in json.loads(out).get("tests", []):
        labels = []
        for p in t.get("properties", []):
            if p["name"] == "LABELS":
                labels = p["value"]
        found.append({"name": t["name"], "command": t.get("command", []), "labels": labels})
    return found


def owners(path, targets):
    """The targets that build a file: by their sources, or a header by the sources of its module."""
    direct = {i for i, t in targets.items() if path in t["sources"]}
    if direct:
        return direct
    if os.path.basename(path) == "CMakeLists.txt":  # a folder's build file: the targets built from that folder
        folder = os.path.dirname(path)
        return {i for i, t in targets.items() if any(s.startswith(folder + "/") for s in t["sources"])}
    root = path.split("/include/")[0] if "/include/" in path else os.path.dirname(path)
    return {i for i, t in targets.items() if any(s.startswith(root + "/") for s in t["sources"])}


def reached(start, targets):
    users = {i: set() for i in targets}
    for i, t in targets.items():
        for d in t["deps"]:
            users.setdefault(d, set()).add(i)
    seen, pending = set(start), list(start)
    while pending:
        for u in users.get(pending.pop(), ()):
            if u not in seen:
                seen.add(u)
                pending.append(u)
    return seen


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("files", nargs="*", help="changed files, relative to the repository (default: from git)")
    ap.add_argument("--build", default=os.path.join(ROOT, "build-docker-deepstream"))
    ap.add_argument("--base", default="HEAD", help="what the working tree is compared with")
    ap.add_argument("--run", action="store_true", help="run the tests with ctest instead of listing them")
    ap.add_argument("-j", type=int, default=2, help="parallel tests when running")
    args = ap.parse_args()

    files = args.files or changed_files(args.base)
    targets = codemodel(args.build)
    all_tests = tests(args.build)
    if any(EVERYTHING.search(f) for f in files):
        chosen = [t["name"] for t in all_tests]
        why = "a build file changed: every test"
    else:
        start = set().union(*(owners(f, targets) for f in files)) if files else set()
        hit = reached(start, targets)
        names = {targets[i]["name"] for i in hit}
        artifacts = set().union(*(targets[i]["artifacts"] for i in hit)) if hit else set()
        changed = {os.path.normpath(os.path.join(ROOT, f)) for f in files}
        chosen = []
        for t in all_tests:
            command = [os.path.normpath(c) for c in t["command"]]
            covers = {l.split(":", 1)[1] for l in t["labels"] if l.startswith("covers:")}
            if ALWAYS.search(t["name"]) or (command and command[0] in artifacts) or covers & names or changed & set(command):
                chosen.append(t["name"])
        why = f"{len(files)} changed files, {len(start)} owning targets, {len(hit)} reached"
    print(f"# {why}; {len(chosen)} of {len(all_tests)} tests", file=sys.stderr)
    if not args.run:
        print("\n".join(chosen))
        return 0
    if not chosen:
        return 0
    pattern = "^(" + "|".join(re.escape(n) for n in chosen) + ")$"
    return subprocess.run(["ctest", "-R", pattern, "--output-on-failure", "-j", str(args.j)], cwd=args.build).returncode


if __name__ == "__main__":
    sys.exit(main())
