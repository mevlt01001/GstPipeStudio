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

GstPipeStudio ships the local `gps-mcp` server. Register it for the AI clients you use under your own account after installing GstPipeStudio.

- **From GstPipeStudio:** Open the **MCP** panel or **Help → Welcome & Quick Tour…** and select your client.
- **From a terminal:**
  ```sh
  gps-mcp --install-client all
  # Or register individual clients.
  gps-mcp --install-client antigravity
  gps-mcp --install-client claude-code
  gps-mcp --install-client claude-desktop
  gps-mcp --install-client codex
  gps-mcp --client-status
  ```

| Client | User configuration on Linux | Verify in the client |
| --- | --- | --- |
| Antigravity | `~/.gemini/config/mcp_config.json` | `agy mcp list` or **Customizations → MCP Servers** |
| Claude Code | `~/.claude.json` | `claude mcp list` or `/mcp` |
| Claude Desktop | `~/.config/Claude/claude_desktop_config.json` | Restart Claude Desktop and inspect its MCP settings |
| Codex | `~/.codex/config.toml` | `codex mcp list` or the **MCP servers** settings |

The server is named `gstpipestudio`. Reload the client after registering, then ask it to find the GStreamer element `videotestsrc`. Codex shows the direct registration under **MCP servers**. Native plugin bundles have their own installation flows and appear in each client's plugin manager.

For source builds, run `cmake --build <build-dir> --target install-mcp-clients` on the machine that runs the AI clients. The registered command points to that build's executable, so keep the build directory available. With an installed desktop package, use the packaged `gps-mcp` command instead.
