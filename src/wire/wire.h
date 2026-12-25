// wire.h – the engine's answers as JSON lines, the form other programs read,
// and the engine worker's protocol.
// Secret: which keys and values a message has. The programs' answers, and the
// requests and replies between engine.supervisor and gps-engine-worker (one
// JSON object per line).
// SPDX-License-Identifier: MIT
#ifndef GPS_WIRE_WIRE_H_
#define GPS_WIRE_WIRE_H_

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "engine/explain/explain.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/plan/plan.h"
#include "os/packages/packages.h"

namespace gps::json {
struct Value;
}

namespace gps::wire {

// What is not installed comes in every answer that can meet it, and only then,
// as "notInstalled":[{"element","package","similar","text","command"}] and
// "install", one command for all of them.

struct ErrorReply {
  std::string error;  // a usage problem: the program did not run anything
  std::vector<os::Absent> absent{};
};

// {"status":"eos|error|timeout|interrupted|refused","message","ms",
//  "notInstalled","install"}
std::string ToJson(const engine::RunResult& result);
// {"error"}, with "notInstalled" and "install" when that is why
std::string ToJson(const ErrorReply& reply);
// gps-monitor's line:
// {"type":"sample","elapsedMs","elements":[{"element","ageMs",..}]}; an unknown
// number is null. "silence":{"element","message"} comes with it while something
// has given nothing since the run began.
std::string ToJson(const engine::MetricsSample& sample);
// {"status":"ok|error|timeout|pad-missing","message","errorElement","ms","pads":[..],"missing":["e.pad"],
//  "refused":["src -> sink:
//  reason"],"notInstalled","install","diagnostics":[..],"complete"}
std::string ToJson(const engine::Report& report);

// ---- gps-inspect
struct FactoryList {
  std::vector<model::FactoryEntry> elements;
};
struct EverydayList {  // of model.everyday, in its order
  struct Element {
    model::FactoryEntry entry;
    std::string group;  // "Where it begins"
    std::string words;  // "A camera on this computer"
  };
  std::vector<Element> elements;
};
struct CompatibleFactories {
  std::vector<std::string> factories;
};
std::string ToJson(const model::VersionInfo&
                       v);  // {"gstreamer":{..},"nvidia":{..},"plugins":{..}}
std::string ToJson(
    const FactoryList& list);  // {"elements":[{"factory",..,"nvidia"}]}
// The same rows, each with "group" and "words".
std::string ToJson(const EverydayList& list);
std::string ToJson(const model::FactoryInfo&
                       info);  // the entry's keys flat, then description,
                               // author, padTemplates, properties
std::string ToJson(const CompatibleFactories& c);         // {"factories":[..]}
std::string ToJson(const model::PadTemplateInfo& pad);    // as in padTemplates
std::string ToJson(const model::PropertyInfo& property);  // as in properties
// {"ok","error","text","structures"}: error "" when ok; text and structures
// empty when not.
std::string ToJson(const std::variant<model::ParsedCaps, std::string>& caps);

// ---- gps-import
struct ImportReply {
  std::string status,
      message;  // "ok" and "", or "error" and why; the rest is then empty
  std::string native_name;
  int elements = 0, links = 0;  // of the document that was written
  std::vector<std::string> warnings;
  // "gstreamer", or "text" when not all of it is installed: the pipeline is
  // then what the description says, and nothing of it has been tried. "link":
  // what a link held.
  std::string reader;
  std::vector<os::Absent> absent{};
};
// {"status","message","nativeName","elements","links","warnings","reader"},
// and "notInstalled","install" when something is not.
std::string ToJson(const ImportReply& reply);

// ---- gps-element, gps-ship
struct BuildDiagnostic {  // what the compiler said about a place in a file
  std::string file;
  int line = 0, column = 0;
  std::string severity, message;
};
// What the compiler said about a place in an element's C++ file, and where
// that is in the element: the part (forge.parts) and, in a hole written in the
// element language, the script's line.
struct ElementDiagnostic {
  std::string file;
  int line = 0, column = 0;
  std::string severity, message;
  std::string part;     // "" when not in a part
  int script_line = 0;  // 0 when not from a script
};
struct ElementReply {
  std::string status,
      message;  // "ok" and "", or "error" and why; the rest is then empty
  std::string id, folder, source;  // new, update, the import of a folder: the
                                   // element, its folder, the file to write in
  // build, install, the import of a module: the module's file
  std::string module;
  std::vector<std::string>
      factories;  // install, the import of a module: what can be used now
  std::vector<ElementDiagnostic> diagnostics;  // build, analyze; also when it
                                               // went well
};
// A problem the element language found: where, how bad, and what to do.
struct ScriptProblem {
  int line = 0, column = 0;
  std::string severity, message, fix;  // severity: error|warning
};
// The script of an element's work hole (gps-element script).
struct ElementScript {
  std::string status, message;  // "ok" and "", or "error" and why
  std::string id, hole;         // hole: "work"
  std::string language;         // script|cpp: how the hole is written now
  std::string script;           // "" when it is written in C++
  std::vector<ScriptProblem> problems;
};
// {"status","message","id","hole","language","script","problems":[{"line","column","severity","message","fix"}]}
std::string ToJson(const ElementScript& script);

// JSON written by another module, kept as it is; null when empty.
struct RawJson {
  std::string json;
};
// An element's work as blocks (gps-element blocks, set-blocks): the blocks are
// forge.blocks' JSON.
struct ElementBlocks {
  std::string status, message;  // "ok" and "", or "error" and why
  std::string id, hole;         // hole: "work"
  std::string language;         // script|cpp: how the hole is written now
  RawJson blocks;   // null when the work is C++ or its script cannot be read
  RawJson palette;  // the blocks this kind's hook can be written with
  std::vector<ScriptProblem> problems;
};
// {"status","message","id","hole","language","blocks":{"hooks":[…],"notes":[…]},"palette":[…],"problems":[…]}
std::string ToJson(const ElementBlocks& blocks);

// A buffer's way through an element, step by step (gps-element way).
struct ElementWay {
  std::string status, message;  // "ok" and "", or "error" and why
  std::string id;
  struct Step {
    std::string title, about;
    int line = 0;   // the script's; 0 when a locked part, or C++, does it
    int depth = 0;  // how many loops and ifs it stands in
  };
  std::vector<Step> steps;
};
// {"status","message","id","steps":[{"title","about","line","depth"}]}
std::string ToJson(const ElementWay& way);

// An element tried on a moving test picture (gps-element try).
struct ElementTrial {
  std::string status, message;  // "ok" and "", or "error" and why
  std::string id;
  std::string summary;  // what happened to the picture, in words
  int frames_in = 0, frames_out = 0;
  double changed_percent = 0;                   // of the pixels
  std::vector<double> mean_before, mean_after;  // red, green, blue, 0-255
  std::vector<std::string> files;               // the pictures written
};
// {"status","message","id","summary","framesIn","framesOut","changedPercent",
// "meanBefore":[r,g,b],"meanAfter":[r,g,b],"files":[…]}
std::string ToJson(const ElementTrial& trial);

// An element's C++ file as its parts (gps-element parts, check).
struct ElementParts {
  std::string status, message;  // "ok" and "", or "error" and why
  std::string id, kind;         // kind: its archetype, as plugin.json says it
  struct Part {
    std::string name, kind;  // kind: frozen|hole
    std::string what;        // what it does, for someone new
    int first_line = 0;
    std::string text;
  };
  std::vector<Part> parts;
  std::vector<std::string> changed;     // frozen parts not as the definition
                                        // says; a script's hole not as its
                                        // script makes it
  std::vector<ScriptProblem> problems;  // of the scripts in the holes
};
// {"status","message","id","kind","parts":[{"name","kind","what","firstLine","text"}],"changed":[..],"problems":[..]}
std::string ToJson(const ElementParts& parts);

struct ElementList {
  struct Row {
    std::string id, long_name;
    std::string state;      // needs-build|built|outdated|failed
    std::string installed;  // no|old|current
    bool binary_only = false;
    std::string folder, source, error;
  };
  std::vector<Row> plugins;
};
std::string ToJson(
    const ElementReply&
        reply);  // {"status","message","id","folder","source","module","factories","diagnostics":[{"file","line","column","severity","message","part","scriptLine"}]}
std::string ToJson(const ElementList& list);  // {"plugins":[{"id",..}]}

struct ShipReply {
  std::string status, message;  // "ok" and "", or "error" and why; the rest is
                                // then empty, but for diagnostics
  std::string name, library, guide, example;  // of the package: its files
  struct Param {
    std::string name, element, property, type, default_value;
  };  // type: string|bool|int64|double
  struct Port {
    std::string name, element, pad, caps;
    bool is_src = false;
  };
  std::vector<Param> params;
  std::vector<Port> ports;
  std::vector<BuildDiagnostic> diagnostics;
  std::vector<std::string> readable;  // what is private in the library
};
// {"status","message","name","library","guide","example","params":[{..,"default"}],"ports":[{"name","direction":"sink|src",..}],"diagnostics","readable"}
std::string ToJson(const ShipReply& reply);

// ---- gps-mcp
// {"name","elements":[{"name","factory","group","props","requestSrc"}],"links":[{"srcElement","srcPad","sinkElement",
//  "sinkPad","caps","sinkPadProps"}],"exposed":[{"name","element","property"}],"templates":[{"id","template","parameters"}]}
std::string ToJson(const model::Graph& graph);
struct FoundElements {
  std::vector<model::FactoryEntry> elements;
  int total = 0;             // how many there are; elements may hold fewer
  std::string message = {};  // told only when there is one
};
std::string ToJson(
    const FoundElements& found);  // {"elements":[..],"total"(,"message")}
struct Validation {
  engine::Report report;
  std::vector<std::string> left;  // what was not played
  std::string mend = {};  // JSON: the operations that should help; "": null
};
// The report's keys, then "mend" and "left"; made to be short: of a link that
// works only {"element","pad","caps"} of its src pad, and of the caps what
// tells of the picture or the sound; of any other pad no structures, and no
// text longer than a few lines.
std::string ToJson(const Validation& validation);
struct RunSummary {  // gps-monitor's last line: a RunResult's keys and one more
  engine::RunResult result;
  std::optional<engine::Explanation> explanation;
};
std::string ToJson(const RunSummary& summary);  // "explanation" as in a Probe
struct Probe {
  engine::RunResult result;
  std::vector<engine::ElementMetrics> elements;
  std::optional<engine::Explanation> explanation;
};
// {"status","message","ms","elements":[..],"explanation":null|{"kind":"fine|
// pace|trouble","element","what","help","edit":null|{"op",..}}}; the edit is
// one of doc.editops.
std::string ToJson(const Probe& probe);
struct Media {  // what is in a media file
  std::string path;
  std::uint64_t bytes = 0;
  engine::RunResult result;  // of reading it
  struct Stream {
    std::string caps;
    std::uint64_t buffers = 0;
  };
  std::vector<Stream> streams;
};
std::string ToJson(
    const Media&
        media);  // {"path","bytes","status","message","ms","streams":[{"caps","buffers"}]}

// ---- the engine worker's protocol. One request per line in; any number of log
// and sample lines, then one result or one error line out. A worker answers one
// request at a time; stopping and cancelling are SIGTERM (engine.supervisor).
struct Request {
  enum class Op {
    kVersion,
    kFactories,
    kFactory,
    kCompatible,
    kCaps,
    kPluginFile,
    kValidate,
    kRun,
    kImport
  };
  Op op = Op::kVersion;
  std::string text;  // factory: its name; compatible, caps: caps text;
                     // pluginFile: the file; import: the description
  model::Plan plan;  // validate, run
  std::int64_t timeout_ms = 0;  // validate, run; import: its probe
  model::ParamValues values;    // run
  bool measure = false;         // run: with sample lines
};
std::string ToJson(const Request& request);
std::optional<Request> RequestOf(
    const std::string& line);  // nullopt: not a request

// ---- a plan on its own, as the programs' own text (a packaged pipeline
// carries one)
std::string ToJson(const model::Plan& plan);
std::optional<model::Plan> PlanOf(
    const std::string& json);  // nullopt: not an object

std::string LogLine(const std::string& text);                 // {"log":..}
std::string SampleLine(const engine::MetricsSample& sample);  // {"sample":..}
std::string ErrorLine(
    const std::string& why);  // {"error":..}: the answer's "why not", or a
                              // request it cannot read
// {"result":..}: Report, RunResult (with its element), VersionInfo,
// FactoryList, FactoryInfo, CompatibleFactories, ParsedCaps, Imported
// last: whoever says it ends with it, and takes no further request.
template <class T>
std::string ResultLine(const T& result, bool last = false);

// One line from a worker.
class Frame {
 public:
  enum class Kind { kLog, kSample, kError, kResult };
  static std::optional<Frame> Of(
      const std::string& line);  // nullopt: not a frame
  Kind kind() const { return kind_; }
  bool IsLast() const { return last_; }  // see ResultLine
  const std::string& text() const {
    return text_;
  }  // the log line or the error
  template <class T>
  bool Read(T& out) const;  // a result line's value (the types ResultLine
                            // writes) or a sample's

 private:
  Kind kind_ = Kind::kError;
  bool last_ = false;
  std::string text_;
  std::shared_ptr<const json::Value> value_;
};

}  // namespace gps::wire

#endif  // GPS_WIRE_WIRE_H_
