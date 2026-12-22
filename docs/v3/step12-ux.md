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

## 5. Still v2's

Version history and projects in the window
(`gps-project` has them), a notice when a file changes on the disk, settings, a first tour, notifications, the bridge
that lets an AI drive the open window.
