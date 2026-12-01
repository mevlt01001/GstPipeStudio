---
name: author-skill-or-rule
description: Creates, updates, or audits .agents/rules/, .agents/skills/, and AGENTS.md files while enforcing agentskills.io specs, line budgets, and zero contradictions. Use when adding or modifying any AI developer rule or skill.
---

# Author Skill or Rule

Keep the AI-Driven Development environment lean, non-contradictory, and mechanically verified.

## Workflow
1. **Check for Overlap:** Read `.agents/rules/governance.md` and list existing files in `.agents/rules/` and `.agents/skills/` before creating a new file. Merge into an existing file if the topic already has an owner.
2. **Choose the Right Artifact:**
   - **Rule (`.agents/rules/*.md` or `AGENTS.md`):** Always-on invariant that applies to every task in that directory scope. Keep `<= 120` lines (subtree `AGENTS.md` `<= 80` lines), NO YAML frontmatter.
   - **Skill (`.agents/skills/<name>/SKILL.md`):** On-demand multi-step procedure. Keep `<= 350` lines; move reference snippets into `references/`.
3. **Follow `agentskills.io` Format for Skills:**
   - Folder name must match `name` in YAML frontmatter (`^[a-z0-9]+(-[a-z0-9]+)*$`, `<= 64` chars).
   - Write `description` in third person (`10–1024` chars), stating clearly **what** the skill does and **when** to use it.
4. **Validate Mechanically:**
   ```sh
   python3 scripts/check_agents_governance.py
   ```
   Fix any reported budget, frontmatter, broken-link, or duplicate-name errors before committing.
