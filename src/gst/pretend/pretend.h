// pretend.h – an element that acts as a detector, to try others on.
// Secret (C71): what it says is in the picture, where, and how that is written
// on a buffer: GStreamer's regions of interest, with a "detection" of a
// confidence and an object_id. An element that works on what a detector finds
// can so be tried without a model or a GPU.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_GST_PRETEND_PRETEND_H_
#define GPS_V3_GST_PRETEND_PRETEND_H_

namespace gps::gst {

// Pipelines of this process can use "pretenddetector" from now on; after
// Init(). Asked again it does nothing. Only this process's: another program,
// gst-launch-1.0 among them, does not know it.
void AddPretendDetector();

}  // namespace gps::gst

#endif  // GPS_V3_GST_PRETEND_PRETEND_H_
