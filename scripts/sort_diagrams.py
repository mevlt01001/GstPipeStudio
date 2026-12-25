#!/usr/bin/env python3
"""sort_diagrams.py – puts the folders, files and arrows of PlantUML diagrams in the order of their names.

    scripts/sort_diagrams.py <diagram.puml>...

clang-uml reads the files in the order the file system lists them, which is another on every computer. Class diagrams
stay as they are: each is read from one file. scripts/diagrams.sh calls this.
"""

import re
import sys

OPENS = re.compile(r'(?:package|folder|file) [\["]([^\]"]*)[\]"] as (C_\d+)( \{)?$')
ARROW = re.compile(r"(C_\d+) \S+ (C_\d+)$")


def entries(lines, names, folder):
    """The entries up to the closing brace, by name; lines (its last is the next) is used up to there."""
    found = []
    while lines and (opens := OPENS.match(lines[-1])):
        text = [lines.pop()]
        name = f"{folder}/{opens[1]}"
        names[opens[2]] = name
        if opens[3]:
            text += entries(lines, names, name) + [lines.pop()]
        found.append((name, text))
    return [line for _, text in sorted(found) for line in text]


def sort(text):
    lines = text.split("\n")[::-1]
    out = [lines.pop()]  # @startuml
    if not lines or not OPENS.match(lines[-1]):
        return text
    names = {}
    out += entries(lines, names, "")
    arrows = []
    while lines and (joins := ARROW.match(lines[-1])):
        arrows.append((names[joins[1]], names[joins[2]], lines.pop()))
    return "\n".join(out + [line for *_, line in sorted(arrows)] + lines[::-1])


for path in sys.argv[1:]:
    with open(path, encoding="utf-8") as file:
        diagram = file.read()
    with open(path, "w", encoding="utf-8") as file:
        file.write(sort(diagram))
