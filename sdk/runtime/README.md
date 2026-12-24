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
