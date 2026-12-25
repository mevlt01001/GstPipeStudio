// wire.cc – see wire.h. Fields() lists the JSON of one type once; Writer and
// Reader walk that same list.
// SPDX-License-Identifier: MIT
#include "wire/wire.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "engine/explain/explain.h"
#include "json/json.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/packages/packages.h"

namespace gps::wire {
namespace {

using engine::Report;
using engine::RunResult;

// ---- the names of enumerations, one table each, read both ways

using EndNames = std::vector<std::pair<RunResult::End, const char*>>;
const EndNames& Names(RunResult::End) {
  using E = RunResult::End;
  static const EndNames kN{{E::kEos, "eos"},
                           {E::kInterrupted, "interrupted"},
                           {E::kTimeout, "timeout"},
                           {E::kError, "error"},
                           {E::kRefused, "refused"}};
  return kN;
}
using KindNames =
    std::vector<std::pair<engine::Explanation::Kind, const char*>>;
const KindNames& Names(engine::Explanation::Kind) {
  using K = engine::Explanation::Kind;
  static const KindNames kN{
      {K::kFine, "fine"}, {K::kPace, "pace"}, {K::kTrouble, "trouble"}};
  return kN;
}
using StatusNames = std::vector<std::pair<Report::Status, const char*>>;
const StatusNames& Names(Report::Status) {
  using S = Report::Status;
  static const StatusNames kN{{S::kOk, "ok"},
                              {S::kError, "error"},
                              {S::kTimeout, "timeout"},
                              {S::kPadMissing, "pad-missing"}};
  return kN;
}
using PresenceNames = std::vector<std::pair<model::PadPresence, const char*>>;
const PresenceNames& Names(model::PadPresence) {
  using P = model::PadPresence;
  static const PresenceNames kN{{P::kAlways, "always"},
                                {P::kSometimes, "sometimes"},
                                {P::kRequest, "request"}};
  return kN;
}
using OpNames = std::vector<std::pair<Request::Op, const char*>>;
const OpNames& Names(Request::Op) {
  using O = Request::Op;
  static const OpNames kN{
      {O::kVersion, "version"},   {O::kFactories, "factories"},
      {O::kFactory, "factory"},   {O::kCompatible, "compatible"},
      {O::kCaps, "caps"},         {O::kPluginFile, "pluginFile"},
      {O::kValidate, "validate"}, {O::kRun, "run"},
      {O::kImport, "import"}};
  return kN;
}

// ---- the lists. v(key, member); v.flag(key, member, yes, no) for a bool
// written as one of two words; v.Optional(key, member) for a number whose
// negative values mean "unknown" (null); v.Constant(key, text) is only written.

struct CapsAnswer {  // gps-inspect's one shape for both outcomes of Caps()
  bool ok = false;
  std::string error;
  model::ParsedCaps parsed;
};
struct RunEnd {  // the worker's RunResult: gps-run's keys and the element
  RunResult result;
};

template <class V>
void Fields(V& v, os::Absent& a) {
  v("element", a.element);
  v("package", a.package);
  v("similar", a.similar);
  v("text", a.text);
  v("command", a.command);
}
// What is not installed, and one command for all of it; nothing when all is.
template <class V>
void Absent(V& v, std::vector<os::Absent>& absent) {
  v.Unless(absent.empty(), "notInstalled", absent);
  if (!absent.empty()) v.Constant("install", os::InstallCommand(absent));
}

template <class V>
void Fields(V& v, ErrorReply& r) {
  v("error", r.error);
  Absent(v, r.absent);
}
template <class V>
void Fields(V& v, RunResult& r) {
  v("status", r.end);
  v("message", r.message);
  v("ms", r.ms);
  Absent(v, r.absent);
}
template <class V>
void Fields(V& v, RunEnd& e) {
  Fields(v, e.result);
  v("element", e.result.element);
}

template <class V>
void Fields(V& v, engine::ElementMetrics& m) {
  v("element", m.element);
  v.Optional("ageMs", m.age_ms);
  v.Optional("queueMs", m.queue_ms);
  v.Optional("queueFull", m.queue_full);
  v.Optional("processingMs", m.processing_ms);
  v.Optional("pendingMs", m.pending_ms);
  v.Optional("waitingMs", m.waiting_ms);
  v("processingCycles", m.processing_cycles);
  v.Optional("dropRatePercent", m.drop_rate_percent);
  v("qosProcessed", m.qos_processed);
  v("qosDropped", m.qos_dropped);
  v.Optional("lostBuffers", m.lost_buffers);
  v("inputBuffers", m.input_buffers);
  v("outputBuffers", m.output_buffers);
  v("inThread", m.in_thread);
  v("outThread", m.out_thread);
}
template <class V>
void Fields(V& v, engine::Silence& s) {
  v("element", s.element);
  v("message", s.message);
}
template <class V>
void Fields(V& v, engine::MetricsSample& s) {
  v.Constant(
      "type",
      "sample");  // gps-monitor prints samples and, at the end, a RunResult
  v("elapsedMs", s.elapsed_ms);
  v("elements", s.elements);
  v.Unless(s.silence.message.empty(), "silence", s.silence);
}

template <class V>
void Fields(V& v, model::CapsField& f) {
  v("name", f.name);
  v("type", f.type);
  v("kind", f.kind);
  v("values", f.values);
}
template <class V>
void Fields(V& v, model::CapsStructure& s) {
  v("media", s.media);
  v("features", s.features);
  v("fields", s.fields);
}
template <class V>
void Fields(V& v, model::ParsedCaps& c) {
  v("text", c.text);
  v("structures", c.structures);
}
template <class V>
void Fields(V& v, CapsAnswer& c) {
  v("ok", c.ok);
  v("error", c.error);
  Fields(v, c.parsed);
}

template <class V>
void Fields(V& v, engine::PadReport& p) {
  v("element", p.element);
  v("pad", p.pad);
  v("identity", p.identity);
  v("template", p.template_name);
  v("presence", p.presence);
  v("isSrc", p.is_src);
  v("linked", p.linked);
  v("temporaryEnd", p.temporary_end);
  v("unknownData", p.unknown_data);
  v("spare", p.spare);
  v("caps", p.caps);
  v("allowed", p.allowed);
  v("allowedStructures", p.allowed_structures);
}
template <class V>
void Fields(V& v, engine::Diagnostic& d) {
  v("element", d.element);
  v("pad", d.pad);
  v("message", d.message);
  v("isError", d.is_error);
  v("between", d.between);
  v("beforeCaps", d.before_caps);
}
template <class V, class Pads>
void Fields(V& v, Report& r, Pads& pads) {
  v("status", r.status);
  v("message", r.message);
  v("errorElement", r.error_element);
  v("ms", r.ms);
  v("pads", pads);
  v("missing", r.missing);
  v("refused", r.refused);
  Absent(v, r.absent);
  v("diagnostics", r.diagnostics);
  v("part", r.part);
  v("complete", r.complete);
}
template <class V>
void Fields(V& v, Report& r) {
  Fields(v, r, r.pads);
}

template <class V>
void Fields(V& v, model::FactoryEntry& e) {
  v("factory", e.factory);
  v("klass", e.klass);
  v("longName", e.long_name);
  v("rank", e.rank);
  v("plugin", e.plugin);
  v("isSource", e.is_source);
  v("isSink", e.is_sink);
  v("hasAlwaysSrc", e.has_always_src);
  v("hasAlwaysSink", e.has_always_sink);
  v("hasSometimesSrc", e.has_sometimes_src);
  v("hasSometimesSink", e.has_sometimes_sink);
  v("hasRequestSrc", e.has_request_src);
  v("hasRequestSink", e.has_request_sink);
  v("nvidia", e.nvidia);
}
template <class V>
void Fields(V& v, FactoryList& l) {
  v("elements", l.elements);
}
template <class V>
void Fields(V& v, EverydayList::Element& e) {
  Fields(v, e.entry);  // flat, as in a list
  v("group", e.group);
  v("words", e.words);
}
template <class V>
void Fields(V& v, EverydayList& l) {
  v("elements", l.elements);
}
template <class V>
void Fields(V& v, model::EnumValue& e) {
  v("nick", e.nick);
  v("name", e.name);
  v("value", e.value);
}
template <class V>
void Fields(V& v, model::PropertyInfo& p) {
  v("name", p.name);
  v("nick", p.nick);
  v("blurb", p.blurb);
  v("kind", p.kind);
  v("typeName", p.type_name);
  v("default", p.default_value);
  v("min", p.min);
  v("max", p.max);
  v("enumValues", p.enum_values);
  v("readable", p.readable);
  v("writable", p.writable);
  v("construct", p.construct);
  v("constructOnly", p.construct_only);
  v("deprecated", p.deprecated);
  v("mutableReady", p.mutable_ready);
  v("mutablePaused", p.mutable_paused);
  v("mutablePlaying", p.mutable_playing);
}
template <class V>
void Fields(V& v, model::PadTemplateInfo& t) {
  v("name", t.name);
  v.Flag("direction", t.is_src, "src", "sink");
  v("presence", t.presence);
  v("caps", t.caps);
  v("structures", t.structures);
  v("padProperties", t.pad_properties);
}
template <class V>
void Fields(V& v, model::FactoryInfo& i) {
  Fields(v, i.entry);  // the factory's row, flat in the same object
  v("description", i.description);
  v("author", i.author);
  v("padTemplates", i.pad_templates);
  v("properties", i.properties);
}
template <class V>
void Fields(V& v, CompatibleFactories& c) {
  v("factories", c.factories);
}
template <class V>
void Fields(V& v, model::VersionInfo::Gst& g) {
  v("version", g.version);
  v("major", g.major);
  v("minor", g.minor);
  v("micro", g.micro);
}
template <class V>
void Fields(V& v, model::VersionInfo::Nvidia& n) {
  v("present", n.present);
  v("elements", n.elements);
}
template <class V>
void Fields(V& v, model::VersionInfo::Plugins& p) {
  v("count", p.count);
  v("elements", p.elements);
}
template <class V>
void Fields(V& v, model::VersionInfo& i) {
  v("gstreamer", i.gstreamer);
  v("nvidia", i.nvidia);
  v("plugins", i.plugins);
}

template <class V>
void Fields(V& v, model::Plan::Element& e) {
  v("name", e.name);
  v("factory", e.factory);
  v("props", e.props);
  v("requestSrc", e.request_src);
}
template <class V>
void Fields(V& v, model::Plan::Link& l) {
  v("src", l.src);
  v("sink", l.sink);
  v("caps", l.caps);
  v("sinkPadProps", l.sink_pad_props);
}
template <class V>
void Fields(V& v, model::Plan::Param& p) {
  v("name", p.name);
  v("element", p.element);
  v("property", p.property);
}
template <class V>
void Fields(V& v, model::Plan& p) {
  v("elements", p.elements);
  v("links", p.links);
  v("params", p.params);
}
template <class V>
void Fields(V& v, model::Imported& i) {
  v("nativeName", i.native_name);
  v("plan", i.plan);
  v("requestSink", i.request_sink);
  v("next", i.next);
  v("warnings", i.warnings);
  v("asWritten", i.as_written);
  v("notInstalled", i.not_installed);
}
template <class V>
void Fields(V& v, ImportReply& r) {
  v("status", r.status);
  v("message", r.message);
  v("nativeName", r.native_name);
  v("elements", r.elements);
  v("links", r.links);
  v("warnings", r.warnings);
  v("reader", r.reader);
  Absent(v, r.absent);
}
template <class V>
void Fields(V& v, BuildDiagnostic& d) {
  v("file", d.file);
  v("line", d.line);
  v("column", d.column);
  v("severity", d.severity);
  v("message", d.message);
}
template <class V>
void Fields(V& v, ElementDiagnostic& d) {
  v("file", d.file);
  v("line", d.line);
  v("column", d.column);
  v("severity", d.severity);
  v("message", d.message);
  v("part", d.part);
  v("scriptLine", d.script_line);
}
template <class V>
void Fields(V& v, ElementReply& r) {
  v("status", r.status);
  v("message", r.message);
  v("id", r.id);
  v("folder", r.folder);
  v("source", r.source);
  v("module", r.module);
  v("factories", r.factories);
  v("diagnostics", r.diagnostics);
}
template <class V>
void Fields(V& v, ScriptProblem& p) {
  v("line", p.line);
  v("column", p.column);
  v("severity", p.severity);
  v("message", p.message);
  v("fix", p.fix);
}
template <class V>
void Fields(V& v, ElementBlocks& r) {
  v("status", r.status);
  v("message", r.message);
  v("id", r.id);
  v("hole", r.hole);
  v("language", r.language);
  v("blocks", r.blocks);
  v("palette", r.palette);
  v("problems", r.problems);
}
template <class V>
void Fields(V& v, ElementWay::Step& s) {
  v("title", s.title);
  v("about", s.about);
  v("line", s.line);
  v("depth", s.depth);
}
template <class V>
void Fields(V& v, ElementWay& w) {
  v("status", w.status);
  v("message", w.message);
  v("id", w.id);
  v("steps", w.steps);
}
template <class V>
void Fields(V& v, ElementTrial& t) {
  v("status", t.status);
  v("message", t.message);
  v("id", t.id);
  v("summary", t.summary);
  v("framesIn", t.frames_in);
  v("framesOut", t.frames_out);
  v("changedPercent", t.changed_percent);
  v("meanBefore", t.mean_before);
  v("meanAfter", t.mean_after);
  v("files", t.files);
}
template <class V>
void Fields(V& v, ElementScript& s) {
  v("status", s.status);
  v("message", s.message);
  v("id", s.id);
  v("hole", s.hole);
  v("language", s.language);
  v("script", s.script);
  v("problems", s.problems);
}
template <class V>
void Fields(V& v, ElementParts::Part& p) {
  v("name", p.name);
  v("kind", p.kind);
  v("what", p.what);
  v("firstLine", p.first_line);
  v("text", p.text);
}
template <class V>
void Fields(V& v, ElementParts& p) {
  v("status", p.status);
  v("message", p.message);
  v("id", p.id);
  v("kind", p.kind);
  v("parts", p.parts);
  v("changed", p.changed);
  v("problems", p.problems);
}
template <class V>
void Fields(V& v, ElementList::Row& r) {
  v("id", r.id);
  v("longName", r.long_name);
  v("state", r.state);
  v("installed", r.installed);
  v("binaryOnly", r.binary_only);
  v("folder", r.folder);
  v("source", r.source);
  v("error", r.error);
}
template <class V>
void Fields(V& v, ElementList& l) {
  v("plugins", l.plugins);
}
template <class V>
void Fields(V& v, ShipReply::Param& p) {
  v("name", p.name);
  v("element", p.element);
  v("property", p.property);
  v("type", p.type);
  v("default", p.default_value);
}
template <class V>
void Fields(V& v, ShipReply::Port& p) {
  v("name", p.name);
  v.Flag("direction", p.is_src, "src", "sink");
  v("element", p.element);
  v("pad", p.pad);
  v("caps", p.caps);
}
template <class V>
void Fields(V& v, ShipReply& r) {
  v("status", r.status);
  v("message", r.message);
  v("name", r.name);
  v("library", r.library);
  v("guide", r.guide);
  v("example", r.example);
  v("params", r.params);
  v("ports", r.ports);
  v("diagnostics", r.diagnostics);
  v("readable", r.readable);
}

// A document's link names its ends apart: what a person gives to change it.
template <class V>
void Fields(V& v, model::Graph::Element& e) {
  v("name", e.name);
  v("factory", e.factory);
  v("group", e.group);
  v("props", e.props);
  v("requestSrc", e.request_src);
}
template <class V>
void Fields(V& v, model::Graph::Link& l) {
  v("srcElement", l.src.element);
  v("srcPad", model::PadText(l.src));
  v("sinkElement", l.sink.element);
  v("sinkPad", l.sink.name);
  v("caps", l.caps);
  v("sinkPadProps", l.sink_pad_props);
}
template <class V>
void Fields(V& v, model::Graph::Expose& x) {
  v("name", x.name);
  v("element", x.element);
  v("property", x.property);
}
template <class V>
void Fields(V& v, model::Graph::Template& t) {
  const std::string* name = t.Get("template");
  std::map<std::string, std::string> parameters;
  for (const auto& [key, value] : t.keys) {
    if (key.rfind("prop.", 0) == 0) parameters[key.substr(5)] = value;
  }
  v("id", t.id);
  v("template", name ? *name : std::string());
  v("parameters", parameters);
}
template <class V>
void Fields(V& v, model::Graph& g) {
  v("name", g.header().name);
  v("elements", g.elements());
  v("links", g.links());
  v("exposed", g.exposed());
  v("templates", g.templates());
}
template <class V>
void Fields(V& v, FoundElements& f) {
  v("elements", f.elements);
  v("total", f.total);
  if (!f.message.empty()) v.Constant("message", f.message);
}
constexpr size_t kBrief = 600;
std::string Brief(const std::string& text) {
  if (text.size() <= kBrief) return text;
  size_t end = kBrief;
  while ((text[end] & 0xC0) == 0x80) --end;  // not inside a character
  return text.substr(0, end) + "…";
}
// Caps without the fields nobody reads: a codec's own bytes, fine points of
// colour.
std::string Telling(const std::string& caps) {
  constexpr std::array<std::string_view, 9> kUntold = {
      "codec_data",      "streamheader",
      "colorimetry",     "chroma-site",
      "multiview-mode",  "multiview-flags",
      "bit-depth-luma",  "coded-picture-structure",
      "bit-depth-chroma"};
  std::string out;
  int depth = 0;
  bool quoted = false;
  std::size_t from = 0;
  for (std::size_t i = 0; i <= caps.size(); ++i) {
    const char c = i < caps.size() ? caps[i] : ',';
    if (quoted) {
      if (c == '\\') {
        ++i;
      } else if (c == '"') {
        quoted = false;
      }
      if (i < caps.size()) continue;
    } else if (c == '"') {
      quoted = true;
    } else if (c == '(' || c == '{' || c == '[') {
      ++depth;
    } else if (c == ')' || c == '}' || c == ']') {
      --depth;
    }
    if (i < caps.size() && (c != ',' || depth > 0 || quoted)) continue;
    const std::string field = caps.substr(from, i - from);
    from = i + 1;
    const std::size_t name = field.find_first_not_of(' ');
    const bool untold =
        name != std::string::npos &&
        std::ranges::any_of(kUntold, [&](std::string_view word) {
          return field.compare(name, word.size(), word) == 0 &&
                 field[name + word.size()] == '=';
        });
    if (untold) continue;
    if (!out.empty()) out += ',';
    out += field;
  }
  return out;
}
bool Works(const engine::PadReport& p) {
  return p.linked && !p.temporary_end && !p.unknown_data && !p.caps.empty();
}
struct BriefPad {
  engine::PadReport pad;
};
template <class V>
void Fields(V& v, BriefPad& b) {
  const engine::PadReport& p = b.pad;
  v("element", p.element);
  v("pad", p.pad);
  if (!Works(p)) {
    v("identity", p.identity);
    v("isSrc", p.is_src);
    v("linked", p.linked);
    v("temporaryEnd", p.temporary_end);
    v("unknownData", p.unknown_data);
    v("spare", p.spare);
    v("allowed", Brief(p.allowed));
  }
  v("caps", Brief(Works(p) ? Telling(p.caps) : p.caps));
}
template <class V>
void Fields(V& v, Validation& a) {
  std::vector<BriefPad> pads;
  for (const engine::PadReport& p : a.report.pads) {
    if (p.is_src || !Works(p)) {
      pads.push_back(
          {p});  // the sink pad of a link that works has the src pad's caps
    }
  }
  Fields(v, a.report, pads);
  v("mend", RawJson{a.mend});
  v("left", a.left);
}
template <class V>
void Fields(V& v, Media::Stream& s) {
  v("caps", Brief(s.caps));
  v("buffers", s.buffers);
}
template <class V>
void Fields(V& v, Media& m) {
  v("path", m.path);
  v("bytes", m.bytes);
  Fields(v, m.result);
  v("streams", m.streams);
}
// The remedy as an operation of doc.editops; "": there is none.
std::string EditOf(const engine::Remedy& remedy) {
  json::Writer w;
  if (const auto* queue = std::get_if<engine::QueueAfter>(&remedy)) {
    w.BeginObject().Key("op").String("add_after");
    w.Key("factory").String("queue").Key("element").String(queue->pad.element);
    w.Key("srcPad").String(model::PadText(queue->pad)).End();
  } else if (const auto* set = std::get_if<engine::SetProperty>(&remedy)) {
    w.BeginObject().Key("op").String("set_property");
    w.Key("element").String(set->element).Key("property").String(set->property);
    w.Key("value").String(set->value).End();
  }
  return w.str();
}
template <class V>
void Fields(V& v, engine::Explanation& e) {
  v("kind", e.kind);
  v("element", e.element);
  v("what", e.what);
  v("help", e.help);
  v("edit", RawJson{EditOf(e.remedy)});
}
template <class V>
void Fields(V& v, RunSummary& s) {
  Fields(v, s.result);
  v("explanation", s.explanation);
}
template <class V>
void Fields(V& v, Probe& p) {
  Fields(v, p.result);
  v("elements", p.elements);
  v("explanation", p.explanation);
}

template <class V>
void Fields(V& v, Request& r) {
  v("op", r.op);
  v("text", r.text);
  v("plan", r.plan);
  v("timeoutMs", r.timeout_ms);
  v("values", r.values);
  v("measure", r.measure);
}

// Pad keys travel as their display text, "dm.src_%u#0" and "mix.sink_%u"; a
// refusal as "src -> sink: reason".
std::string RefusalText(const engine::LinkRefusal& f) {
  return model::DisplayName(f.src) + " -> " + model::DisplayName(f.sink) +
         ": " + f.reason;
}

// ---- writing

class Writer {
 public:
  json::Writer w;

  template <class T>
  void operator()(const char* key, const T& member) {
    w.Key(key);
    value(member);
  }
  void Flag(const char* key, bool member, const char* yes, const char* no) {
    w.Key(key).String(member ? yes : no);
  }
  template <class T>
  void Optional(const char* key, const T& member) {
    w.Key(key);
    if (member < 0) {
      w.Null();
    } else {
      value(member);
    }
  }
  template <class T>
  void Unless(bool left_out, const char* key, const T& member) {
    if (!left_out) (*this)(key, member);
  }
  void Constant(const char* key, const std::string& text) {
    w.Key(key).String(text);
  }

  void value(const std::string& s) { w.String(s); }
  void value(bool b) { w.Boolean(b); }
  void value(int i) { w.Integer(i); }
  void value(std::int64_t i) { w.Integer(i); }
  void value(std::uint64_t i) { w.Integer(static_cast<std::int64_t>(i)); }
  void value(double d) { w.Number(d); }
  template <class T>
  void value(const std::optional<T>& maybe) {
    if (maybe) {
      value(*maybe);
    } else {
      w.Null();
    }
  }
  void value(const model::SrcPadKey& k) { w.String(model::DisplayName(k)); }
  void value(const model::SinkPadKey& k) { w.String(model::DisplayName(k)); }
  void value(const engine::LinkRefusal& f) { w.String(RefusalText(f)); }
  void value(const RawJson& r) {
    if (r.json.empty()) {
      w.Null();
    } else {
      w.Raw(r.json);
    }
  }
  template <class E, std::enable_if_t<std::is_enum_v<E>, int> = 0>
  void value(E e) {
    for (const auto& [known, name] : Names(e)) {
      if (known == e) w.String(name);
    }
  }
  template <class T>
  void value(const std::vector<T>& all) {
    w.BeginArray();
    for (const T& item : all) value(item);
    w.End();
  }
  template <class T>
  void value(const std::map<std::string, T>& all) {
    w.BeginObject();
    for (const auto& [key, item] : all) (*this)(key.c_str(), item);
    w.End();
  }
  template <class T, std::enable_if_t<std::is_class_v<T>, int> = 0>
  void value(const T& object) {
    w.BeginObject();
    Fields(*this, const_cast<T&>(object));  // the Writer only reads
    w.End();
  }
};

template <class T>
std::string Written(const T& value) {
  Writer writer;
  writer.value(value);
  return writer.w.str();
}

// ---- reading: a missing or mistyped member keeps its default

std::optional<std::pair<std::string, std::string>> SplitKey(
    const std::string& text) {
  const size_t dot = text.find('.');
  if (dot == std::string::npos) return std::nullopt;
  return std::make_pair(text.substr(0, dot), text.substr(dot + 1));
}

class Reader {
 public:
  explicit Reader(const json::Value& object) : object_(object) {}

  template <class T>
  void operator()(const char* key, T& member) {
    if (const json::Value* v = object_.Find(key)) Get(*v, member);
  }
  void Flag(const char* key, bool& member, const char* yes, const char*) {
    if (const json::Value* v = object_.Find(key)) member = v->text == yes;
  }
  template <class T>
  void Optional(const char* key, T& member) {
    (*this)(key, member);
  }  // null is no number: the default stays
  template <class T>
  void Unless(bool, const char* key, T& member) {
    (*this)(key, member);  // not there: the default stays
  }
  void Constant(const char*, const std::string&) {}

  static void Get(const json::Value& v, std::string& s) {
    if (v.type == json::Value::Type::kString) s = v.text;
  }
  static void Get(const json::Value& v, bool& b) {
    if (v.type == json::Value::Type::kBool) b = v.boolean;
  }
  static void Get(const json::Value& v, int& i) {
    if (v.type == json::Value::Type::kNumber) i = static_cast<int>(v.number);
  }
  static void Get(const json::Value& v, std::int64_t& i) {
    if (v.type == json::Value::Type::kNumber) {
      i = static_cast<std::int64_t>(v.number);
    }
  }
  static void Get(const json::Value& v, std::uint64_t& i) {
    if (v.type == json::Value::Type::kNumber && v.number >= 0) {
      i = static_cast<std::uint64_t>(v.number);
    }
  }
  static void Get(const json::Value& v, double& d) {
    if (v.type == json::Value::Type::kNumber) d = v.number;
  }
  static void Get(const json::Value& v, model::SrcPadKey& k) {
    if (auto split = SplitKey(v.text)) {
      if (auto key = model::SrcFromText(split->first, split->second)) k = *key;
    }
  }
  static void Get(const json::Value& v, model::SinkPadKey& k) {
    if (auto split = SplitKey(v.text)) k = {split->first, split->second};
  }
  static void Get(const json::Value& v, engine::LinkRefusal& f) {
    const size_t arrow = v.text.find(" -> ");
    const size_t colon =
        arrow == std::string::npos ? arrow : v.text.find(": ", arrow);
    if (colon == std::string::npos) return;
    Get(json::Value{json::Value::Type::kString,
                    false,
                    0,
                    v.text.substr(0, arrow),
                    {},
                    {}},
        f.src);
    Get(json::Value{json::Value::Type::kString,
                    false,
                    0,
                    v.text.substr(arrow + 4, colon - arrow - 4),
                    {},
                    {}},
        f.sink);
    f.reason = v.text.substr(colon + 2);
  }
  template <class E, std::enable_if_t<std::is_enum_v<E>, int> = 0>
  static void Get(const json::Value& v, E& e) {
    for (const auto& [known, name] : Names(e)) {
      if (v.text == name) e = known;
    }
  }
  template <class T>
  static void Get(const json::Value& v, std::vector<T>& all) {
    all.clear();
    for (const json::Value& item : v.items) {
      all.emplace_back();
      Get(item, all.back());
    }
  }
  template <class T>
  static void Get(const json::Value& v, std::map<std::string, T>& all) {
    all.clear();
    for (const auto& [key, item] : v.members) Get(item, all[key]);
  }
  template <class T, std::enable_if_t<std::is_class_v<T>, int> = 0>
  static void Get(const json::Value& v, T& object) {
    if (v.type != json::Value::Type::kObject) return;
    Reader reader(v);
    Fields(reader, object);
  }

 private:
  const json::Value& object_;
};

}  // namespace

// ---- the programs' answers

std::string ToJson(const engine::RunResult& result) { return Written(result); }
std::string ToJson(const ErrorReply& reply) { return Written(reply); }
std::string ToJson(const engine::MetricsSample& sample) {
  return Written(sample);
}
std::string ToJson(const engine::Report& report) { return Written(report); }
std::string ToJson(const model::VersionInfo& v) { return Written(v); }
std::string ToJson(const FactoryList& list) { return Written(list); }
std::string ToJson(const EverydayList& list) { return Written(list); }
std::string ToJson(const model::FactoryInfo& info) { return Written(info); }
std::string ToJson(const CompatibleFactories& c) { return Written(c); }
std::string ToJson(const model::PadTemplateInfo& pad) { return Written(pad); }
std::string ToJson(const model::PropertyInfo& property) {
  return Written(property);
}
std::string ToJson(const ImportReply& reply) { return Written(reply); }
std::string ToJson(const ElementReply& reply) { return Written(reply); }
std::string ToJson(const ElementList& list) { return Written(list); }
std::string ToJson(const ElementParts& parts) { return Written(parts); }
std::string ToJson(const ElementScript& script) { return Written(script); }
std::string ToJson(const ElementBlocks& blocks) { return Written(blocks); }
std::string ToJson(const ElementWay& way) { return Written(way); }
std::string ToJson(const ElementTrial& trial) { return Written(trial); }
std::string ToJson(const ShipReply& reply) { return Written(reply); }
std::string ToJson(const model::Graph& graph) { return Written(graph); }
std::string ToJson(const FoundElements& found) { return Written(found); }
std::string ToJson(const Validation& validation) { return Written(validation); }
std::string ToJson(const Probe& probe) { return Written(probe); }
std::string ToJson(const RunSummary& summary) { return Written(summary); }
std::string ToJson(const Media& media) { return Written(media); }
std::string ToJson(const std::variant<model::ParsedCaps, std::string>& caps) {
  CapsAnswer a;
  if (const auto* ok = std::get_if<model::ParsedCaps>(&caps)) {
    a.ok = true;
    a.parsed = *ok;
  } else {
    a.error = std::get<std::string>(caps);
  }
  return Written(a);
}

// ---- the engine worker's protocol

std::string ToJson(const Request& request) { return Written(request); }

std::optional<Request> RequestOf(const std::string& line) {
  auto v = json::Parse(line);
  if (!v || v->type != json::Value::Type::kObject) return std::nullopt;
  const json::Value* op = v->Find("op");
  Request r;
  r.op = static_cast<Request::Op>(-1);
  Reader::Get(*v, r);
  if (!op || r.op == static_cast<Request::Op>(-1)) return std::nullopt;
  return r;
}

std::string ToJson(const model::Plan& plan) { return Written(plan); }

std::optional<model::Plan> PlanOf(const std::string& json) {
  const auto v = json::Parse(json);
  if (!v || v->type != json::Value::Type::kObject) return std::nullopt;
  model::Plan plan;
  Reader::Get(*v, plan);
  return plan;
}

std::string LogLine(const std::string& text) {
  json::Writer w;
  return w.BeginObject().Key("log").String(text).End().str();
}

std::string SampleLine(const engine::MetricsSample& sample) {
  Writer writer;
  writer.w.BeginObject();
  writer("sample", sample);
  writer.w.End();
  return writer.w.str();
}

std::string ErrorLine(const std::string& why) {
  json::Writer w;
  return w.BeginObject().Key("error").String(why).End().str();
}

template <class T>
std::string ResultLine(const T& result, bool last) {
  Writer writer;
  writer.w.BeginObject().Key("result");
  if constexpr (std::is_same_v<T, RunResult>) {
    writer.value(RunEnd{result});
  } else {
    writer.value(result);
  }
  if (last) writer.w.Key("last").Boolean(true);
  writer.w.End();
  return writer.w.str();
}

std::optional<Frame> Frame::Of(const std::string& line) {
  auto v = json::Parse(line);
  if (!v || v->type != json::Value::Type::kObject) return std::nullopt;
  Frame f;
  if (const json::Value* log = v->Find("log");
      log && log->type == json::Value::Type::kString) {
    f.kind_ = Kind::kLog;
    f.text_ = log->text;
  } else if (const json::Value* error = v->Find("error");
             error && error->type == json::Value::Type::kString) {
    f.kind_ = Kind::kError;
    f.text_ = error->text;
  } else if (const json::Value* result = v->Find("result");
             result && result->type == json::Value::Type::kObject) {
    f.kind_ = Kind::kResult;
    f.last_ = v->Find("last") != nullptr;
    f.value_ = std::make_shared<const json::Value>(*result);
  } else if (const json::Value* sample = v->Find("sample");
             sample && sample->type == json::Value::Type::kObject) {
    f.kind_ = Kind::kSample;
    f.value_ = std::make_shared<const json::Value>(*sample);
  } else {
    return std::nullopt;
  }
  return f;
}

template <class T>
bool Frame::Read(T& out) const {
  if (!value_) return false;
  if constexpr (std::is_same_v<T, RunResult>) {
    RunEnd e;
    Reader::Get(*value_, e);
    out = e.result;
  } else {
    Reader::Get(*value_, out);
  }
  return true;
}

#define GPS_RESULT(T)                                 \
  template std::string ResultLine<T>(const T&, bool); \
  template bool Frame::Read<T>(T&) const;
GPS_RESULT(engine::Report)
GPS_RESULT(engine::RunResult)
GPS_RESULT(model::VersionInfo)
GPS_RESULT(FactoryList)
GPS_RESULT(model::FactoryInfo)
GPS_RESULT(CompatibleFactories)
GPS_RESULT(model::ParsedCaps)
GPS_RESULT(model::Imported)
#undef GPS_RESULT
template bool Frame::Read<engine::MetricsSample>(engine::MetricsSample&) const;

}  // namespace gps::wire
