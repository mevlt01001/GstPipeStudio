// value_test.cc – v2's 16 refused and 8 accepted values
// (gstreamer/tests/property_test.cpp), on bare elements.
// SPDX-License-Identifier: MIT
#include "gst/value/value.h"

#include <cstddef>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "gst/value/caps.h"
#include "testing/check.h"

using gps::testing::contains;

namespace {

std::optional<std::string> write(const char* factory,
                                 const std::string& property,
                                 const std::string& text) {
  GstElement* e = gst_element_factory_make(factory, "e");
  auto r = gps::gst::SetProperty(G_OBJECT(e), property, text, "e." + property);
  gst_object_unref(e);
  return r;
}

void refused(const char* factory, const std::string& property,
             const std::string& text, const std::string& part) {
  const auto r = write(factory, property, text);
  const std::string prefix =
      "e." + property + ": '" + text + "' is not valid, ";
  GPS_CHECK(r && r->rfind(prefix, 0) == 0 && contains(*r, part));
  if (!r || !contains(*r, part)) {
    std::printf("   %s.%s=%s -> %s\n", factory, property.c_str(), text.c_str(),
                r ? r->c_str() : "(written)");
  }
}

void accepted(const char* factory, const std::string& property,
              const std::string& text) {
  const auto r = write(factory, property, text);
  GPS_CHECK(!r);
  if (r) std::printf("   %s\n", r->c_str());
}

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);
  refused("audiotestsrc", "volume", "5", "allowed range is 0 to 1");
  refused("audiotestsrc", "volume", "-1", "0 to 1");
  refused("queue", "max-size-buffers", "-5", "negative number");
  refused("queue", "max-size-time", "-1", "negative number");
  refused("videotestsrc", "num-buffers", "", "empty text");
  refused("videotestsrc", "num-buffers", "   ", "empty text");
  refused("audiotestsrc", "volume", "", "empty text");
  refused("videotestsrc", "is-live", "", "empty text");
  refused("videotestsrc", "pattern", "", "empty text");
  refused("videotestsrc", "pattern", "nonsense", "cannot be read as");
  refused("videotestsrc", "num-buffers", "abc", "cannot be read as");
  refused("videotestsrc", "num-buffers", "99999999999", "");
  refused("videotestsrc", "is-live", "maybe", "cannot be read as");
  refused("videotestsrc", "no-such-property", "1", "no such property");
  refused("videotestsrc", "name", "other", "GstObject");
  refused("queue", "current-level-buffers", "3", "read-only");

  accepted("audiotestsrc", "volume", "0.5");
  accepted("audiotestsrc", "volume", "1");
  accepted("queue", "max-size-buffers", "0");
  accepted("videotestsrc", "pattern", "ball");
  accepted("videotestsrc", "pattern", "18");
  accepted("videotestsrc", "pattern", "Moving ball");
  accepted("videotestsrc", "is-live", "false");
  accepted("videotestsrc", "num-buffers", "-1");
  accepted("filesrc", "location",
           "");  // a string may be empty; filesrc fails at run time, not here

  // A refused value leaves the object as it was.
  GstElement* e = gst_element_factory_make("videotestsrc", "e");
  GPS_CHECK(gps::gst::SetProperty(G_OBJECT(e), "num-buffers", "abc",
                                  "e.num-buffers"));
  gint n = 0;
  g_object_get(e, "num-buffers", &n, nullptr);
  GPS_CHECK_EQ(n, -1);
  GPS_CHECK(
      !gps::gst::SetProperty(G_OBJECT(e), "num-buffers", "7", "e.num-buffers"));
  g_object_get(e, "num-buffers", &n, nullptr);
  GPS_CHECK_EQ(n, 7);
  gst_object_unref(e);
  // Caps as values (v2 nativeinfo): fixed, list, range; features; ANY and
  // nullptr give nothing.
  GstCaps* caps = gst_caps_from_string(
      "video/x-raw(memory:NVMM), format=(string){ NV12, RGBA }, width=(int)[ "
      "1, 4096 ], framerate=(fraction)30/1; audio/x-raw");
  const auto s = gps::gst::structures(caps);
  gst_caps_unref(caps);
  GPS_CHECK_EQ(s.size(), size_t(2));
  if (s.size() == 2) {
    GPS_CHECK_EQ(s[0].media, std::string("video/x-raw"));
    GPS_CHECK(s[0].features == std::vector<std::string>{"memory:NVMM"});
    GPS_CHECK_EQ(s[0].fields.size(), size_t(3));
    GPS_CHECK(
        s[0].fields[0].kind == "list" && s[0].fields[0].type == "gchararray" &&
        s[0].fields[0].values == std::vector<std::string>({"NV12", "RGBA"}));
    GPS_CHECK(s[0].fields[1].kind == "range" && s[0].fields[1].type == "gint" &&
              s[0].fields[1].values == std::vector<std::string>({"1", "4096"}));
    GPS_CHECK(s[0].fields[2].kind == "fixed" &&
              s[0].fields[2].type == "GstFraction" &&
              s[0].fields[2].values == std::vector<std::string>{"30/1"});
    GPS_CHECK(s[1].features.empty() && s[1].fields.empty());
  }
  GstCaps* any = gst_caps_new_any();
  GPS_CHECK(gps::gst::structures(any).empty());
  gst_caps_unref(any);
  GPS_CHECK(gps::gst::structures(nullptr).empty());
  // SetCapsField: a template's caps-field parameter (v2 templates.cpp setParam)
  std::string c = "video/x-raw, width=(int)320, format=(string)I420";
  GPS_CHECK(!gps::gst::SetCapsField(c, "width", "640"));
  GPS_CHECK_EQ(c,
               std::string("video/x-raw, width=(int)640, format=(string)I420"));
  GPS_CHECK(gps::gst::SetCapsField(c, "width", "wide").has_value());
  GPS_CHECK_EQ(
      c, std::string(
             "video/x-raw, width=(int)640, format=(string)I420"));  // untouched
  GPS_CHECK(!gps::gst::SetCapsField(c, "format", ""));
  GPS_CHECK_EQ(c, std::string("video/x-raw, width=(int)640"));
  GPS_CHECK(!gps::gst::SetCapsField(c, "note", "a b"));
  GPS_CHECK(contains(c, "note=(string)\"a\\ b\""));
  std::string empty;
  GPS_CHECK(gps::gst::SetCapsField(empty, "width", "1").has_value());
  // CloneSpec: a .conf parameter as a property of its own, typed like its
  // target (gstgpsconf)
  {
    GstElement* v = gst_element_factory_make("videotestsrc", nullptr);
    GParamSpec* n =
        g_object_class_find_property(G_OBJECT_GET_CLASS(v), "num-buffers");
    GParamSpec* c = gps::gst::CloneSpec("frames", "src.num-buffers: ", n);
    GPS_CHECK(G_IS_PARAM_SPEC_INT(c) && G_PARAM_SPEC_INT(c)->minimum == -1 &&
              G_PARAM_SPEC_INT(c)->default_value == -1);
    GPS_CHECK(contains(g_param_spec_get_blurb(c), "src.num-buffers: "));
    GParamSpec* e = gps::gst::CloneSpec(
        "pattern", "",
        g_object_class_find_property(G_OBJECT_GET_CLASS(v), "pattern"));
    GPS_CHECK(G_IS_PARAM_SPEC_ENUM(e));
    GParamSpec* none = gps::gst::CloneSpec("x", "", nullptr);
    GPS_CHECK(G_IS_PARAM_SPEC_STRING(none));
    for (GParamSpec* p : {c, e, none}) {
      g_param_spec_sink(p), g_param_spec_unref(p);
    }
    gst_object_unref(v);
  }
  // A property's value now, as text that can be written back.
  {
    GstElement* v = gst_element_factory_make("videotestsrc", "v");
    GPS_CHECK_EQ(gps::gst::PropertyText(G_OBJECT(v), "pattern").value_or("?"),
                 std::string("smpte"));
    GPS_CHECK_EQ(
        gps::gst::PropertyText(G_OBJECT(v), "num-buffers").value_or("?"),
        std::string("-1"));
    GPS_CHECK_EQ(gps::gst::PropertyText(G_OBJECT(v), "name").value_or("?"),
                 std::string("v"));
    GPS_CHECK(!gps::gst::PropertyText(G_OBJECT(v), "nope"));
    gst_object_unref(v);
    GstElement* k = gst_element_factory_make("identity", nullptr);
    const std::string error = "error-after";
    GPS_CHECK(!gps::gst::SetProperty(G_OBJECT(k), error, "7", error));
    GPS_CHECK_EQ(gps::gst::PropertyText(G_OBJECT(k), error).value_or("?"),
                 std::string("7"));
    gst_object_unref(k);
  }
  return gps::testing::finish("value_test");
}
