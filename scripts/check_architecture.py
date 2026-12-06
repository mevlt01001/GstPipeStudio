#!/usr/bin/env python3
"""Parnas two-structures architecture checker: module tree, acyclic uses DAG, levels, and module invariants."""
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

COMPONENT_ROOTS = ("pipeline", "gstreamer", "studio", "gui", "sdk")
LIBRARIES = ("sdk",)
COMPONENT_GROUPS = {"sdk/element:port": "sdk/element:element"}
QT_FREE_GATES = (
    "common.h",
    "templatepath.h",
    "gps-inspect.cpp",
    "gps-update.cpp",
    "gps-run.cpp",
    "gps-import.cpp",
    "gps-monitor.cpp",
    "gstgpsconf.cpp",
)
QT_FREE_CMAKE_TARGETS = {"gps-inspect", "gps-update", "gps-run", "gps-import", "gps-monitor", "gstgpsconf", "${tool}"}
VIOLATION_BASELINE = pathlib.Path(__file__).resolve().parent / "architecture_violations.txt"

# A QSettings on a file named with QSettings::IniFormat is only a file format, not application state.
APP_STATE_RE = re.compile(
    r"\bQSettings\b(?![^;\n]*IniFormat)(?![>\w])|\b(QStandardPaths|qEnvironmentVariable\w*|getenv|qgetenv)\b"
)
CLASS_RE = re.compile(r"^\s*(?:class|struct)\s+(\w+)\b[^;]*\{", re.MULTILINE)
DEFINITION_RE = re.compile(
    r"^(?:[A-Za-z_][\w:<>,\*& ]*?[\s\*&])?(\w+)::~?\w+\s*\([^;{]*\)\s*(?:const\s*)?(?:noexcept\s*)?(?::[^;{]*)?\{",
    re.MULTILINE,
)
CMAKE_CALL_RE = re.compile(r"\b(gps_component|gps_family|gps_node)\(\s*([^)\s]+)([^)]*)\)", re.DOTALL)
CMAKE_LINK_RE = re.compile(r"target_link_libraries\(\s*(\S+)\s+(?:PRIVATE|PUBLIC|INTERFACE)\s+([^)]+)\)", re.DOTALL)
PROTO_CLASS_RE = re.compile(r"(?<!enum\s)\bclass\s+(I[A-Z][A-Za-z0-9_]*)\b[^{;]*\{")


def strip_comments_and_strings(text: str) -> str:
    text = RAW_STR_RE.sub("", text)
    text = BLOCK_COMMENT_RE.sub("", text)
    text = LINE_COMMENT_RE.sub("", text)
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


def is_library(module: str) -> bool:
    return any(module == lib or module.startswith(lib + "/") for lib in LIBRARIES)


def is_ancestor(anc: str, desc: str) -> bool:
    if anc == desc:
        return False
    if anc == "":
        return desc != ""
    return desc.startswith(anc + "/")


def tree_files() -> list[pathlib.Path]:
    """Every source and header of the tree: the root's own files and the folders under it, without tests/examples."""
    files = [p for p in ROOT.iterdir() if p.is_file() and p.suffix in (".h", ".hpp", ".cpp", ".c")]
    for root in COMPONENT_ROOTS:
        base = ROOT / root
        if base.exists():
            files += [
                p
                for p in base.rglob("*")
                if p.suffix in (".h", ".hpp", ".cpp", ".c")
                and "tests" not in p.relative_to(ROOT).parts
                and "examples" not in p.relative_to(ROOT).parts
            ]
    return sorted(files)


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


def parse_cmake() -> tuple[dict[str, tuple[str, list[str]]], dict[str, list[str]], dict[str, bool], dict[str, list[str]]]:
    """Return (comp_targets, node_children, mod_has_qt, root_target_deps)."""
    cmakes = [ROOT / "CMakeLists.txt"]
    for root in COMPONENT_ROOTS:
        base = ROOT / root
        if base.exists():
            cmakes += sorted(base.rglob("CMakeLists.txt"))

    comp_targets: dict[str, tuple[str, list[str]]] = {}
    node_children: dict[str, list[str]] = {}
    mod_has_qt: dict[str, bool] = {}
    root_target_deps: dict[str, list[str]] = {}

    for cm in cmakes:
        rel_dir = cm.parent.relative_to(ROOT).as_posix()
        if rel_dir == ".":
            rel_dir = ""
        if "tests" in rel_dir.split("/") or "examples" in rel_dir.split("/"):
            continue
        text = re.sub(r"#[^\n]*", "", cm.read_text(encoding="utf-8", errors="replace"))
        for m in CMAKE_CALL_RE.finditer(text):
            kind, tgt, args = m.groups()
            toks = args.split()
            if kind == "gps_node":
                node_children[tgt] = [t for t in toks if not t.startswith("$")]
                continue
            deps: list[str] = []
            parts: list[str] = []
            mode: str | None = None
            has_qt = False
            for tok in toks:
                if tok in ("DEPS", "PARTS", "MEMBERS"):
                    mode = tok
                elif tok == "QT":
                    has_qt = True
                elif mode == "DEPS":
                    deps.append(tok)
                    if tok.startswith("Qt6::"):
                        has_qt = True
                elif mode in ("PARTS", "MEMBERS"):
                    parts.append(f"{tgt}_{tok}")
            if has_qt:
                mod_has_qt[rel_dir] = True
            if kind == "gps_family":
                comp_targets[f"{tgt}_base"] = (rel_dir, deps)
                node_children[tgt] = [f"{tgt}_base"] + parts
            else:
                comp_targets[tgt] = (rel_dir, deps + parts)
        if rel_dir == "":
            for m in CMAKE_LINK_RE.finditer(text):
                tgt, libs = m.groups()
                root_target_deps.setdefault(tgt, []).extend(libs.split())
    return comp_targets, node_children, mod_has_qt, root_target_deps


def build_uses_graph(
    comp_graph: dict[str, set[str]],
    comp_module: dict[str, str],
    comp_targets: dict[str, tuple[str, list[str]]],
    node_children: dict[str, list[str]],
) -> dict[str, set[str]]:
    """Build the module uses DAG from #include edges and direct CMake component DEPS."""
    uses: dict[str, set[str]] = {
        m: set() for m in set(comp_module.values()) if not is_library(m)
    }
    for c, deps in comp_graph.items():
        u = comp_module[c]
        if is_library(u):
            continue
        for d in deps:
            v = comp_module[d]
            if u != v and not is_library(v):
                uses[u].add(v)
    for _tgt, (u, deps) in comp_targets.items():
        if is_library(u):
            continue
        uses.setdefault(u, set())
        for d in deps:
            if d in comp_targets:
                v = comp_targets[d][0]
                if u != v and not is_library(v):
                    uses[u].add(v)
    return uses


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


def current_cycles(comp_graph: dict[str, set[str]], comp_module: dict[str, str], uses: dict[str, set[str]]) -> list[str]:
    lines = [f"component: {' <-> '.join(part)}" for part in cycles(comp_graph)]
    lines += [f"module: {' <-> '.join(part)}" for part in cycles(uses)]
    depths = {len(m.split("/")) for m in uses if m}
    for depth in sorted(depths):
        nodes: dict[str, set[str]] = {}
        for m, deps in uses.items():
            if not m:
                continue
            parts = m.split("/")
            if len(parts) <= depth:
                continue
            node = "/".join(parts[:depth])
            nodes.setdefault(node, set()).update("/".join(d.split("/")[:depth]) for d in deps if d and len(d.split("/")) > depth)
        for node, deps in nodes.items():
            deps.discard(node)
        lines += [f"node: {' <-> '.join(part)}" for part in cycles(nodes) if len(part) > 1]
    return sorted(set(lines))


def compute_levels(uses: dict[str, set[str]]) -> dict[str, int]:
    memo: dict[str, int] = {}

    def level_of(m: str) -> int:
        if m in memo:
            return memo[m]
        deps = uses.get(m, set())
        lvl = 0 if not deps else 1 + max(level_of(d) for d in deps)
        memo[m] = lvl
        return lvl

    for mod in sorted(uses):
        level_of(mod)
    return memo


def check_ancestor_and_sdk_uses(
    comp_graph: dict[str, set[str]],
    comp_module: dict[str, str],
    comp_targets: dict[str, tuple[str, list[str]]],
    node_children: dict[str, list[str]],
    uses: dict[str, set[str]],
    errors: list[str],
) -> None:
    def expand(tgt: str, seen: set[str] | None = None) -> set[str]:
        if seen is None:
            seen = set()
        if tgt in seen:
            return set()
        seen.add(tgt)
        if tgt in comp_targets:
            return {comp_targets[tgt][0]}
        if tgt in node_children:
            out: set[str] = set()
            for ch in node_children[tgt]:
                out |= expand(ch, seen)
            return out
        return set()

    for user in sorted(uses):
        for used in sorted(uses[user]):
            if is_ancestor(used, user):
                errors.append(f"ancestor use: {user or '.'} -> {used or '.'}")

    for _tgt, (user, deps) in sorted(comp_targets.items()):
        for d in deps:
            for used in sorted(expand(d)):
                if is_library(user) and not is_library(used):
                    errors.append(f"sdk dependency: {user} -> {used or '.'}")
                elif not is_library(user) and not is_library(used) and is_ancestor(used, user):
                    msg = f"ancestor use: {user or '.'} -> {used or '.'}"
                    if msg not in errors:
                        errors.append(msg)

    for c, deps in comp_graph.items():
        user = comp_module[c]
        if is_library(user):
            for d in deps:
                used = comp_module[d]
                if not is_library(used):
                    errors.append(f"sdk dependency: {user} -> {used or '.'}")


def check_protocol_headers(files: list[pathlib.Path], violations: list[str]) -> int:
    protocols = 0
    for path in files:
        if path.suffix not in (".h", ".hpp"):
            continue
        rel = path.relative_to(ROOT)
        if is_library(module_of(rel)):
            continue
        cleaned = strip_comments_and_strings(path.read_text(encoding="utf-8", errors="replace"))
        for m in PROTO_CLASS_RE.finditer(cleaned):
            protocols += 1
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
                violations.append(f"protocol: {rel}: '{cls_name}' must declare 'virtual ~{cls_name}() = default;'")
            pure_count = len(re.findall(r"=\s*0\s*;", body))
            if pure_count == 0:
                violations.append(f"protocol: {rel}: '{cls_name}' has 0 pure virtual methods")
            if pure_count > 8:
                violations.append(f"protocol: {rel}: '{cls_name}' has {pure_count} pure virtual methods (max 8)")
            # Zero non-static data members at top level of the protocol class body
            bdepth = 0
            stmt = []
            for ch in body:
                if ch == "{":
                    bdepth += 1
                    stmt.append(ch)
                elif ch == "}":
                    bdepth -= 1
                    stmt.append(ch)
                elif ch == ";" and bdepth == 0:
                    s = "".join(stmt).strip()
                    stmt.clear()
                    if not s or s.endswith(":"):
                        continue
                    s_nolead = re.sub(r"^(?:public|protected|private)\s*:", "", s).strip()
                    if not s_nolead:
                        continue
                    if s_nolead.startswith(("using ", "typedef ", "static ", "friend ", "enum ", "struct ", "class ")):
                        continue
                    if "(" in s_nolead:
                        continue
                    violations.append(f"protocol: {rel}: '{cls_name}' must have zero non-static data members ('{s_nolead}')")
                else:
                    if bdepth == 0:
                        stmt.append(ch)
    return protocols


def check_qt_and_gst_boundaries(
    files: list[pathlib.Path],
    comp_graph: dict[str, set[str]],
    comp_module: dict[str, str],
    comp_targets: dict[str, tuple[str, list[str]]],
    node_children: dict[str, list[str]],
    mod_has_qt: dict[str, bool],
    root_target_deps: dict[str, list[str]],
    violations: list[str],
) -> None:
    def expand(tgt: str, seen: set[str] | None = None) -> set[str]:
        if seen is None:
            seen = set()
        if tgt in seen:
            return set()
        seen.add(tgt)
        out: set[str] = set()
        if tgt in comp_targets:
            mod, deps = comp_targets[tgt]
            out.add(mod)
            for d in deps:
                out |= expand(d, seen)
        elif tgt in node_children:
            for ch in node_children[tgt]:
                out |= expand(ch, seen)
        return out

    gate_comps = {f":{pathlib.Path(g).stem}" for g in QT_FREE_GATES}
    seen_c = set(gate_comps & set(comp_graph.keys()))
    stack = list(seen_c)
    while stack:
        c = stack.pop()
        for d in comp_graph.get(c, ()):
            if d not in seen_c:
                seen_c.add(d)
                stack.append(d)

    qt_free_mods = {comp_module[c] for c in seen_c if comp_module[c]}
    for tgt in QT_FREE_CMAKE_TARGETS:
        for d in root_target_deps.get(tgt, ()):
            qt_free_mods |= {m for m in expand(d) if m}

    for mod in sorted(qt_free_mods):
        if mod_has_qt.get(mod):
            violations.append(f"qt-free: {mod}/CMakeLists.txt links Qt")

    for path in files:
        rel = path.relative_to(ROOT)
        text = rel.as_posix()
        mod = module_of(rel)
        in_qt_free = (
            text in QT_FREE_GATES
            or mod in qt_free_mods
            or mod.startswith(("pipeline/", "gstreamer/"))
            or mod in ("pipeline", "gstreamer")
            or is_library(mod)
        )
        allows_gst = text in QT_FREE_GATES or mod == "gstreamer" or mod.startswith("gstreamer/") or is_library(mod)
        for inc in includes_of(path):
            if in_qt_free and is_qt_header(inc):
                violations.append(f"qt-free: {rel} includes Qt header '{inc}'")
            if not allows_gst and inc.startswith("gst/"):
                violations.append(f"gst-free: {rel} includes GStreamer header '{inc}'")


def check_header_jobs(files: list[pathlib.Path], violations: list[str]) -> None:
    for path in files:
        if path.suffix not in (".h", ".hpp"):
            continue
        rel = path.relative_to(ROOT)
        if is_library(module_of(rel)):
            continue
        first = (path.read_text(encoding="utf-8", errors="replace").splitlines() or [""])[0]
        pattern = re.compile(rf"^//\s*(?:[\w./-]+/)?{re.escape(path.name)}\s*[–-]\s*\S")
        if not pattern.match(first):
            violations.append(f"header job: {rel}")


def check_member_homes(files: list[pathlib.Path], violations: list[str]) -> None:
    def component(p: pathlib.Path) -> str:
        c = f"{module_of(p.relative_to(ROOT))}:{p.stem}"
        return COMPONENT_GROUPS.get(c, c)

    declared: dict[str, set[str]] = {}
    for p in files:
        if p.suffix in (".h", ".hpp"):
            for m in CLASS_RE.finditer(strip_comments_and_strings(p.read_text(encoding="utf-8", errors="replace"))):
                declared.setdefault(m.group(1), set()).add(component(p))

    headers = {component(p) for p in files if p.suffix in (".h", ".hpp")}
    for p in files:
        entry = len(p.relative_to(ROOT).parts) == 1
        if p.suffix in (".cpp", ".c") and not entry and component(p) not in headers:
            violations.append(f"member home: {p.relative_to(ROOT)} has no header of its own name")
    for p in files:
        if p.suffix not in (".cpp", ".c"):
            continue
        for m in DEFINITION_RE.finditer(strip_comments_and_strings(p.read_text(encoding="utf-8", errors="replace"))):
            owners = declared.get(m.group(1), set())
            if len(owners) == 1 and component(p) not in owners:
                violations.append(
                    f"member home: {p.relative_to(ROOT)} defines members of {m.group(1)} ({next(iter(owners))}'s)"
                )


def check_app_state(files: list[pathlib.Path], violations: list[str]) -> None:
    seen_hits: set[str] = set()
    for path in files:
        rel = path.relative_to(ROOT)
        mod = module_of(rel)
        if not mod:
            continue
        cleaned = strip_comments_and_strings(path.read_text(encoding="utf-8", errors="replace"))
        if APP_STATE_RE.search(cleaned):
            hit = f"app state: {mod} ({path.name})"
            if hit not in seen_hits:
                seen_hits.add(hit)
                violations.append(hit)


def check_resource_ownership(
    files: list[pathlib.Path],
    uses: dict[str, set[str]],
    violations: list[str],
) -> None:
    qt_res_re = re.compile(r"\bqt_add_resources\(\s*\S+\s+(\w+)")
    init_res_re = re.compile(r"\bQ_INIT_RESOURCE\(\s*(\w+)\s*\)")
    owners: dict[str, str] = {}
    for cmake in ROOT.rglob("CMakeLists.txt"):
        rel = cmake.relative_to(ROOT)
        if any(part.startswith("build") or part in (".git", "external", "tests") for part in rel.parts):
            continue
        mod = module_of(rel)
        for m in qt_res_re.finditer(cmake.read_text(encoding="utf-8", errors="replace")):
            owners[m.group(1)] = mod

    def reaches(start: str) -> set[str]:
        seen: set[str] = set()
        stack = [start]
        while stack:
            cur = stack.pop()
            for nxt in uses.get(cur, ()):
                if nxt not in seen:
                    seen.add(nxt)
                    stack.append(nxt)
        return seen

    for path in files:
        cleaned = strip_comments_and_strings(path.read_text(encoding="utf-8", errors="replace"))
        for m in init_res_re.finditer(cleaned):
            res = m.group(1)
            owner = owners.get(res)
            if not owner:
                continue
            rel = path.relative_to(ROOT)
            caller = module_of(rel)
            if caller != owner and owner not in reaches(caller):
                violations.append(
                    f"resource-order: {rel} initializes resource '{res}' owned by '{owner}' without dependency"
                )


def main() -> int:
    files = tree_files()
    comp_graph, comp_module = component_graph()
    comp_targets, node_children, mod_has_qt, root_target_deps = parse_cmake()
    uses = build_uses_graph(comp_graph, comp_module, comp_targets, node_children)

    hard_errors: list[str] = []
    for cyc in current_cycles(comp_graph, comp_module, uses):
        hard_errors.append(f"dependency cycle: {cyc}")
    check_ancestor_and_sdk_uses(comp_graph, comp_module, comp_targets, node_children, uses, hard_errors)

    if "--levels" in sys.argv:
        if hard_errors:
            print("Cannot compute levels while cycles or ancestor uses exist:", file=sys.stderr)
            for err in hard_errors:
                print(f"  - {err}", file=sys.stderr)
            return 1
        levels = compute_levels(uses)
        for mod, lvl in sorted(((m, l) for m, l in levels.items()), key=lambda item: (-item[1], item[0] or ".")):
            print(f"{lvl:2d}  {mod or '.'}")
        return 0

    violations: list[str] = []
    protocols = check_protocol_headers(files, violations)
    check_qt_and_gst_boundaries(
        files, comp_graph, comp_module, comp_targets, node_children, mod_has_qt, root_target_deps, violations
    )
    check_header_jobs(files, violations)
    check_member_homes(files, violations)
    check_app_state(files, violations)
    check_resource_ownership(files, uses, violations)

    now = sorted(set(violations))
    if "--write-baseline" in sys.argv or "--write-baselines" in sys.argv:
        VIOLATION_BASELINE.write_text(
            "# Current architecture violations still to fix (scripts/check_architecture.py). Only ever shrinks.\n"
            + ("\n".join(now) + "\n" if now else ""),
            encoding="utf-8",
        )
        print(f"wrote {VIOLATION_BASELINE} ({len(now)} violations)")
        return 0

    known: set[str] = set()
    if VIOLATION_BASELINE.exists():
        known = {
            line.strip()
            for line in VIOLATION_BASELINE.read_text(encoding="utf-8").splitlines()
            if line.strip() and not line.startswith("#")
        }

    baseline_errors: list[str] = []
    for line in sorted(set(now) - known):
        baseline_errors.append(f"new architecture violation (fix it; do not list it): {line}")
    for line in sorted(known - set(now)):
        baseline_errors.append(f"violation is gone, strike it from {VIOLATION_BASELINE.name}: {line}")

    all_errors = hard_errors + baseline_errors
    if all_errors:
        print("Architecture check FAILED:", file=sys.stderr)
        for err in all_errors:
            print(f"  - {err}", file=sys.stderr)
        return 1

    levels = compute_levels(uses)
    max_lvl = max(levels.values()) if levels else 0
    print(
        f"governance.architecture OK (files={len(files)}, modules={len(uses)}, max level={max_lvl}, "
        f"protocols={protocols}, cycles=0, violations left={len(now)})"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
