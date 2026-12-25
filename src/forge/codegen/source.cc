// source.cc – an element that makes buffers; see archetype.h.
// SPDX-License-Identifier: MIT
#include <string>

#include "forge/codegen/archetype.h"
#include "forge/codegen/literal.h"
#include "forge/spec/spec.h"

namespace gps::forge::codegen {
namespace {

// The caps a new source starts with, as far as its port allows them.
const char* Example(const Spec& spec) {
  switch (spec.ports.front().caps) {
    case Caps::kVideoRaw:
      return "video/x-raw,width=64,height=64,framerate=30/"
             "1,format=(string){RGBA,GRAY8,BGRx,RGB,I420,NV12}";
    case Caps::kAudioRaw:
      return "audio/"
             "x-raw,rate=48000,channels=1,layout=interleaved,format=(string){"
             "F32LE,S16LE,S32LE,U8}";
    default:
      return "application/octet-stream";
  }
}

std::string Options(const Spec& spec) {
  std::string text =
      "    void configure() { setLiveSource(" +
      std::string(Boolean(spec.live)) +
      "); }\n"
      "    bool start() override {\n        index_ = 0;\n        auto* src = "
      "srcPort(\"src\");\n"
      "        auto example = src->templateCaps().intersect(readCaps(" +
      Quoted(Example(spec)) +
      "));\n"
      "        if (example.isEmpty()) example = src->templateCaps();\n"
      "        example = example.fixate();\n"
      "        if (!example.isFixed()) return false;\n"
      "        src->setCaps(example);\n"
      "        bytes_ = 16;\n"
      "        if (auto info = VideoInfo::fromCaps(example)) bytes_ = "
      "info->size();\n"
      "        if (auto info = AudioInfo::fromCaps(example)) bytes_ = 480 * "
      "info->bpf();\n"
      "        return SourceElement::start();\n    }\n";
  if (spec.uri_protocol.empty()) return text;
  return text +
         "    std::string currentUri() const override { return uri_; }\n"
         "    bool setUri(const std::string& value, std::string& error) "
         "override {\n"
         "        if (value.rfind(" +
         Quoted(spec.uri_protocol + "://") +
         ", 0) != 0) {\n"
         "            error = \"Invalid URI scheme\";\n            return "
         "false;\n        }\n"
         "        uri_ = value;\n        return true;\n    }\n"
         "    std::string uri_;\n";
}

}  // namespace

const ArchetypeCode kSource{
    "SourceElement",
    Options,
    [](const Spec&) -> std::string {
      return "    uint64_t index_ = 0;  // buffers made since start()\n"
             "    size_t bytes_ = 16;   // start(): one example frame's size\n";
    },
    "    GstFlowReturn produce(SrcPort& src) override {\n",
    [](const Spec& spec) -> std::string {
      const std::string in_time =
          spec.live ? "        if (!driver().waitFor(33 * GST_MSECOND)) return "
                      "GST_FLOW_FLUSHING;  // in real time: one each 33 ms\n"
                    : "";
      return in_time +
             R"cpp(        if (index_ == 3) return GST_FLOW_EOS;  // three buffers, then the end
        Buffer buffer = Buffer::allocate(bytes_);
        {
            auto map = buffer.write();
            if (!map.valid()) return GST_FLOW_ERROR;
            std::memset(map.data(), 0, map.size());
        }
        buffer.setPts(index_++ * 33 * GST_MSECOND);
        buffer.setDuration(33 * GST_MSECOND);
        return src.push(std::move(buffer));
)cpp";
    },
};

}  // namespace gps::forge::codegen
