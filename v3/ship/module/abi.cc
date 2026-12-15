// abi.cc – the C module's face of a packaged pipeline (sdk/runtime's abi.h). v2
// studio/export/source/abi. Two locks. `control` puts start, pause, stop and
// destroy in a row; `state` guards the members and is never held while
// GStreamer is called in a way that can wait for a callback: a callback may
// call set_param while another thread stops.
// SPDX-License-Identifier: MIT
#include "gps_runtime/abi.h"

#include <algorithm>
#include <cstring>
#include <exception>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "engine/metrics/metrics.h"
#include "gst/base/init.h"
#include "ship/module/live.h"
#include "ship/module/module.h"
#include "ship/module/self.h"

using gps::ship::Live;
using gps::ship::Port;
using gps::ship::Self;

namespace {

const Self* g_self =
    nullptr;  // of this shared library; set before its module is handed out

struct Callback {
  GpsRuntimeFrameCallback call = nullptr;
  void* user = nullptr;
};

gps::gst::FrameFn frameFn(const std::string& port, Callback cb) {
  if (!cb.call) return {};
  return [port, cb](const gps::gst::Frame& f) {
    const GpsRuntimeFrame frame{f.data, f.size, f.ptsNs, f.durationNs,
                                f.caps.c_str()};
    cb.call(port.c_str(), &frame, cb.user);
  };
}

const Port* findPort(const char* name, bool isSrc) {
  for (const Port& p : g_self->manifest.ports) {
    if (name && p.name == name && p.isSrc == isSrc) return &p;
  }
  return nullptr;
}

const char* knownParam(const char* name) {
  for (const auto& p : g_self->manifest.params) {
    if (name && p.name == name) return p.name.c_str();
  }
  return nullptr;
}

void copy(const std::string& text, char* out, size_t cap) {
  if (!out || cap == 0) return;
  const size_t n = std::min(text.size(), cap - 1);
  std::memcpy(out, text.data(), n);
  out[n] = '\0';
}

}  // namespace

struct GpsPipelineHandle {
  std::mutex control;

  std::mutex state;
  std::shared_ptr<Live> live;  // null: it could not be built again
  std::string error;           // why
  std::map<std::string, std::string> params;  // what set_param accepted
  std::map<std::string, Callback> frames;
  GpsRuntimeLogCallback logCall = nullptr;
  void* logUser = nullptr;

  std::shared_ptr<Live> current() {
    std::lock_guard<std::mutex> lock(state);
    return live;
  }

  void log(int level, const std::string& text) {
    GpsRuntimeLogCallback call;
    void* user;
    {
      std::lock_guard<std::mutex> lock(state);
      call = logCall;
      user = logUser;
    }
    if (call) call(level, text.c_str(), user);
  }

  // A fresh pipeline in place of the last one, with what the host has set so
  // far; it plays nothing yet.
  bool build() {
    auto made = Live::make(*g_self, [this](int level, const std::string& text) {
      log(level, text);
    });
    std::lock_guard<std::mutex> lock(state);
    auto* fresh = std::get_if<std::shared_ptr<Live>>(&made);
    live = fresh ? *fresh : nullptr;
    error = fresh ? "" : std::get<std::string>(made);
    if (!live) return false;
    for (const auto& [name, text] : params)
      live->pipeline().setParam(name, text);
    for (const auto& [port, cb] : frames)
      live->pipeline().onFrame(port, frameFn(port, cb));
    return true;
  }

  std::string why() {
    std::lock_guard<std::mutex> lock(state);
    return error;
  }
};

namespace {

// No C++ exception leaves the module: work() gives why not, or nullopt.
template <class Work>
int answer(char* err, size_t cap, const Work& work) {
  try {
    const std::optional<std::string> why = work();
    if (!why) return 1;
    copy(*why, err, cap);
  } catch (const std::exception& e) {
    copy(e.what(), err, cap);
  }
  return 0;
}
template <class Work>
int answer(const Work& work) {
  return answer(nullptr, 0, work);
}

using Why = std::optional<std::string>;

GpsPipelineHandle* create(char* err, size_t cap) {
  GpsPipelineHandle* made = nullptr;
  answer(err, cap, [&]() -> Why {
    std::string why;
    if (!gps::gst::init(nullptr, nullptr, &why))
      return "GStreamer cannot start: " + why;
    gps::ship::showBundledPlugins();
    auto handle = std::make_unique<GpsPipelineHandle>();
    if (!handle->build()) return handle->why();
    made = handle.release();
    return std::nullopt;
  });
  return made;
}

void destroy(GpsPipelineHandle* h) {
  if (!h) return;
  answer([&]() -> Why {
    if (auto live = h->current()) live->stop();
    delete h;
    return std::nullopt;
  });
}

Why change(GpsPipelineHandle* h, Why (Live::*to)()) {
  if (!h) return "";
  std::lock_guard<std::mutex> lock(h->control);
  const auto live = h->current();
  return live ? (live.get()->*to)() : h->why();
}

int start(GpsPipelineHandle* h, char* err, size_t cap) {
  return answer(err, cap, [&] { return change(h, &Live::play); });
}

int pause(GpsPipelineHandle* h, char* err, size_t cap) {
  return answer(err, cap, [&] { return change(h, &Live::pause); });
}

int stop(GpsPipelineHandle* h) {
  return answer([&]() -> Why {
    if (!h) return "";
    std::lock_guard<std::mutex> lock(h->control);
    if (const auto live = h->current())
      live->stop();  // what waits on it is told; the next start is of a new one
    return h->build() ? std::nullopt : Why("");
  });
}

int sendEos(GpsPipelineHandle* h) {
  return answer([&]() -> Why {
    const auto live = h ? h->current() : nullptr;
    return live && live->sendEos() ? std::nullopt : Why("");
  });
}

int waitForEos(GpsPipelineHandle* h, int64_t timeoutMs, char* err, size_t cap) {
  return answer(err, cap, [&]() -> Why {
    const auto live = h ? h->current() : nullptr;
    return live ? live->wait(timeoutMs) : Why(h ? h->why() : "");
  });
}

int setParam(GpsPipelineHandle* h, const char* name, const char* value,
             char* err, size_t cap) {
  return answer(err, cap, [&]() -> Why {
    if (!h) return "";
    const char* known = knownParam(name);
    if (!known) return std::string("Unknown parameter: ") + (name ? name : "");
    for (auto live = h->current(); live;) {
      if (auto why = live->pipeline().setParam(known, value ? value : ""))
        return why;
      std::lock_guard<std::mutex> lock(h->state);
      h->params[known] = value ? value : "";
      if (live == h->live) return std::nullopt;
      live = h->live;  // a stop made a new one meanwhile
    }
    return h->why();
  });
}

int getParam(GpsPipelineHandle* h, const char* name, char* out, size_t cap) {
  return answer([&]() -> Why {
    const auto live = h && knownParam(name) ? h->current() : nullptr;
    const auto value = live ? live->pipeline().param(name) : std::nullopt;
    if (!value) return "";
    copy(*value, out, cap);
    return std::nullopt;
  });
}

int pushFrame(GpsPipelineHandle* h, const char* port, const uint8_t* data,
              size_t size, uint64_t ptsNs, const char* caps, char* err,
              size_t cap) {
  return answer(err, cap, [&]() -> Why {
    if (!h) return "";
    if (!findPort(port, false))
      return std::string("Unknown sink port: ") + (port ? port : "");
    const auto live = h->current();
    if (!live) return h->why();
    gps::gst::Frame frame;
    frame.data = data;
    frame.size = size;
    frame.ptsNs = ptsNs;
    if (caps) frame.caps = caps;
    return live->pipeline().push(port, frame);
  });
}

void setFrameCallback(GpsPipelineHandle* h, const char* port,
                      GpsRuntimeFrameCallback call, void* user) {
  answer([&]() -> Why {
    if (!h || !findPort(port, true)) return "";
    std::lock_guard<std::mutex> lock(h->state);
    h->frames[port] = {call, user};
    if (h->live) h->live->pipeline().onFrame(port, frameFn(port, {call, user}));
    return std::nullopt;
  });
}

void setLogCallback(GpsPipelineHandle* h, GpsRuntimeLogCallback call,
                    void* user) {
  if (!h) return;
  std::lock_guard<std::mutex> lock(h->state);
  h->logCall = call;
  h->logUser = user;
}

int getMetrics(GpsPipelineHandle* h, GpsRuntimeMetrics* out) {
  return answer([&]() -> Why {
    const auto live = h && out ? h->current() : nullptr;
    if (!live) return "";
    // Per thread: what one caller reads, another does not change.
    thread_local gps::engine::MetricsSample sample;
    thread_local std::vector<GpsRuntimeElementMetric> rows;
    sample = gps::engine::metrics::sampleOf(live->pipeline().readMeter(),
                                            live->elapsedMs());
    rows.clear();
    for (const auto& m : sample.elements)
      rows.push_back({m.element.c_str(), m.ageMs, m.queueMs, m.processingMs,
                      m.dropRatePercent, m.inputBuffers, m.outputBuffers});
    *out = {sample.elapsedMs, rows.data(), rows.size()};
    return std::nullopt;
  });
}

GpsRuntimeParamType typeOf(gps::ship::Param::Type type) {
  using T = gps::ship::Param::Type;
  return type == T::Bool     ? GPS_PARAM_BOOL
         : type == T::Int64  ? GPS_PARAM_INT64
         : type == T::Double ? GPS_PARAM_DOUBLE
                             : GPS_PARAM_STRING;
}

struct Module {  // the manifest as the C tables; its texts are the Self's
  std::vector<GpsRuntimeParamDesc> params;
  std::vector<GpsRuntimePortDesc> ports;
  GpsPipelineModuleV1 face;

  explicit Module(const gps::ship::Manifest& m) {
    for (const auto& p : m.params)
      params.push_back({p.name.c_str(), p.element.c_str(), p.property.c_str(),
                        typeOf(p.type), p.defaultValue.c_str()});
    for (const auto& p : m.ports)
      ports.push_back({p.name.c_str(), p.isSrc ? GPS_PORT_SRC : GPS_PORT_SINK,
                       p.caps.c_str()});
    face = {GPS_PIPELINE_ABI_VERSION,
            m.name.c_str(),
            m.version.c_str(),
            params.data(),
            params.size(),
            ports.data(),
            ports.size(),
            create,
            destroy,
            start,
            pause,
            stop,
            sendEos,
            waitForEos,
            setParam,
            getParam,
            pushFrame,
            setFrameCallback,
            setLogCallback,
            getMetrics};
  }
};

}  // namespace

const void* gps::ship::moduleFace(const char* manifest, const char* plan) {
  g_self = self(manifest, plan);
  if (!g_self) return nullptr;
  static const Module module(g_self->manifest);
  return &module.face;
}
