// registry_test.cc – v2 gstreamer/tests/inspector_test.cpp's cases, and the
// plugin file v2 left untested.
// SPDX-License-Identifier: MIT
#include "gst/registry/registry.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <variant>
#include <vector>

#include <gst/gst.h>

#include "gst/value/caps.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"
#include "testing/check.h"

namespace gst = gps::gst;
namespace model = gps::model;
using gps::testing::contains;
using model::PadPresence;

namespace {

const model::PropertyInfo* prop(const std::vector<model::PropertyInfo>& all,
                                const std::string& name) {
  for (const auto& p : all) {
    if (p.name == name) return &p;
  }
  return nullptr;
}

const model::PadTemplateInfo* tmpl(const model::FactoryInfo& info,
                                   const std::string& name) {
  for (const auto& t : info.pad_templates) {
    if (t.name == name) return &t;
  }
  return nullptr;
}

model::FactoryInfo info(const std::string& name) {
  auto r = gst::factory(name);
  GPS_CHECK(std::holds_alternative<model::FactoryInfo>(r));
  return std::holds_alternative<model::FactoryInfo>(r)
             ? std::get<model::FactoryInfo>(r)
             : model::FactoryInfo{};
}

std::vector<std::string> fits(const std::string& caps) {
  auto r = gst::compatible(caps);
  GPS_CHECK(std::holds_alternative<std::vector<std::string>>(r));
  return std::holds_alternative<std::vector<std::string>>(r)
             ? std::get<std::vector<std::string>>(r)
             : std::vector<std::string>{};
}

bool has(const std::vector<std::string>& all, const std::string& name) {
  return std::find(all.begin(), all.end(), name) != all.end();
}

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);

  std::puts("-- factories: sorted, roles decided once");
  const auto all = gst::factories();
  GPS_CHECK(all.size() > 200);
  GPS_CHECK(std::is_sorted(
      all.begin(), all.end(),
      [](const auto& a, const auto& b) { return a.factory < b.factory; }));
  auto entry = [&](const std::string& n) -> const model::FactoryEntry* {
    for (const auto& e : all) {
      if (e.factory == n) return &e;
    }
    return nullptr;
  };
  const auto* vts = entry("videotestsrc");
  GPS_CHECK(vts && vts->is_source && !vts->is_sink && !vts->nvidia &&
            vts->plugin == "videotestsrc" && contains(vts->klass, "Source"));
  GPS_CHECK(entry("fakesink") && entry("fakesink")->is_sink &&
            !entry("fakesink")->is_source);
  GPS_CHECK(entry("tee") && entry("tee")->has_request_src &&
            !entry("tee")->is_source && !entry("tee")->is_sink);

  std::puts("-- factory: properties as values, GstObject's own left out");
  auto v = info("videotestsrc");
  const auto* pattern = prop(v.properties, "pattern");
  GPS_CHECK(pattern && pattern->kind == "enum" &&
            pattern->default_value == "smpte" && pattern->readable &&
            pattern->writable);
  GPS_CHECK(pattern &&
            std::any_of(pattern->enum_values.begin(),
                        pattern->enum_values.end(),
                        [](const auto& e) { return e.nick == "ball"; }));
  const auto* frames = prop(v.properties, "num-buffers");
  GPS_CHECK(frames && frames->kind == "int" && frames->min == "-1" &&
            frames->default_value == "-1");
  GPS_CHECK(!prop(v.properties, "name") && !prop(v.properties, "parent"));
  GPS_CHECK(prop(v.properties, "is-live") &&
            prop(v.properties, "is-live")->kind == "boolean" &&
            prop(v.properties, "is-live")->default_value == "false");
  GPS_CHECK(v.entry.is_source && v.description.size() > 3);
  auto a = info("audiotestsrc");
  const auto* volume = prop(a.properties, "volume");
  GPS_CHECK(volume && volume->kind == "double" && volume->min == "0" &&
            volume->max == "1" && volume->default_value == "0.8");
  GPS_CHECK(volume && !volume->mutable_playing);
  auto q = info("queue");
  const auto* buffers = prop(q.properties, "max-size-buffers");
  GPS_CHECK(buffers && buffers->kind == "uint" &&
            buffers->default_value == "200" && buffers->mutable_playing);
  GPS_CHECK(prop(q.properties, "leaky") &&
            prop(q.properties, "leaky")->enum_values.size() == 3);

  std::puts(
      "-- pad templates: presence, ANY caps, pad properties of a Request "
      "template");
  auto c = info("compare");
  GPS_CHECK(tmpl(c, "sink") && tmpl(c, "check"));
  auto t = info("tee");
  GPS_CHECK(tmpl(t, "src_%u") && tmpl(t, "src_%u")->is_src &&
            tmpl(t, "src_%u")->presence == PadPresence::kRequest);
  GPS_CHECK(tmpl(t, "sink") && !tmpl(t, "sink")->is_src &&
            tmpl(t, "sink")->caps == "ANY" &&
            tmpl(t, "sink")->structures.empty());
  auto m = info("compositor");
  const auto* mix_sink = tmpl(m, "sink_%u");
  GPS_CHECK(mix_sink && mix_sink->presence == PadPresence::kRequest);
  if (mix_sink) {
    GPS_CHECK(prop(mix_sink->pad_properties, "xpos") &&
              prop(mix_sink->pad_properties, "xpos")->kind == "int");
    GPS_CHECK(prop(mix_sink->pad_properties, "alpha"));
    for (const char* base :
         {"name", "parent", "template", "direction", "offset"}) {
      GPS_CHECK(!prop(mix_sink->pad_properties, base));
    }
  }
  auto conv = info("videoconvert");
  const auto* conv_src = tmpl(conv, "src");
  GPS_CHECK(conv_src && !conv_src->structures.empty());
  if (conv_src && !conv_src->structures.empty()) {
    const auto& s = conv_src->structures[0];
    auto field = [&](const std::string& n) -> const model::CapsField* {
      for (const auto& f : s.fields) {
        if (f.name == n) return &f;
      }
      return nullptr;
    };
    GPS_CHECK(field("format") && field("format")->kind == "list" &&
              field("format")->type == "gchararray" &&
              field("format")->values.size() > 10);
    GPS_CHECK(field("width") && field("width")->kind == "range" &&
              field("width")->type == "gint" &&
              field("width")->values[0] == "1");
    GPS_CHECK(field("framerate") && field("framerate")->type == "GstFraction" &&
              field("framerate")->values[0] == "0/1");
  }
  const auto none = gst::factory("no-such-element-xyz");
  GPS_CHECK(std::holds_alternative<std::string>(none) &&
            contains(std::get<std::string>(none), "no-such-element-xyz"));

  std::puts("-- compatible: sink templates that meet the caps, rank first");
  auto fit =
      fits("video/x-raw, format=(string)I420, width=(int)320, height=(int)240");
  GPS_CHECK(has(fit, "videoconvert") && has(fit, "fakesink") &&
            has(fit, "queue") && !has(fit, "audioconvert") &&
            !has(fit, "videotestsrc"));
  GPS_CHECK(fit.size() > 10 && fit.size() < all.size());
  fit = fits("audio/x-raw");
  GPS_CHECK(has(fit, "audioconvert") && !has(fit, "videoconvert"));
  fit = fits("");
  GPS_CHECK(has(fit, "fakesink") && has(fit, "audioconvert") &&
            !has(fit, "videotestsrc") && fit.size() > 100);
  GPS_CHECK(std::holds_alternative<std::string>(
      gst::compatible("video/x-raw, width=(int")));

  std::puts("-- caps text: normalized, with structures");
  auto parsed = gst::ParseCaps("video/x-raw,width=(int)640");
  GPS_CHECK(std::holds_alternative<model::ParsedCaps>(parsed));
  if (auto* p = std::get_if<model::ParsedCaps>(&parsed)) {
    GPS_CHECK_EQ(p->text, std::string("video/x-raw, width=(int)640"));
    GPS_CHECK(p->structures.size() == 1 &&
              p->structures[0].fields.size() == 1 &&
              p->structures[0].fields[0].type == "gint");
  }
  GPS_CHECK(std::holds_alternative<std::string>(
      gst::ParseCaps("video/x-raw, width=(int")));
  GPS_CHECK(std::holds_alternative<std::string>(gst::ParseCaps("")));

  std::puts(
      "-- plugin file: a stock plugin's .so lists its factories; a wrong file "
      "says why");
  GstPlugin* core =
      gst_registry_find_plugin(gst_registry_get(), "coreelements");
  GPS_CHECK(core && gst_plugin_get_filename(core));
  if (core && gst_plugin_get_filename(core)) {
    auto listed = gst::PluginFile(gst_plugin_get_filename(core));
    GPS_CHECK(std::holds_alternative<std::vector<model::FactoryEntry>>(listed));
    if (auto* l = std::get_if<std::vector<model::FactoryEntry>>(&listed)) {
      GPS_CHECK(std::any_of(l->begin(), l->end(), [](const auto& e) {
        return e.factory == "fakesink";
      }));
    }
  }
  if (core) gst_object_unref(core);
  GPS_CHECK(std::holds_alternative<std::string>(
      gst::PluginFile("/nonexistent/libgstnothing.so")));

  std::puts("-- version: the numbers of the list");
  const auto ver = gst::version();
  GPS_CHECK(ver.gstreamer.major == 1 &&
            ver.gstreamer.version == std::to_string(ver.gstreamer.major) + "." +
                                         std::to_string(ver.gstreamer.minor) +
                                         "." +
                                         std::to_string(ver.gstreamer.micro));
  GPS_CHECK(ver.plugins.elements == static_cast<int>(all.size()) &&
            ver.plugins.count > 20);
  GPS_CHECK(ver.nvidia.present == (ver.nvidia.elements > 0));
  return gps::testing::finish("registry_test");
}
