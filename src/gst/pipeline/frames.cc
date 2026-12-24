// frames.cc – see frames.h.
// SPDX-License-Identifier: MIT
#include "gst/pipeline/frames.h"

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "gst/base/gst.h"
#include "gst/pipeline/pipeline.h"
#include "model/plan/plan.h"

namespace gps::gst {
namespace {

// Core plumbing named like the temporary end's.
const char* const kIn = "appsrc";
const char* const kOut = "fakesink";

// Frames given faster than they are read take no more memory than this, for
// each port.
constexpr guint64 kMostWaiting = guint64{256} * 1024 * 1024;

// A host program may look the ends up by these names.
std::string EndName(const HostPort& port) {
  return std::string(port.is_src ? "gps_fakesink_" : "gps_appsrc_") + port.name;
}

struct Caps {
  explicit Caps(const std::string& text)
      : caps(gst_caps_from_string(text.c_str())) {}
  ~Caps() {
    if (caps) gst_caps_unref(caps);
  }
  Caps(const Caps&) = delete;
  Caps& operator=(const Caps&) = delete;
  bool exact() const { return caps && gst_caps_is_fixed(caps); }
  GstCaps* caps;
};

}  // namespace

struct Frames::Port {
  HostPort what;
  GstElement* end = nullptr;  // the pipeline's; it outlives this
  std::mutex mutex;           // of what follows
  std::string caps;           // sink port: what the appsrc was last told
  FrameFn fn;                 // src port

  bool SetCaps(const std::string& text) {
    const Caps parsed(text);
    if (!parsed.exact()) return false;
    g_object_set(end, "caps", parsed.caps, nullptr);
    caps = text;
    return true;
  }

  static void OnHandoff(GstElement*, GstBuffer* buffer, GstPad* pad,
                        gpointer self) {
    Port* port = static_cast<Port*>(self);
    FrameFn fn;
    {
      std::lock_guard<std::mutex> lock(port->mutex);
      fn = port->fn;
    }
    GstMapInfo map;
    if (!fn || !gst_buffer_map(buffer, &map, GST_MAP_READ)) return;
    Frame frame;
    frame.data = map.data;
    frame.size = map.size;
    if (GST_BUFFER_PTS_IS_VALID(buffer)) frame.pts_ns = GST_BUFFER_PTS(buffer);
    if (GST_BUFFER_DURATION_IS_VALID(buffer)) {
      frame.duration_ns = GST_BUFFER_DURATION(buffer);
    }
    if (GstCaps* caps = gst_pad_get_current_caps(pad)) {
      frame.caps = Take(gst_caps_to_string(caps));
      gst_caps_unref(caps);
    }
    fn(frame);
    gst_buffer_unmap(buffer, &map);
  }
};

Frames::Frames(const std::vector<HostPort>& ports, model::Plan& plan) {
  for (const HostPort& p : ports) {
    const std::string end = EndName(p);
    if (p.is_src) {
      plan.elements.push_back(
          {end, kOut, {{"signal-handoffs", "true"}, {"sync", "false"}}, {}});
      plan.links.push_back({{p.element, p.pad, -1}, {end, "sink"}, "", {}});
    } else {
      plan.elements.push_back(
          {end, kIn, {{"format", "time"}, {"is-live", "false"}}, {}});
      plan.links.push_back({{end, "src", -1}, {p.element, p.pad}, "", {}});
    }
    auto port = std::make_unique<Port>();
    port->what = p;
    ports_[p.name] = std::move(port);
  }
}

Frames::~Frames() = default;

bool Frames::Owns(const std::string& element) const {
  for (const auto& [name, port] : ports_) {
    if (EndName(port->what) == element) return true;
  }
  return false;
}

void Frames::Attach(
    const std::function<GstElement*(const std::string&)>& by_name) {
  for (auto& [name, port] : ports_) {
    port->end = by_name(EndName(port->what));
    if (port->what.is_src) {
      g_signal_connect(port->end, "handoff", G_CALLBACK(Port::OnHandoff),
                       port.get());
    } else {
      port->SetCaps(port->what.caps);  // a range or ANY is left out: GStreamer
    }
    // would choose a format of its own
  }
}

std::optional<std::string> Frames::Push(const std::string& name,
                                        const Frame& frame) {
  const auto it = ports_.find(name);
  if (it == ports_.end() || it->second->what.is_src) {
    return "unknown sink port: " + name;
  }
  if (frame.size > 0 && !frame.data) return "the frame has no data";
  Port& port = *it->second;
  std::lock_guard<std::mutex> lock(
      port.mutex);  // caps and the frame they belong to stay together
  if (!frame.caps.empty() && frame.caps != port.caps &&
      !port.SetCaps(frame.caps)) {
    return "the frame's caps are not one exact format: " + frame.caps;
  }
  guint64 waiting = 0;
  g_object_get(port.end, "current-level-bytes", &waiting, nullptr);
  if (waiting + frame.size > kMostWaiting && waiting > 0) {
    return "the pipeline does not keep up: " +
           std::to_string(waiting / (1024 * 1024)) +
           " MB of frames wait to be read; give this one again later";
  }
  GstBuffer* buffer = gst_buffer_new_allocate(nullptr, frame.size, nullptr);
  if (!buffer) return "no memory for the frame";
  gst_buffer_fill(buffer, 0, frame.data, frame.size);
  GST_BUFFER_PTS(buffer) = frame.pts_ns;
  if (frame.duration_ns) GST_BUFFER_DURATION(buffer) = frame.duration_ns;
  GstFlowReturn flow = GST_FLOW_ERROR;
  g_signal_emit_by_name(port.end, "push-buffer", buffer, &flow);
  gst_buffer_unref(buffer);
  if (flow != GST_FLOW_OK) {
    return std::string("appsrc push-buffer failed: ") + gst_flow_get_name(flow);
  }
  return std::nullopt;
}

void Frames::OnFrame(const std::string& name, FrameFn fn) {
  const auto it = ports_.find(name);
  if (it == ports_.end() || !it->second->what.is_src) return;
  std::lock_guard<std::mutex> lock(it->second->mutex);
  it->second->fn = std::move(fn);
}

void Frames::End() {
  for (auto& [name, port] : ports_) {
    if (port->what.is_src) continue;
    GstFlowReturn flow = GST_FLOW_OK;
    g_signal_emit_by_name(port->end, "end-of-stream", &flow);
  }
}

}  // namespace gps::gst
