// init.h – starts GStreamer in this process; no GStreamer header, so program gates can call it.
#pragma once

#include <string>

namespace gps::gst {

// gst_init_check: reads and removes the --gst-* options of argv. False with the reason when GStreamer cannot start.
bool init(int* argc, char*** argv, std::string* error);

}  // namespace gps::gst
