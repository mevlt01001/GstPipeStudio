# Use a pipeline in your own program

A `.conf` file is more than a drawing. There are three ways to use it, from the simplest to the most independent.

## Values from outside: parameters

First decide what should be changeable: the camera's address, a threshold, the output file. Click the element's box, point at the property,
press the arrow **↗** that appears beside its name, and say what it is called from outside. In the file it looks like this:

```ini
[expose:address]
target=rtspsrc_0.location
```

## In a terminal or a script

```sh
gps-run examples/network-camera.conf address=rtsp://192.168.1.10/stream1
```

This is one of [the examples](install.md#the-examples); without a camera, `gps-run examples/four-in-one.conf` plays too.

Ctrl+C ends it properly: files that are being written are finished first. It says how it ended, to you in words and to a program in one line of
JSON, and its exit code says it too:

| Exit code | The pipeline |
|---|---|
| 0 | came to its end |
| 1 | failed, also when the file holds no pipeline, or was stopped: by Ctrl+C, or when the time given with `--timeout-ms` was up |
| 2 | was not played: the command is not right, the file cannot be read, or a parameter has another name |
| 3 | is not complete: an output leads nowhere |

## As an element of its own

Every `.conf` in a folder named in `GPS_PIPELINE_PATH` is a GStreamer element with the file's name. Free pads become its pads, parameters
its properties. Here is one, `grey_small`, that scales a picture down and takes the colour out. You can draw it in the window and save it, or
make it in a terminal:

```sh
gps-import --output ~/pipelines/grey_small.conf "videoscale ! video/x-raw,width=160,height=120 ! videoconvert ! videobalance saturation=0"
gps-edit edit ~/pipelines/grey_small.conf \
  '[{"op":"expose_param","name":"colour","element":"videobalance_3","property":"saturation"}]'
```

`gps-check ~/pipelines/grey_small.conf` says that it is a part, and which pads are free. Now GStreamer's own programs know it:

```sh
export GPS_PIPELINE_PATH=~/pipelines
gst-inspect-1.0 grey_small
gst-launch-1.0 videotestsrc ! grey_small colour=0.5 ! videoconvert ! autovideosink
```

So every language that has GStreamer can use it. In Python (`sudo apt install python3-gi gir1.2-gstreamer-1.0`), started in the same terminal:

```python
import gi
gi.require_version("Gst", "1.0")
from gi.repository import GLib, Gst

Gst.init(None)
pipeline = Gst.parse_launch("videotestsrc ! grey_small name=small ! videoconvert ! autovideosink")
pipeline.get_by_name("small").set_property("colour", 0.3)
pipeline.set_state(Gst.State.PLAYING)
GLib.MainLoop().run()
```

GstPipeStudio has to be installed where it runs; the window is not used. When [an element of your own](own-element.md#in-other-programs) is in
the pipeline, GStreamer has to be told where that is.

## As a library

**File > Export Shared Library** (Ctrl+E), or:

```sh
gps-ship examples/network-camera-record.conf door_camera ./door
```

The folder then holds `libdoor_camera.so`, the C++ files your program needs, an example, and `INTEGRATION.md` that names every parameter
and pad. The computer it runs on needs GStreamer and the elements the pipeline uses, not GstPipeStudio.

```cpp
#include "gps_runtime/pipeline.hpp"

std::string why;
auto camera = gps::runtime::Pipeline::open("./libdoor_camera.so", &why);
if (!camera) { std::cerr << why << "\n"; return 1; }
camera->setParam("address", "rtsp://192.168.1.10/stream1", &why);
camera->start(&why);
```

Your program does not link GStreamer or Qt. Pictures and data get in and out through free pads: `pushFrame` gives a buffer to one, and what you
hand to `setFrameCallback` is called for each that leaves. After a successful check you can export a part with free pads from the window or with
`gps-ship`. A part needs its host to supply the missing ends before it can play. When frames are given faster than they are read, `pushFrame` says so once 256 MB of them wait.

## Which one

| | Needs GstPipeStudio there | Good for |
|---|---|---|
| `gps-run` | yes | trying, scripts, services |
| An element | yes | programs that use GStreamer already |
| A library | no | a product you hand over |
