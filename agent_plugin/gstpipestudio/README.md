# GstPipeStudio Agent Plugin

This plugin connects AI coding assistants (**Antigravity**, **Claude Code**, and **OpenAI Codex**) to **GstPipeStudio** via the audited `gps-mcp` MCP server and teaches the agent how to drive it safely and effectively.

## What Is Included

- **MCP Server (`gps-mcp`)**: 13 tools for inspecting GStreamer/DeepStream factories, editing pipelines atomically, validating negotiated caps, probing live latency/drop metrics, scaffolding/building C++17 `element_sdk` plugins, and compiling dual-personality `.so` runtimes.
- **Always-on Driver Rules (`rules/AGENTS.md`)**: Enforces inspect-before-inventing, clarify-before-mutating, atomic undoable edits + mandatory validation, and explicit product scope boundaries.
- **3 Progressive-Disclosure Skills**:
  1. `pipeline-architect` — Designing, modifying, validating, and profiling GStreamer/DeepStream pipelines.
  2. `custom-element-sdk` — Authoring and compiling custom C++17 `GstElement` plugins (`VideoFrame`, `AudioFrame`, `ByteStreamAdapter`, `Mailbox`, `CustomMeta`, `NVMM`).
  3. `runtime-so-handoff` — Exporting a validated pipeline as a `.so` (`RuntimeSDK` + `GstBin`) and generating a Host UI Integration Prompt.

## Installation

- **From GstPipeStudio GUI:** Open the bottom **MCP** panel (or **Help -> Welcome & Quick Tour…** Step 4) and click your AI client pill (**Antigravity**, **Claude Code**, **Codex**, or **Claude Desktop**).
- **From CLI:**
  ```sh
  gps-mcp --install-client all
  # or individually:
  gps-mcp --install-client antigravity
  gps-mcp --install-client claude-code
  gps-mcp --install-client codex
  ```
