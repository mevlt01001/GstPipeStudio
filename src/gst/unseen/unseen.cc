// unseen.cc – see unseen.h.
// SPDX-License-Identifier: MIT
#include "gst/unseen/unseen.h"

#include <dlfcn.h>

#include <cstdlib>
#include <memory>
#include <mutex>
#include <string>
#include <type_traits>

#include <gst/gst.h>
#include <gst/video/videooverlay.h>

namespace gps::gst {
namespace {

using XId = guintptr;  // unsigned long to Xlib, and as wide

// Xlib, looked up when a sink asks: this program does not need it otherwise.
struct Xlib {
  void* (*open)(const char*) = nullptr;
  int (*close)(void*) = nullptr;
  XId (*root)(void*) = nullptr;
  XId (*create)(void*, XId, int, int, unsigned, unsigned, unsigned, XId,
                XId) = nullptr;
  int (*sync)(void*, int) = nullptr;

  bool Load() {
    void* library = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL);
    if (library == nullptr) return false;
    const auto find = [library](auto& function, const char* name) {
      function = reinterpret_cast<std::decay_t<decltype(function)>>(
          dlsym(library, name));
      return function != nullptr;
    };
    return find(open, "XOpenDisplay") && find(close, "XCloseDisplay") &&
           find(root, "XDefaultRootWindow") &&
           find(create, "XCreateSimpleWindow") && find(sync, "XSync");
  }
};

// Whether the sink draws through X: only then is an X window one to it.
bool DrawsWithX(GstObject* sink) {
  for (GstObject* o = sink; o != nullptr; o = GST_OBJECT_PARENT(o)) {
    if (!GST_IS_ELEMENT(o)) continue;
    GstElementFactory* factory = gst_element_get_factory(GST_ELEMENT(o));
    if (factory == nullptr) continue;
    const std::string name = GST_OBJECT_NAME(factory);
    if (name == "waylandsink" || name == "gtkwaylandsink") return false;
    if (name.rfind("glimagesink", 0) == 0) {  // it takes Wayland when it can
      const char* chosen = std::getenv("GST_GL_WINDOW");
      return chosen != nullptr ? std::string(chosen) == "x11"
                               : std::getenv("WAYLAND_DISPLAY") == nullptr;
    }
  }
  return true;
}

}  // namespace

struct Unseen::Impl {
  GstBus* bus = nullptr;
  std::mutex mutex;  // sinks ask on their own threads
  bool tried = false;
  Xlib x;
  void* display = nullptr;
  int windows = 0;

  XId Window() {
    const std::lock_guard<std::mutex> lock(mutex);
    if (!tried) {
      tried = true;
      if (x.Load()) display = x.open(nullptr);
    }
    if (display == nullptr) return 0;
    // Never mapped: no window manager hears of it.
    const auto window =
        x.create(display, x.root(display), 0, 0, 320, 240, 0, 0, 0);
    x.sync(display, 0);  // there for the sink's own connection too
    if (window != 0) ++windows;
    return window;
  }

  static GstBusSyncReply Hear(GstBus* /*bus*/, GstMessage* message,
                              gpointer self) {
    if (!gst_is_video_overlay_prepare_window_handle_message(message)) {
      return GST_BUS_PASS;
    }
    GstObject* sink = GST_MESSAGE_SRC(message);
    if (!GST_IS_VIDEO_OVERLAY(sink) || !DrawsWithX(sink)) return GST_BUS_PASS;
    const auto window = static_cast<Impl*>(self)->Window();
    if (window == 0) return GST_BUS_PASS;  // it opens its own
    gst_video_overlay_set_window_handle(GST_VIDEO_OVERLAY(sink), window);
    gst_message_unref(message);
    return GST_BUS_DROP;
  }
};

Unseen::Unseen() : impl_(std::make_unique<Impl>()) {}

void Unseen::Watch(_GstElement* pipeline) {
  impl_->bus = gst_element_get_bus(pipeline);
  if (impl_->bus == nullptr) return;  // a single element has none
  gst_bus_set_sync_handler(impl_->bus, &Impl::Hear, impl_.get(), nullptr);
}

Unseen::~Unseen() {
  if (impl_->bus != nullptr) {
    gst_bus_set_sync_handler(impl_->bus, nullptr, nullptr, nullptr);
    gst_object_unref(impl_->bus);
  }
  if (impl_->display != nullptr) impl_->x.close(impl_->display);
}

int Unseen::Windows() const {
  const std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->windows;
}

}  // namespace gps::gst
