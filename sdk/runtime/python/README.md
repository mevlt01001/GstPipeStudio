# GstPipeStudio Runtime

Run a trusted GstPipeStudio shared library from Python on Linux.
Install the GStreamer runtime, the plugins listed in the export and any
required models or drivers. Use a library built for your CPU architecture.
The editor is not required.

```python
from gps_runtime import Pipeline

with Pipeline("./libsample.so") as pipe:
    print(pipe.manifest.name, pipe.parameters)
    pipe.start()
    pipe.wait_for_eos(timeout_ms=5000)
```

This example expects a finite pipeline. For a live recording, request
`pipe.send_eos()` before waiting. For NumPy images install
`gstpipestudio-runtime[video]`. See the exported INTEGRATION.md for ports.
