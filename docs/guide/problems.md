# Mend what a check finds

A check starts the pipeline for a moment, shows nothing and touches no file. It runs by itself after each change, when you press **Check**
(F5), or in a terminal: `gps-check pipeline.conf`.

**Problems** lists what it found. Click a line and the box or link it is about is shown.

## The usual ones

| It says | Why | What helps |
|---|---|---|
| *… is not installed* | The element is in a package this computer does not have. | The message names the package; **Copy the command** gives the line for the terminal. |
| *… cannot be linked*, *not negotiated* | The two sides have no format in common: one gives RGB, the other takes only I420. | `videoconvert` between them for pictures, `audioconvert ! audioresample` for sound, `videoscale` for sizes. Drop it on the link. |
| *Nothing came from …* | A source is silent: a camera that is off, a file that ends at once, a port nobody sends to. | Look at the source, not at the elements behind it. |
| *… took pictures in but let none out* | An element keeps everything it gets: a closed `valve`, a model that never answers. | Look at its properties, then at the log. |
| *Could not open …* | A file or device is not there, or you may not read it. | Check the path. A camera needs you in the group `video`. |
| *… has no link* | An output leads nowhere, so GStreamer would stop. | Press its **+**, or put `fakesink` there when you do not need it. |
| *a queue is missing* | Two branches of a `tee` wait for each other. | A `queue` at the beginning of each branch. |

## Free pads

A pipeline with a free pad is not wrong: it is a **part**. Saved as a file, it can be [an element of its own](use-it.md#as-an-element-of-its-own),
and its free pads are the way in and out.

## When the message does not help

- The **Log** shows what happened, step by step, with times.
- `gps-doctor check` says whether GStreamer itself is in order.
- **Help > Report a Problem** puts together what we need to look into it. Names, folders and passwords are taken out, and you see it before
  anything is sent.
