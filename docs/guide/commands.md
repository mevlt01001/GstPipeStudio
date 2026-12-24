# The commands

Everything the window does can be done in a terminal, on a computer without a screen, or in a script.

| Command | What for |
|---|---|
| `gps-run` | Play a pipeline |
| `gps-check` | Say whether it would play, and why not |
| `gps-monitor` | Play it and measure every element |
| `gps-edit` | Make and change one, step by step; draw it |
| `gps-import` | Take one from a `gst-launch` command |
| `gps-ship` | Make a library of it for a C++ program |
| `gps-inspect` | Ask what elements there are, their pads and properties |
| `gps-element` | Make elements of your own |
| `gps-project` | Keep the pipelines of one job together |
| `gps-doctor` | See whether this computer has what it takes |
| `gps-mcp` | Serve an AI helper; `--activity` lists what it did |
| `gstpipestudio` | The window |

Each explains itself with `--help`.

## In scripts

`gps-check`, `gps-run`, `gps-monitor`, `gps-doctor check` and `gps-edit examples` answer a person at a terminal in words. When a program reads
the answer, or with `--json`, it is one line of JSON, as with the other commands; `gps-monitor` writes one for each measurement. What happens
meanwhile goes to stderr.

The exit code is 0 when it was done and 2 when the command was wrong; [`gps-run`](use-it.md#in-a-terminal-or-a-script) says more with it, and
`--help` has the codes of each. `gps-check` also ends with 0 when it *found* problems, or that the file holds no pipeline, because it did its
job; read `status` and `complete`:

```sh
gps-check pipeline.conf | python3 -c 'import json,sys; r = json.load(sys.stdin); sys.exit(r["status"] != "ok" or not r["complete"])'
```

`ok` without `complete` means: what is there fits together, but it is not finished; something has no link yet, and `gps-run` does not play it.

## Examples

What takes a camera's address?

```sh
gps-inspect list --text rtsp --role source
gps-inspect element rtspsrc
```

Build a pipeline without the window:

```sh
gps-edit new cam.conf
gps-edit edit cam.conf '[{"op":"add_element","factory":"videotestsrc","id":"s"},
                         {"op":"add_after","element":"s","factory":"autovideosink"}]'
gps-run cam.conf --timeout-ms 5000
```

`s` is a name for this one command only; the next one needs the names in the file, which the answer lists under `created`, here
`videotestsrc_0` and `autovideosink_1`:

```sh
gps-edit edit cam.conf '[{"op":"set_property","element":"videotestsrc_0","property":"pattern","value":"ball"}]'
```

Take a command from the web, and put in what its links lack:

```sh
gps-import --output found.conf "videotestsrc ! video/x-raw,format=I420 ! alphacolor ! autovideosink"
gps-edit fix found.conf
```

Run one for ever as a service (`/etc/systemd/system/door.service`):

```ini
[Service]
ExecStart=/usr/bin/gps-run /srv/door.conf address=rtsp://192.168.1.10/stream1
Restart=always
KillSignal=SIGINT

[Install]
WantedBy=multi-user.target
```
