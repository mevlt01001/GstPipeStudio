# GstPipeStudio — Product Vision, Scope & Modular Architecture

## 1. Identity & Core Purpose

**GstPipeStudio** is a **Universal Real-Time Stream Pipeline IDE, Custom Element Workstation, and Compiled Pipeline Runtime** built natively on GStreamer.

It is NOT limited to computer vision or AI inference. Any real-time streaming workload — video, audio, sensor/UDP telemetry, custom binary protocols, byte-streams, or GPU-accelerated DeepStream pipelines — can be designed visually or imported via `gst-launch`, extended with native C++17 custom elements (`element_sdk/`), observed live with lock-free latency/drop telemetry, exported as a **standalone compiled `.so` stream engine** controlled from any C/C++ host application (`runtime_sdk/`), and driven by an **audited AI Driver via MCP (`gps-mcp`)**.

---

## 2. Explicit Scope & Non-Goals (Commercial & Engineering Boundaries)

Defining clear boundaries keeps the product sharp, maintainable, and commercially viable:

| What GstPipeStudio **DOES** | What GstPipeStudio **DOES NOT** Do (Explicit Non-Goals) |
| :--- | :--- |
| Designs, validates, and debugs arbitrary `M -> N` real-time GStreamer / DeepStream pipelines. | Does **not** build domain-specific end-user desktop/web UIs (e.g., a broadcaster studio app or hospital dashboard). |
| Builds native C++17 `GstElement` `.so` plugins (`element_sdk/`) with custom data contracts (`VideoFrame`, `AudioFrame`, `ByteStreamAdapter`, `CustomMeta<T>`, `NVMM`, `Mailbox` async side-inputs). | Does **not** train ML/GAN models. Instead, it wraps inference engines or custom processing nodes and exposes runtime controls. |
| Compiles any authored pipeline into a **dual-personality `.so`** (both a C/C++ `gps_pipeline_get_module_v1` module for `runtime_sdk/` and a native `GstBin` GStreamer plugin) + generates a **Host UI Team Integration Prompt** (`INTEGRATION.md`). | Does **not** embed a monolithic remote-SSH execution daemon in v0.5. Remote GPU offload is modeled explicitly via network/streaming elements (UDP/RTP/RTSP/SRT/TCP/custom `element_sdk` sender & receiver nodes). |
| Provides an **audited MCP server (`gps-mcp`)** with a live GUI **MCP Inspector** so external LLM drivers (Claude, Codex, Cursor, Antigravity) can inspect, build, validate, and export pipelines transparently. | Does **not** execute silent, unlogged AI mutations. Every MCP request and response is persistently audited and visible in real time. |

---

## 3. Pitchfork + Lakos 8-Level Physical Dependency DAG

```text
  apps/{studio,cli,mcp,gst_plugin}  (Level 7 — Thin Composition Roots)
        │
        ├──► src/gui/{contracts,canvas,explorer,pages,widgets,shell}  (Level 6 — Qt6 Widgets, zero GStreamer)
        │          │
        │          ▼
        └──► src/app/{contracts,model,services,persistence,plugins,compiler,controller,layout,mcp}  (Levels 4–5 — Qt Core/Gui)
                   │
                   ▼
             src/engine/{contracts,gstwrapper,session,inspector,importer,telemetry}  (Levels 2–3 — GStreamer, zero Qt)
                   │
                   ├──► src/pipeline  (Level 1 — Pure C++17 Graph/Editor/Templates, zero Qt/GStreamer)
                   ├──► sdk/element   (Level 1 — Standalone C++17 GstElement SDK)
                   ├──► sdk/runtime   (Level 1 — Standalone C99/C++17 .so Host Loader)
                   ▼
             src/core  (Level 0 — Pure C++17 IModule & ExtensionRegistry<T>)
```

| Level | Location | Responsibility | Allowed Dependencies |
| :--- | :--- | :--- | :--- |
| **0. `Core`** | `src/core/` | `IModule` Protocol Class and `ExtensionRegistry<T>`. | Pure C++17 only. **Zero Qt, zero GStreamer.** |
| **1. `Pipeline`** | `src/pipeline/` | Authored `Graph`, topology rules, undo/redo (`GraphEditor`), `.conf` codec, `TemplateInstance` semantics, structured `ElementDiagnostic`. | Pure C++17 + `src/core`. **Zero Qt, zero GStreamer.** |
| **1. `ElementSDK`** | `sdk/element/` | Pure OOP C++17 `GstElement` custom plugin SDK (`Video`, `Audio`, `ByteStream`, `BufferList`, `BufferPool`, `DmaBuf`, `CustomMeta<T>`, `NVMM`, `Pull-mode`, `URI`, `Clock`). | GStreamer C APIs (+ optional DeepStream). **Zero Qt, zero `src/`.** |
| **1. `RuntimeSDK`** | `sdk/runtime/` | Standalone ABI-stable C99/C++17 host library (`gps::runtime::Pipeline`) that loads compiled pipeline `.so` files (`open`, `start`, `pause`, `stop`, `setParam`, `pushFrame`, `setFrameCallback`, `metrics`). | Standard C++17 + `dlopen`. **Zero Qt, zero `src/` headers.** |
| **2–3. `Engine`** | `src/engine/` | `contracts/` (`IFactoryInspector`, `IPipelineImporter`, `IExecutionBackend`) + `gstwrapper/`, `session/`, `inspector/`, `importer/`, `telemetry/`. | `src/pipeline`, `src/core`, GStreamer C APIs (`contracts/` has zero `<gst/...>`). **Zero Qt.** |
| **4–5. `App`** | `src/app/` | `contracts/` (`IMcpTool`, `IPipelineExporter`), `controller/`, `services/`, `persistence/`, `plugins/`, `compiler/`, `layout/`, `mcp/` (modular `IMcpTool` registry). | `src/core`, `src/pipeline`, Qt6 Core/Gui/Network, `external/quickjs`. **Zero `QtWidgets`, zero `<gst/...>`.** |
| **6. `GUI`** | `src/gui/` | `contracts/` (`IExplorerSource`), `canvas/`, `explorer/`, `pages/`, `widgets/`, `shell/` (`MainWindow`, `OnboardingDialog`, `McpInspectorPanel`, `TelemetryPanel`). | `src/app`, Qt6 Widgets. **Zero direct `<gst/...>` includes.** |
| **7. `Apps`** | `apps/` | Thin Composition Roots: `studio/` (`gstpipestudio`), `cli/` (`gps-*`), `mcp/` (`gps-mcp`), `gst_plugin/` (`libgstgpsconf.so`). | Wires implementations to contracts. |

- **Scope Lock & AIDD Governance:** Enforced mechanically by `scripts/check_architecture.py` and `scripts/check_agents_governance.py` (`ctest -L governance`), backed by `AGENTS.md` and `.agents/{rules,skills}/`.

---

## 4. Future Roadmap

See [Roadmap (`v0.6` – `v1.0`)](ROADMAP.md) for scheduled future milestones (in-app LLM connector, MCP v2, template diffing/sharing, `runtime_sdk` bindings, Jetson cross-compile/deployment, and open-core commercialization).
