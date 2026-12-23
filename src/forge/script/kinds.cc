// kinds.cc – see kinds.h.
// SPDX-License-Identifier: MIT

#include "forge/script/kinds.h"

#include <algorithm>
#include <iterator>
#include <string_view>

#include "forge/spec/spec.h"

namespace gps::forge::script {

const HookShape* ShapeOf(Archetype kind) {
  static const HookShape kFrame{
      "frame",
      Type::kFrame,
      "frame",
      "VideoFrame&",
      "return GST_FLOW_OK;",
      "a video filter passes every frame on; to drop buffers, make the "
      "element a transform",
      "",
      "",
      "(f)",
      "when a frame comes"};
  static const HookShape kBuffer{"buffer",
                                 Type::kBuffer,
                                 "buffer",
                                 "Buffer&",
                                 "return src.push(std::move(buffer));",
                                 "",
                                 "",
                                 "",
                                 "(b)",
                                 "when a buffer comes"};
  static const HookShape kSamples{
      "samples",
      Type::kAudio,
      "frame",
      "AudioFrame&",
      "return GST_FLOW_OK;",
      "an audio filter passes every buffer on; to drop buffers, make the "
      "element a transform",
      "",
      "",
      "(a)",
      "when a piece of sound comes"};
  static const HookShape kConsumed{
      "buffer",
      Type::kBuffer,
      "buffer",
      "Buffer&",
      "return GST_FLOW_OK;",
      "a sink is where buffers end: there is nothing to drop; `return` "
      "ends the work early",
      "",
      "",
      "(b)",
      "when a buffer reaches the end"};
  static const HookShape kMade{
      "buffer",
      Type::kBuffer,
      "buffer",
      "Buffer&",
      "return src.push(std::move(buffer));",
      "a source makes its buffers: `stop` ends the stream instead",
      "const int64_t gps_index = static_cast<int64_t>(index_++);\n"
      "Buffer buffer = Buffer::allocate(bytes_);\n"
      "{\n"
      "    auto map = buffer.write();\n"
      "    if (!map.valid()) return GST_FLOW_ERROR;\n"
      "    std::memset(map.data(), 0, map.size());\n"
      "}\n"
      "buffer.setPts(static_cast<GstClockTime>(gps_index) * 33 * "
      "GST_MSECOND);\n"
      "buffer.setDuration(33 * GST_MSECOND);\n",
      "gps_index",
      "(b)",
      "when a new buffer is needed"};
  switch (kind) {
    case Archetype::kVideoFilter:
      return &kFrame;
    case Archetype::kTransform:
      return &kBuffer;
    case Archetype::kAudioFilter:
      return &kSamples;
    case Archetype::kSink:
      return &kConsumed;
    case Archetype::kSource:
      return &kMade;
    default:
      return nullptr;
  }
}

bool FindsObjects(const HookShape& shape) {
  return shape.param != Type::kAudio && *shape.index == '\0';
}

int ChannelIn(const Layout& l, std::string_view c) {
  if (c == "r") return l.r;
  if (c == "g") return l.g;
  if (c == "b") return l.b;
  if (c == "a") return l.a;
  return l.gray;
}
bool IsChannel(std::string_view m) {
  return std::find(std::begin(kChannels), std::end(kChannels), m) !=
         std::end(kChannels);
}

}  // namespace gps::forge::script
