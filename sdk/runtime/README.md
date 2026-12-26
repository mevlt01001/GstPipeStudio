# Load an exported pipeline in your own program

`gps-ship`, or **File > Export Shared Library** in the window, turns a pipeline into `lib<name>.so`. This library opens
it: C++17 (`gps_runtime/pipeline.hpp`) over a small C interface (`gps_runtime/abi.h`). Your program needs no header of
GStreamer or Qt and does not link them.

```cpp
#include <iostream>

#include "gps_runtime/pipeline.hpp"

int main() {
    std::string why;
    auto camera = gps::runtime::Pipeline::open("./libdoor_camera.so", &why);
    if (!camera || !camera->start(&why)) {
        std::cerr << why << "\n";
        return 1;
    }
    camera->setParam("threshold", 180, &why);
    auto measured = camera->metrics();
    camera->stop();
}
```

The exported folder holds a copy of these files, an example and `INTEGRATION.md`, which names every parameter and pad.
[Use a pipeline in your own program](../../docs/guide/use-it.md) shows the whole way.

## Build and test it alone

```sh
cmake -S sdk/runtime -B build-runtime
cmake --build build-runtime -j4
ctest --test-dir build-runtime --output-on-failure
```

## Python 3.9 or newer

From the repository root, run `python3 -m pip install ./sdk/runtime/python`.
The import name is `gps_runtime`. Only load shared libraries you trust.
Keep control calls on the thread that opened the pipeline.

```python
from gps_runtime import Pipeline

with Pipeline("./libdemo.so") as pipe:
    print(pipe.manifest.name, pipe.parameters)
    pipe.set_param("frames", 12)  # expose num-buffers as frames in this example
    pipe.start()
    pipe.wait_for_eos(timeout_ms=5000)
    print(pipe.metrics())
```

For live sources call `send_eos()` before waiting for the end of a recording.
A timeout raises `TimeoutError`. Call `stop()` before restarting. Leaving the
block releases the pipeline even after an exception.

For a filter with two open pads, look up the port names in `pipe.manifest.ports`.
After starting, call `pipe.push_frame("id_sink", data, pts_ns=0, caps="application/x-test")`
with bytes and an exact format the filter accepts. Call `pipe.read_frame("id_src", 1000)`
to get a frame with its own bytes, timestamps and caps. Or loop over
`pipe.frames("id_src")` until EOS. A stalled port raises `TimeoutError`.

Each output keeps the latest frame by default. Set `Pipeline(path, queue_size=8)`
for a larger queue. Oldest frames are dropped on overflow. For event loops,
register `on_frame(port, handler)` or `on_log(handler)` and call `dispatch()`
regularly. This runs handlers on your thread with a frame or (level, message).
Reading and dispatching consume the same queue. The last 64 logs are kept.

## NumPy and OpenCV

With NumPy installed, pass a uint8 image directly to `push_frame`. Use a filter
with open pads, for example an identity element named id. Use the actual names
from the exported manifest.

```python
import cv2
from gps_runtime import Pipeline

with Pipeline("./libfilter.so") as pipe:
    pipe.start()
    pipe.push_frame("id_sink", cv2.imread("input.png"))
    image = pipe.read_frame("id_src").numpy()
    cv2.imwrite("output.png", image)
```

The default channel orders are GRAY8, BGR and BGRA. For RGB or RGBA pass
`pixel_format="RGB"` or `"RGBA"`. To supply a different layout use raw bytes
and explicit caps. The array view is read-only. Copy it to edit pixels. Use
standard four-byte row alignment and CPU memory. For planar video or GPU
buffers, convert inside the pipeline before the output port.

## C++ frame ownership

Call `pipe->enableFrameReader("id_src")` before starting, then
`auto frame = pipe->readFrame("id_src", 1000);`. This returns the newest
unread frame or an empty optional on timeout, stop or an unregistered port.
The frame owns its bytes. A reader keeps one frame per enabled port and
replaces stale frames. For every frame, use `setFrameCallback` instead.
A callback's FrameView is valid only during that callback. Do not stop,
destroy or wait for the pipeline from a native callback.

For C++ OpenCV users, include `gps_runtime/opencv.hpp` and link OpenCV core.
`gps::runtime::pushBgr(*pipe, "id_sink", mat, ptsNs, &error)` takes a CV_8UC3
image, including a cropped view. Use `gps::runtime::toBgr(*frame)` to copy
an owned frame to a Mat. An empty Mat means the output is not standard
CPU BGR video. Set the output format to BGR inside the pipeline.

## CMake

For a pipeline export under `vendor/camera`, use
`add_subdirectory(vendor/camera/cpp)` and
`target_link_libraries(my_app PRIVATE GpsRuntimeSdk::Runtime)`.
To install the standalone SDK instead, configure it with
`-DGPS_RUNTIME_INSTALL_DIR=runtime`, build, then run
`cmake --install build-runtime --prefix /path/to/install`.
Point `GpsRuntimeSdk_DIR` at `/path/to/install/runtime/cmake` and call
`find_package(GpsRuntimeSdk CONFIG REQUIRED)` before linking the same target.
