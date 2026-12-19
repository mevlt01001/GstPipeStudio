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
| 9b | The frame: a top bar (tabs, the command search, the validation's word, Validate / Stop / Run), a rail, an inspector on the right, the drawer below; every border dragged, lit while held, a corner moving two | |
| 9c | The canvas's look: boxes with name and factory, pads as dots, NVIDIA's mark, square links that flow while running, a rate on a sink, zoom buttons | |
| 9d | The command palette (Ctrl+K): every command and every element, typed for | |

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
