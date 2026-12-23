# GstPipeStudio for AI clients

With this, an AI client (Claude Code, Claude Desktop, Codex, Antigravity) builds, checks, plays and measures GStreamer pipelines on your
computer, through `gps-mcp`. With the window open it works on the pipeline in front of you, and each of its changes is one step you can undo.

It holds the server's address (`gps-mcp`), a few rules, and three skills: building a pipeline, writing an element of one's own, and handing a
pipeline to another program.

## Connect

Install GstPipeStudio first. Then, in the window: **Edit > Settings**, and **Connect** beside your client. Or in a terminal:

```sh
gps-mcp --install-client claude-code    # or claude-desktop, codex, antigravity, all
gps-mcp --client-status
```

Restart the client, then ask it: "What does videotestsrc do?"

| Client | Its file | Where to look |
|---|---|---|
| Claude Code | `~/.claude.json` | `/mcp` |
| Claude Desktop | `~/.config/Claude/claude_desktop_config.json` | its connector settings |
| Codex | `~/.codex/config.toml` | `codex mcp list` |
| Antigravity | `~/.gemini/config/mcp_config.json` | its MCP servers |

`gps-mcp --uninstall-client <name>` takes it out again. Nothing else in those files is changed.
