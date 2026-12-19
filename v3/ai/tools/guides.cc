// guides.cc – the guides beside the manual: writing a custom element, using a
// packaged pipeline. See table.h.
// SPDX-License-Identifier: MIT
#include <string>

#include "ai/tools/table.h"
#include "forge/spec/spec.h"

namespace gps::ai {
namespace {

template <class E>
std::string Options() {
  std::string out;
  for (const std::string& name : forge::Names<E>()) {
    out += (out.empty() ? "`" : ", `") + name + "`";
  }
  return out;
}

const char* const kElement = R"(# Custom elements

When no installed element does what is needed, make one, in C++17. It is compiled here and then used as any other.

1. `scaffold_custom_plugin` with a definition: writes a source that compiles as it is and passes the stream on.
   With the id of one that is there, its definition is changed and your code stays.
2. `get_custom_plugin_code`, put your code into it, send the **whole** file back with `update_custom_plugin_code`.
   The file is in parts, each between `// gps:frozen <name>` or `// gps:hole <name>` and `// gps:end <name>`.
   Write only in the holes (`includes`, `work`, `helpers`); a changed frozen part is refused, the definition writes
   them. (A file made before parts has `// BEGIN GPS_…` / `// END GPS_…` regions instead: leave those as they are.)
3. `build_custom_plugin`. When `status` is not `ok`, `diagnostics` and `message` say why: mend the code, build again.
4. `edit_pipeline` with `add_element`, the id as its `factory`; then `validate_pipeline`.

## The definition
`id` (lowercase letters, digits, `_`; the factory's name), `longName` and `ports` are needed. An unknown key is an error.
)";

const char* const kExample = R"(
Example:
```json
{"id": "tint", "longName": "Tint", "description": "Adds red to a picture.",
 "ports": [{"name": "sink", "capsPreset": "VideoRaw", "capsDetail": "RGBA"},
           {"name": "src", "direction": "Src", "capsPreset": "VideoRaw", "capsDetail": "RGBA"}],
 "properties": [{"name": "amount", "type": "Int", "default": "40", "min": "0", "max": "255"}]}
```

## The code
The kind of element decides which method you write; the source has it already, empty:

| Kind | Method | Gets |
|---|---|---|
| `VideoFilter` | `GstFlowReturn filterInPlace(VideoFrame& frame)` | a picture, changed in place |
| `AudioFilter` | `GstFlowReturn filterInPlace(AudioFrame& frame)` | samples, changed in place |
| `Transform` | `GstFlowReturn transform(Buffer& buffer, SrcPort& src)` | a buffer; gives one (or more, or none) with `src.push(std::move(out))` |
| `Source` | `GstFlowReturn produce(SrcPort& src)` | nothing; pushes a buffer, or returns `GST_FLOW_EOS` at the end |
| `Sink` | `GstFlowReturn consume(Buffer& buffer)` | a buffer, to keep or send |
| `GeneralElement` | `GstFlowReturn process(const std::string& input, Buffer buffer)` | a buffer and the name of the port it came to; gives with `srcPort("name")->push(…)` |

For the example, in place of the empty one:
The `work` hole of that `VideoFilter`: what goes between `// gps:hole work` and `// gps:end work`, inside
`GstFlowReturn filterInPlace(VideoFrame& frame) override {`, which is frozen:
```cpp
        for (int y = 0; y < frame.height(); ++y) {
            uint8_t* row = frame.row(0, y);
            for (int x = 0; x < frame.width(); ++x) {
                uint8_t* pixel = row + x * frame.pixelStride(0);
                pixel[0] = static_cast<uint8_t>(std::min(255, pixel[0] + prop_amount_));
            }
        }
        return GST_FLOW_OK;
```
- A property `my-gain` is the member `prop_my_gain_`; it may change while the pipeline plays.
- `VideoFrame`: `format()` (a `GstVideoFormat`), `width()`, `height()`, `planeCount()`, `row(plane, y)`, `planeData(plane)`,
  `planeStride(plane)`, `pixelStride(plane)`. The format is one of `capsDetail`: name few, and write for each of them.
- `AudioFrame`: `samples()`, `channels()`, `rate()`, `samplesAs<int16_t>()` (interleaved: sample i of channel c is `[i * channels() + c]`).
- `Buffer`: `size()`, `read()` / `write()` (a map: `valid()`, `data()`, `size()`; let it go before you push), `Buffer::allocate(bytes)`,
  `copyMetadataFrom(other)`, `pts()` / `setPts(ns)`, `setDuration(ns)`, `asPod<T>()`, `Buffer::fromPod(value)`.
- A `Mailbox` port keeps the last thing that came: `sinkPort("name")->latest()` is an `std::optional<Buffer>`.
- `bool start() override` and `bool stop() override`: called before the first buffer and after the last. A source, and a `GeneralElement`
  with queues, has one already: add to it.
- To keep something between frames, add a member in the `helpers` hole. `#include` what you use (`<algorithm>`, `<vector>`, …)
  in the `includes` hole. A library: name its pkg-config
  package in `extraPkgConfig`.
- A picture that changes its size or format is no `VideoFilter`: use `Transform`, or put `videoscale` / `videoconvert` beside it.
)";

const char* const kRuntime = R"(# Packaged pipelines

`export_pipeline_so` makes the document into a shared library another program loads, with no GstPipeStudio on that machine.

1. `expose_param` every property the program must set while it runs.
2. `validate_pipeline`: `status` `ok`. Pads left open on purpose become ports: the program pushes frames into an open sink pad and
   gets those of an open src pad.
3. `export_pipeline_so` with `moduleName` (lowercase letters, digits, `_`) and `outputDir` (a full path). It writes `lib<moduleName>.so`,
   `INTEGRATION.md`, `example_host.cpp`, `include/gps_runtime/` and `src/pipeline.cpp`.
4. `generate_host_integration_prompt`: the text for whoever builds that program, with this pipeline's parameters and ports.

```cpp
#include "gps_runtime/pipeline.hpp"

std::string err;
auto pipe = gps::runtime::Pipeline::open("./libmy_engine.so", &err);
if (!pipe) { /* err says why */ }
pipe->setParam("gain", "0.75", &err);
pipe->start(&err);
// pipe->metrics(); pipe->pushFrame(port, data, size, ptsNs, caps); pipe->setFrameCallback(port, …);
pipe->waitForEos(10000, &err);
pipe->stop();
```
The library is a GStreamer plugin too: `GST_PLUGIN_PATH=<outputDir> gst-launch-1.0 <moduleName>`.

GstPipeStudio makes the streaming engine, not the program's own windows: when a user wants those, hand over the library and the text of step 4.
)";

std::string Row(const char* key, const std::string& says) {
  return "| `" + std::string(key) + "` | " + says + " |\n";
}

std::string Keys() {
  using gps::forge::Archetype;
  using gps::forge::Coordination;
  using gps::forge::Direction;
  using gps::forge::Input;
  using gps::forge::Mutability;
  using gps::forge::Overflow;
  using gps::forge::Presence;
  using gps::forge::PropertyType;
  return "\n| Key | Says |\n|---|---|\n" +
         Row("archetype",
             "the kind of element: " + Options<Archetype>() +
                 ". `Auto` (when not given) goes by the ports: a `sink` and a "
                 "`src` of raw video are a "
                 "`VideoFilter`, of raw audio an `AudioFilter`, of anything "
                 "else a `Transform`; one port is a `Source` or a `Sink`; "
                 "more, or other names, a `GeneralElement`") +
         Row("ports", "a list of `name`, `direction` " + Options<Direction>() +
                          ", `capsPreset` " + Options<forge::Caps>() +
                          ", `capsDetail` (raw formats: `RGBA` or `RGBA,NV12`; "
                          "of `CustomMime` the caps themselves), `presence` " +
                          Options<Presence>() + ", `inputMode` " +
                          Options<Input>() +
                          " with `mailboxDefault` or `queueCapacity` and "
                          "`overflowPolicy` " +
                          Options<Overflow>()) +
         Row("properties",
             "a list of `name`, `type` " + Options<PropertyType>() +
                 ", `default`, `min`, `max` (all three as text), `blurb`, "
                 "`mutability` (the state up to which it "
                 "can be set) " +
                 Options<Mutability>() + ", `controllable`") +
         Row("coordination",
             Options<Coordination>() +
                 "; of two or more `BoundedQueue` ports, with `toleranceMs`: "
                 "whether a buffer of each is waited for") +
         Row("live",
             "of a source: true when it makes its data in real time "
             "(`clockSync` of a sink: it shows each buffer at its time)") +
         "| `description`, `klass`, `author`, `version`, `license`, "
         "`uriProtocol` (of a source), `extraPkgConfig`, `extraFindPackages` | "
         "each a key of its own, text |\n";
}

}  // namespace

std::string ElementGuide() { return kElement + Keys() + kExample; }
std::string RuntimeGuide() { return kRuntime; }

}  // namespace gps::ai
