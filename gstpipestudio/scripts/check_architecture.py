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
    src = ROOT / "src"
    apps = ROOT / "apps"

    for child in sorted(src.iterdir()):
        if child.is_dir() and child.name not in SRC_ALLOWLIST:
            errors.append(f"src/{child.name}: unauthorized domain directory (allowlist: {sorted(SRC_ALLOWLIST)})")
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


def main() -> int:
    errors: list[str] = []
    if (ROOT / "src").exists():
        files_checked, contracts_checked = check_src_layout(errors)
        mode = "pitchfork-lakos"
    else:
        files_checked, contracts_checked = check_legacy_layout(errors)
        mode = "pre-migration"

    if errors:
        print(f"Architecture check ({mode}) FAILED:", file=sys.stderr)
        for err in errors:
            print(f"  - {err}", file=sys.stderr)
        return 1

    print(f"governance.architecture OK (mode={mode}, files={files_checked}, contracts={contracts_checked})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
