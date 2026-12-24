// kind.cc – see kind.h.
// SPDX-License-Identifier: MIT
#include "model/kind/kind.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <set>
#include <string>
#include <string_view>

#include "model/catalog/catalog.h"

namespace gps::model {
namespace {

// "Generic", most of them.
constexpr std::array<std::string_view, 4> kQueues{"queue", "queue2",
                                                  "multiqueue", "nvdsqueue"};
constexpr std::array<std::string_view, 16> kBranches{
    "tee",         "compositor",         "glvideomixer",    "videomixer",
    "audiomixer",  "input-selector",     "output-selector", "funnel",
    "concat",      "interleave",         "deinterleave",    "switchbin",
    "nvstreammux", "nvmultistreamtiler", "nvstreamdemux",   "nvcompositor"};

template <std::size_t N>
bool Among(const std::array<std::string_view, N>& names,
           const std::string& name) {
  return std::ranges::find(names, name) != names.end();
}

}  // namespace

Kind KindOf(const FactoryEntry& f, const std::set<std::string>& own) {
  if (own.contains(f.factory)) return Kind::kOwn;
  if (Among(kQueues, f.factory)) return Kind::kQueue;
  if (Among(kBranches, f.factory)) return Kind::kBranch;
  if (f.is_source) return Kind::kSource;
  if (f.is_sink) return Kind::kSink;
  const auto says = [&f](std::string_view word) {
    return f.klass.find(word) != std::string::npos;
  };
  if (says("Muxer") || says("Demuxer") || says("Mixer")) return Kind::kBranch;
  if (says("Codec") || says("Decoder") || says("Encoder")) return Kind::kCodec;
  if (says("Audio")) return Kind::kSound;
  // DeepStream's own do not use GStreamer's words: "NvInfer Plugin".
  if (f.nvidia && !says("/") && !says("Generic")) return Kind::kAi;
  return Kind::kFilter;
}

}  // namespace gps::model
