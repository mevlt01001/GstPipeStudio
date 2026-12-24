# Let an AI work with you

An AI helper that speaks MCP can use GstPipeStudio as you do: find elements, build a pipeline, check it, play it, measure it. It works on the
pipeline in front of you, and you watch each change appear.

It sees the real elements of your computer and gets GStreamer's own answer to each check. So it does not have to guess names from memory,
which is where such helpers usually go wrong.

## Connect

In the window: **Edit > Settings**, then **Connect** beside your helper. Or in a terminal:

```sh
gps-mcp --install-client claude-code
```

| Helper | Its name here |
|---|---|
| Claude Code | `claude-code` |
| Claude Desktop | `claude-desktop` |
| Codex | `codex` |
| Antigravity | `antigravity` |

Restart it, and ask something:

- "Show my webcam and record it at the same time."
- "Why is this pipeline slow?"
- "Put the time on the picture and make the camera's address a parameter."
- "Make an element that hides faces."

Another MCP client works too: the server's command is `gps-mcp`, without arguments, over stdin and stdout.

## Who is in charge

You are.

- Every change is one step. **Ctrl+Z** takes it back.
- What you change is never written over: if you changed something meanwhile, it has to look again.
- It cannot change a pipeline that runs, and it does not press Run in your window. It plays and measures in a process of its own.
- It saves `.conf` files and your own elements. When it plays a pipeline that records, that writes a file too. Before it goes over a file that
  is there, it has to say so and is told to ask you.
- It can do with a pipeline what you could do with one. So connect only a helper you trust.
- **View > AI Activity** lists all it did. `gps-mcp --activity` says the same in a terminal.
- **View > Let AI Clients Work Here** switches it off.

GstPipeStudio itself sends nothing anywhere. What your helper sends to its maker is between you and them.

## Without the window

When the window is closed, the helper works on a pipeline of its own and saves it as a file. `gps-mcp --headless` always works so.
