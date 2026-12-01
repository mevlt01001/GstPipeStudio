# Product Scope Lock

## Product Identity
GstPipeStudio is a **Universal Real-Time Stream Pipeline Studio, Custom Element Workstation, and Compiled Pipeline Runtime** built natively on GStreamer.

Every feature added to the core repository MUST directly advance one of four core pillars:
1. **Visual & AI-Assisted Stream Design:** Composing, validating, and debugging real-time `M -> N` pipelines without forcing users to memorize GStreamer boilerplate.
2. **Live Dataflow & Telemetry Observability:** Inspecting per-element latency, queue fill levels, negotiated caps, and buffer drops in real time.
3. **Native Extensibility (`sdk/element`):** Authoring and compiling pure C++17 `GstElement` plugins for arbitrary media, sensor, or DeepStream workloads.
4. **Embeddable Production Output (`sdk/runtime`):** Compiling validated pipelines into standalone `.so`/C++ host modules and integration handoffs.

## Hard Non-Goals (Explicitly Forbidden in Core)
- **No Domain-Specific End-User Vertical UIs:** Do NOT build broadcaster consoles, hospital dashboards, NVR surveillance walls, or domain-specific operator apps inside GstPipeStudio. Instead, export the compiled `.so` + `expose_param` controls for external host UIs.
- **No ML/GAN Model Training:** Do NOT add model training pipelines, dataset managers, or PyTorch/TensorFlow training loops. Wrap inference engines as elements and expose runtime parameters.
- **No Non-Linear Video Editing (NLE):** Do NOT build multi-track timeline editors, keyframe compositors, or offline transcoding suites.
- **No Mandatory Cloud / External Database Dependencies:** Core studio workflows must remain 100% local, deterministic, and offline-capable.

## Mechanical Enforcement
- `scripts/check_architecture.py` maintains an explicit allowlist of top-level domains under `src/` (`core`, `pipeline`, `engine`, `app`, `gui`) and `apps/` (`studio`, `cli`, `mcp`, `gst_plugin`).
- Introducing a new top-level domain outside this allowlist fails `ctest -L governance`.
