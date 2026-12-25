// main.cc – gps-engine-worker: the engine in a child process of
// engine.supervisor. One request per line on stdin; for each, log and sample
// lines and then one result or error line on stdout (wire). What a plugin
// prints goes to stderr. SIGTERM cancels a validation or stops a run, and the
// worker ends (os.cli); the end of stdin (the supervisor went away) does the
// same. It reads requests, asks the engine and writes its answers; it holds no
// rule.
// SPDX-License-Identifier: MIT
#include <iostream>
#include <memory>
#include <mutex>
#include <string>
#include <variant>

#include "engine/api/api.h"
#include "engine/local/local.h"
#include "engine/policy/policy.h"
#include "gst/base/init.h"
#include "os/cli/cli.h"
#include "wire/wire.h"

namespace {

namespace engine = gps::engine;
namespace gst = gps::gst;
namespace os = gps::os;
namespace wire = gps::wire;

bool Ended() { return os::StopRequested() || os::InputEnded(); }

class Out {
 public:
  void Line(const std::string& text) {
    std::lock_guard<std::mutex> lock(mutex_);
    out_.Line(text);
  }
  // The result is known; an element that hangs must not keep it here.
  template <class T>
  void Found(const T& result) {
    os::AnswerFound(out_, wire::ResultLine(result, /*last=*/true), 1,
                    engine::policy::kStopForceKillMs);
  }
  // The answer to a request. From here on a forced end tells nothing: what was
  // found is no answer to the next one.
  void Answer(const std::string& line) {
    std::lock_guard<std::mutex> lock(mutex_);
    os::ForceEndIn(0);  // nothing hung, and a long answer may be read slowly
    os::ForceEndSays(out_, "");
    out_.Line(line);
    if (Ended()) os::ForceEndIn(engine::policy::kStopForceKillMs);
  }
  // Nobody asks any more. What is being written is written to its end.
  void NobodyAsks() {
    std::lock_guard<std::mutex> lock(mutex_);
    os::ForceEndIn(engine::policy::kStopForceKillMs);
  }

 private:
  os::JsonOut out_;
  std::mutex mutex_;
};

template <class T, class Wrap>
std::string answer(const std::variant<T, std::string>& r, Wrap wrap) {
  if (auto* why = std::get_if<std::string>(&r)) return wire::ErrorLine(*why);
  return wire::ResultLine(wrap(std::get<T>(r)));
}
auto same = [](const auto& v) { return v; };

struct Forward : engine::RunObserver {
  explicit Forward(Out& out) : out(out) {}
  Out& out;
  void Log(const std::string& line) override {
    os::StillEnding();
    out.Line(wire::LogLine(line));
  }
  void Sample(const engine::MetricsSample& s) override {
    os::StillEnding();
    out.Line(wire::SampleLine(s));
  }
  void Ending(const engine::RunResult& result) override { out.Found(result); }
  void Finished(const engine::RunResult&) override {}
};

std::string Run(engine::Engine& engine, const wire::Request& q, Out& out) {
  engine::RunHandle handle =
      engine.Run(q.plan, q.values, {q.timeout_ms, q.measure},
                 std::make_shared<Forward>(out));
  return wire::ResultLine(handle.WaitUntil(Ended, engine::policy::kStopPollMs));
}

std::string Reply(engine::Engine& engine, const wire::Request& q, Out& out) {
  using Op = wire::Request::Op;
  switch (q.op) {
    case Op::kVersion:
      return wire::ResultLine(engine.Version());
    case Op::kFactories:
      return wire::ResultLine(wire::FactoryList{engine.Factories()});
    case Op::kFactory:
      return answer(engine.Factory(q.text), same);
    case Op::kCompatible:
      return answer(engine.Compatible(q.text),
                    [](const auto& v) { return wire::CompatibleFactories{v}; });
    case Op::kCaps:
      return answer(engine.Caps(q.text), same);
    case Op::kPluginFile:
      return answer(engine.PluginFile(q.text),
                    [](const auto& v) { return wire::FactoryList{v}; });
    case Op::kValidate: {
      engine::CancelToken cancel(Ended);
      engine::ValidateOptions options{q.timeout_ms, [&](const std::string& l) {
                                        out.Line(wire::LogLine(l));
                                      }};
      options.found = [&](const engine::Report& r) { out.Found(r); };
      return wire::ResultLine(engine.Validate(q.plan, options, cancel));
    }
    case Op::kRun:
      return Run(engine, q, out);
    case Op::kImport:
      return answer(
          engine.Import(q.text, q.timeout_ms, engine::CancelToken(Ended)),
          same);
  }
  return wire::ErrorLine("unknown request");
}

const char* const kHelp =
    "Usage: gps-engine-worker\n\n"
    "Runs GStreamer for the other programs, which start it themselves.\n";

}  // namespace

int main(int argc, char** argv) {
  if (os::Answered(argc, argv, kHelp, gst::LibraryVersion())) return 0;
  static auto& out = *new Out;  // who waits for the end of the input keeps it
  os::CatchStopSignals(engine::policy::kStopForceKillMs);
  os::WhenInputEnds([] { out.NobodyAsks(); });  // first: the next may hang
  std::string why;
  if (!gst::Init(&argc, &argv, &why)) {
    out.Line(wire::ErrorLine(why));
    return 2;
  }
  gst::NameWindows("GstPipeStudio");
  engine::LocalEngine engine;
  for (std::string line;
       !os::StopRequested() && std::getline(std::cin, line);) {
    const auto request = wire::RequestOf(line);
    const std::string reply =
        request ? Reply(engine, *request, out)
                : wire::ErrorLine("not a request: " + line.substr(0, 80));
    out.Answer(reply);
  }
  return 0;
}
