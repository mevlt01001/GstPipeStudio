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

Choose a dedicated output folder. Keep the library and its `plugins/` folder together.
On the target, use the same CPU architecture and compatible GStreamer libraries.
Install the elements in `gps/dependencies.json` and supply any model files and
drivers the pipeline uses. GstPipeStudio and its window are not needed there.
Only load libraries you trust. Keep passwords out of the project before export
because the library contains the original settings.

### Try both languages without a camera

```sh
gps-import --output sample.conf "videotestsrc num-buffers=9 ! fakesink"
gps-edit edit sample.conf '[{"op":"expose_param","name":"frames","element":"videotestsrc_0","property":"num-buffers"}]'
gps-check sample.conf
gps-ship sample.conf sample ./exported
python3 exported/python/example_host.py exported/libsample.so frames=12
cmake -S exported/cpp -B host-build
cmake --build host-build -j4
./host-build/example_host exported/libsample.so
```

Both examples open the same library. They list the ports of a filter or wait
up to ten seconds for a finite pipeline to finish. The Python command changes
the frame count for this run only. The C++ example uses the original nine.
Open `exported/INTEGRATION.md` for your own port and parameter names. A program
can also read `exported/gps/manifest.json` before it loads the library.

### Python

The example uses the copy of `gps_runtime` beside it. For your own program,
run `python3 -m pip install ./exported/python` in your environment or copy
the `gps_runtime` folder beside your script. Python 3.9 or later is required.

```python
from gps_runtime import Pipeline

with Pipeline("./exported/libsample.so") as pipe:
    pipe.set_param("frames", 12)
    pipe.start()
    pipe.wait_for_eos(timeout_ms=5000)
    print(pipe.metrics())
```

For a camera, call `send_eos()` when you want to finish recording, then
`wait_for_eos()`. Stop before restarting. Keep Python controls on one thread.

### C++17

Add `add_subdirectory(exported/cpp)` to your CMake project and link
`target_link_libraries(my_app PRIVATE GpsRuntimeSdk::Runtime)`.
For the door camera exported above, use the camera address you want.

```cpp
#include "gps_runtime/pipeline.hpp"

std::string why;
auto camera = gps::runtime::Pipeline::open("./door/libdoor_camera.so", &why);
if (!camera) { std::cerr << why << "\n"; return 1; }
camera->setParam("address", "rtsp://192.168.1.10/stream1", &why);
camera->start(&why);
```

Your program does not link GStreamer or Qt. Pictures and data get in and out through free pads: `pushFrame` gives a buffer to one, and what you
hand to `setFrameCallback` is called for each that leaves. After a successful check you can export a part with free pads from the window or with
`gps-ship`. A part needs its host to supply the missing ends before it can play. When frames are given faster than they are read, `pushFrame` says so once 256 MB of them wait.

### Read a processed image

For a filter with an open input and output, start the pipeline and call
`pipe.push_frame("id_sink", image)` followed by `pipe.read_frame("id_src").numpy()`.
Replace the port names with yours. Use NumPy uint8 images and set the output
to packed BGR for OpenCV. The view is read-only. For other formats use bytes
and exact caps. In C++ enable the reader with `enableFrameReader("id_src")`
before starting. Call `readFrame("id_src", 1000)` for an owned frame.
Both readers keep only the newest frame by default.

## Which one

| | Needs GstPipeStudio there | Good for |
|---|---|---|
| `gps-run` | yes | trying, scripts, services |
| An element | yes | programs that use GStreamer already |
| A library | no | a product you hand over |
