// pretend.cc – see pretend.h.
// SPDX-License-Identifier: MIT
#include "gst/pretend/pretend.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>

#include <gst/base/gstbasetransform.h>
#include <gst/gst.h>
#include <gst/video/gstvideometa.h>

namespace {

// Each goes to and fro; everything in parts of the picture.
struct Thing {
  const char* label;
  double confidence;
  double top, width, height;
  double seconds;  // once there and back
  double start;    // of its way, 0 to 1
};
constexpr std::array<Thing, 3> kThings{{
    {"person", 0.92, 0.25, 0.14, 0.5, 6, 0.1},
    {"person", 0.61, 0.35, 0.11, 0.4, 9, 0.7},
    {"car", 0.88, 0.62, 0.32, 0.26, 4, 0.4},
}};

struct Detector {
  GstBaseTransform parent;
  int width, height;
};
struct DetectorClass {
  GstBaseTransformClass parent;
};

G_DEFINE_TYPE(Detector, gps_pretend_detector, GST_TYPE_BASE_TRANSFORM)

gboolean SetCaps(GstBaseTransform* base, GstCaps* in, GstCaps* /*out*/) {
  auto* self = reinterpret_cast<Detector*>(base);
  const GstStructure* s = gst_caps_get_structure(in, 0);
  return gst_structure_get_int(s, "width", &self->width) &&
         gst_structure_get_int(s, "height", &self->height);
}

GstFlowReturn Detect(GstBaseTransform* base, GstBuffer* buffer) {
  const auto* self = reinterpret_cast<const Detector*>(base);
  const double now = GST_BUFFER_PTS_IS_VALID(buffer)
                         ? static_cast<double>(GST_BUFFER_PTS(buffer)) /
                               static_cast<double>(GST_SECOND)
                         : 0;
  const auto pixels = [](double part, int whole) {
    return static_cast<guint>(std::lround(std::max(part, 0.0) * whole));
  };
  int id = 0;
  for (const Thing& t : kThings) {
    double way = std::fmod(now / t.seconds + t.start, 1.0) * 2;
    if (way > 1) way = 2 - way;
    GstVideoRegionOfInterestMeta* said =
        gst_buffer_add_video_region_of_interest_meta(
            buffer, t.label, pixels(way * (1 - t.width), self->width),
            pixels(t.top, self->height), pixels(t.width, self->width),
            pixels(t.height, self->height));
    gst_video_region_of_interest_meta_add_param(
        said, gst_structure_new("detection", "confidence", G_TYPE_DOUBLE,
                                t.confidence, "object_id", G_TYPE_INT, ++id,
                                nullptr));
  }
  return GST_FLOW_OK;
}

void gps_pretend_detector_class_init(DetectorClass* klass) {
  GstElementClass* element = GST_ELEMENT_CLASS(klass);
  GstCaps* video = gst_caps_from_string("video/x-raw");
  gst_element_class_add_pad_template(
      element,
      gst_pad_template_new("sink", GST_PAD_SINK, GST_PAD_ALWAYS, video));
  gst_element_class_add_pad_template(
      element, gst_pad_template_new("src", GST_PAD_SRC, GST_PAD_ALWAYS, video));
  gst_caps_unref(video);
  gst_element_class_set_static_metadata(
      element, "Pretend detector", "Filter/Analyzer/Video",
      "Says that two persons and a car move through any picture: to try what "
      "works on a detector's results without a model or a GPU",
      "GstPipeStudio");
  GstBaseTransformClass* base = GST_BASE_TRANSFORM_CLASS(klass);
  base->set_caps = SetCaps;
  base->transform_ip = Detect;
}

void gps_pretend_detector_init(Detector* self) {
  gst_base_transform_set_in_place(GST_BASE_TRANSFORM(self), TRUE);
}

gboolean Load(GstPlugin* plugin) {
  return gst_element_register(plugin, "pretenddetector", GST_RANK_NONE,
                              gps_pretend_detector_get_type());
}

}  // namespace

namespace gps::gst {

void AddPretendDetector() {
  static std::once_flag once;
  std::call_once(once, [] {
    gst_plugin_register_static(
        GST_VERSION_MAJOR, GST_VERSION_MINOR, "gpspretend",
        "What GstPipeStudio tries elements on", Load, "3.0", "MIT/X11",
        "gstpipestudio", "GstPipeStudio", "GstPipeStudio");
  });
}

}  // namespace gps::gst
