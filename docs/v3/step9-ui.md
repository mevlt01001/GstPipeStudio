# v3 step 9 – the interface

Step 8 finished everything that is not the interface: every module the window uses is used by a command-line
program too (`check_uses.py` rule 5, K2 of [step8-core.md](step8-core.md)), except the four whose rules need a
program a person works in (`INTERACTIVE`). Step 9 is the interface: designed as a Claude artifact, built in the
Qt window. The window keeps calling the modules, the same code the command-line programs call; it does not start
those programs for each click (a validation 35 ms after each edit, a run's metrics as they come, undo: they need
one process that stays open). The one program it does start is `gps-engine-worker`, as before.

## 1. Design

The canvas "GstPipeStudio themes: light and dark" (https://claude.ai/artifact/GagE2camfgoES9mF652q7i) holds the
three colour directions and the main window, dark and light, 1440×900. The user's design system (Geist, Outfit,
Geist Mono; spacing, radii) is its base. The user asked for panes resized by dragging their borders, the border
lit while it is held, and the corner where two borders meet moving both (a screen recording, 2026-12-19).

## 2. Colours: the combined direction

GStreamer's blue designs (the selection, a pad, the focus), NVIDIA's green runs (the Run button, a flowing link,
Playing, a rate), GStreamer's red is an error. The ground is a neutral graphite (dark) or paper (light). The
logos' colours are used, never the logos. On light, green and blue as text are darkened to read (4.5:1); Run's
fill stays NVIDIA's #76B900 on both.

| Role | Dark | Light |
|---|---|---|
| background / panel / raised | #111214 / #17191c / #1f2226 | #f4f5f7 / #ffffff / #ffffff |
| text / muted | #e7e9ec / #9aa0a8 | #181a1f / #575c66 |
| accent (designing) | #8c8cff | #3232cc |
| run / on run | #76b900 / #0b1400 | #76b900 / #0b1400 |
| live (running) | #8fd400 | #4f7d00 |
| error / warning | #ff6b6b / #f2b54a | #c81e1e / #8a5a00 |

## 3. Steps

| Step | What | Done |
|---|---|---|
| 9a | Two schemes in `qtui` (dark, light; System follows the desktop), View > Theme, the choice kept in `os::Places::settings` by the gate; every screen draws again when the scheme changes | ✓ |
| 9b | The frame: a top bar (the menus, the pipeline's word, Validate / Stop / Run), a rail, an inspector on the right, the drawer below; every border dragged, lit while held, a corner moving two | ✓ |
| 9c | The canvas's look: a dotted ground, boxes with name and factory, NVIDIA's mark, square links that flow while running, zoom buttons | ✓ |
| 9d | The command palette (Ctrl+K): every command and every element, typed for | ✓ |

## 4. 9a – the schemes

- `qtui/theme`: `Scheme {kSystem, kDark, kLight}`, `ColorsOf`, `Current`, `IsDark`, `NameOf`, `SchemeNamed`,
  `IsSchemeChange`; `Apply(scheme)` puts the palette and, for System, follows the desktop's changes
  (`QStyleHints::colorSchemeChanged`; no desktop says: dark). New roles: `raised`, `accent_soft`, `run`, `on_run`,
  `nvidia`.
- Screens take colours from `Current()`. The canvas, the element list and the validation pane draw again when
  their `changeEvent` `IsSchemeChange`; the property form's subtitle uses the palette's placeholder colour. Qt
  tells widgets in the event loop, after `Apply` returns.
- The settings file: `$XDG_CONFIG_HOME/GstPipeStudio/gstpipestudio/settings.ini`, or `GPS_USER_DIR/config/` (tests).
  The gate reads `theme` before the window opens and writes it when View > Theme changes; modules keep no state.
- A validation that is complete is now told in `live` (green), not in the accent: the accent is designing's.

## 5. 9b – the frame

- `qtui/splitter` (`qtui::Splitter`): a border is a hairline in `line`, 3 px of `accent` while the mouse is on it
  or it is held. Pressed where a border of the other direction meets it (looked for 4 px around the press, under
  the mouse), it moves that one too and lights it; the cursor shows the four arrows there. The window's panes
  (elements | tabs | inspector) and each document's (canvas over drawer) use it, so the drawer's top and the
  inspector's left move together from their T.
- `ui.topbar` (new, L1 among the UI): the menus (a QMenuBar inside the bar, not the desktop's), the pipeline's
  word (Running, Validating…, ✓ Valid · n elements, Not complete, Problems, Not validated; nothing for an empty
  canvas), and Validate, Stop and Run as QToolButtons on the window's actions, so they are on, off and explained
  as the menus are. It is the window's menu widget.
- The window: a rail (one button for now: the element list), the element list on the left, the tabs in the
  middle, the inspector (the property form) on the right. Tabs close with the scheme's "×".
- `qtui`'s style sheet names the frame's parts (`TopBar`, `Rail`, `RailButton`, `Side`, `Inspector`,
  `PaneTitle`, `Validate`, `Stop`, `Run`, `TabClose`) and makes lists, tabs, headers and fields flat; it is put
  again with each scheme.
- Not yet: tabs in the top bar (they stay over the canvas), the command search (9d), the rail's other panes
  (Explorer, Templates, Plugins: none of them exists yet).

## 6. 9c – the canvas

- The ground is drawn by the canvas (`drawBackground`): `background`, and a dot of `grid` every 16 px while the
  zoom is 50% or more.
- A box: rounded 8, a line under its name and factory; an element whose factory `nvidia::Badge` names gets a dot
  of NVIDIA green after its name (tooltip "NVIDIA"); the rule stays in `nvidia.badge`.
- Links go square (across, up or down, across); a sink behind its src is gone round, out of both boxes. While
  a pipeline runs (`CanvasView::Flow`, from the window's command state) they are dashes of `live` that move every
  40 ms; otherwise a line of `link`.
- The zoom: −, the level, + and Fit in the canvas's corner; Ctrl+wheel as before. Kept between 25% and 300%; Fit
  shows every box, never larger than life.
- Not yet: a rate badge on a sink (the notes under the boxes say the numbers), boxes moved by hand.

## 7. 9d – the command palette

- `ui.palette` (new): `CommandPalette`, a pop-up under the top bar, and `Match`, how typed text picks an entry
  (the whole text, its start, a word's start, inside, its letters in order; case does not matter). Up and Down
  choose, Enter runs, Escape or a click on the window goes. An entry that cannot run now is shown greyed with
  why, and is not run. It is as tall as its rows, up to twelve.
- The window gives it every command (its keys, and the command rule's reason when it is off), the three themes,
  the templates and the elements the element list shows (NVIDIA's said). An element or a template is added as a
  double click in the list adds it. View > Command Palette… and Ctrl+K open it, and the top bar's search field.
- The palette finds; it decides nothing: what can run is `commands`' rule, what an element is the catalog's.

## 8. 10a – the studio's own frame, and narrow windows

The user's review of the 9d .deb (2026-12-20): one bar, not two; the inspector slid sideways when narrowed; the
top bar's buttons went off the window's side.

- `qtui/frame`: `Frameless(window)` takes the desktop's title bar away; the window's edges (6 px) resize it
  through `QWindow::startSystemResize`, so the desktop snaps and tiles it as before. `MoveWindow` and
  `ToggleMaximized` are what a press and a double click on a bar do.
- The top bar is the title bar: dragged it moves the window, double-clicked it maximizes; minimize, maximize
  (restore) and close are on its right. Narrower than 1180 px the search says "Search…", than 1100 the brand
  goes, than 920 the pipeline's word; the menus fold into "»". The window is at least 760 × 480, so Run and the
  window's buttons are always inside.
- The property form shrinks: a value goes under its name when the pane is narrow (`WrapLongRows`), a list is
  as wide as six letters, a long title wraps, and the form never scrolls sideways.

## 9. 10b – the metrics pane: what to watch, and what it means

The user's review: the chart drew things not wanted, its scale read "0 … 0,0", and a user could not tell what a
number means or watch several.

- `doc.trend` owns what the numbers mean: `TitleOf`, `UnitOf`, `WhatOf` (a sentence for someone new to
  GStreamer), and `ChartMetrics()`, the numbers worth a chart, the most telling first: throughput, processing,
  latency, dropped, queued. Pending and input rate stay in the table only.
- `Number` writes three figures and never by the locale (`std::to_chars`): "0.042", not "0,0". `ScaleTop` rounds
  a chart's top to 1, 2, 2.5 or 5 of a power of ten. A sample's time is kept, so a chart's time axis is real
  ("−6 s … now"), and a short run fills the chart.
- The pane: WATCH chips (several at once, a chart each, side by side; a hover tells what the number means),
  ELEMENT chips in each line's colour (click hides a line, hover picks it out, a table row does too); a hover on
  a chart shows that moment's values. The table leaves out a column no element knows; its headers tell the same
  meaning. Charts and table share a dragged border.

## 10. 10c – the element list's filters, as v2's picker had

- `model.factoryfilter` (L2, new, C60): what a typed text (every word, anywhere in the name, long name or
  class) and three choices leave of the catalog: role (sources, filters, sinks), pads (always, sometimes,
  request) and domain (video, audio, network: the class's words; DeepStream: NVIDIA's own), and the words a
  command line and a menu use for each.
- `gps-inspect list [--text <words>] [--role source|filter|sink] [--pads always|sometimes|request]
  [--domain video|audio|network|deepstream]` uses it: the same filter without the window.
- The element list: a "Filter" button beside the search opens Role, Pads and Domain (each choice's hover
  says what it means), says how many choices narrow ("Filter · 2") and "N of M shown"; "Clear filters". A
  row shows the name and, under it, the long name; NVIDIA's elements have a green dot. A template has no role
  or pads: only the text finds it, and a choice hides it.
