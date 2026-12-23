// log.h – where engine text lines go: one function, no GStreamer header.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_GST_BASE_LOG_H_
#define GPS_V3_GST_BASE_LOG_H_

#include <functional>
#include <string>

namespace gps::gst {

using LogFn = std::function<void(const std::string&)>;

}  // namespace gps::gst

#endif  // GPS_V3_GST_BASE_LOG_H_
