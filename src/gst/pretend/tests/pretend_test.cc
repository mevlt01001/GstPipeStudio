// pretend_test.cc – what the pretend detector says of a picture.
// SPDX-License-Identifier: MIT
#include "gst/pretend/pretend.h"

#include <cstdio>
#include <string>

#include <gst/gst.h>
#include <gst/video/gstvideometa.h>

#include "testing/check.h"

namespace {

struct Seen {
  int buffers = 0, persons = 0, cars = 0, outside = 0, unsure = 0;
  guint first_x = 0, last_x = 0;
};

GstPadProbeReturn Look(GstPad* /*pad*/, GstPadProbeInfo* info, gpointer data) {
  auto* seen = static_cast<Seen*>(data);
  GstBuffer* buffer = GST_PAD_PROBE_INFO_BUFFER(info);
  ++seen->buffers;
  gpointer state = nullptr;
  bool first = true;
  while (GstMeta* meta = gst_buffer_iterate_meta_filtered(
             buffer, &state, GST_VIDEO_REGION_OF_INTEREST_META_API_TYPE)) {
    auto* roi = reinterpret_cast<GstVideoRegionOfInterestMeta*>(meta);
    const std::string label = g_quark_to_string(roi->roi_type);
    seen->persons += label == "person" ? 1 : 0;
    seen->cars += label == "car" ? 1 : 0;
    seen->outside += roi->x + roi->w > 320 || roi->y + roi->h > 240 ? 1 : 0;
    double confidence = -1;
    const GstStructure* said =
        gst_video_region_of_interest_meta_get_param(roi, "detection");
    if (said == nullptr ||
        !gst_structure_get_double(said, "confidence", &confidence) ||
        confidence <= 0 || confidence > 1) {
      ++seen->unsure;
    }
    if (first) (seen->buffers == 1 ? seen->first_x : seen->last_x) = roi->x;
    first = false;
  }
  return GST_PAD_PROBE_OK;
}

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);
  gps::gst::AddPretendDetector();
  gps::gst::AddPretendDetector();
  GError* error = nullptr;
  GstElement* pipeline = gst_parse_launch(
      "videotestsrc num-buffers=45 ! video/x-raw,width=320,height=240,"
      "framerate=30/1 ! pretenddetector ! fakesink name=end",
      &error);
  GPS_CHECK(pipeline != nullptr && error == nullptr);
  if (pipeline == nullptr) return gps::testing::Finish("pretend_test");
  Seen seen;
  GstElement* end = gst_bin_get_by_name(GST_BIN(pipeline), "end");
  GstPad* pad = gst_element_get_static_pad(end, "sink");
  gst_pad_add_probe(pad, GST_PAD_PROBE_TYPE_BUFFER, Look, &seen, nullptr);
  gst_element_set_state(pipeline, GST_STATE_PLAYING);
  GstBus* bus = gst_element_get_bus(pipeline);
  GstMessage* message = gst_bus_timed_pop_filtered(
      bus, 20 * GST_SECOND,
      static_cast<GstMessageType>(GST_MESSAGE_EOS | GST_MESSAGE_ERROR));
  GPS_CHECK(message != nullptr && GST_MESSAGE_TYPE(message) == GST_MESSAGE_EOS);
  if (message != nullptr) gst_message_unref(message);
  gst_element_set_state(pipeline, GST_STATE_NULL);
  gst_object_unref(bus);
  gst_object_unref(pad);
  gst_object_unref(end);
  gst_object_unref(pipeline);

  std::puts("-- two persons and a car in every picture, in it, and they move");
  GPS_CHECK_EQ(seen.buffers, 45);
  GPS_CHECK_EQ(seen.persons, 90);
  GPS_CHECK_EQ(seen.cars, 45);
  GPS_CHECK_EQ(seen.outside, 0);
  GPS_CHECK_EQ(seen.unsure, 0);
  GPS_CHECK(seen.first_x != seen.last_x);
  return gps::testing::Finish("pretend_test");
}
