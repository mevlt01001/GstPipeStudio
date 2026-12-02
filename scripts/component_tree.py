#!/usr/bin/env python3
"""component_tree.py – the component tree as it is on disk, for docs/architecture/components.md.

A leaf is a folder with include/ (or a contracts folder of headers); its job is the first comment line of its header.
A node is a folder of leaves and nodes, in the order its CMakeLists.txt adds them (the dependency order).

    scripts/component_tree.py [level ...]     e.g. scripts/component_tree.py src/gui
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
LEVELS = ["src/core", "src/pipeline", "src/engine", "src/app", "src/gui"]
SUBDIR_RE = re.compile(r"add_subdirectory\(\s*([\w./${}]+)")
FOREACH_RE = re.compile(r"foreach\(\s*\w+\s+([^)]*)\)")


def job(folder: pathlib.Path) -> str:
    """The first sentence of the leading comment of the leaf's header, "" when it has none."""
    headers = sorted((folder / "include").glob("*.h")) if (folder / "include").exists() else []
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


def children(folder: pathlib.Path) -> list[pathlib.Path]:
    build = folder / "CMakeLists.txt"
    names: list[str] = []
    if build.exists():
        text = build.read_text(encoding="utf-8")
        for loop in FOREACH_RE.findall(text):
            if "add_subdirectory(${" in text:
                names += loop.split()
        names += [n for n in SUBDIR_RE.findall(text) if "$" not in n and "/" not in n]
    found = [folder / n for n in dict.fromkeys(names) if (folder / n).is_dir()]
    return [f for f in found if f.name != "tests"]


def walk(folder: pathlib.Path, prefix: str, number: str, out: list[str]) -> None:
    kids = children(folder)
    for i, kid in enumerate(kids, 1):
        last = i == len(kids)
        branch, more = ("└── ", "    ") if last else ("├── ", "│   ")
        label = f"{number}.{i} {kid.name}" if number else f"{i} {kid.name}"
        leaf = (kid / "include").exists()
        text = f"{prefix}{branch}{label}"
        if leaf:
            text = f"{text:<44} {job(kid)}"
        out.append(text.rstrip())
        if not leaf:
            walk(kid, prefix + more, label.split()[0], out)


def unsaid(folder: pathlib.Path) -> list[str]:
    """The leaves under folder whose header does not say what they do."""
    out = []
    for kid in children(folder):
        if (kid / "include").exists():
            if not job(kid):
                out.append(str(kid.relative_to(ROOT)))
        else:
            out += unsaid(kid)
    return out


def main() -> int:
    levels = sys.argv[1:] or LEVELS
    out: list[str] = []
    missing: list[str] = []
    for level in levels:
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
