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

#include "engine/local/local.h"
#include "engine/policy/policy.h"
#include "gst/base/init.h"
#include "os/cli/cli.h"
#include "wire/wire.h"

namespace {

using namespace gps;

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
  if (auto* why = std::get_if<std::string>(&r)) return wire::errorLine(*why);
  return wire::resultLine(wrap(std::get<T>(r)));
}
auto same = [](const auto& v) { return v; };

bool ended() { return gps::os::stopRequested() || gps::os::inputEnded(); }

struct Forward : engine::RunObserver {
  explicit Forward(Out& out) : out(out) {}
  Out& out;
  void log(const std::string& line) override { out.line(wire::logLine(line)); }
  void sample(const engine::MetricsSample& s) override {
    out.line(wire::sampleLine(s));
  }
  void finished(const engine::RunResult&) override {}
};

std::string run(engine::Engine& engine, const wire::Request& q, Out& out) {
  engine::RunHandle handle =
      engine.run(q.plan, q.values, {q.timeoutMs, q.measure},
                 std::make_shared<Forward>(out));
  return wire::resultLine(handle.waitUntil(ended, engine::policy::kStopPollMs));
}

std::string reply(engine::Engine& engine, const wire::Request& q, Out& out) {
  using Op = wire::Request::Op;
  switch (q.op) {
    case Op::Version:
      return wire::resultLine(engine.version());
    case Op::Factories:
      return wire::resultLine(wire::FactoryList{engine.factories()});
    case Op::Factory:
      return answer(engine.factory(q.text), same);
    case Op::Compatible:
      return answer(engine.compatible(q.text),
                    [](const auto& v) { return wire::CompatibleFactories{v}; });
    case Op::Caps:
      return answer(engine.caps(q.text), same);
    case Op::PluginFile:
      return answer(engine.pluginFile(q.text),
                    [](const auto& v) { return wire::FactoryList{v}; });
    case Op::Validate: {
      engine::CancelToken cancel(ended);
      engine::ValidateOptions options{q.timeoutMs, [&](const std::string& l) {
                                        out.line(wire::logLine(l));
                                      }};
      return wire::resultLine(engine.validate(q.plan, options, cancel));
    }
    case Op::Run:
      return run(engine, q, out);
    case Op::Import:
      return answer(engine.import(q.text, q.timeoutMs), same);
  }
  return wire::errorLine("unknown request");
}

}  // namespace

int main(int argc, char** argv) {
  Out out;
  os::catchStopSignals(engine::policy::kStopForceKillMs);
  std::string why;
  if (!gst::init(&argc, &argv, &why)) {
    out.line(wire::errorLine(why));
    return 2;
  }
  engine::LocalEngine engine;
  for (std::string line;
       !os::stopRequested() && std::getline(std::cin, line);) {
    const auto request = wire::requestOf(line);
    out.line(request ? reply(engine, *request, out)
                     : wire::errorLine("not a request: " + line.substr(0, 80)));
  }
  return 0;
}
