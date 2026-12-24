// init.h – starts GStreamer in this process and shows it plugins; no GStreamer
// header, so the programs can call it.
// SPDX-License-Identifier: MIT
#ifndef GPS_GST_BASE_INIT_H_
#define GPS_GST_BASE_INIT_H_

#include <string>

namespace gps::gst {

// gst_init_check: reads and removes the --gst-* options of argv. False with the
// reason when GStreamer cannot start. Before this process opens an X11 display:
// several video windows need Xlib told of threads first.
bool Init(int* argc, char*** argv, std::string* error);

// What stands over a window that a sink opens in this process, once. Without it
// that is the program's file name.
void NameWindows(const std::string& name);

// The version of the GStreamer this process uses, "1.20.3"; also before Init.
std::string LibraryVersion();

// The plugins in folder and below can be used in this process from now on.
void ScanPlugins(const std::string& folder);

}  // namespace gps::gst

#endif  // GPS_GST_BASE_INIT_H_
