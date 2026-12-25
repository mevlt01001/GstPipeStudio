// guides.cc – the guides beside the manual: writing a custom element, using a
// packaged pipeline. See table.h.
// SPDX-License-Identifier: MIT
#include <string>
#include <utility>

#include "ai/tools/table.h"
#include "forge/script/script.h"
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
Text, the time or a clock on the picture is there already: `textoverlay`, `timeoverlay`, `clockoverlay`.

1. `scaffold_custom_plugin` with a definition: writes a source that compiles as it is and passes the stream on.
   With the id of one that is there, its definition is changed and your code stays.
2. Write its work, in one of three ways. The C++ file is always the truth; the other two write it.
   - **The element language** (a `VideoFilter`, `AudioFilter`, `Transform`, `Source` or `Sink`): write a short script
     and send it with `set_custom_plugin_script`. It is checked first: with an error nothing is written, and
     `problems` say the line, the column and why. See "The element language" below. The easiest way.
   - **Blocks**: `get_custom_plugin_blocks` gives the work as blocks and the `palette` of blocks its kind can use,
     each with its words and its script; change the blocks and send them with `set_custom_plugin_blocks`.
   - **C++**: the file is in parts, each between `// gps:frozen <name>` or `// gps:hole <name>` and `// gps:end <name>`.
     `get_custom_plugin_parts` lists them. Write a hole (`includes`, `work`, `helpers`) with `set_custom_plugin_hole`,
     or send the **whole** file (`get_custom_plugin_code`) back with `update_custom_plugin_code`. A changed frozen part
     is refused: the definition writes them. (A file made before parts has `// BEGIN GPS_…` / `// END GPS_…` regions
     instead: leave those as they are.)
3. `analyze_custom_plugin` checks the C++ without building it, in seconds; then `build_custom_plugin`. When `status` is
   not `ok`, `diagnostics` and `message` say why, each diagnostic with its `part` and, under a script, its `scriptLine`:
   mend it, build again. `try_custom_plugin` then plays it on a test picture and says what changed.
4. `edit_pipeline` with `add_element`, the id as its `factory`; then `validate_pipeline`. A picture filter takes and gives only
   the formats you named, and few decoders and screens know RGBA: put a `videoconvert` before it and one behind it.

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
  `planeStride(plane)`, `pixelStride(plane)`. When it is shown: `GST_BUFFER_PTS(frame.buffer())`, in nanoseconds from the start
  (`GST_CLOCK_TIME_NONE`: not said); do not count frames for it. The format is one of `capsDetail`: name few, and write for each of them.
- `AudioFrame`: `samples()`, `channels()`, `rate()`, `samplesAs<int16_t>()` (interleaved: sample i of channel c is `[i * channels() + c]`).
- `Buffer`: `size()`, `read()` / `write()` (a map: `valid()`, `data()`, `size()`; let it go before you push), `Buffer::allocate(bytes)`,
  `copyMetadataFrom(other)`, `pts()` / `setPts(ns)`, `setDuration(ns)`, `asPod<T>()`, `Buffer::fromPod(value)`.
- A `Mailbox` port keeps the last thing that came: `sinkPort("name")->latest()` is an `std::optional<Buffer>`.
- `bool start() override` and `bool stop() override`: called before the first buffer and after the last. A source, and a `GeneralElement`
  with queues, has one already: add to it.
- The mouse and the keys: the window that shows the video tells them to every element before it. Add to `helpers`, for a wheel that zooms:
  `std::atomic<double> zoom_{1.0};` and `void onPointer(const Pointer& p) override { if (p.kind == Pointer::Kind::Wheel) zoom_ =
  std::clamp(zoom_ * (p.steps > 0 ? 1.1 : 1 / 1.1), 1.0, 8.0); }`. `kind` is `Move`, `Press`, `Release`, `Wheel` or `Key`; `x` and `y` are in
  the picture; `button`, `steps`, `key`. Never read `/dev/input`: a user may not.
- One element cannot set another's property, and no element of GStreamer takes a stream of numbers. What works together (a zoom, and what
  is drawn over it) is **one** element that does all of it, in its order.
- To move or zoom pixels in place, copy the picture first (`std::vector<uint8_t>` as a member, each row `width * pixelStride`) and read from the copy.
- A `Source` with `live` waits for its time itself, or it gives millions of buffers a second:
  `if (!driver().waitFor(33 * GST_MSECOND)) return GST_FLOW_FLUSHING;`.
- To keep something between frames, add a member in the `helpers` hole. `#include` what you use (`<algorithm>`, `<vector>`, …)
  in the `includes` hole. A library: name its pkg-config
  package in `extraPkgConfig`.
- A picture that changes its size or format is no `VideoFilter`: use `Transform`, or put `videoscale` / `videoconvert` beside it.
)";

const char* const kLanguage = R"(
## The element language
A Python-like text for the work of an element: each line becomes C++ in the `work` hole, which keeps the script
above its C++. Indent with four spaces. The script has one hook, the kind's:
)";

const char* const kLanguageRest = R"(
- A name holds a number, a text or True/False: `n = 0`, `n += 1`. A property `my-gain` is the name `my_gain`, read only.
- A value kept from one buffer to the next stands at the left edge, above the hook, with what it begins as: `count = 0`. The
  hook then changes it as any name: `count += 1`. There is no `global`. Each element in a pipeline keeps its own.
- A function of your own stands at the left edge too: `def half(x):` with `return x / 2` under it; call it as `half(p.r)`. It
  can be given a pixel, a sample or the frame (`def dim(p):`, `dim(p)`). It knows what it is given, what is kept and the
  properties, not the hook's own names; it cannot call itself, `drop` or `stop`.
- What a detector before the element found (`nvinfer`, or anything that writes regions of interest), in a picture or a
  buffer: `for o in f.objects():`, with `o.label` (`"person"`), `o.confidence` (0 to 1), `o.id` (after a tracker), `o.left`,
  `o.top`, `o.width`, `o.height`, `o.source` (its camera); `f.found` is how many. In a picture `for p in o.pixels():` goes
  through that object's pixels only. `try_custom_plugin` says that two persons and a car are there.
- A list holds several values of one kind (numbers, texts, or True/False), kept or not: `seen = []`, `last = [0, 0]`. Then
  `seen.append(v)`, `seen.pop(0)` (the first out; `pop()` the last), `seen.clear()`, `seen[0]`, `seen[-1] = v`, `len(seen)`,
  `sum`, `min`, `max`, `v in seen`, `v not in seen`, `for one in seen:`. A place that is not there reads as 0 or "". A
  function can be given a list and changes that one; `b = a` does not copy one.
- One pixel of a picture by its place, column then row, from the left top: `f.pixel(3, 5).r` is read and set. Reading and
  changing all pixels at once (a mirror, a blur, edges) reads `f.original(x, y).r`: the picture before any change. Outside
  the picture the nearest pixel is read, and nothing is set.
- `if …:`, `elif …:`, `else:`, `for i in range(10):`, `while …:`, `break`, `continue`, `return` (ends the work), `pass`.
- Numbers, `"text"`, `True`, `False`; `+ - * / // %`, `== != < <= > >=`, `and or not`; `clamp(v, lowest, highest)`,
  `min`, `max`, `abs`, `int`, `float`, `round`, `sqrt`. A channel is kept from 0 to 255, a sample from -1 to 1.
- `print(a, b)` writes a line to the terminal, `log(a, b)` to GStreamer's log.
- `cpp:` with C++ lines indented under it: they go in as they are. `# a note` is kept, as a `// note` in the C++.

The example's work, as a script:
```text
on frame(f):
    for p in f.pixels():
        p.r = clamp(p.r + amount, 0, 255)
```

A picture that blinks, with a kept value and a function:
```text
count = 0

def dark(p):
    p.r = p.r / 4
    p.g = p.g / 4
    p.b = p.b / 4

on frame(f):
    count += 1
    if count % 30 < 15:
        for p in f.pixels():
            dark(p)
```

A mirror:
```text
on frame(f):
    for p in f.pixels():
        p.r = f.original(f.width - 1 - p.x, p.y).r
        p.g = f.original(f.width - 1 - p.x, p.y).g
        p.b = f.original(f.width - 1 - p.x, p.y).b
```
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

// Each kind's hook and what it is given, as forge.script says them.
std::string Hooks() {
  using gps::forge::Archetype;
  std::string out = "\n| Kind | Hook | Gives |\n|---|---|---|\n";
  const std::pair<Archetype, const char*> kinds[]{
      {Archetype::kVideoFilter, "VideoFilter"},
      {Archetype::kAudioFilter, "AudioFilter"},
      {Archetype::kTransform, "Transform"},
      {Archetype::kSink, "Sink"},
      {Archetype::kSource, "Source"}};
  for (const auto& [kind, name] : kinds) {
    forge::Spec spec;
    spec.archetype = kind;
    std::string hook, gives;
    for (const forge::ScriptWord& w : forge::WordsOf(spec)) {
      if (w.shape == "hat") hook = w.script;
      if (w.family == "Frame" || w.family == "Audio" || w.family == "Buffer") {
        gives += (gives.empty() ? "`" : ", `") + w.script + "`";
      }
    }
    out += "| `" + std::string(name) + "` | `" + hook + "` | " + gives + " |\n";
  }
  return out;
}

std::string ElementGuide() {
  return kElement + Keys() + kExample + kLanguage + Hooks() + kLanguageRest;
}
std::string RuntimeGuide() { return kRuntime; }

}  // namespace gps::ai
