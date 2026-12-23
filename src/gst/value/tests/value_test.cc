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

using gps::testing::Contains;

namespace {

std::optional<std::string> Write(const char* factory,
                                 const std::string& property,
                                 const std::string& text) {
  GstElement* e = gst_element_factory_make(factory, "e");
  auto r = gps::gst::SetProperty(G_OBJECT(e), property, text, "e." + property);
  gst_object_unref(e);
  return r;
}

void Refused(const char* factory, const std::string& property,
             const std::string& text, const std::string& part) {
  const auto r = Write(factory, property, text);
  const std::string prefix =
      "e." + property + ": '" + text + "' is not valid, ";
  GPS_CHECK(r && r->rfind(prefix, 0) == 0 && Contains(*r, part));
  if (!r || !Contains(*r, part)) {
    std::printf("   %s.%s=%s -> %s\n", factory, property.c_str(), text.c_str(),
                r ? r->c_str() : "(written)");
  }
}

void Accepted(const char* factory, const std::string& property,
              const std::string& text) {
  const auto r = Write(factory, property, text);
  GPS_CHECK(!r);
  if (r) std::printf("   %s\n", r->c_str());
}

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);
  Refused("audiotestsrc", "volume", "5", "allowed range is 0 to 1");
  Refused("audiotestsrc", "volume", "-1", "0 to 1");
  Refused("queue", "max-size-buffers", "-5", "negative number");
  Refused("queue", "max-size-time", "-1", "negative number");
  Refused("videotestsrc", "num-buffers", "", "empty text");
  Refused("videotestsrc", "num-buffers", "   ", "empty text");
  Refused("audiotestsrc", "volume", "", "empty text");
  Refused("videotestsrc", "is-live", "", "empty text");
  Refused("videotestsrc", "pattern", "", "empty text");
  Refused("videotestsrc", "pattern", "nonsense", "cannot be read as");
  Refused("videotestsrc", "num-buffers", "abc", "cannot be read as");
  Refused("videotestsrc", "num-buffers", "99999999999", "");
  Refused("videotestsrc", "is-live", "maybe", "cannot be read as");
  Refused("videotestsrc", "no-such-property", "1", "no such property");
  Refused("videotestsrc", "name", "other", "GstObject");
  Refused("queue", "current-level-buffers", "3", "read-only");

  Accepted("audiotestsrc", "volume", "0.5");
  Accepted("audiotestsrc", "volume", "1");
  Accepted("queue", "max-size-buffers", "0");
  Accepted("videotestsrc", "pattern", "ball");
  Accepted("videotestsrc", "pattern", "18");
  Accepted("videotestsrc", "pattern", "Moving ball");
  Accepted("videotestsrc", "is-live", "false");
  Accepted("videotestsrc", "num-buffers", "-1");
  Accepted("filesrc", "location",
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
  const auto s = gps::gst::Structures(caps);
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
  GPS_CHECK(gps::gst::Structures(any).empty());
  gst_caps_unref(any);
  GPS_CHECK(gps::gst::Structures(nullptr).empty());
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
  GPS_CHECK(Contains(c, "note=(string)\"a\\ b\""));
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
    GPS_CHECK(Contains(g_param_spec_get_blurb(c), "src.num-buffers: "));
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
  return gps::testing::Finish("value_test");
}
