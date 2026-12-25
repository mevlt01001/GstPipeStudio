#!/usr/bin/env python3
"""check_uses.py – the uses structure (Parnas) as declared in CMake: names, levels, no cycle; file heads.

  check_uses.py [<source root>] [--levels]      (src/ when no root is named)

Which headers a file may include is the compiler's to check: CMake writes DEPS and LIBS as a clang module map and
clang's layering check refuses the rest (cmake/module.cmake, scripts/lint.sh). This script checks what the map
cannot say:

1. Every module is declared by gps_module(<name> ... DEPS ... LIBS ...) in <folder>/CMakeLists.txt; its folder is the
   dotted name with '/' (model.padkey -> model/padkey); lint.sh finds a file's module by this rule. Inner folders
   hold no code. Its C++ files are named as Google's: lower case, '_' between words, .cc or .h.
2. DEPS name declared modules, each included by a file of the module (misc-include-cleaner makes every use a direct
   include), with no cycle; level = 1 + the highest level used (0 when it uses nothing).
3. GStreamer is a library of gst.* modules only (LIBS PkgConfig::GST), and of their headers only GST_FACES include it.
   Qt (Qt6::*) is a library of the studio's window only: qtui, ui.* and programs.gstpipestudio, and of their tests.
4. Every C++ file starts with its job line (// <file name> – <job>), its top comment ends with the license line,
   and a header is guarded as Google's: #ifndef/#define GPS_<PATH>_ right after that comment, #endif  // GPS_<PATH>_
   last (doc/session/session.h -> GPS_DOC_SESSION_SESSION_H_).
5. Every module the window uses, but for the window's own (qtui, ui.*), is used by another program too: what the
   window can do, a command line can. INTERACTIVE names the few whose rules need a
   program a person works in, which only the window is; each says why. Their rules are in modules, with tests.
"""
import os
import re
import sys

GST_LIB = "PkgConfig::GST"
GST_FACES = {"gst/base/gst.h", "gst/value/value.h"}
QT_MODULE = re.compile(r"qtui|ui\.[\w.-]+|programs\.gstpipestudio")
DECL = re.compile(r"gps_(?:module|program|plugin)\(\s*([\w.-]+)(.*?)\)", re.S)
TEST_DECL = re.compile(r"gps_test\(\s*([\w.-]+)(.*?)\)", re.S)
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.M)
KEYWORDS = ("SOURCES", "DEPS", "LIBS", "TEST_DEPS")
CXX = (".h", ".cc", ".cpp", ".cxx", ".c", ".hpp", ".hh", ".hxx")
FILE_NAME = re.compile(r"[a-z0-9_]+\.(cc|h)")
LICENSE = "// SPDX-License-Identifier: MIT"
WINDOW = "programs.gstpipestudio"
# Used by the window only: their rules need a program a person works in, over time.
INTERACTIVE = {
    "ai.handoff": "a question about the pipeline that is open in front of the user, put into an AI app",
    "commands": "which command can be given now: a running pipeline, the last validation",
    "doc.arrangement": "where the boxes were put by hand: kept while the document is open, never saved",
    "doc.hotexit": "when a backup is written: a second after the last change",
    "doc.known": "whether a file may be checked when it is opened; in a terminal the check is what was asked for",
    "doc.lookup": "the boxes that fit what is being typed over the canvas; a file is searched with grep",
    "doc.pace": "how fast each box works, in words short enough for the box",
    "doc.panechoice": "which pane below the canvas is open",
    "doc.standing": "how the pipeline in front is just then: checked, running, being checked",
    "forge.draft": "what was typed in an element's tab while other programs may write its file",
    "doc.validationschedule": "when a validation starts after an edit",
    "sight": "which part of the pipeline a view of some size shows",
    "model.stock": "the element list's groups; gps-inspect lists and searches by the same words",
}


def read(path):
    with open(path) as f:
        return f.read()


def head_problems(rel, text):
    """Rule 4 for one file; rel is its path from the source root."""
    lines = text.rstrip("\n").split("\n")
    name = os.path.basename(rel)
    found = []
    if not re.match(rf"// {re.escape(name)} – \S", lines[0]):
        found.append(f"{rel}: the first line is its job: // {name} – <job>")
    top = 0
    while top < len(lines) and lines[top].startswith("//"):
        top += 1
    if top == 0 or lines[top - 1] != LICENSE:
        found.append(f"{rel}: its top comment ends with {LICENSE}")
    if rel.endswith(".h"):
        guard = "GPS_" + re.sub(r"[^A-Z0-9]", "_", rel.upper()) + "_"
        if lines[top:top + 2] != [f"#ifndef {guard}", f"#define {guard}"] or lines[-1] != f"#endif  // {guard}":
            found.append(f"{rel}: guarded by #ifndef/#define {guard} after its top comment, #endif  // {guard} last")
    return found


def modules(root):
    found = {}
    for folder, _, files in os.walk(root):
        if "CMakeLists.txt" not in files or folder == root:
            continue
        text = read(os.path.join(folder, "CMakeLists.txt"))
        for name, rest in DECL.findall(text):
            lists, key = {k: [] for k in KEYWORDS}, None
            for word in rest.split():                # words before the first keyword: a program's executable
                if word in KEYWORDS:
                    key = word
                elif key:
                    lists[key].append(word)
            found[name] = {"folder": os.path.relpath(folder, root), "deps": lists["DEPS"], "libs": lists["LIBS"],
                           "test_deps": lists["TEST_DEPS"], "test_libs": []}
        for name, rest in TEST_DECL.findall(text):
            words = rest.split()
            libs = words[words.index("LIBS") + 1:] if "LIBS" in words else []
            if name in found:
                found[name]["test_libs"] += [w for w in libs if w not in ("DEPS", "ENV")]
    return found


def files_of(root, module):
    """(path relative to root, text) of every C++ file of a module, its tests included."""
    base = os.path.join(root, module["folder"])
    for folder, _, files in os.walk(base):
        for f in sorted(files):
            if f.endswith(CXX):
                path = os.path.join(folder, f)
                yield os.path.relpath(path, root), read(path)


def check(root):
    """(modules, problems, levels) of the tree at root."""
    mods = modules(root)
    problems = []
    by_folder = {m["folder"]: name for name, m in mods.items()}

    for name, m in mods.items():
        if m["folder"] != name.replace(".", "/"):
            problems.append(f"{name}: lives in {m['folder']}, expected {name.replace('.', '/')}")
        for key in ("deps", "test_deps"):
            for d in m[key]:
                if d not in mods:
                    problems.append(f"{name}: {key.upper()} names unknown module {d}")
        for parent in by_folder:
            if parent != m["folder"] and m["folder"].startswith(parent + "/"):
                problems.append(f"{name}: inside module {by_folder[parent]}; inner folders hold no code")
        if any(lib.startswith(GST_LIB) for lib in m["libs"]) and not name.startswith("gst."):
            problems.append(f"{name}: LIBS {GST_LIB}; GStreamer belongs to gst.* modules")
        if not QT_MODULE.fullmatch(name):
            for lib in m["libs"] + m["test_libs"]:
                if lib.startswith("Qt6::"):
                    problems.append(f"{name}: LIBS {lib}; Qt belongs to qtui, ui.* and programs.gstpipestudio")

    for name, m in mods.items():
        included = set()
        for rel, text in files_of(root, m):
            if not FILE_NAME.fullmatch(os.path.basename(rel)):
                problems.append(f"{rel}: C++ files are named <lower_case>.cc or .h")
            for inc in INCLUDE.findall(text):
                if inc.startswith("gst/") and rel.endswith(".h") and "/tests/" not in rel and rel not in GST_FACES \
                        and not os.path.exists(os.path.join(root, inc)):
                    problems.append(f"{rel}: includes <{inc}>; only {', '.join(sorted(GST_FACES))} show GStreamer")
                included.add(by_folder.get(os.path.dirname(inc)))
        problems += [f"{name}: DEPS {d}, which none of its files includes" for d in m["deps"] if d in mods and d not in included]

    for folder, _, files in os.walk(root):
        for f in sorted(files):
            if f.endswith(CXX):
                path = os.path.join(folder, f)
                problems.extend(head_problems(os.path.relpath(path, root), read(path)))

    levels, visiting = {}, set()

    def level(name):
        if name in levels:
            return levels[name]
        if name in visiting:
            problems.append(f"cycle through {name}")
            return 0
        visiting.add(name)
        used = [level(d) for d in mods[name]["deps"] if d in mods]
        visiting.discard(name)
        levels[name] = 1 + max(used) if used else 0
        return levels[name]

    for name in mods:
        level(name)

    def reached(start):
        seen, todo = set(), [start]
        while todo:
            for d in mods[todo.pop()]["deps"]:
                if d in mods and d not in seen:
                    seen.add(d)
                    todo.append(d)
        return seen

    others = set()
    for name in mods:
        if name.startswith("programs.") and name != WINDOW:
            others |= reached(name)
    if WINDOW in mods:
        for name in sorted(reached(WINDOW)):
            if QT_MODULE.fullmatch(name) or name in others:
                if name in INTERACTIVE and name in others:
                    problems.append(f"{name}: another program uses it now; take it out of INTERACTIVE")
                continue
            if name not in INTERACTIVE:
                problems.append(f"{name}: only the window uses it; give a command line program its use (K2)")
    return mods, problems, levels


def main():
    named = [a for a in sys.argv[1:] if not a.startswith("--")]
    src = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src")
    mods, problems, levels = check(named[0] if named else os.path.normpath(src))
    if "--levels" in sys.argv:
        for n in sorted(mods, key=lambda x: (levels[x], x)):
            print(f"L{levels[n]}  {n:22} uses {', '.join(mods[n]['deps']) or '-'}")
    for p in problems:
        print("PROBLEM", p)
    print(f"{len(mods)} modules, {len(problems)} problems")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
