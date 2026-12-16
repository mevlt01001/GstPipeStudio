// main.cc – gps-engine-worker: the engine in a child process of
// engine.supervisor. One request per line on stdin; for each, log and sample
// lines and then one result or error line on stdout (wire). What a plugin
// prints goes to stderr. SIGTERM cancels a validation or stops a run, and the
// worker ends (os.cli); the end of stdin (the supervisor went away) does the
// same. A gate: it reads requests, asks the engine and writes its answers; it
// holds no rule.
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

class Out {
 public:
  void line(const std::string& text) {
    std::lock_guard<std::mutex> lock(mutex_);
    out_.line(text);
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

bool ended() { return gps::os::StopRequested() || gps::os::InputEnded(); }

struct Forward : engine::RunObserver {
  explicit Forward(Out& out) : out(out) {}
  Out& out;
  void log(const std::string& line) override { out.line(wire::LogLine(line)); }
  void sample(const engine::MetricsSample& s) override {
    out.line(wire::SampleLine(s));
  }
  void finished(const engine::RunResult&) override {}
};

std::string run(engine::Engine& engine, const wire::Request& q, Out& out) {
  engine::RunHandle handle =
      engine.run(q.plan, q.values, {q.timeout_ms, q.measure},
                 std::make_shared<Forward>(out));
  return wire::ResultLine(handle.WaitUntil(ended, engine::policy::kStopPollMs));
}

std::string reply(engine::Engine& engine, const wire::Request& q, Out& out) {
  using Op = wire::Request::Op;
  switch (q.op) {
    case Op::kVersion:
      return wire::ResultLine(engine.version());
    case Op::kFactories:
      return wire::ResultLine(wire::FactoryList{engine.factories()});
    case Op::kFactory:
      return answer(engine.factory(q.text), same);
    case Op::kCompatible:
      return answer(engine.compatible(q.text),
                    [](const auto& v) { return wire::CompatibleFactories{v}; });
    case Op::kCaps:
      return answer(engine.caps(q.text), same);
    case Op::kPluginFile:
      return answer(engine.PluginFile(q.text),
                    [](const auto& v) { return wire::FactoryList{v}; });
    case Op::kValidate: {
      engine::CancelToken cancel(ended);
      engine::ValidateOptions options{q.timeout_ms, [&](const std::string& l) {
                                        out.line(wire::LogLine(l));
                                      }};
      return wire::ResultLine(engine.validate(q.plan, options, cancel));
    }
    case Op::kRun:
      return run(engine, q, out);
    case Op::kImport:
      return answer(engine.import(q.text, q.timeout_ms), same);
  }
  return wire::ErrorLine("unknown request");
}

}  // namespace

int main(int argc, char** argv) {
  Out out;
  os::CatchStopSignals(engine::policy::kStopForceKillMs);
  std::string why;
  if (!gst::init(&argc, &argv, &why)) {
    out.line(wire::ErrorLine(why));
    return 2;
  }
  engine::LocalEngine engine;
  for (std::string line;
       !os::StopRequested() && std::getline(std::cin, line);) {
    const auto request = wire::RequestOf(line);
    out.line(request ? reply(engine, *request, out)
                     : wire::ErrorLine("not a request: " + line.substr(0, 80)));
  }
  return 0;
}
