#!/usr/bin/env python3
"""Mechanical Lakos physical DAG, Protocol Class, and Product Scope Lock checker."""
from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
if not (ROOT / "AGENTS.md").exists():
    ROOT = pathlib.Path(__file__).resolve().parents[1]

SRC_ALLOWLIST = {"core", "pipeline", "engine", "app", "gui"}
APPS_ALLOWLIST = {"studio", "cli", "mcp", "gst_plugin"}

RAW_STR_RE = re.compile(r'R"([A-Za-z0-9_]*)\(.*?\)\1"', re.DOTALL)
BLOCK_COMMENT_RE = re.compile(r"/\*.*?\*/", re.DOTALL)
LINE_COMMENT_RE = re.compile(r"//[^\n]*")
STR_LIT_RE = re.compile(r'"(?:\\.|[^"\\])*"')
INCLUDE_RE = re.compile(r'^\s*#\s*include\s*[<"]([^">]+)[">]', re.MULTILINE)

QT_WIDGET_HEADERS = {
    "QAction", "QActionGroup", "QApplication", "QCheckBox", "QComboBox", "QDialog",
    "QDialogButtonBox", "QDockWidget", "QFileDialog", "QFrame", "QGraphicsItem",
    "QGraphicsScene", "QGraphicsView", "QGroupBox", "QHBoxLayout", "QHeaderView",
    "QLabel", "QLineEdit", "QListWidget", "QMainWindow", "QMenu", "QMenuBar",
    "QMessageBox", "QPlainTextEdit", "QProgressBar", "QPushButton", "QRadioButton",
    "QScrollArea", "QSpinBox", "QSplitter", "QStackedWidget", "QStatusBar",
    "QStyle", "QTabBar", "QTabWidget", "QTableWidget", "QTextEdit", "QToolBar",
    "QToolButton", "QTreeWidget", "QVBoxLayout", "QWidget", "QtWidgets",
}


def strip_comments_and_strings(text: str) -> str:
    text = RAW_STR_RE.sub("", text)
    text = BLOCK_COMMENT_RE.sub("", text)
    text = LINE_COMMENT_RE.sub("", text)
    # Keep #include "..." intact by stripping strings only on non-#include lines
    out_lines = []
    for line in text.splitlines():
        if line.lstrip().startswith("#include"):
            out_lines.append(line)
        else:
            out_lines.append(STR_LIT_RE.sub('""', line))
    return "\n".join(out_lines)


def includes_of(path: pathlib.Path) -> list[str]:
    cleaned = strip_comments_and_strings(path.read_text(encoding="utf-8", errors="replace"))
    return INCLUDE_RE.findall(cleaned)


def is_qt_header(inc: str) -> bool:
    base = inc.split("/", 1)[0]
    return base.startswith(("Qt", "Q")) and (len(base) >= 2 and base[1].isupper() or base.startswith("Qt"))


def is_qtwidgets_header(inc: str) -> bool:
    top = inc.split("/", 1)[0]
    leaf = inc.rsplit("/", 1)[-1].split(".", 1)[0]
    return top == "QtWidgets" or leaf in QT_WIDGET_HEADERS


def check_protocol_header(path: pathlib.Path, errors: list[str]) -> None:
    rel = path.relative_to(ROOT)
    cleaned = strip_comments_and_strings(path.read_text(encoding="utf-8", errors="replace"))
    # Match pure abstract protocol classes named I...
    for m in re.finditer(r"\bclass\s+(I[A-Za-z0-9_]*)\b[^{;]*\{", cleaned):
        cls_name = m.group(1)
        start = m.end() - 1
        depth = 0
        end = start
        for idx in range(start, len(cleaned)):
            ch = cleaned[idx]
            if ch == "{":
                depth += 1
            elif ch == "}":
                depth -= 1
                if depth == 0:
                    end = idx
                    break
        body = cleaned[start + 1 : end]
        if f"~{cls_name}" not in body or "virtual ~" not in body:
            errors.append(f"{rel}: Protocol class '{cls_name}' must declare 'virtual ~{cls_name}() = default;'")
        pure_count = len(re.findall(r"=\s*0\s*;", body))
        if pure_count == 0:
            errors.append(f"{rel}: Protocol class '{cls_name}' has 0 pure virtual methods")
        if pure_count > 8:
            errors.append(f"{rel}: Protocol class '{cls_name}' has {pure_count} pure virtual methods (max 8)")


def collect_headers_by_unit(base_dir: pathlib.Path, unit_dirs: dict[str, str]) -> dict[str, set[str]]:
    headers: dict[str, set[str]] = {u: set() for u in set(unit_dirs.values())}
    for sub, unit in unit_dirs.items():
        d = base_dir / sub
        if not d.exists():
            continue
        for h in d.rglob("*.h"):
            headers[unit].add(h.name)
    return headers


def check_src_layout(errors: list[str]) -> tuple[int, int]:
    src = ROOT  # the levels sit right under the root: core, pipeline, engine, app, gui
    apps = ROOT / "apps"

    if apps.exists():
        for child in sorted(apps.iterdir()):
            if child.is_dir() and child.name not in APPS_ALLOWLIST:
                errors.append(f"apps/{child.name}: unauthorized app directory (allowlist: {sorted(APPS_ALLOWLIST)})")

    unit_map = {"core": "core", "pipeline": "pipeline", "engine": "engine", "app": "app", "gui": "gui"}
    unit_headers = collect_headers_by_unit(src, unit_map)

    files_checked = 0
    contracts_checked = 0

    for unit in ("core", "pipeline", "engine", "app", "gui"):
        unit_dir = src / unit
        if not unit_dir.exists():
            continue
        for path in sorted(list(unit_dir.rglob("*.h")) + list(unit_dir.rglob("*.cpp"))):
            rel = path.relative_to(ROOT)
            if "tests" in rel.parts:
                continue
            files_checked += 1
            if "contracts" in rel.parts and path.suffix == ".h":
                contracts_checked += 1
                check_protocol_header(path, errors)

            incs = includes_of(path)
            is_contract = "contracts" in rel.parts
            for inc in incs:
                leaf = inc.rsplit("/", 1)[-1]
                if unit == "core":
                    if is_qt_header(inc) or inc.startswith("gst/"):
                        errors.append(f"{rel}: core must not include '{inc}'")
                    for higher in ("pipeline", "engine", "app", "gui"):
                        if leaf in unit_headers[higher] and leaf not in unit_headers["core"]:
                            errors.append(f"{rel}: core must not include {higher} header '{inc}'")
                elif unit == "pipeline":
                    if is_qt_header(inc) or inc.startswith("gst/"):
                        errors.append(f"{rel}: pipeline must not include '{inc}'")
                    for higher in ("engine", "app", "gui"):
                        if leaf in unit_headers[higher] and leaf not in unit_headers["pipeline"]:
                            errors.append(f"{rel}: pipeline must not include {higher} header '{inc}'")
                elif unit == "engine":
                    if is_qt_header(inc):
                        errors.append(f"{rel}: engine must not include Qt header '{inc}'")
                    if is_contract and inc.startswith("gst/"):
                        errors.append(f"{rel}: engine/contracts must not include GStreamer header '{inc}'")
                    for higher in ("app", "gui"):
                        if leaf in unit_headers[higher] and leaf not in unit_headers["engine"]:
                            errors.append(f"{rel}: engine must not include {higher} header '{inc}'")
                elif unit == "app":
                    if inc.startswith("gst/") or is_qtwidgets_header(inc):
                        errors.append(f"{rel}: app must not include '{inc}'")
                    if leaf in unit_headers["gui"] and leaf not in unit_headers["app"]:
                        errors.append(f"{rel}: app must not include gui header '{inc}'")
                elif unit == "gui":
                    if inc.startswith("gst/"):
                        errors.append(f"{rel}: gui must not include GStreamer header '{inc}'")

    return files_checked, contracts_checked


def check_legacy_layout(errors: list[str]) -> tuple[int, int]:
    base = ROOT / "gstpipestudio"
    files_checked = 0
    for unit, forbid_qt, forbid_gst, forbid_widgets in (
        ("Pipeline", True, True, True),
        ("GstEngine", True, False, True),
        ("Application", False, True, True),
        ("GUI", False, True, False),
    ):
        d = base / unit
        if not d.exists():
            continue
        for path in sorted(list(d.rglob("*.h")) + list(d.rglob("*.cpp"))):
            files_checked += 1
            rel = path.relative_to(ROOT)
            for inc in includes_of(path):
                if forbid_qt and is_qt_header(inc):
                    errors.append(f"{rel}: {unit} must not include Qt header '{inc}'")
                if forbid_gst and inc.startswith("gst/"):
                    errors.append(f"{rel}: {unit} must not include GStreamer header '{inc}'")
                if forbid_widgets and is_qtwidgets_header(inc):
                    errors.append(f"{rel}: {unit} must not include QtWidgets header '{inc}'")
    return files_checked, 0


# ---- cycles inside the levels (docs/architecture/components.md, rule 3)
#
# A component is a header with its source (Lakos); a module is the folder that holds them (gui/canvas). The level
# checks above keep dependencies flowing down between levels; these keep them acyclic inside a level too. Today's
# cycles are listed in CYCLE_BASELINE and are being broken one by one: a cycle not in the list fails, and so does a
# listed one that is gone, so a broken cycle is struck off and cannot come back unnoticed.
CYCLE_BASELINE = pathlib.Path(__file__).resolve().parent / "architecture_cycles.txt"
COMPONENT_ROOTS = ("core", "pipeline", "engine", "app", "gui", "sdk", "apps")
# Files that make one component together although their names differ: each needs the other by nature. An element of
# the element SDK owns its ports and every port calls back into its element's virtuals; a base class users derive
# from cannot take an interface in between without breaking the SDK's ABI.
COMPONENT_GROUPS = {"sdk/element:port": "sdk/element:element"}


def module_of(rel: pathlib.PurePath) -> str:
    text = rel.as_posix()
    for marker in ("/include/", "/src/"):
        if marker in text:
            return text.split(marker)[0]
    return rel.parent.as_posix()


def component_graph() -> tuple[dict[str, set[str]], dict[str, str]]:
    """Every component with the components it includes, and the module of each."""
    files = []
    for root in COMPONENT_ROOTS:
        base = ROOT / root
        if base.exists():
            files += [p for p in base.rglob("*") if p.suffix in (".h", ".hpp", ".cpp", ".c")
                      and "tests" not in p.relative_to(ROOT).parts and "examples" not in p.relative_to(ROOT).parts]
    component = {p: f"{module_of(p.relative_to(ROOT))}:{p.stem}" for p in files}
    component = {p: COMPONENT_GROUPS.get(c, c) for p, c in component.items()}
    headers: dict[str, list[str]] = {}
    for p, c in component.items():
        if p.suffix in (".h", ".hpp"):
            headers.setdefault(p.name, []).append(c)
    graph: dict[str, set[str]] = {c: set() for c in component.values()}
    module = {c: c.split(":")[0] for c in graph}
    for p, c in component.items():
        for inc in includes_of(p):
            found = headers.get(inc.rsplit("/", 1)[-1], [])
            same = [h for h in found if module[h] == module[c]]
            for h in (same or found)[:1]:
                if h != c:
                    graph[c].add(h)
    return graph, module


def cycles(graph: dict[str, set[str]]) -> list[list[str]]:
    """The strongly connected parts of more than one member (Tarjan, without recursion)."""
    index: dict[str, int] = {}
    low: dict[str, int] = {}
    stack: list[str] = []
    on_stack: set[str] = set()
    found: list[list[str]] = []
    counter = 0
    for start in sorted(graph):
        if start in index:
            continue
        work = [(start, iter(sorted(graph[start])))]
        index[start] = low[start] = counter
        counter += 1
        stack.append(start)
        on_stack.add(start)
        while work:
            node, children = work[-1]
            advanced = False
            for child in children:
                if child not in index:
                    index[child] = low[child] = counter
                    counter += 1
                    stack.append(child)
                    on_stack.add(child)
                    work.append((child, iter(sorted(graph.get(child, ())))))
                    advanced = True
                    break
                if child in on_stack:
                    low[node] = min(low[node], index[child])
            if advanced:
                continue
            work.pop()
            if work:
                low[work[-1][0]] = min(low[work[-1][0]], low[node])
            if low[node] == index[node]:
                part = []
                while True:
                    member = stack.pop()
                    on_stack.discard(member)
                    part.append(member)
                    if member == node:
                        break
                if len(part) > 1:
                    found.append(sorted(part))
    return found


def current_cycles() -> list[str]:
    graph, module = component_graph()
    modules: dict[str, set[str]] = {}
    for c, deps in graph.items():
        modules.setdefault(module[c], set()).update(module[d] for d in deps if module[d] != module[c])
    lines = [f"component: {' <-> '.join(part)}" for part in cycles(graph)]
    lines += [f"module: {' <-> '.join(part)}" for part in cycles(modules)]
    # Every node of the tree as well: the folders above the leaves, compared with the other nodes at their depth.
    depths = {len(m.split("/")) for m in modules}
    for depth in sorted(depths):
        nodes: dict[str, set[str]] = {}
        for m, deps in modules.items():
            parts = m.split("/")
            if len(parts) <= depth:
                continue
            node = "/".join(parts[:depth])
            nodes.setdefault(node, set()).update("/".join(d.split("/")[:depth]) for d in deps if len(d.split("/")) > depth)
        for node, deps in nodes.items():
            deps.discard(node)
        lines += [f"node: {' <-> '.join(part)}" for part in cycles(nodes) if len(part) > 1]
    return sorted(set(lines))


# A class is one component's: its members are defined in that component's own source, never in another file. Members
# spread over two components hide a dependency the cycle check cannot see (graph.h with its .conf members in conf.cpp).
CLASS_RE = re.compile(r"^\s*(?:class|struct)\s+(\w+)\b[^;]*\{", re.MULTILINE)
DEFINITION_RE = re.compile(r"^(?:[A-Za-z_][\w:<>,\*& ]*?[\s\*&])?(\w+)::~?\w+\s*\([^;{]*\)\s*(?:const\s*)?(?:noexcept\s*)?(?::[^;{]*)?\{",
                           re.MULTILINE)


def check_member_homes(errors: list[str]) -> None:
    files = []
    for root in COMPONENT_ROOTS:
        base = ROOT / root
        if base.exists():
            files += [p for p in base.rglob("*") if p.suffix in (".h", ".hpp", ".cpp", ".c")
                      and "tests" not in p.relative_to(ROOT).parts and "examples" not in p.relative_to(ROOT).parts]

    def component(p: pathlib.Path) -> str:
        c = f"{module_of(p.relative_to(ROOT))}:{p.stem}"
        return COMPONENT_GROUPS.get(c, c)

    declared: dict[str, set[str]] = {}
    for p in files:
        if p.suffix in (".h", ".hpp"):
            for m in CLASS_RE.finditer(strip_comments_and_strings(p.read_text(encoding="utf-8", errors="replace"))):
                declared.setdefault(m.group(1), set()).add(component(p))
    # A component is a header with its source: a source with no header of its name defines what another header
    # declares (engine/session.cpp once defined update() and run() of builder.h). apps/ holds entry points.
    headers = {component(p) for p in files if p.suffix in (".h", ".hpp")}
    for p in files:
        if p.suffix in (".cpp", ".c") and not p.relative_to(ROOT).parts[0] == "apps" and component(p) not in headers:
            errors.append(f"{p.relative_to(ROOT)}: a source with no header of its own name")
    for p in files:
        if p.suffix not in (".cpp", ".c"):
            continue
        for m in DEFINITION_RE.finditer(strip_comments_and_strings(p.read_text(encoding="utf-8", errors="replace"))):
            owners = declared.get(m.group(1), set())
            if len(owners) == 1 and component(p) not in owners:
                errors.append(f"{p.relative_to(ROOT)}: defines members of {m.group(1)}, which is {next(iter(owners))}'s")


# Siblings never use each other (component-tree skill, R3): two leaves in one folder that is not a level's root (the
# parts of one owner, the members of one family, the leaves of a plain folder) include nothing of each other. The
# foundation right under a level's root is ordered by the cycle check alone. The uses still to remove are listed in
# SIBLING_BASELINE, which only shrinks (docs/architecture/module-guide.md).
SIBLING_BASELINE = pathlib.Path(__file__).resolve().parent / "architecture_siblings.txt"
LEVEL_ROOTS = ("core", "pipeline", "engine", "app", "gui")


def current_sibling_uses() -> list[str]:
    graph, module = component_graph()
    lines = set()
    for c, deps in graph.items():
        folder = module[c]
        parent = folder.rsplit("/", 1)[0] if "/" in folder else ""
        if folder.split("/")[0] not in LEVEL_ROOTS or parent in LEVEL_ROOTS or not parent:
            continue
        for d in deps:
            other = module[d]
            if other != folder and other.rsplit("/", 1)[0] == parent:
                lines.add(f"{folder} -> {other}")
    return sorted(lines)


def check_sibling_uses(errors: list[str]) -> int:
    known = set()
    if SIBLING_BASELINE.exists():
        known = {l.strip() for l in SIBLING_BASELINE.read_text().splitlines() if l.strip() and not l.startswith("#")}
    now = set(current_sibling_uses())
    for line in sorted(now - known):
        errors.append(f"new sibling use (let the owner wire them, or move what both need down; do not list it): {line}")
    for line in sorted(known - now):
        errors.append(f"sibling use is gone, strike it from {SIBLING_BASELINE.name}: {line}")
    return len(now)


def check_cycles(errors: list[str]) -> int:
    known = set()
    if CYCLE_BASELINE.exists():
        known = {l.strip() for l in CYCLE_BASELINE.read_text().splitlines() if l.strip() and not l.startswith("#")}
    now = set(current_cycles())
    for line in sorted(now - known):
        errors.append(f"new dependency cycle (break it; do not list it): {line}")
    for line in sorted(known - now):
        errors.append(f"cycle is gone, strike it from {CYCLE_BASELINE.name}: {line}")
    return len(now)


def main() -> int:
    errors: list[str] = []
    if "--write-cycle-baseline" in sys.argv or "--write-baselines" in sys.argv:
        CYCLE_BASELINE.write_text("# Dependency cycles still to break (scripts/check_architecture.py). Only ever shrinks.\n"
                                  + "\n".join(current_cycles()) + "\n")
        SIBLING_BASELINE.write_text("# Sibling uses still to remove (scripts/check_architecture.py, docs/architecture/module-guide.md)."
                                    " Only ever shrinks.\n" + "\n".join(current_sibling_uses()) + "\n")
        print(f"wrote {CYCLE_BASELINE} and {SIBLING_BASELINE}")
        return 0
    known_cycles = sibling_uses = 0
    if all((ROOT / level).is_dir() for level in SRC_ALLOWLIST):
        files_checked, contracts_checked = check_src_layout(errors)
        known_cycles = check_cycles(errors)
        sibling_uses = check_sibling_uses(errors)
        check_member_homes(errors)
        mode = "lakos-tree"
    else:
        files_checked, contracts_checked = check_legacy_layout(errors)
        mode = "pre-migration"

    if errors:
        print(f"Architecture check ({mode}) FAILED:", file=sys.stderr)
        for err in errors:
            print(f"  - {err}", file=sys.stderr)
        return 1

    print(f"governance.architecture OK (mode={mode}, files={files_checked}, contracts={contracts_checked}, cycles left={known_cycles}, sibling uses left={sibling_uses})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
