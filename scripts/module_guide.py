#!/usr/bin/env python3
"""module_guide.py – writes docs/development/modules.md, the module guide, from what the modules say of themselves.

  module_guide.py [--check]      (--check: writes nothing; exit 1 when the page is not what the code says)

A module's job is the first sentence of its header (// <name>.h – <job>.), what it hides is the sentence after
"Secret:". Its level is check_uses.py's. A program's job is the head of its main.cc.
"""
import os
import re
import sys

import check_uses

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
PAGE = os.path.join(ROOT, "docs", "development", "modules.md")
GROUPS = [  # the folders of src/, in the order a reader needs them
    ("model", "Plain values", "What the other modules speak in: a document, a plan, caps, pads. No GStreamer, no Qt."),
    ("gst", "GStreamer", "The only modules that include its headers. Everything above them sees plain values."),
    ("engine", "Engine", "Checks, plays, measures and imports pipelines, in this process or in child processes."),
    ("doc", "Document", "A pipeline document: read, written, edited, laid out, kept and remembered."),
    ("forge", "Custom elements", "From a definition, blocks or a script to C++, and from C++ to an installed element."),
    ("ship", "Export", "A pipeline made into a library that other programs load."),
    ("ai", "AI clients", "The MCP server, and its place in the open window."),
    ("ui", "Window", "Qt Widgets. The window calls the modules above and holds none of their rules."),
    ("os", "Computer", "Files, folders, processes, the clock and the command line."),
    ("", "Shared", "Small modules that belong to no group."),
    ("programs", "Programs", "They read arguments and wire the modules; they hold no rule."),
]


def head(path):
    """The top comment of a C++ file as text, without its license line."""
    lines = []
    for line in check_uses.read(path).split("\n"):
        if not line.startswith("//") or line == check_uses.LICENSE:
            break
        lines.append(line[2:])
    return lines


def sentence(text):
    """The first sentence of text, on one line."""
    text = " ".join(text.split())
    end = re.search(r"\.(?= [A-Z(]|$)", text)
    text = text[:end.end()] if end else text
    return text[:-1] + "." if text.endswith(":") else text


def face(module, name):
    """The file that tells a module's job: its header, a program's main.cc, a plugin's plugin.cc."""
    folder = os.path.join(ROOT, "src", module["folder"])
    last = name.split(".")[-1]
    for file in (last + ".h", "main.cc", "plugin.cc"):
        if os.path.exists(os.path.join(folder, file)):
            return [os.path.join(folder, file)]
    return sorted(os.path.join(folder, f) for f in os.listdir(folder) if f.endswith(".h"))


def says(path):
    """(job, secret) of one file."""
    lines = head(path)
    plain = []                       # up to the first list or usage line: those are indented
    for line in lines:
        if line.startswith("  "):
            break
        plain.append(line)
    text = "\n".join(plain)
    job, _, secret = text.partition("Secret:")
    job = sentence(job.split("–", 1)[1])
    own = os.path.basename(os.path.dirname(path)) + ": "          # "main.cc – gps-run: runs a .conf"
    return job[len(own):] if job.startswith(own) else job, sentence(secret)


def cell(text):
    return text.replace("|", "\\|")


def guide():
    mods, _, levels = check_uses.check(os.path.join(ROOT, "src"))
    group_of = {}
    for name in mods:
        top = name.split(".")[0]
        group_of[name] = "ui" if top == "qtui" else top if any(g == top for g, _, _ in GROUPS) and "." in name else ""
    out = ["# Module guide", "",
           "Written by `scripts/module_guide.py` from the headers; do not edit it by hand.", "",
           "One module is one folder of `src/`, one CMake target and one job. What a module hides is the decision that may",
           "change without touching another module. A module uses only modules of a lower level; level 0 uses none.",
           "`scripts/check_uses.py --levels` prints who uses whom.", ""]
    for group, title, about in GROUPS:
        names = sorted(n for n in mods if group_of[n] == group)
        out += [f"## {title}", "", about, "", "| Module | Level | Job | Hides |", "|---|--:|---|---|"]
        for name in names:
            told = [says(p) for p in face(mods[name], name)]
            job = " ".join(j[:1].upper() + j[1:] for j, _ in told)
            secret = " ".join(s[:1].upper() + s[1:] for _, s in told if s)
            shown = name[len("programs."):] if group == "programs" else name
            out.append(f"| [`{shown}`](../../src/{mods[name]['folder']}) | {levels[name]} | {cell(job)} | {cell(secret) or '–'} |")
        out.append("")
    return "\n".join(out)


def main():
    text = guide()
    old = check_uses.read(PAGE) if os.path.exists(PAGE) else ""
    if "--check" in sys.argv:
        if text != old:
            print("docs/development/modules.md is not what the code says: run scripts/module_guide.py")
        return text != old
    with open(PAGE, "w") as f:
        f.write(text)
    print(f"{'the same' if text == old else 'written'}: docs/development/modules.md")
    return 0


if __name__ == "__main__":
    sys.exit(main())
