# AI-Driven Development Governance Rules

## 1. Context Budget & Size Limits
- **Root `AGENTS.md`:** Plain Markdown (NO YAML frontmatter), **<= 120 lines**. Holds only global DAG boundaries, decision gates, and verification commands.
- **Subtree `AGENTS.md`:** Plain Markdown (NO YAML frontmatter), **<= 80 lines**. Holds only local module invariants and scoped test commands.
- **Rule Files (`.agents/rules/*.md`):** Plain Markdown, **<= 120 lines** each. Never duplicate content already in `AGENTS.md`.
- **Skill Files (`.agents/skills/<name>/SKILL.md`):** Must comply with `agentskills.io`:
  - YAML frontmatter with required `name` (`^[a-z0-9]+(-[a-z0-9]+)*$`, matching parent folder name, <= 64 chars) and third-person `description` (10–1024 chars stating *what* and *when*).
  - Body **<= 350 lines**; move bulky templates or checklists into `references/` and link via relative markdown paths.

## 2. Anti-Contradiction & Evolution
- Before adding a new rule or skill, check `.agents/rules/` and `.agents/skills/` for overlap. Update or merge rather than creating conflicting rules.
- Use `.agents/skills/author-skill-or-rule/SKILL.md` whenever creating or modifying rules or skills.
- Every change to `AGENTS.md`, `.agents/rules/`, or `.agents/skills/` must pass:
  ```sh
  python3 scripts/check_agents_governance.py
  ```
