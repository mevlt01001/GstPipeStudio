# GstPipeStudio Future Roadmap (`v0.6` – `v1.0`)

> Living planning document for upcoming GstPipeStudio milestones. See [Product Vision](PRODUCT_VISION.md) for product boundaries and the 7-unit dependency DAG, and [Architecture](architecture/README.md) for internal contracts.

---

## Shipped Baseline (`v0.5.0`)

- **7-Unit Modular DAG:** `Pipeline` (pure C++17) -> `GstEngine` (GStreamer) -> `Application` (Qt6 Core/Gui) -> `GUI` (Qt6 Widgets), plus standalone `ElementSDK` (`element_sdk/`), standalone `RuntimeSDK` (`runtime_sdk/`), and `MCP` (`gps-mcp`).
- **Universal Custom Elements (`element_sdk/`):** Pure OOP C++17 `GstElement` SDK supporting `VideoFrame`, `AudioFrame`, `ByteStreamAdapter`, `BufferList`, `BufferPool`/`DmaBuf`, `CustomMeta<T>`, `Mailbox` async side-inputs, pull-mode, URI handlers, clock providers, and DeepStream `NVMM` + `NvDsBatchMeta`.
- **Dual-Personality Compiled Pipelines (`PipelineCompiler` + `runtime_sdk/`):** Exports any authored graph into `lib<name>.so` (`gps_pipeline_get_module_v1` C99 ABI + native `GstBin` GStreamer plugin) with `INTEGRATION.md` and `example_host.cpp`.
- **Audited AI Driver & Cross-Client Agent Plugin:** `gps-mcp` JSON-RPC 2.0 stdio server, `QLocalServer` live bridge to the open document, `gps-mcp --install-client` registration, one driver manual (`get_studio_manual`), and `agent_plugin/gstpipestudio/` bundle for **Antigravity**, **Claude Code**, **Claude Desktop**, and **OpenAI Codex**.

---

## Horizon 1 — `v0.6`: In-App LLM Assistant & MCP v2

### 1.1 Provider-Agnostic In-App LLM Connector
- Single settings boundary for API endpoint, model name, API key, and optional system profile (supporting OpenAI API, Anthropic-compatible proxies, and local `Ollama` / `vLLM` endpoints).
- Reuse `McpServerCore` tool execution directly from the in-app assistant so external MCP clients and the built-in AI assistant share one audited execution path (zero duplicate graph-mutation logic).

### 1.2 Contextual "Ask AI" Entry Points
- **Canvas / Toolbar:** Describe a real-time stream goal in plain language; the assistant clarifies ambiguous requirements (format, FPS, CPU vs. DeepStream NVMM, runtime params), proposes a graph, applies an atomic `edit_pipeline`, and validates it.
- **Plugin Studio (`PluginEditorWindow`):** "Ask AI" side-drawer with the active `PluginSpec` and C++17 code context to generate or debug `element_sdk/` processing logic and fix compiler diagnostics.
- **Validation & Telemetry Panels:** One-click "Diagnose with AI" on failed caps negotiation, missing dynamic pads, or high `dropRatePercent` / `processingMs` bottlenecks.

### 1.3 MCP v2 & Official Marketplace Publishing
- **Template Tools:** List, inspect, place, and save library templates via `gps-mcp`.
- **Multi-Tab & Guarded Run Control:** List/switch open tabs and start/stop guarded preview runs with explicit user-visible audit indicators.
- **Streamable HTTP Transport (`gps-mcp --http`):** Enable remote/containerized agents to connect cleanly alongside stdio.
- **Marketplace Releases:** Publish `agent_plugin/gstpipestudio/` to official Antigravity, Claude Code, and OpenAI Codex marketplaces.

---

## Horizon 2 — `v0.7`: Templates, Diffing & Team Workflows

*(Incorporates maintainer notes from `docs/FUTURE_PLAN.md`.)*

- **Direct `.conf` -> Template Import:** Add any existing project `.conf` directly into the template library (complementing selection-based "Save as template").
- **Single-File Template Sharing:** Export and import a template as one self-contained portable file for teams and community packs, with interactive name-clash resolution.
- **Visual Version Compare:** Diff two revisions of a `.conf` or template (added/removed elements, changed links/caps, modified properties) before restoring.
- **Enhanced Template Library UI:** Search, category/media tags (`Source / Filter / Sink`, `Video / Audio / Sensor`, `DeepStream`), peek thumbnails, and background self-check flagging templates whose GStreamer plugins are missing on the current machine.

---

## Horizon 3 — `v0.8`: ElementSDK v3, RuntimeSDK Ecosystem & Pad Probing

- **Standalone Public `runtime_sdk` Package:** Separate versioned distribution with C99/C++17 headers plus official **Python** (`ctypes`/`pybind11`) and **Rust** FFI bindings for loading compiled `.so` pipelines.
- **Curated `element_sdk` Blueprints:** Production-ready starter templates in Plugin Wizard for:
  - Async UDP / ZeroMQ binary & float control `Mailbox` side-inputs
  - ONNX / TensorRT inference wrapper
  - Real-time Audio DSP filter
  - DeepStream `NvDsBatchMeta` metadata filter/annotator
- **Live Pad Probe & Telemetry Export:** Inspect sample buffers/caps on any pad during a run and export `TelemetrySample` sessions as JSON/CSV for regression benchmarking.
- **Cross-Compile Profiles:** Target `aarch64` (NVIDIA Jetson) from `x86_64` workstations for both custom `element_sdk` plugins and exported `.so` pipelines.

---

## Horizon 4 — `v1.0`: Remote GPU/Jetson Fleet & Open-Core Commercialization

- **Remote Target Deployment & Telemetry Bridge:** Deploy compiled `.so` modules and `.conf` graphs to remote GPU servers or Jetson edge devices and stream live `TelemetrySampler` metrics back into the IDE.
- **Open-Core Commercial Model:**
  - **Open Source (MIT):** GstPipeStudio IDE, `Pipeline`, `GstEngine`, `element_sdk/`, `runtime_sdk/`, `gps-mcp`, and `agent_plugin/`.
  - **Commercial / Pro Layer (Optional):** Signed & encrypted production `.so` bundles, shared team template registry, multi-node Jetson fleet observability, and commercial hardware/DeepStream support.

---

## Open Decisions / Backlog

- [ ] Choose default in-app LLM settings storage (plain `QSettings` vs. OS keyring / env-var fallback for API keys).
- [ ] Decide whether `runtime_sdk` should be split into a mirror GitHub repo synced from `runtime_sdk/` on release tags.
- [ ] Prioritize first `element_sdk` v3 starter blueprints (TensorRT vs. Audio DSP vs. Network/SRT).
