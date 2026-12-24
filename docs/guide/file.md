# The pipeline file

A pipeline is saved as a small text file, `something.conf`. You can read it, change it with any editor and keep it in Git: one change is a few
lines of difference.

```ini
[gstpipestudio]
version=1
name=hello
complete=1
next=2

[element:videotestsrc_0]
factory=videotestsrc
prop.num-buffers=60

[element:fakesink_1]
factory=fakesink

[link:0]
src=videotestsrc_0
srcpad=src
sink=fakesink_1
sinkpad=sink
caps=video/x-raw, width=(int)320, height=(int)240

[expose:pictures]
target=videotestsrc_0.num-buffers
```

| Section | Says |
|---|---|
| `[gstpipestudio]` | That it is one. `version` is always 1. `complete=1`: the last check found nothing missing. `next`: the number the next element gets. |
| `[element:NAME]` | An element: its `factory`, and `prop.…=…` for every property you set. |
| `[link:N]` | From which pad (`src`, `srcpad`) to which (`sink`, `sinkpad`). `caps`, when only this format may pass. |
| `[expose:NAME]` | A parameter: the property that `NAME=value` sets. |
| `[template:NAME]` | Another pipeline used as one box; `template` is its name. |

- A line that begins with `#` is a note. The window does not keep notes when it saves.
- In a value, `\n` is a new line and `\\` a backslash.
- A pad that is made on request has a number behind its name: `src_%u#0` is the first branch of a `tee`, `src_%u#1` the second.
- Where the boxes stand is not in this file, so that moving one is no change.
- Files of every earlier version open. What GstPipeStudio does not know in a file is passed over, and is gone once the file is saved.

Several pipelines of one job live in a folder with a `.gpsproj` file. Earlier states of a file are kept beside it in `.gpsstudio/`; **File >
Version History** (Ctrl+H) goes back to one. Add that folder to your `.gitignore`.
