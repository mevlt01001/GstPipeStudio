# Step 12: what v2 did better for its user

v2 and v3 were used side by side, with the same small jobs: begin a pipeline, add elements, go on from one, change it,
run it, make an element of one's own. v3's structure is the better one; this page is only about using it.

## 1. What was found

| Job | v2 | v3 before | v3 now |
|---|---|---|---|
| Begin | a text on the empty canvas | nothing said | the text, and a button that begins one |
| Add an element | Add menu, a dialog, a name | double click | also dragged from the list, onto a link or a box |
| What comes next | "Add after", only what fits | one searched the whole list | the "+" of a free pad, only what fits |
| Right click | long menus | nothing | a short menu for what is under it |
| Undo, a new tab | buttons | keys only | buttons and keys |
| Another one like it | Duplicate, copy and paste | – | Duplicate (Ctrl+D) |
| Files used before | Recent files | – | Open Recent |
| Zoom, tabs | keys | a bar, the mouse | keys too (Ctrl + = - 0 9, Ctrl+Tab) |
| Find anything | – | the palette (Ctrl+K) | it also looks in what an element does |
| Numbers while it runs | a panel to turn on | on every box, with charts | the words are explained on hover |
| An element of one's own | a form and C++ | blocks, script, C++ | also seen on a test picture |

## 2. Where the rules live

The window has no new rule (K3): behind a pad, in between and another one like it are `doc::Editor`'s (`AddAfter`,
`Duplicate`; operations `add_after`, `duplicate_element`; `gps-doc after`), what a pad gives is `doc::OfferOf`'s, what
takes it is the catalog's, when a command is on is `commands`'. The recent files are the window's list; the program
keeps them in its settings, as the theme.

## 3. The newcomer again

The test of step 11i was repeated on 12b by another tester who knew nothing of the program: the same wish, the same
rules. The goal was reached in 20 actions (34 before), and nothing was tried in vain after "Build and try". Where it
still stumbled is put right (12d): the empty canvas offers "Make an effect of your own…", the test picture moves in a
pipeline as it does in a trial (`forge::TestPicture`), and unnamed tabs are numbered.

## 4. By hand, and several at once (step 13)

- **A box is moved by dragging it**; near another's edge it jumps in line. From the first move on no box moves by
  itself: a new one is placed beside what it is linked to, a dropped one where it is let go. Edit > Undo takes moves
  back in their turn; View > Arrange the Pipeline (Ctrl+Shift+L) gives all back to the layout.
- **A place is no change of the document** (D21, docs/TEMPLATE_PLAN.md): it is not in the `.conf`, the tab does not ask to
  be saved for it, and the next opening lays the pipeline out anew.
- **Several:** Ctrl or Shift and a click, a rectangle drawn on the ground, or Ctrl+A; the middle button and the wheel
  move the view. A selection is moved, deleted, duplicated, cut, copied and pasted, with the links between its boxes.
  What is copied is `.conf` text, so another tab, another studio and `gps-doc` read it.
- Not done: a link goes round its own two boxes, but it may cross a third one put in its way.
- During a run boxes can be moved and copied; what would change the document is refused with the reason.

| Module | Its part |
|---|---|
| `geometry` (C44, new) | a new box's place among those that may not move |
| `doc.arrangement` (C67, new) | how long a place given by hand is kept, and its undo |
| `doc.diagram` | `Placement(graph, sizes, kept)`: the layout, or `geometry` when some stay |
| `doc.editrules` | `PartOf` (what is copied), `Append` (what is pasted, templates too), `Duplicate` of several |

From the command line: `gps-doc part <conf> <box>...`, the operations `add_part` and `duplicate_element` (several names
with commas), and `gps-doc layout` with the places that stay.

## 5. Earlier versions and projects (step 13b)

The rail has three buttons: Elements, Project, History. A click on another's shows its panel, on the shown one's hides it.

- **Every save keeps what it goes over** (D20), in a project or not, from the window, `gps-doc` and an AI alike: the
  newest 50, in `.gpsstudio/history/` beside the file (v2's place). v2 did so for projects only.
- **History** (View > Version History, Ctrl+H): each version by its time and by what the save after it did ("added
  queue_3; changed nvinfer_1"). Going back is a change like any other: undone with Ctrl+Z, in the file only once saved.
- **Project** (File > New Project, Ctrl+Shift+N; Open Project, Ctrl+Shift+O): the folder's pipelines and the copies of
  templates they use. It follows the document in front, and the folder when files come or go from outside. New Pipeline
  makes one and opens it; Delete moves one to the desktop's trash, refused while it is open. All Projects: those known.
- Not done: renaming a pipeline here; removing a project.

| Module | Its part |
|---|---|
| `doc.timeline` (C68, new) | how two versions are compared, and in which words |
| `doc.session` | `Save` keeps what it goes over and tells the project; `BackTo` a version |
| `doc.projectfile` | `NewProject`, `AddPipeline`, `RemovePipeline`, `ContentsOf` (they were the program's) |
| `ui.sidebar` (new) | how the panels take turns |
| `ui.explorer`, `ui.history` (new) | how a project and the versions are shown |
| `qtui` | `rows`: a list's row of two lines, the element list's too |

From the command line: `gps-doc versions <conf>` (with `then`), `gps-doc restore <conf> <saved>`,
`gps-project add <folder> <name>`, `gps-project remove <conf>`.

## 6. The file, changed by another program (step 13c)

The same `.conf` may be open in the window, at an AI (`gps-mcp`) and in an editor. The document remembers the text it last
read or wrote; the rule is `doc.session`'s (`CheckDisk`), for the window and the AI alike:

| The file | The document | What happens |
|---|---|---|
| changed | saved | it is as the file now, a step that Ctrl+Z takes back; a word in the status bar |
| changed | has changes of its own | a strip over it: Read It Again, or Keep Mine. Nothing is lost by either |
| cannot be read | either | the strip says so; it is looked at again when the file changes |
| holds the same, written another way | either | nothing is asked; it is saved |
| gone | either | it is not saved any more; Save writes the file again |

- **Save does not go over what another program wrote:** the window shows the strip, `save_pipeline` is refused unless
  `overwrite` is given (what it goes over is in the version history), and `get_pipeline_state` tells the AI of the change.
- During a run nothing is taken; it is looked at when the run ends.
- Not done: work back from hot exit does not know that the file changed while the studio was closed. A save keeps
  what it goes over.

| Module | Its part |
|---|---|
| `doc.session` | what another program did to the file, and what of it is taken |
| `qtui::FileWatch` (new) | how Qt is made to tell of it, also when a file is replaced |
| `ui.disknotice` (new) | when it is looked at, and how it is told |

**13d, found on the way:** a pipeline with two video windows (`autovideosink` twice) hung its validation for 18 s, then
said "the engine worker stopped answering": Xlib was not told that threads use it. `gst::Init` now tells it as
`gst-launch` does (C1).

## 7. An AI client works in the open window (step 14a)

`gps-mcp` and the window share **the document in front**, nothing else. v2 ran the tools inside the window, on its GUI
thread, so a long validation froze it; here every tool runs in `gps-mcp`, with its own engine, on a mirror of the document
(`doc::Session::Mirror`), and only an edit's result goes back.

| When | What happens |
|---|---|
| The window is open | before each tool the mirror is brought up to date; an `edit_pipeline` appears in the window as one step that Ctrl+Z takes back |
| The user edits meanwhile | the state's number tells it; the edit is done again on what is there now, three times at most |
| Another tab is in front, or the window was closed or opened | the next tool that works on the document is refused once: the client looks first (`get_pipeline_state`) |
| The pipeline runs, or the window asks something | the edit is refused, with what to ask the user |
| `open_pipeline`, `save_pipeline` | done by the window: a tab of its own; the same rules as Ctrl+S (13c), without a dialog |
| A custom element was built, a template saved | the window reads them again |
| `gps-mcp` has work of its own that is not saved | it stays with that until it is saved |

- **Who may:** a socket in the user's state folder, readable by the user alone; the other end's user is checked. It is not in
  `XDG_RUNTIME_DIR`: AI clients start `gps-mcp` with few variables, and `HOME` is one that is always there.
- **What the user sees:** "AI: claude-code" in the status bar once one has come, each change in words ("added queue_3").
  View > Let AI Clients Work Here turns it off; the choice is kept.
- `gps-mcp --headless`: always a document of its own.
- Not done: a second window lets nobody in while the first is open; an AI cannot press Run in the window (it plays the
  pipeline itself with `probe_pipeline_metrics`).

| Module | Its part |
|---|---|
| `ai.bridge` (C16) | how the two meet and what is sent |
| `ai.tools`, `desk` | whose document a tool works on, and that nobody's work is lost |
| `ui.aiguest` (C69) | what a client may do to the document in front, and when |

## 8. Settings (step 14b)

Edit > Settings (Ctrl+,): the theme, and AI clients connected with a button instead of a command. Every choice is on at
once; there is no OK.

| An AI client | What is said | Its button |
|---|---|---|
| starts this studio's `gps-mcp` | Connected | Disconnect |
| starts another program under the studio's name (v2's) | Uses another studio, and which program | Use this one |
| is here, without the studio | Not connected | Connect |
| is not here | Not found on this computer | off |

- `ai.clients` says **which** program is registered (`Client::command`), no longer only that one is; so v2 is never replaced
  without the user seeing it. `gps-mcp --client-status` prints it too.
- `ui.settings` (C70) has no rule about a client's file: the same `Install` and `Uninstall` as `gps-mcp --install-client`. A file
  that cannot be read is left as it is, and the window says so.
- The theme and "Let them work in this window" trigger the View menu's own actions: one way in.
- **Not a setting:** v2's folder for new projects (a new one is proposed beside the last), automatic alignment and curved links
  (boxes stay where they are put; Ctrl+Shift+L arranges).

## 9. Every program in the package (step 14c)

What the window does can be done without it (K2, [step8-core.md](step8-core.md)); now the package has those programs, each as
`<name>-v3` because v2's have the plain names:

| To | Program |
|---|---|
| make and change a pipeline, its templates, versions and backups | `gps-doc` |
| check it, play it, measure it | `gps-update`, `gps-run`, `gps-monitor` |
| make it from a `gst-launch-1.0` command, make a library of it | `gps-import`, `gps-ship` |
| find an element, make one of one's own | `gps-inspect`, `gps-element` |
| keep the pipelines of a job together | `gps-project` |
| find out why the studio does not run | `gps-doctor` |
| let an AI client work | `gps-mcp` |

- **The user's own elements are there for all of them.** Before, `gps-doc` could put one in a pipeline that `gps-run`,
  `gps-update`, `gps-monitor`, `gps-import`, `gps-inspect` and `gps-ship` then did not know. The gates show GStreamer the folder
  (`gst::ScanPlugins`); `gps-ship` looks there when `--plugins` names no other. Only `gps-inspect plugin-file` does not: it looks
  at one file alone.
- **`--help`** says what the program is for, its commands and an example, by the name it was called (`os::Helped`), so an
  example can be typed as it stands. What a program answers to wrong arguments is as before: other programs read it.
- **The GStreamer plugin** (`gstgpsconf`: each `.conf` in `GPS_PIPELINE_PATH` is an element) is in
  `/usr/lib/gstpipestudio-v3/gstreamer-1.0`, which GStreamer does not search by itself; v2's is where it does.
  `GST_PLUGIN_PATH` shows it.

## 10. What an outside review found (step 16a)

Seen from far, v3 lacked four things v2 did well, and a second reader (Antigravity's Carbon) found bugs in the engine and
the files. Four of its eight claims were true:

| Bug | Now |
|---|---|
| `save_pipeline` with `overwrite` went over any file, `~/.bashrc` too | `Session::Save`: a new place ends with `.conf` |
| A file changed while the program was closed was gone at the next save, when hot exit brought work back | the backup keeps what the file held (`<id>.file`); the notice of §6 shows |
| Two tabs checked at once: the first got a false error | a validation is ended only by its own token |
| A big pipeline sent to a hung worker waited for ever | `Worker::Ask` sends inside its loop: stop and the watchdog count |

What came back from v2:

- **What a link carries** is written on it: size, format, rate, and whose memory when it is not the system's. Of the last
  validation; kept while the document changes, replaced by the next. Not drawn where it would lie over a box; the mouse's
  tip and the inspector ("What flowed here…") say all fields. `model.capswords` (C73) says caps in words, `doc::FlowsOf`
  finds a reference's link inside its template, `gps-doc flows` prints it. Layers stand 110 apart, not 70, to make room.
- **Properties are searched** by name and description, or only the changed ones. The search stays while the same element is
  shown.
- **A parameter from the window:** the arrow beside a property lets it be set from outside (its name is asked), pressed
  again it is taken back. With nothing selected the inspector lists the pipeline's parameters. The operations are
  `expose_param` and `remove_param`, for `gps-doc edit` and the AI too.
- **An older element's C++** (made before step 11a) is shown and changed in the studio: a file without parts is one hole.
- **A check opens no video window** (`gst.unseen`, C74): an X11 sink gets a window that is never shown, so what it accepts is
  still what is checked. Limits: `waylandsink`, and `glimagesink` on Wayland, open their own. Wired by `engine.local`, so a
  library `gps-ship` makes does not need it.

## 11. Real DeepStream pipelines, end to end (step 17a)

The user's own face tracking (five H.264 cameras over RTSP → `nvstreammux` → `nvinfer` → `nvtracker` → tiler → screen) was
taken through v3 in the DeepStream 6.4 container: checked, run and measured in the window, exported, and the library played
from a C++ program. The cameras were stand-ins: recorded videos served over RTSP. It played as fast as `gst-launch-1.0`
does (about 25 pictures a second from each camera). The check was wrong in three ways, all from one mistake: its waits
began before the elements had started, and `nvinfer` takes seconds to load a model, or minutes to make its engine first.

| Seen | Now |
|---|---|
| "OK", but no caps on any NVIDIA link: the 1.5 s wait for live input was over before the cameras were connected | waits begin when the elements have started; a live pipeline is done 3 s after the last thing that was negotiated |
| A model that cannot be loaded: "no buffer arrived within 10000 ms" | what the element said, and which one it was |
| A first engine build (54 s for a small model) was killed after 12 s, so Run never opened | the start has its own limit, 10 minutes (`kValidateStartLimitMs`); the window says what it waits for, Cancel and an edit end it |

A timeout the caller chooses (`gps-update --timeout-ms`) is still for all of it. The price: an element that hangs while it
starts is noticed after 10 minutes, not 12 seconds, unless it is cancelled; the two cannot be told apart from outside.

## 12. Still v2's

A first tour (the empty canvas says how to start) and notifications (the status bar says what happened).
