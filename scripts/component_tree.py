#!/usr/bin/env python3
"""component_tree.py – the component tree as it is on disk, for docs/architecture/components.md.

A leaf is a folder with its header and source side by side; its job is the first sentence of its header's comment.
A node is a folder of leaves and nodes, in the order its CMakeLists.txt adds them (the dependency order). An owner
(gps_component ... PARTS) or a family (gps_family ... MEMBERS) is a node with a job of its own.

    scripts/component_tree.py [level ...]     e.g. scripts/component_tree.py gui
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
LEVELS = ["base", "studio", "gui"]
SUBDIR_RE = re.compile(r"add_subdirectory\(\s*([\w./${}]+)")
FOREACH_RE = re.compile(r"foreach\(\s*\w+\s+([^)]*)\)")
SUBPARTS_RE = re.compile(r"\b(?:PARTS|MEMBERS)\b([^)]*)\)")


def job(folder: pathlib.Path) -> str:
    """The first sentence of the leading comment of the leaf's header, "" when it has none. A level's contracts/ is the
    set of its Protocol Classes: its job is their names."""
    headers = sorted(folder.glob("*.h"))
    if folder.name == "contracts":
        return "Protocol Classes: " + ", ".join(h.stem for h in headers)
    for header in headers:
        lines = []
        for line in header.read_text(encoding="utf-8", errors="replace").splitlines():
            if not line.startswith("//"):
                break
            lines.append(line[2:].strip())
        text = re.sub(r"^[\w./-]+\s*[–-]\s*", "", " ".join(lines)).strip()
        if text:
            return re.split(r"(?<=[a-z0-9)\]])\.(\s|$)", text, maxsplit=1)[0].strip()
    return ""


def subparts(folder: pathlib.Path) -> list[str]:
    """The PARTS of an owner or the MEMBERS of a family, in the order written."""
    build = folder / "CMakeLists.txt"
    if not build.exists():
        return []
    names: list[str] = []
    for found in SUBPARTS_RE.findall(build.read_text(encoding="utf-8")):
        names += [n for n in found.split() if n.isidentifier() or re.fullmatch(r"[\w-]+", n)]
    return names


def is_leaf(folder: pathlib.Path) -> bool:
    return any(folder.glob("*.h")) and not subparts(folder)


def children(folder: pathlib.Path) -> list[pathlib.Path]:
    build = folder / "CMakeLists.txt"
    names: list[str] = []
    if build.exists():
        text = build.read_text(encoding="utf-8")
        for loop in FOREACH_RE.findall(text):
            if "add_subdirectory(${" in text:
                names += loop.split()
        names += [n for n in SUBDIR_RE.findall(text) if "$" not in n and "/" not in n]
    names += subparts(folder)
    if folder.parent == ROOT and (folder / "contracts").is_dir():
        names.insert(0, "contracts")  # a level's Protocol Classes, under everything else of the level
    found = [folder / n for n in dict.fromkeys(names) if (folder / n).is_dir()]
    return [f for f in found if f.name != "tests"]


def walk(folder: pathlib.Path, prefix: str, number: str, out: list[str]) -> None:
    kids = children(folder)
    for i, kid in enumerate(kids, 1):
        last = i == len(kids)
        branch, more = ("└── ", "    ") if last else ("├── ", "│   ")
        label = f"{number}.{i} {kid.name}" if number else f"{i} {kid.name}"
        leaf = is_leaf(kid)
        text = f"{prefix}{branch}{label}"
        if leaf or job(kid):
            text = f"{text:<44} {job(kid)}"
        out.append(text.rstrip())
        if not leaf:
            walk(kid, prefix + more, label.split()[0], out)


def unsaid(folder: pathlib.Path) -> list[str]:
    """The leaves under folder whose header does not say what they do."""
    out = []
    for kid in children(folder):
        if is_leaf(kid):
            if not job(kid):
                out.append(str(kid.relative_to(ROOT)))
        else:
            out += unsaid(kid)
    return out


def main() -> int:
    levels = sys.argv[1:] or LEVELS
    out: list[str] = []
    missing: list[str] = []
    whole = not sys.argv[1:]
    if whole:
        out.append("gps  (the repository root: the studio program; cli/, mcp/ and gstplugin/ are its other programs)")
    for i, level in enumerate(levels, 1):
        last = i == len(levels)
        if whole:
            sub: list[str] = []
            walk(ROOT / level, "", f"{i}", sub)
            out.append(("└── " if last else "├── ") + f"{i} {level}")
            out += [("    " if last else "│   ") + line for line in sub]
        else:
            out.append(level)
            walk(ROOT / level, "", "", out)
            out.append("")
        missing += unsaid(ROOT / level)
    print("\n".join(out).rstrip())
    if missing:
        print("\n# leaves whose header does not say their job:", file=sys.stderr)
        print("\n".join("#   " + m for m in missing), file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
