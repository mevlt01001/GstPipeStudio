// supervisor_test.cc – the engine contract on engine.supervisor, then what only
// isolation gives: a crashing or hung worker, a superseded validation, a plugin
// file's own registry, plugin folders of its own, a refresh while a validation
// runs, a missing worker program, a plugin's stdout.
// SPDX-License-Identifier: MIT
#include "engine/supervisor/supervisor.h"

#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include <gst/gst.h>

#include "engine/api/api.h"
#include "engine/api/tests/contract.h"
#include "engine/policy/policy.h"
#include "model/catalog/catalog.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "testing/check.h"

namespace contract = gps::contract;
namespace engine = gps::engine;
namespace model = gps::model;
namespace os = gps::os;
using contract::Collect;
using contract::el;
using contract::ln;
using End = engine::RunResult::End;
using Status = engine::Report::Status;
using gps::testing::contains;

namespace {

double MsSince(std::chrono::steady_clock::time_point t) {
  return std::chrono::duration<double, std::chrono::milliseconds::period>(
             std::chrono::steady_clock::now() - t)
      .count();
}

std::string script(const std::string& folder, const std::string& name,
                   const std::string& body) {
  const std::string path = folder + "/" + name;
  std::ofstream(path) << "#!/bin/sh\n" << body;
  chmod(path.c_str(), 0755);
  return path;
}

model::Plan open() {
  model::Plan p;
  p.elements = {el("v", "videotestsrc", {{"num-buffers", "3"}})};
  return p;
}

engine::RunResult RunOn(engine::Engine& e, const model::Plan& p, Collect& seen,
                        std::int64_t stop_after_ms = -1) {
  auto observer = std::shared_ptr<Collect>(&seen, [](Collect*) {});
  auto handle = e.run(p, {}, {}, observer);
  if (stop_after_ms >= 0) {
    std::this_thread::sleep_for(std::chrono::milliseconds(stop_after_ms));
    handle.stop();
  }
  return handle.wait();
}

}  // namespace

int main(int argc, char** argv) {
  const char* worker_path = std::getenv("GPS_ENGINE_WORKER");
  GPS_CHECK(worker_path != nullptr);
  if (!worker_path) return gps::testing::finish("supervisor_test");
  os::TempFolder tmp("gps-v3-supervisor");
  contract::prepare(tmp.path());
  gst_init(&argc, &argv);  // this process only looks up a stock plugin's file
  engine::CancelToken never;

  engine::SupervisorEngine e({worker_path});
  contract::EngineContract(e, tmp.path());

  std::puts(
      "-- a worker that crashes: every call says so, the next call starts a "
      "new worker");
  {
    engine::SupervisorEngine c(
        {script(tmp.path(), "crash.sh",
                "read line\necho '{\"log\":\"one\"}'\nkill -SEGV $$\n")});
    auto r = c.validate(open(), {}, never);
    GPS_CHECK(r.status == Status::kError &&
              contains(r.message, "the engine worker crashed (signal 11)"));
    auto f = c.factory("tee");
    GPS_CHECK(std::holds_alternative<std::string>(f) &&
              contains(std::get<std::string>(f), "signal 11"));
    GPS_CHECK(std::holds_alternative<std::string>(c.factory("tee")));
    Collect seen;
    auto run = RunOn(c, open(), seen);
    GPS_CHECK(run.end == End::kError && contains(run.message, "signal 11") &&
              seen.done);
    GPS_CHECK(seen.lines.size() == 1 &&
              seen.lines[0] == "one");  // what it said before it died is heard
    auto i = c.import("videotestsrc ! fakesink", 0);
    GPS_CHECK(std::holds_alternative<std::string>(i) &&
              contains(std::get<std::string>(i), "signal 11"));
    engine::SupervisorEngine m({script(
        tmp.path(), "sample.sh",
        "read line\necho "
        "'{\"sample\":{\"elapsedMs\":5,\"elements\":[{\"element\":\"v\","
        "\"outputBuffers\":3,\"ageMs\":null}]}}'\nkill -SEGV $$\n")});
    Collect measured;
    run = RunOn(m, open(), measured);
    GPS_CHECK(run.end == End::kError && contains(run.message, "signal 11"));
    GPS_CHECK(measured.samples.size() == 1 &&
              measured.samples[0].elements.size() == 1 &&
              measured.samples[0].elements[0].output_buffers == 3 &&
              measured.samples[0].elements[0].age_ms == -1);
  }

  std::puts("-- a worker that ignores SIGTERM is killed");
  {
    engine::SupervisorEngine h({script(
        tmp.path(), "hung.sh", "trap '' TERM\nread line\nexec sleep 30\n")});
    engine::CancelToken cancel;
    std::thread asker([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      cancel.cancel();
    });
    auto begin = std::chrono::steady_clock::now();
    auto r = h.validate(open(), {}, cancel);
    const double took = MsSince(begin);
    asker.join();
    GPS_CHECK(r.status == Status::kError &&
              contains(r.message, "stopped answering"));
    GPS_CHECK(took >= engine::policy::kStopForceKillMs - 100 &&
              took < engine::policy::kStopForceKillMs + 2500);
    Collect seen;
    begin = std::chrono::steady_clock::now();
    auto run = RunOn(h, open(), seen, 100);
    GPS_CHECK(run.end == End::kInterrupted &&
              contains(run.message, "stopped answering") &&
              MsSince(begin) < engine::policy::kStopForceKillMs + 2500);
  }

  std::puts("-- a new validation supersedes the running one");
  {
    engine::Report first;
    std::thread older(
        [&] { first = e.validate(contract::live(), {5000, {}}, never); });
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    const auto begin = std::chrono::steady_clock::now();
    auto second = e.validate(open(), {}, never);
    older.join();
    GPS_CHECK(second.status == Status::kOk);
    GPS_CHECK(first.status == Status::kError &&
              contains(first.message, "asked to stop"));
    GPS_CHECK(MsSince(begin) < 2000);
  }

  std::puts(
      "-- a plugin file is loaded in a worker of its own with an empty "
      "registry");
  {
    engine::SupervisorEngine p({script(
        tmp.path(), "env.sh",
        "read line\nprintf '{\"error\":\"%s|%s|%s|%s\"}\\n' "
        "\"$GST_REGISTRY_1_0\" \"$LD_BIND_NOW\" "
        "\"${GST_PLUGIN_PATH_1_0-unset}\" \"${GST_PLUGIN_PATH-unset}\"\n")});
    auto r = p.PluginFile("/x.so");
    GPS_CHECK(std::holds_alternative<std::string>(r));
    const std::string seen =
        std::holds_alternative<std::string>(r) ? std::get<std::string>(r) : "";
    const size_t bar = seen.find('|');
    const std::string registry = seen.substr(0, bar);
    GPS_CHECK(contains(registry, "gps-plugin-file-") &&
              contains(registry, "/registry.bin"));
    GPS_CHECK_EQ(seen.substr(bar), std::string("|1||"));
    GPS_CHECK(access(os::FolderOf(registry).c_str(), F_OK) !=
              0);  // its folder went with the call
  }
  GstPlugin* core =
      gst_registry_find_plugin(gst_registry_get(), "coreelements");
  if (core && gst_plugin_get_filename(core)) {
    auto listed = e.PluginFile(gst_plugin_get_filename(core));
    bool tee = false;
    if (auto* all = std::get_if<std::vector<model::FactoryEntry>>(&listed)) {
      for (const auto& f : *all) tee |= f.factory == "tee";
    }
    GPS_CHECK(tee);
    auto wrong = e.PluginFile(tmp.path() + "/crash.sh");
    GPS_CHECK(std::holds_alternative<std::string>(wrong));
  }
  if (core) gst_object_unref(core);

  std::puts(
      "-- a plugin file that is sound, misses a symbol, crashes: the "
      "registry's worker never notices");
  {
    const std::string starts = tmp.path() + "/starts";
    engine::SupervisorEngine p(
        {script(tmp.path(), "counted.sh",
                "echo >> " + starts + "\nexec " + worker_path + "\n")});
    auto started = [&] { return contract::FileSize(starts); };
    GPS_CHECK(!p.factories().empty());
    GPS_CHECK_EQ(started(), 1L);
    auto file = p.PluginFile(contract::TestPlugin("unresolved"));
    GPS_CHECK(std::holds_alternative<std::string>(file) &&
              contains(std::get<std::string>(file), "gps_symbol_nobody_has"));
    file = p.PluginFile(contract::TestPlugin("crash"));
    GPS_CHECK(std::holds_alternative<std::string>(file) &&
              contains(std::get<std::string>(file), "crashed (signal 6)"));
    GPS_CHECK_EQ(started(), 3L);
    GPS_CHECK(!p.factories().empty());
    GPS_CHECK_EQ(started(), 3L);  // the worker it started with answers
  }

  std::puts(
      "-- plugin folders of its own; a validation that runs across a refresh "
      "leaves no old worker behind");
  {
    const std::string own = tmp.path() + "/own";
    GPS_CHECK(!os::MakeFolder(own));
    setenv("GST_PLUGIN_PATH_1_0", "", 1);
    engine::SupervisorEngine p({worker_path, {own}});
    model::Plan plan;
    plan.elements = {el("v", "videotestsrc", {{"num-buffers", "3"}}),
                     el("x", "gpstestsound"), el("k", "fakesink")};
    plan.links = {ln("v", "src", "x", "sink"), ln("x", "src", "k", "sink")};
    GPS_CHECK(!contract::lists(p, "gpstestsound"));
    auto file = p.PluginFile(contract::TestPlugin("sound"));
    auto* found = std::get_if<std::vector<model::FactoryEntry>>(&file);
    GPS_CHECK(found && found->size() == 1 &&
              (*found)[0].factory == "gpstestsound");
    GPS_CHECK(
        !contract::lists(p, "gpstestsound"));  // it stayed in its own worker
    engine::Report old;
    std::thread running(
        [&] { old = p.validate(contract::live(), {1000, {}}, never); });
    std::this_thread::sleep_for(
        std::chrono::milliseconds(500));  // its worker has the old registry
    contract::drop(contract::TestPlugin("sound"), own);
    p.refresh();
    running.join();
    GPS_CHECK(old.status == Status::kTimeout);
    GPS_CHECK(p.validate(plan, {}, never).status == Status::kOk);
    GPS_CHECK(contract::lists(p, "gpstestsound"));
    Collect seen;
    GPS_CHECK(RunOn(p, plan, seen).end == End::kEos);
    GPS_CHECK(std::holds_alternative<model::Imported>(
        p.import("videotestsrc num-buffers=1 ! gpstestsound ! fakesink", 0)));
    contract::prepare(tmp.path());
  }

  std::puts("-- no worker program: every call says so at once");
  {
    engine::SupervisorEngine m({"/nonexistent/gps-engine-worker"});
    const auto begin = std::chrono::steady_clock::now();
    auto r = m.validate(open(), {}, never);
    GPS_CHECK(r.status == Status::kError &&
              contains(r.message, "could not start"));
    GPS_CHECK(m.factories().empty());
    Collect seen;
    auto run = RunOn(m, open(), seen);
    GPS_CHECK(run.end == End::kError &&
              contains(run.message, "could not start") && seen.done);
    GPS_CHECK(MsSince(begin) < 1000);
  }

  std::puts(
      "-- what a plugin prints to stdout is a log line, not a broken answer");
  {
    model::Plan p;
    p.elements = {el("v", "videotestsrc", {{"num-buffers", "2"}}),
                  el("k", "fakesink", {{"dump", "true"}})};
    p.links = {ln("v", "src", "k", "sink",
                  "video/x-raw, width=(int)8, height=(int)8")};
    Collect seen;
    auto run = RunOn(e, p, seen);
    bool dumped = false;
    for (const std::string& l : seen.lines) dumped |= contains(l, "00000000");
    GPS_CHECK(run.end == End::kEos && dumped);
  }
  return gps::testing::finish("supervisor_test");
}
