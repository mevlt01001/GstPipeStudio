---
name: custom-element-sdk
description: Author, update, and compile custom C++17 GStreamer elements using GstPipeStudio's ElementSDK (VideoFrame, AudioFrame, ByteStreamAdapter, Mailbox async side-inputs, CustomMeta, DeepStream NVMM). Use when no stock GStreamer element can perform the requested real-time stream operation.
---

# Custom ElementSDK Authoring (GstPipeStudio)

When no stock GStreamer/DeepStream element satisfies a processing, protocol, or control requirement, build a native C++17 `GstElement` plugin using `element_sdk/`.

## 1. Workflow
1. Call `list_custom_plugins` to check existing custom elements in the workspace library.
2. Call `scaffold_custom_plugin` with a `PluginSpec` JSON object.
3. Inspect or customize the generated C++17 code outside the `BEGIN GPS_PLUGIN_SPEC` / `END GPS_PLUGIN_SPEC` marker regions using `update_custom_plugin_code`.
4. Call `build_custom_plugin` (`id`) and fix any compiler `diagnostics` (`file`, `line`, `column`, `message`).
5. Place the new element on the canvas using `edit_pipeline` (`factory`: `<id>`) and verify with `validate_pipeline`.

## 2. `PluginSpec` JSON Contract
```json
{
  "id": "reticle_overlay",
  "longName": "Reticle Overlay",
  "description": "Overlays a reticle controlled by an async float mailbox input.",
  "archetype": "GeneralElement",
  "coordination": "Independent",
  "toleranceMs": 20,
  "live": false,
  "clockSync": false,
  "ports": [
    {
      "name": "sink_video",
      "direction": "Sink",
      "presence": "Always",
      "capsPreset": "VideoRaw",
      "capsDetail": "RGBA",
      "inputMode": "Direct"
    },
    {
      "name": "sink_ctrl",
      "direction": "Sink",
      "presence": "Always",
      "capsPreset": "CustomMime",
      "capsDetail": "application/x-float",
      "inputMode": "Mailbox",
      "mailboxDefault": "0.5"
    },
    {
      "name": "src",
      "direction": "Src",
      "presence": "Always",
      "capsPreset": "VideoRaw",
      "capsDetail": "RGBA"
    }
  ],
  "properties": [
    {
      "name": "intensity",
      "nick": "Intensity",
      "blurb": "Overlay blend intensity",
      "type": "Float",
      "defaultValue": "1.0",
      "minValue": "0.0",
      "maxValue": "1.0",
      "mutability": "Playing",
      "controllable": true
    }
  ]
}
```

## 3. Key `element_sdk/` Capabilities
- **Archetypes:** `Auto`, `VideoFilter`, `AudioFilter`, `Transform`, `Source`, `Sink`, `GeneralElement`.
- **Caps Presets:** `VideoRaw`, `VideoNvmm`, `AudioRaw`, `ByteStream`, `CustomMime`, `Any`.
- **Input Modes:** `Direct` (synchronous), `Mailbox` (latest async side-input without blocking primary stream — ideal for UDP float controls or ML weights), `BoundedQueue` (with `queueCapacity` & `overflowPolicy`).
- **Stream Types & Metadata:** `VideoFrame`, `AudioFrame`, `ByteStreamAdapter`, `BufferList`, `BufferPool` / `DmaBuf`, `CustomMeta<T>`, and DeepStream `NVMM` + `NvDsBatchMeta`.
- **Code Preservation:** Never delete `// BEGIN GPS_PLUGIN_SPEC` or `// END GPS_PLUGIN_SPEC` markers in the generated C++ file; `PluginScaffolder` regenerates boilerplate only inside those markers when properties/ports change.
