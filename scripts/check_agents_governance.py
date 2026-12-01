#!/usr/bin/env python3
"""Mechanical governance check for AGENTS.md, .agents/rules/, and agentskills.io skills."""
from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
if not (ROOT / "AGENTS.md").exists():
    # Fallback when invoked from gstpipestudio/scripts before Phase 2 move
    ROOT = pathlib.Path(__file__).resolve().parents[1]

NAME_RE = re.compile(r"^[a-z0-9]+(-[a-z0-9]+)*$")
LINK_RE = re.compile(r"\[[^\]]+\]\(([^)]+)\)")


def parse_frontmatter(text: str) -> tuple[dict[str, str] | None, str]:
    lines = text.splitlines()
    if not lines or lines[0].strip() != "---":
        return None, text
    end = None
    for i in range(1, len(lines)):
        if lines[i].strip() == "---":
            end = i
            break
    if end is None:
        return None, text
    meta: dict[str, str] = {}
    current_key: str | None = None
    for line in lines[1:end]:
        if not line.strip() or line.strip().startswith("#"):
            continue
        if line.startswith((" ", "\t")) and current_key:
            meta[current_key] = (meta[current_key] + " " + line.strip()).strip()
            continue
        if ":" in line:
            k, v = line.split(":", 1)
            current_key = k.strip()
            v = v.strip()
            if v in (">", ">-", "|", "|-"):
                v = ""
            meta[current_key] = v.strip("\"'")
    return meta, "\n".join(lines[end + 1 :])


def check_links(md_path: pathlib.Path, body: str, errors: list[str]) -> None:
    for match in LINK_RE.finditer(body):
        target = match.group(1).strip()
        if not target or target.startswith(("http://", "https://", "mailto:", "#", "customization://", "gps://")):
            continue
        target_path = target.split("#", 1)[0]
        if not target_path:
            continue
        resolved = (md_path.parent / target_path).resolve()
        if not resolved.exists():
            errors.append(f"{md_path.relative_to(ROOT)}: broken relative link '{target}'")


def check_skills_root(skills_root: pathlib.Path, errors: list[str]) -> int:
    if not skills_root.exists():
        return 0
    seen_names: set[str] = set()
    count = 0
    for skill_md in sorted(skills_root.glob("*/SKILL.md")):
        count += 1
        rel = skill_md.relative_to(ROOT)
        text = skill_md.read_text(encoding="utf-8")
        lines = text.splitlines()
        if len(lines) > 350:
            errors.append(f"{rel}: exceeds 350-line budget ({len(lines)} lines)")
        meta, body = parse_frontmatter(text)
        if meta is None:
            errors.append(f"{rel}: missing YAML frontmatter")
            continue
        name = meta.get("name", "")
        desc = meta.get("description", "")
        folder = skill_md.parent.name
        if name != folder:
            errors.append(f"{rel}: frontmatter name '{name}' != folder '{folder}'")
        if not (1 <= len(name) <= 64) or not NAME_RE.match(name):
            errors.append(f"{rel}: invalid skill name '{name}'")
        if name in seen_names:
            errors.append(f"{rel}: duplicate skill name '{name}'")
        seen_names.add(name)
        if not (10 <= len(desc) <= 1024):
            errors.append(f"{rel}: description must be 10..1024 chars (got {len(desc)})")
        check_links(skill_md, body, errors)
    return count


def main() -> int:
    errors: list[str] = []

    root_agents = ROOT / "AGENTS.md"
    if not root_agents.exists():
        errors.append("Missing root AGENTS.md")
    else:
        text = root_agents.read_text(encoding="utf-8")
        if parse_frontmatter(text)[0] is not None:
            errors.append("AGENTS.md: must not contain YAML frontmatter")
        lines = text.splitlines()
        if len(lines) > 120:
            errors.append(f"AGENTS.md: exceeds 120-line budget ({len(lines)} lines)")

    # Subtree AGENTS.md files
    for path in sorted(ROOT.rglob("AGENTS.md")):
        rel = path.relative_to(ROOT)
        if any(part.startswith("build") or part in (".archive", "external", "third_party") for part in rel.parts):
            continue
        if path == root_agents:
            continue
        text = path.read_text(encoding="utf-8")
        if parse_frontmatter(text)[0] is not None:
            errors.append(f"{rel}: AGENTS.md must not contain YAML frontmatter")
        if len(text.splitlines()) > 80:
            errors.append(f"{rel}: subtree AGENTS.md exceeds 80-line budget ({len(text.splitlines())} lines)")

    # .agents/rules/*.md
    rules_dir = ROOT / ".agents" / "rules"
    if not rules_dir.exists() or not list(rules_dir.glob("*.md")):
        errors.append("Missing .agents/rules/*.md")
    else:
        for rule_md in sorted(rules_dir.glob("*.md")):
            rel = rule_md.relative_to(ROOT)
            text = rule_md.read_text(encoding="utf-8")
            if not text.strip():
                errors.append(f"{rel}: rule file is empty")
            if parse_frontmatter(text)[0] is not None:
                errors.append(f"{rel}: rule file must not contain YAML frontmatter")
            if len(text.splitlines()) > 120:
                errors.append(f"{rel}: exceeds 120-line budget ({len(text.splitlines())} lines)")

    dev_skills = check_skills_root(ROOT / ".agents" / "skills", errors)
    if dev_skills == 0:
        errors.append("Missing developer skills under .agents/skills/*/SKILL.md")
    plugin_skills = check_skills_root(ROOT / "agent_plugin" / "gstpipestudio" / "skills", errors)

    if errors:
        print("AGENTS governance check FAILED:", file=sys.stderr)
        for err in errors:
            print(f"  - {err}", file=sys.stderr)
        return 1

    print(f"governance.agents OK (dev_skills={dev_skills}, plugin_skills={plugin_skills})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
