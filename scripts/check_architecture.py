#!/usr/bin/env python3
"""Mechanical Lakos physical DAG, Protocol Class, and Product Scope Lock checker."""
from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
if not (ROOT / "AGENTS.md").exists():
    ROOT = pathlib.Path(__file__).resolve().parents[1]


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


# What a part may include from outside the tree, by where it sits (the first matching folder wins): GStreamer runs
# Qt-free; the application logic has no widgets; the GUI no GStreamer. A language says in its CMakeLists what it is
# written with (gps_language(... QT ...) for Qt Core/Gui, PkgConfig::GST for GStreamer); anything else is pure C++17.
QT, GST, WIDGETS = "Qt", "GStreamer", "QtWidgets"
PURITY = (
    ("gstreamer", {QT}),
    ("studio", {GST, WIDGETS}),
    ("gui", {GST}),
)


def forbidden(inc: str, rules: set[str]) -> str:
    if QT in rules and is_qt_header(inc):
        return QT
    if GST in rules and inc.startswith("gst/"):
        return GST
    if WIDGETS in rules and is_qtwidgets_header(inc):
        return WIDGETS
    return ""


def check_purity(errors: list[str]) -> tuple[int, int]:
    files_checked = contracts_checked = 0
    for path in tree_files():
        rel = path.relative_to(ROOT)
        text = rel.as_posix()
        lang = language_of(module_of(rel))
        if lang is not None:
            rules = {QT, GST, WIDGETS} - languages()[lang]
        else:
            rules = next((r for folder, r in PURITY if text.startswith(folder + "/")), None)
        if text in QT_FREE_GATES:
            rules = {QT}
        if rules is None:
            continue
        files_checked += 1
        if "contracts" in rel.parts and path.suffix == ".h":
            contracts_checked += 1
            check_protocol_header(path, errors)
        for inc in includes_of(path):
            what = forbidden(inc, rules)
            if what:
                errors.append(f"{rel}: must not include {what} header '{inc}'")
    return files_checked, contracts_checked


# ---- cycles inside the levels (docs/architecture/components.md, rule 3)
#
# A component is a header with its source (Lakos); a module is the folder that holds them (gui/canvas). The level
# checks above keep dependencies flowing down between levels; these keep them acyclic inside a level too. Today's
# cycles are listed in CYCLE_BASELINE and are being broken one by one: a cycle not in the list fails, and so does a
# listed one that is gone, so a broken cycle is struck off and cannot come back unnoticed.
CYCLE_BASELINE = pathlib.Path(__file__).resolve().parent / "architecture_cycles.txt"
COMPONENT_ROOTS = ("pipeline", "vocabulary", "gstreamer", "studio", "gui", "sdk")
# The root's gates that run without Qt: the engine programs and the GStreamer plugin.
QT_FREE_GATES = ("common.h", "templatepath.h", "gps-inspect.cpp", "gps-update.cpp", "gps-run.cpp", "gps-import.cpp", "gps-monitor.cpp",
                 "gstgpsconf.cpp")


def tree_files() -> list[pathlib.Path]:
    """Every source and header of the tree: the root's own files and the folders under it, without tests and examples."""
    files = [p for p in ROOT.iterdir() if p.is_file() and p.suffix in (".h", ".hpp", ".cpp", ".c")]
    for root in COMPONENT_ROOTS:
        base = ROOT / root
        if base.exists():
            files += [p for p in base.rglob("*") if p.suffix in (".h", ".hpp", ".cpp", ".c")
                      and "tests" not in p.relative_to(ROOT).parts and "examples" not in p.relative_to(ROOT).parts]
    return files
# Files that make one component together although their names differ: each needs the other by nature. An element of
# the element SDK owns its ports and every port calls back into its element's virtuals; a base class users derive
# from cannot take an interface in between without breaking the SDK's ABI.
COMPONENT_GROUPS = {"sdk/element:port": "sdk/element:element"}


def module_of(rel: pathlib.PurePath) -> str:
    text = rel.as_posix()
    for marker in ("/include/", "/src/"):
        if marker in text:
            return text.split(marker)[0]
    parent = rel.parent.as_posix()
    return "" if parent == "." else parent


def component_graph() -> tuple[dict[str, set[str]], dict[str, str]]:
    """Every component with the components it includes, and the module of each."""
    files = tree_files()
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
    files = tree_files()

    def component(p: pathlib.Path) -> str:
        c = f"{module_of(p.relative_to(ROOT))}:{p.stem}"
        return COMPONENT_GROUPS.get(c, c)

    declared: dict[str, set[str]] = {}
    for p in files:
        if p.suffix in (".h", ".hpp"):
            for m in CLASS_RE.finditer(strip_comments_and_strings(p.read_text(encoding="utf-8", errors="replace"))):
                declared.setdefault(m.group(1), set()).add(component(p))
    # A component is a header with its source: a source with no header of its name defines what another header
    # declares (engine/session.cpp once defined update() and run() of builder.h). The programs' entry points have none.
    headers = {component(p) for p in files if p.suffix in (".h", ".hpp")}
    for p in files:
        entry = len(p.relative_to(ROOT).parts) == 1
        if p.suffix in (".cpp", ".c") and not entry and component(p) not in headers:
            errors.append(f"{p.relative_to(ROOT)}: a source with no header of its own name")
    for p in files:
        if p.suffix not in (".cpp", ".c"):
            continue
        for m in DEFINITION_RE.finditer(strip_comments_and_strings(p.read_text(encoding="utf-8", errors="replace"))):
            owners = declared.get(m.group(1), set())
            if len(owners) == 1 and component(p) not in owners:
                errors.append(f"{p.relative_to(ROOT)}: defines members of {m.group(1)}, which is {next(iter(owners))}'s")


# The module rule (docs/architecture/modules.md). There are two kinds of module:
#   a part      (gps_component) uses its own code, the faces of its direct children and the languages it can see; never
#               a sibling, a grandchild, its owner or anything above it. Two children that must work together are put
#               together by their owner.
#   a language  (gps_language) is words: types, pure functions, protocols and tools that know no part and keep no
#               application state. It uses only languages. It is seen inside its owner: the part it sits in (a language
#               in studio/export is export's), the language it is a piece of (graph's pads), or the whole tree for a
#               language at the root; a folder that only groups languages (pipeline/) does not count as an owner.
#               It sits at the lowest owner of all its users: a language only graph uses is graph's.
# sdk/ is the standalone SDK: it knows nothing of the tree. The uses still to remove are listed in TREE_BASELINE and
# the languages still to move or clean in LANGUAGE_BASELINE; both only shrink.
TREE_BASELINE = pathlib.Path(__file__).resolve().parent / "architecture_siblings.txt"
LANGUAGE_BASELINE = pathlib.Path(__file__).resolve().parent / "architecture_languages.txt"
LIBRARIES = ("sdk",)
LANGUAGE_RE = re.compile(r"gps_language\(\s*\S+([^)]*)\)", re.DOTALL)
# What a language must not touch: the application's state (its settings, the user's folders, the environment). A
# QSettings on a file named with QSettings::IniFormat is only a file format.
APP_STATE_RE = re.compile(r"\bQSettings\b(?![^;\n]*IniFormat)(?![>\w])|\b(QStandardPaths|qEnvironmentVariable\w*|getenv|qgetenv)\b")
_LANGUAGES: dict[str, set[str]] | None = None
_GROUPS: set[str] | None = None


def languages() -> dict[str, set[str]]:
    """Every language module with what it may include besides the C++ standard library."""
    global _LANGUAGES, _GROUPS
    if _LANGUAGES is None:
        _LANGUAGES, _GROUPS = {}, set()
        for root in COMPONENT_ROOTS:
            for cm in (ROOT / root).rglob("CMakeLists.txt") if (ROOT / root).exists() else []:
                rel = cm.parent.relative_to(ROOT).as_posix()
                if "tests" in rel.split("/"):
                    continue
                text = LINE_COMMENT_RE.sub("", re.sub(r"#[^\n]*", "", cm.read_text()))
                m = LANGUAGE_RE.search(text)
                if m:
                    args = m.group(1)
                    _LANGUAGES[rel] = ({QT} if re.search(r"\bQT\b|Qt6::", args) else set()) | (
                        {GST} if "PkgConfig::GST" in args else set())
                elif "gps_node(" in text and "gps_component(" not in text and "gps_family(" not in text:
                    _GROUPS.add(rel)
        # A grouping folder counts as one only when everything under it is a language.
        _GROUPS = {g for g in _GROUPS if any(l.startswith(g + "/") for l in _LANGUAGES)}
    return _LANGUAGES


def language_of(module: str) -> str | None:
    return module if module in languages() else None


def owner_of(language: str) -> str:
    """Where a language is seen: the nearest folder above it that is not a grouping folder."""
    languages()
    node = language.rsplit("/", 1)[0] if "/" in language else ""
    while node in _GROUPS:
        node = node.rsplit("/", 1)[0] if "/" in node else ""
    return node


def inside(module: str, node: str) -> bool:
    return node == "" or module == node or module.startswith(node + "/")


def is_library(module: str) -> bool:
    return any(module == lib or module.startswith(lib + "/") for lib in LIBRARIES)


def may_use(user: str, used: str) -> bool:
    if is_library(used):
        return True
    if is_library(user):
        return False
    if used in languages():
        return inside(user, owner_of(used))
    if user in languages():
        return False
    owner = used.rsplit("/", 1)[0] if "/" in used else ""
    return owner == user


def lowest_owner(modules: set[str]) -> str:
    parts = [m.split("/") for m in modules]
    common = []
    for segs in zip(*parts):
        if len(set(segs)) != 1:
            break
        common.append(segs[0])
    return "/".join(common)


def current_language_problems() -> list[str]:
    graph, module = component_graph()
    users: dict[str, set[str]] = {l: set() for l in languages()}
    for c, deps in graph.items():
        for d in deps:
            used, user = module[d], module[c]
            if used in users and not inside(user, used):
                users[used].add(user)
    lines = set()
    for lang, who in users.items():
        if not who:
            lines.add(f"{lang}: used by nobody")
            continue
        home = lowest_owner(who)
        owner = owner_of(lang)
        if home != owner and inside(home, owner) and not inside(lang, home):
            lines.add(f"{lang}: too high, only {home} uses it")
    for path in tree_files():
        lang = language_of(module_of(path.relative_to(ROOT)))
        if lang and APP_STATE_RE.search(strip_comments_and_strings(path.read_text(encoding="utf-8", errors="replace"))):
            lines.add(f"{lang}: keeps application state ({path.name})")
    return sorted(lines)


def check_languages(errors: list[str]) -> int:
    known = set()
    if LANGUAGE_BASELINE.exists():
        known = {l.strip() for l in LANGUAGE_BASELINE.read_text().splitlines() if l.strip() and not l.startswith("#")}
    now = set(current_language_problems())
    for line in sorted(now - known):
        errors.append(f"language out of place (move it under the one that uses it, or give it what it reads; do not "
                      f"list it): {line}")
    for line in sorted(known - now):
        errors.append(f"language problem is gone, strike it from {LANGUAGE_BASELINE.name}: {line}")
    return len(now)


def current_tree_breaks() -> list[str]:
    graph, module = component_graph()
    lines = set()
    for c, deps in graph.items():
        user = module[c]
        for d in deps:
            used = module[d]
            if used != user and not may_use(user, used):
                lines.add(f"{user or '.'} -> {used}")
    return sorted(lines)


def check_tree_rule(errors: list[str]) -> int:
    known = set()
    if TREE_BASELINE.exists():
        known = {l.strip() for l in TREE_BASELINE.read_text().splitlines() if l.strip() and not l.startswith("#")}
    now = set(current_tree_breaks())
    for line in sorted(now - known):
        errors.append(f"new use outside the module rule (a module uses its own code, its direct children and "
                      f"libraries; let the owner put two children together; do not list it): {line}")
    for line in sorted(known - now):
        errors.append(f"use is gone, strike it from {TREE_BASELINE.name}: {line}")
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
        TREE_BASELINE.write_text("# Uses outside the module rule still to remove (scripts/check_architecture.py,"
                                 " docs/architecture/modules.md). Only ever shrinks.\n" + "\n".join(current_tree_breaks()) + "\n")
        LANGUAGE_BASELINE.write_text("# Languages still to move or to clean of application state (scripts/check_architecture.py,"
                                     " docs/architecture/modules.md). Only ever shrinks.\n"
                                     + "\n".join(current_language_problems()) + "\n")
        print(f"wrote {CYCLE_BASELINE}, {TREE_BASELINE} and {LANGUAGE_BASELINE}")
        return 0
    files_checked, contracts_checked = check_purity(errors)
    known_cycles = check_cycles(errors)
    tree_breaks = check_tree_rule(errors)
    language_left = check_languages(errors)
    check_member_homes(errors)

    if errors:
        print("Architecture check FAILED:", file=sys.stderr)
        for err in errors:
            print(f"  - {err}", file=sys.stderr)
        return 1

    print(f"governance.architecture OK (files={files_checked}, contracts={contracts_checked}, cycles left={known_cycles}, "
          f"uses outside the module rule left={tree_breaks}, languages out of place left={language_left})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
