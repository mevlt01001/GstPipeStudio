#!/usr/bin/env python3
"""check_uses.py – the uses structure of v3 (Parnas): who may use whom, checked from the code.

  check_uses.py <v3-root> [--levels]

1. Every module is declared by gps_module(<name> ... DEPS ...) in <folder>/CMakeLists.txt; its folder is the
   dotted name with '/' (model.padkey -> model/padkey). Inner folders hold no code.
2. A module's files include only its own headers and those of the modules in its DEPS.
3. The DEPS have no cycle; level = 1 + the highest level used (0 when it uses nothing).
4. GStreamer headers (<gst/...>) appear only in gst.* modules' .cpp files and in the headers listed in GST_FACES.
"""
import os
import re
import sys

GST_FACES = {"gst/base/gst.h", "gst/value/value.h"}
DECL = re.compile(r"gps_(?:module|program|plugin)\(\s*([\w.-]+)(.*?)\)", re.S)
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.M)


def modules(root):
    found = {}
    for folder, _, files in os.walk(root):
        if "CMakeLists.txt" not in files or folder == root:
            continue
        text = open(os.path.join(folder, "CMakeLists.txt")).read()
        for name, rest in DECL.findall(text):
            words = rest.split()
            deps = []
            if "DEPS" in words:
                for w in words[words.index("DEPS") + 1:]:
                    if w in ("SOURCES", "LIBS"):
                        break
                    deps.append(w)
            found[name] = {"folder": os.path.relpath(folder, root), "deps": deps}
    return found


def main():
    root = sys.argv[1]
    mods = modules(root)
    problems = []
    by_folder = {m["folder"]: name for name, m in mods.items()}

    for name, m in mods.items():
        if m["folder"] != name.replace(".", "/"):
            problems.append(f"{name}: lives in {m['folder']}, expected {name.replace('.', '/')}")
        for d in m["deps"]:
            if d not in mods:
                problems.append(f"{name}: DEPS names unknown module {d}")
        for parent in by_folder:
            if parent != m["folder"] and m["folder"].startswith(parent + "/"):
                problems.append(f"{name}: inside module {by_folder[parent]}; inner folders hold no code")

    for name, m in mods.items():
        allowed = {name, *m["deps"]}
        base = os.path.join(root, m["folder"])
        for folder, _, files in os.walk(base):
            for f in files:
                if not f.endswith((".h", ".cpp")):
                    continue
                path = os.path.join(folder, f)
                rel = os.path.relpath(path, root)
                is_test = "/tests/" in "/" + os.path.relpath(path, base)
                for inc in INCLUDE.findall(open(path).read()):
                    if inc.startswith("gst/") and not os.path.exists(os.path.join(root, inc)):  # a GStreamer header
                        if not (name.startswith("gst.") and (f.endswith(".cpp") or rel in GST_FACES)) and not is_test:
                            problems.append(f"{rel}: includes <{inc}>; GStreamer belongs to gst.* modules")
                        continue
                    owner = by_folder.get(os.path.dirname(inc))
                    if owner and owner not in allowed and not (is_test and inc.startswith("testing/")):
                        problems.append(f"{rel}: includes {inc} of {owner}, not in the DEPS of {name}")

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
    if "--levels" in sys.argv:
        for n in sorted(mods, key=lambda x: (levels[x], x)):
            print(f"L{levels[n]}  {n:22} uses {', '.join(mods[n]['deps']) or '-'}")
    for p in problems:
        print("PROBLEM", p)
    print(f"{len(mods)} modules, {len(problems)} problems")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
