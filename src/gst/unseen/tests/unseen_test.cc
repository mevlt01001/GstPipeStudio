// unseen_test.cc – a video sink plays in a window that is never shown. Without
// a display there is nothing to see: only that it does no harm.
// SPDX-License-Identifier: MIT
#include "gst/unseen/unseen.h"

#include <cstdio>

#include <gst/gst.h>

#include "testing/check.h"

int main(int argc, char** argv) {
  gst_init(&argc, &argv);
  for (const char* sink : {"ximagesink", "xvimagesink", "fakesink"}) {
    std::printf("-- %s\n", sink);
    GstElement* pipeline = gst_pipeline_new("p");
    GstElement* source = gst_element_factory_make("videotestsrc", nullptr);
    GstElement* convert = gst_element_factory_make("videoconvert", nullptr);
    GstElement* end = gst_element_factory_make(sink, nullptr);
    if (source == nullptr || convert == nullptr || end == nullptr) {
      std::puts("   (not installed)");
      continue;
    }
    gst_bin_add_many(GST_BIN(pipeline), source, convert, end, nullptr);
    GPS_CHECK(gst_element_link_many(source, convert, end, nullptr));
    GstBus* bus = gst_element_get_bus(pipeline);
    {
      gps::gst::Unseen unseen;
      unseen.Watch(bus);
      gst_element_set_state(pipeline, GST_STATE_PAUSED);
      const bool showed =
          gst_element_get_state(pipeline, nullptr, nullptr, 5 * GST_SECOND) ==
          GST_STATE_CHANGE_SUCCESS;
      std::printf("   %s, windows given: %d\n",
                  showed ? "played" : "no display", unseen.Windows());
      const bool draws = *sink == 'x';
      GPS_CHECK_EQ(unseen.Windows(), showed && draws ? 1 : 0);
      gst_element_set_state(pipeline, GST_STATE_NULL);
    }
    gst_object_unref(bus);
    gst_object_unref(pipeline);
  }
  return gps::testing::Finish("unseen_test");
}
