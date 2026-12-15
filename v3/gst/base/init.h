// init.h – starts GStreamer in this process and shows it plugins; no GStreamer
// header, so program gates can call it.
#pragma once

#include <string>

namespace gps::gst {

// gst_init_check: reads and removes the --gst-* options of argv. False with the
// reason when GStreamer cannot start.
bool init(int* argc, char*** argv, std::string* error);

// The plugins in folder and below can be used in this process from now on.
void scanPlugins(const std::string& folder);

}  // namespace gps::gst
