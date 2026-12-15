// registry_test.cc – v2 gstreamer/tests/inspector_test.cpp's cases, and the
// plugin file v2 left untested.
// SPDX-License-Identifier: MIT
#include "gst/registry/registry.h"

#include <algorithm>
#include <string>

#include <gst/gst.h>

#include "gst/value/caps.h"
#include "testing/check.h"

using namespace gps;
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
  for (const auto& t : info.padTemplates) {
    if (t.name == name) return &t;
  }
  return nullptr;
}

model::FactoryInfo info(const std::string& name) {
  auto r = gst::factory(name);
  CHECK(std::holds_alternative<model::FactoryInfo>(r));
  return std::holds_alternative<model::FactoryInfo>(r)
             ? std::get<model::FactoryInfo>(r)
             : model::FactoryInfo{};
}

std::vector<std::string> fits(const std::string& caps) {
  auto r = gst::compatible(caps);
  CHECK(std::holds_alternative<std::vector<std::string>>(r));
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
  CHECK(all.size() > 200);
  CHECK(std::is_sorted(
      all.begin(), all.end(),
      [](const auto& a, const auto& b) { return a.factory < b.factory; }));
  auto entry = [&](const std::string& n) -> const model::FactoryEntry* {
    for (const auto& e : all) {
      if (e.factory == n) return &e;
    }
    return nullptr;
  };
  const auto* vts = entry("videotestsrc");
  CHECK(vts && vts->isSource && !vts->isSink && !vts->nvidia &&
        vts->plugin == "videotestsrc" && contains(vts->klass, "Source"));
  CHECK(entry("fakesink") && entry("fakesink")->isSink &&
        !entry("fakesink")->isSource);
  CHECK(entry("tee") && entry("tee")->hasRequestSrc &&
        !entry("tee")->isSource && !entry("tee")->isSink);

  std::puts("-- factory: properties as values, GstObject's own left out");
  auto v = info("videotestsrc");
  const auto* pattern = prop(v.properties, "pattern");
  CHECK(pattern && pattern->kind == "enum" &&
        pattern->defaultValue == "smpte" && pattern->readable &&
        pattern->writable);
  CHECK(pattern &&
        std::any_of(pattern->enumValues.begin(), pattern->enumValues.end(),
                    [](const auto& e) { return e.nick == "ball"; }));
  const auto* frames = prop(v.properties, "num-buffers");
  CHECK(frames && frames->kind == "int" && frames->min == "-1" &&
        frames->defaultValue == "-1");
  CHECK(!prop(v.properties, "name") && !prop(v.properties, "parent"));
  CHECK(prop(v.properties, "is-live") &&
        prop(v.properties, "is-live")->kind == "boolean" &&
        prop(v.properties, "is-live")->defaultValue == "false");
  CHECK(v.entry.isSource && v.description.size() > 3);
  auto a = info("audiotestsrc");
  const auto* volume = prop(a.properties, "volume");
  CHECK(volume && volume->kind == "double" && volume->min == "0" &&
        volume->max == "1" && volume->defaultValue == "0.8");
  CHECK(volume && !volume->mutablePlaying);
  auto q = info("queue");
  const auto* buffers = prop(q.properties, "max-size-buffers");
  CHECK(buffers && buffers->kind == "uint" && buffers->defaultValue == "200" &&
        buffers->mutablePlaying);
  CHECK(prop(q.properties, "leaky") &&
        prop(q.properties, "leaky")->enumValues.size() == 3);

  std::puts(
      "-- pad templates: presence, ANY caps, pad properties of a Request "
      "template");
  auto c = info("compare");
  CHECK(tmpl(c, "sink") && tmpl(c, "check"));
  auto t = info("tee");
  CHECK(tmpl(t, "src_%u") && tmpl(t, "src_%u")->isSrc &&
        tmpl(t, "src_%u")->presence == PadPresence::Request);
  CHECK(tmpl(t, "sink") && !tmpl(t, "sink")->isSrc &&
        tmpl(t, "sink")->caps == "ANY" && tmpl(t, "sink")->structures.empty());
  auto m = info("compositor");
  const auto* mixSink = tmpl(m, "sink_%u");
  CHECK(mixSink && mixSink->presence == PadPresence::Request);
  if (mixSink) {
    CHECK(prop(mixSink->padProperties, "xpos") &&
          prop(mixSink->padProperties, "xpos")->kind == "int");
    CHECK(prop(mixSink->padProperties, "alpha"));
    for (const char* base :
         {"name", "parent", "template", "direction", "offset"})
      CHECK(!prop(mixSink->padProperties, base));
  }
  auto conv = info("videoconvert");
  const auto* convSrc = tmpl(conv, "src");
  CHECK(convSrc && !convSrc->structures.empty());
  if (convSrc && !convSrc->structures.empty()) {
    const auto& s = convSrc->structures[0];
    auto field = [&](const std::string& n) -> const model::CapsField* {
      for (const auto& f : s.fields) {
        if (f.name == n) return &f;
      }
      return nullptr;
    };
    CHECK(field("format") && field("format")->kind == "list" &&
          field("format")->type == "gchararray" &&
          field("format")->values.size() > 10);
    CHECK(field("width") && field("width")->kind == "range" &&
          field("width")->type == "gint" && field("width")->values[0] == "1");
    CHECK(field("framerate") && field("framerate")->type == "GstFraction" &&
          field("framerate")->values[0] == "0/1");
  }
  const auto none = gst::factory("no-such-element-xyz");
  CHECK(std::holds_alternative<std::string>(none) &&
        contains(std::get<std::string>(none), "no-such-element-xyz"));

  std::puts("-- compatible: sink templates that meet the caps, rank first");
  auto fit =
      fits("video/x-raw, format=(string)I420, width=(int)320, height=(int)240");
  CHECK(has(fit, "videoconvert") && has(fit, "fakesink") && has(fit, "queue") &&
        !has(fit, "audioconvert") && !has(fit, "videotestsrc"));
  CHECK(fit.size() > 10 && fit.size() < all.size());
  fit = fits("audio/x-raw");
  CHECK(has(fit, "audioconvert") && !has(fit, "videoconvert"));
  fit = fits("");
  CHECK(has(fit, "fakesink") && has(fit, "audioconvert") &&
        !has(fit, "videotestsrc") && fit.size() > 100);
  CHECK(std::holds_alternative<std::string>(
      gst::compatible("video/x-raw, width=(int")));

  std::puts("-- caps text: normalized, with structures");
  auto parsed = gst::parseCaps("video/x-raw,width=(int)640");
  CHECK(std::holds_alternative<model::ParsedCaps>(parsed));
  if (auto* p = std::get_if<model::ParsedCaps>(&parsed)) {
    CHECK_EQ(p->text, std::string("video/x-raw, width=(int)640"));
    CHECK(p->structures.size() == 1 && p->structures[0].fields.size() == 1 &&
          p->structures[0].fields[0].type == "gint");
  }
  CHECK(std::holds_alternative<std::string>(
      gst::parseCaps("video/x-raw, width=(int")));
  CHECK(std::holds_alternative<std::string>(gst::parseCaps("")));

  std::puts(
      "-- plugin file: a stock plugin's .so lists its factories; a wrong file "
      "says why");
  GstPlugin* core =
      gst_registry_find_plugin(gst_registry_get(), "coreelements");
  CHECK(core && gst_plugin_get_filename(core));
  if (core && gst_plugin_get_filename(core)) {
    auto listed = gst::pluginFile(gst_plugin_get_filename(core));
    CHECK(std::holds_alternative<std::vector<model::FactoryEntry>>(listed));
    if (auto* l = std::get_if<std::vector<model::FactoryEntry>>(&listed))
      CHECK(std::any_of(l->begin(), l->end(),
                        [](const auto& e) { return e.factory == "fakesink"; }));
  }
  if (core) gst_object_unref(core);
  CHECK(std::holds_alternative<std::string>(
      gst::pluginFile("/nonexistent/libgstnothing.so")));

  std::puts("-- version: the numbers of the list");
  const auto ver = gst::version();
  CHECK(ver.gstreamer.major == 1 &&
        ver.gstreamer.version == std::to_string(ver.gstreamer.major) + "." +
                                     std::to_string(ver.gstreamer.minor) + "." +
                                     std::to_string(ver.gstreamer.micro));
  CHECK(ver.plugins.elements == static_cast<int>(all.size()) &&
        ver.plugins.count > 20);
  CHECK(ver.nvidia.present == (ver.nvidia.elements > 0));
  return gps::testing::finish("registry_test");
}
