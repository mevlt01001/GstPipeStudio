# Mend what a check finds

A check starts the pipeline for a moment, shows nothing and touches no file. It runs by itself after each change, when you press **Check**
(F5), or in a terminal: `gps-check pipeline.conf`.

A file or a link that is new on this computer is only shown. Look it over, then press **Check**: that starts its elements, which may open a
camera or a connection. From then on it is checked like your own.

**Problems** lists what it found. Click a line and the box or link it is about is shown.

## The usual ones

| It says | Why | What helps |
|---|---|---|
| *… is not installed* | The element is in a package this computer does not have. | The message names the package; **Copy the Command** gives the line for the terminal. |
| *… gives I420, but … takes only RGB* | The two sides of a link have no format in common. | The button beside it puts in what is missing, `gps-edit fix pipeline.conf` does the same in a terminal: `videoconvert` for colours, `videoscale` for sizes, `audioconvert ! audioresample` for sound. |
| *Nothing came from …* | A source is silent: a camera that is off, a file that ends at once, a port nobody sends to. | Look at the source, not at the elements behind it. |
| *… took pictures in but let none out* | An element keeps everything it gets: a closed `valve`, a model that never answers. | Look at its properties, then at the log. |
| *Resource not found (No such file …)* | The file is not there. | Check the path. One that does not begin with `/` is looked for in the folder you started the program in. |
| *Cannot identify device '/dev/video0'* | There is no camera with this name. | `gst-device-monitor-1.0 Video/Source` lists those there are; set `device`. |
| *Could not open … Permission denied* | It is there, but you may not use it. | For a file, its permissions. For a camera, `sudo usermod -aG video $USER`, then log in again. |
| *… Failed to connect* | Nobody answers at this address: the camera or server is off, or the address or port is wrong. | [What a network camera says](cameras.md#a-network-camera) |
| *… has no link* | An output leads nowhere, so GStreamer would stop. | Press its **+**, or put `fakesink` there when you do not need it. |
| *A queue is missing* | Two branches of a `tee` wait for each other. | A `queue` at the beginning of each branch. |
| *… wants dozens of pictures before it gives the first* | `x264enc` looks ahead to compress better, and behind a `tee` the other branch does not wait that long. | `tune=zerolatency` on the encoder. |

## Free pads

A pipeline in which no element is a source is not wrong: it is a **part**, and the check says which of its pads are free. Saved as a file, it can
be [an element of its own](use-it.md#as-an-element-of-its-own) or [be fed by your program](use-it.md#as-a-library), and its free pads are the way
in and out.

When a source stands beside it and no link leads from it, the check waits ten seconds and then says *Nothing can come into …*: draw the link.

## When the message does not help

- The **Log** shows what happened, step by step, with times.
- `gps-doctor check` says whether GStreamer itself is in order.
- **Help > Report a Problem** puts together what we need to look into it. Names, folders and passwords are taken out, and you see it before
  anything is sent.
