// supervisor_test.cc – the engine contract on engine.supervisor, then what only
// isolation gives: a crashing or hung worker, two validations at once, a plugin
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
#include "os/clock/clock.h"
#include "os/files/files.h"
#include "testing/check.h"

namespace contract = gps::contract;
namespace engine = gps::engine;
namespace model = gps::model;
namespace os = gps::os;
using contract::Collect;
using contract::El;
using contract::Ln;
using End = engine::RunResult::End;
using Status = engine::Report::Status;
using gps::testing::Contains;

namespace {

std::string Script(const std::string& folder, const std::string& name,
                   const std::string& body) {
  const std::string path = folder + "/" + name;
  std::ofstream(path) << "#!/bin/sh\n" << body;
  chmod(path.c_str(), 0755);
  return path;
}

model::Plan Open() {
  model::Plan p;
  p.elements = {El("v", "videotestsrc", {{"num-buffers", "3"}})};
  return p;
}

engine::RunResult RunOn(engine::Engine& e, const model::Plan& p, Collect& seen,
                        std::int64_t stop_after_ms = -1) {
  auto observer = std::shared_ptr<Collect>(&seen, [](Collect*) {});
  auto handle = e.Run(p, {}, {}, observer);
  if (stop_after_ms >= 0) {
    std::this_thread::sleep_for(std::chrono::milliseconds(stop_after_ms));
    handle.Stop();
  }
  return handle.Wait();
}

}  // namespace

int main(int argc, char** argv) {
  const char* worker_path = std::getenv("GPS_ENGINE_WORKER");
  GPS_CHECK(worker_path != nullptr);
  if (!worker_path) return gps::testing::Finish("supervisor_test");
  os::TempFolder tmp("gps-supervisor");
  contract::Prepare(tmp.path());
  gst_init(&argc, &argv);  // this process only looks up a stock plugin's file
  engine::CancelToken never;

  engine::SupervisorEngine e({worker_path});
  contract::EngineContract(e, tmp.path());

  std::puts(
      "-- a worker that crashes: every call says so, the next call starts a "
      "new worker");
  {
    engine::SupervisorEngine c(
        {Script(tmp.path(), "crash.sh",
                "read line\necho '{\"log\":\"one\"}'\nkill -SEGV $$\n")});
    auto r = c.Validate(Open(), {}, never);
    GPS_CHECK(r.status == Status::kError &&
              Contains(r.message, "the engine worker crashed (signal 11)"));
    auto f = c.Factory("tee");
    GPS_CHECK(std::holds_alternative<std::string>(f) &&
              Contains(std::get<std::string>(f), "signal 11"));
    GPS_CHECK(std::holds_alternative<std::string>(c.Factory("tee")));
    Collect seen;
    auto run = RunOn(c, Open(), seen);
    GPS_CHECK(run.end == End::kError && Contains(run.message, "signal 11") &&
              seen.done);
    GPS_CHECK(seen.lines.size() == 1 &&
              seen.lines[0] == "one");  // what it said before it died is heard
    auto i = c.Import("videotestsrc ! fakesink", 0, engine::CancelToken{});
    GPS_CHECK(std::holds_alternative<std::string>(i) &&
              Contains(std::get<std::string>(i), "signal 11"));
    engine::SupervisorEngine m({Script(
        tmp.path(), "sample.sh",
        "read line\necho "
        "'{\"sample\":{\"elapsedMs\":5,\"elements\":[{\"element\":\"v\","
        "\"outputBuffers\":3,\"ageMs\":null}]}}'\nkill -SEGV $$\n")});
    Collect measured;
    run = RunOn(m, Open(), measured);
    GPS_CHECK(run.end == End::kError && Contains(run.message, "signal 11"));
    GPS_CHECK(measured.samples.size() == 1 &&
              measured.samples[0].elements.size() == 1 &&
              measured.samples[0].elements[0].output_buffers == 3 &&
              measured.samples[0].elements[0].age_ms == -1);
  }

  std::puts("-- a cancelled import leaves nothing behind");
  {
    const os::TempFolder kept("gps-supervisor-tmp");
    const char* const was = std::getenv("TMPDIR");
    const std::string before = was ? was : "";
    setenv("TMPDIR", kept.path().c_str(), 1);
    engine::CancelToken cancel;
    std::thread asker([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(700));
      cancel.Cancel();
    });
    // What the muxer writes beside its file goes to a folder of the worker's.
    const auto i = e.Import(
        "videotestsrc is-live=true ! jpegenc ! decodebin ! jpegenc ! qtmux "
        "moov-recovery-file=" +
            tmp.path() + "/r.mrf ! fakesink",
        10'000, cancel);
    asker.join();
    was ? setenv("TMPDIR", before.c_str(), 1) : unsetenv("TMPDIR");
    GPS_CHECK(std::holds_alternative<std::string>(i) &&
              std::get<std::string>(i) == engine::kCancelled);
    GPS_CHECK_EQ(std::system(("rmdir " + kept.path()).c_str()), 0);
    mkdir(kept.path().c_str(), 0700);
  }

  std::puts("-- a worker that said its last words is not asked again");
  {
    engine::SupervisorEngine l({Script(
        tmp.path(), "last.sh",
        "read line\necho '{\"result\":{\"status\":\"ok\"},\"last\":true}'\n"
        "read line\necho '{\"error\":\"asked again\"}'\n")});
    GPS_CHECK(l.Validate(Open(), {}, never).status == Status::kOk);
    GPS_CHECK_EQ(l.Validate(Open(), {}, never).message, "");
  }

  std::puts("-- a worker that ignores SIGTERM is killed");
  {
    engine::SupervisorEngine h({Script(
        tmp.path(), "hung.sh", "trap '' TERM\nread line\nexec sleep 30\n")});
    engine::CancelToken cancel;
    std::thread asker([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      cancel.Cancel();
    });
    auto begin = gps::os::Now();
    auto r = h.Validate(Open(), {}, cancel);
    const double took = gps::os::MsSince(begin);
    asker.join();
    GPS_CHECK(r.status == Status::kError &&
              Contains(r.message, "stopped answering"));
    GPS_CHECK(took >= engine::policy::kStopForceKillMs - 100 &&
              took < engine::policy::kStopForceKillMs + 2500);
    Collect seen;
    begin = gps::os::Now();
    auto run = RunOn(h, Open(), seen, 100);
    GPS_CHECK(run.end == End::kInterrupted &&
              Contains(run.message, "stopped answering") &&
              gps::os::MsSince(begin) <
                  engine::policy::kStopForceKillMs + 2500);
  }

  std::puts("-- two validations at once, of two tabs: each has its own answer");
  {
    engine::Report first;
    engine::CancelToken cancel;
    std::thread older(
        [&] { first = e.Validate(contract::Live(), {5000, {}}, cancel); });
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    const auto begin = gps::os::Now();
    auto second = e.Validate(Open(), {}, never);
    GPS_CHECK(second.status == Status::kOk);
    GPS_CHECK(gps::os::MsSince(begin) < 2000);
    cancel.Cancel();  // only its own caller ends it
    older.join();
    GPS_CHECK(first.status == Status::kError &&
              Contains(first.message, "asked to stop"));
  }

  std::puts("-- a big question, and a worker that speaks before it reads");
  {
    model::Plan big = Open();
    big.elements.at(0).props["name"] = std::string(2'000'000, 'x');
    engine::SupervisorEngine hung(
        {Script(tmp.path(), "deaf.sh", "exec sleep 30\n")});
    engine::CancelToken cancel;
    std::thread asker([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      cancel.Cancel();
    });
    const auto begin = gps::os::Now();
    GPS_CHECK(hung.Validate(big, {}, cancel).status == Status::kError);
    GPS_CHECK(gps::os::MsSince(begin) <
              engine::policy::kStopForceKillMs + 2500);
    asker.join();
    engine::SupervisorEngine talks(
        {Script(tmp.path(), "talks.sh",
                "head -c 500000 /dev/zero | tr '\\0' '\\n' >&2\nread line\n"
                "echo '{\"error\":\"heard\"}'\n")});
    GPS_CHECK_EQ(talks.Validate(big, {}, never).message, std::string("heard"));
  }

  std::puts(
      "-- a plugin file is loaded in a worker of its own with an empty "
      "registry");
  {
    engine::SupervisorEngine p({Script(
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
    GPS_CHECK(Contains(registry, "gps-plugin-file-") &&
              Contains(registry, "/registry.bin"));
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
        {Script(tmp.path(), "counted.sh",
                "echo >> " + starts + "\nexec " + worker_path + "\n")});
    auto started = [&] { return contract::FileSize(starts); };
    GPS_CHECK(!p.Factories().empty());
    GPS_CHECK_EQ(started(), 1L);
    auto file = p.PluginFile(contract::TestPlugin("unresolved"));
    GPS_CHECK(std::holds_alternative<std::string>(file) &&
              Contains(std::get<std::string>(file), "gps_symbol_nobody_has"));
    file = p.PluginFile(contract::TestPlugin("crash"));
    GPS_CHECK(std::holds_alternative<std::string>(file) &&
              Contains(std::get<std::string>(file), "crashed (signal 6)"));
    GPS_CHECK_EQ(started(), 3L);
    GPS_CHECK(!p.Factories().empty());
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
    plan.elements = {El("v", "videotestsrc", {{"num-buffers", "3"}}),
                     El("x", "gpstestsound"), El("k", "fakesink")};
    plan.links = {Ln("v", "src", "x", "sink"), Ln("x", "src", "k", "sink")};
    GPS_CHECK(!contract::Lists(p, "gpstestsound"));
    auto file = p.PluginFile(contract::TestPlugin("sound"));
    auto* found = std::get_if<std::vector<model::FactoryEntry>>(&file);
    GPS_CHECK(found && found->size() == 1 &&
              (*found)[0].factory == "gpstestsound");
    GPS_CHECK(
        !contract::Lists(p, "gpstestsound"));  // it stayed in its own worker
    engine::Report old;
    std::thread running(
        [&] { old = p.Validate(contract::Live(), {1000, {}}, never); });
    std::this_thread::sleep_for(
        std::chrono::milliseconds(500));  // its worker has the old registry
    contract::Drop(contract::TestPlugin("sound"), own);
    p.Refresh();
    running.join();
    GPS_CHECK(old.status == Status::kTimeout);
    GPS_CHECK(p.Validate(plan, {}, never).status == Status::kOk);
    GPS_CHECK(contract::Lists(p, "gpstestsound"));
    // One that never stops: what was found is told, and the next check has a
    // worker that is not held up.
    model::Plan stays = plan;
    stays.elements[1].props = {{"at-start", "stays"}};
    const os::Moment asked = os::Now();
    GPS_CHECK(p.Validate(stays, {}, never).status == Status::kOk);
    GPS_CHECK(os::MsSince(asked) < 2.0 * engine::policy::kStopForceKillMs);
    GPS_CHECK(p.Validate(plan, {}, never).status == Status::kOk);
    Collect seen;
    GPS_CHECK(RunOn(p, plan, seen).end == End::kEos);
    GPS_CHECK(std::holds_alternative<model::Imported>(
        p.Import("videotestsrc num-buffers=1 ! gpstestsound ! fakesink", 0,
                 engine::CancelToken{})));
    // One that never starts, in a worker that found the last check sound: that
    // answer is not told again.
    GPS_CHECK(p.Validate(plan, {}, never).status == Status::kOk);
    stays.elements[1].props = {{"at-start", "blocks"}};
    const engine::Report hung = p.Validate(stays, {500, {}}, never);
    GPS_CHECK(hung.status != Status::kOk && hung.pads.empty());
    // An import that waits for it is given up when nobody wants it any more.
    const os::Moment asked_import = os::Now();
    const auto given_up = p.Import(
        "videotestsrc ! gpstestsound at-start=blocks ! decodebin", 1000,
        engine::CancelToken([&] { return os::MsSince(asked_import) > 500; }));
    GPS_CHECK(std::holds_alternative<std::string>(given_up) &&
              std::get<std::string>(given_up) == engine::kCancelled);
    GPS_CHECK(os::MsSince(asked_import) < 1500);
    contract::Prepare(tmp.path());
  }

  std::puts("-- no worker program: every call says so at once");
  {
    engine::SupervisorEngine m({"/nonexistent/gps-engine-worker"});
    const auto begin = gps::os::Now();
    auto r = m.Validate(Open(), {}, never);
    GPS_CHECK(r.status == Status::kError &&
              Contains(r.message, "could not start"));
    GPS_CHECK(m.Factories().empty());
    Collect seen;
    auto run = RunOn(m, Open(), seen);
    GPS_CHECK(run.end == End::kError &&
              Contains(run.message, "could not start") && seen.done);
    GPS_CHECK(gps::os::MsSince(begin) < 1000);
  }

  std::puts(
      "-- what a plugin prints to stdout is a log line, not a broken answer");
  {
    model::Plan p;
    p.elements = {El("v", "videotestsrc", {{"num-buffers", "2"}}),
                  El("k", "fakesink", {{"dump", "true"}})};
    p.links = {Ln("v", "src", "k", "sink",
                  "video/x-raw, width=(int)8, height=(int)8")};
    Collect seen;
    auto run = RunOn(e, p, seen);
    bool dumped = false;
    for (const std::string& l : seen.lines) dumped |= Contains(l, "00000000");
    GPS_CHECK(run.end == End::kEos && dumped);
  }
  return gps::testing::Finish("supervisor_test");
}
