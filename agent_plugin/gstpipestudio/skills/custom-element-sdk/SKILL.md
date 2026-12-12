---
name: custom-element-sdk
description: Author, update, and compile custom C++17 GStreamer elements using GstPipeStudio's ElementSDK (VideoFrame, AudioFrame, Mailbox async side-inputs, properties that change while the pipeline plays). Use when no stock GStreamer element can perform the requested real-time stream operation.
---

# Custom ElementSDK Authoring (GstPipeStudio)

When no stock GStreamer/DeepStream element does what is needed, build a native C++17 element.

1. `search_elements` first: a stock element is better than a new one. `list_custom_plugins` shows the custom ones that are there already.
2. **Read the guide:** call `get_studio_manual` with `topic` `element-sdk` (also the resource `gps://guide/element-sdk`). It has every key of the
   definition, the method to write for each kind of element, and a complete example.
3. `scaffold_custom_plugin` with `spec`, the definition. A property's values are the keys `default`, `min` and `max`, written as text.
4. `get_custom_plugin_code`, put the processing into it, send the whole file back with `update_custom_plugin_code`. Never delete the
   `// BEGIN GPS_…` / `// END GPS_…` markers: what is between them is written from the definition.
5. `build_custom_plugin`; fix what its `diagnostics` (`file`, `line`, `column`, `message`) say, until its `status` is `ok`.
6. Use it with `edit_pipeline` (`add_element`, its id as the `factory`) and check with `validate_pipeline`.

## Which kind
- A picture or sound changed in place: one `sink` and one `src` of `VideoRaw` or `AudioRaw` (`capsDetail`: the formats, `RGBA`).
- Control from outside, such as a value that comes over UDP: a second input with `inputMode` `Mailbox`, which keeps the latest value and never
  holds the main stream up.
- Inputs that belong together in time: `BoundedQueue` inputs with a `coordination`.
