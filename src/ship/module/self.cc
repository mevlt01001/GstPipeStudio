// self.cc – see self.h.
// SPDX-License-Identifier: MIT
#include "ship/module/self.h"

#include <dlfcn.h>

#include <cstddef>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

#include "gst/base/init.h"
#include "ship/manifest/manifest.h"
#include "wire/wire.h"

namespace gps::ship {

const Self* self(const char* manifest, const char* plan) {
  static const std::optional<Self> kSelf = [&]() -> std::optional<Self> {
    auto m = ManifestOf(manifest);
    auto p = wire::PlanOf(plan);
    if (!m || !p) return std::nullopt;
    return Self{std::move(*m), std::move(*p)};
  }();
  return kSelf ? &*kSelf : nullptr;
}

void ShowBundledPlugins() {
  static std::once_flag once;
  std::call_once(once, [] {
    Dl_info here{};
    if (!dladdr(reinterpret_cast<const void*>(&ShowBundledPlugins), &here) ||
        !here.dli_fname) {
      return;
    }
    const std::string file = here.dli_fname;
    const size_t slash = file.rfind('/');
    gst::ScanPlugins(
        (slash == std::string::npos ? "." : file.substr(0, slash)) +
        "/plugins");
  });
}

}  // namespace gps::ship
