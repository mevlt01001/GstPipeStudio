// module_test.cc – packages as a host program uses them: through sdk/runtime
// alone. argv[1]: their folder.
// SPDX-License-Identifier: MIT
#include <dlfcn.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "gps_runtime/abi.h"
#include "gps_runtime/pipeline.hpp"
#include "testing/check.h"

using gps::runtime::Pipeline;
using gps::testing::Contains;

namespace {

std::string folder;

void Pause(int ms) {
  std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

std::optional<Pipeline> Open(const std::string& name) {
  std::string error;
  auto p = Pipeline::open(folder + "/libgpspkg" + name + ".so", &error);
  if (!p) std::printf("   open %s: %s\n", name.c_str(), error.c_str());
  GPS_CHECK(p);
  return p;
}

bool Give(Pipeline& p, const std::string& text, std::uint64_t pts = 0,
          std::string* error = nullptr) {
  return p.pushFrame("id_sink",
                     reinterpret_cast<const std::uint8_t*>(text.data()),
                     text.size(), pts, "application/x-test", error);
}

// It ends once it goes on.
void EndWhilePaused(Pipeline& p) {
  GPS_CHECK(p.start() && p.pause());
  GPS_CHECK(p.sendEos());
  GPS_CHECK(!p.waitForEos(200));
  GPS_CHECK(p.start());
  GPS_CHECK(p.waitForEos(5000));
  p.stop();
}

}  // namespace

int main(int, char** argv) {
  folder = argv[1];
  std::string error;

  // The manifest, a parameter, a run to its end.
  if (auto p = Open("run")) {
    GPS_CHECK_EQ(p->manifest().name, std::string("gpspkgrun"));
    GPS_CHECK_EQ(p->manifest().version, std::string("0.2.0"));
    GPS_CHECK_EQ(p->manifest().params.size(), size_t(2));
    if (p->manifest().params.size() == 2) {
      const auto& f = p->manifest().params[0];
      GPS_CHECK_EQ(
          f.name + "|" + f.element + "|" + f.property + "|" + f.defaultValue,
          std::string("frames|v|num-buffers|3"));
      GPS_CHECK(f.type == GPS_PARAM_INT64 &&
                p->manifest().params[1].type == GPS_PARAM_STRING);
    }
    GPS_CHECK_EQ(p->getParam("frames").value_or("?"), std::string("3"));
    GPS_CHECK(p->setParam("frames", "2"));
    GPS_CHECK_EQ(p->getParam("frames").value_or("?"), std::string("2"));
    GPS_CHECK_EQ(p->metrics().elapsedMs, 0.0);  // not started yet
    GPS_CHECK(!p->sendEos());                   // nothing to end
    GPS_CHECK(p->start(&error));
    GPS_CHECK(p->waitForEos(5000, &error));

    // what is measured is real
    const auto m = p->metrics();
    GPS_CHECK(m.elapsedMs > 0);
    GPS_CHECK_EQ(m.elements.size(), size_t(2));
    if (m.elements.size() == 2) {
      GPS_CHECK_EQ(
          m.elements[0].element + std::to_string(m.elements[0].outputBuffers),
          std::string("v2"));
      GPS_CHECK_EQ(
          m.elements[1].element + std::to_string(m.elements[1].inputBuffers),
          std::string("k2"));
    }
    // past its end it is stopped before it starts again; the parameter stays
    GPS_CHECK(!p->start(&error));
    GPS_CHECK_EQ(
        error,
        std::string(
            "The pipeline has ended; stop it before starting it again."));
    GPS_CHECK(p->waitForEos(0));  // still at its end
    p->stop();
    GPS_CHECK_EQ(p->getParam("frames").value_or("?"), std::string("2"));
    GPS_CHECK(p->start(&error));
    GPS_CHECK(p->waitForEos(5000, &error));
    const auto again = p->metrics();
    GPS_CHECK_EQ(again.elements.empty() ? 0 : again.elements[0].outputBuffers,
                 std::uint64_t(2));
    p->stop();

    error.clear();
    GPS_CHECK(!p->setParam("nope", "1", &error));
    GPS_CHECK_EQ(error, std::string("Unknown parameter: nope"));
    GPS_CHECK(!p->setParam("frames", "many", &error));
    GPS_CHECK(Contains(error, "v.num-buffers: 'many' is not valid"));
    p->stop();
    GPS_CHECK_EQ(p->getParam("frames").value_or("?"),
                 std::string("2"));  // what was refused is not set again
    GPS_CHECK(!p->getParam("nope"));
    GPS_CHECK(!p->pushFrame("nope", nullptr, 0, 0, {}, &error));
    GPS_CHECK_EQ(error, std::string("Unknown sink port: nope"));

    // it goes on until it is told; pausing; waiting for a limited time; a stop
    // wakes who waits
    GPS_CHECK(p->setParam("frames", -1));
    GPS_CHECK(p->pause(&error));
    GPS_CHECK(p->start(&error));
    GPS_CHECK(!p->waitForEos(200, &error));
    GPS_CHECK_EQ(error, std::string("Timed out waiting for EOS"));
    GPS_CHECK(p->sendEos());
    GPS_CHECK(p->waitForEos(5000, &error));
    p->stop();
    GPS_CHECK(p->start());
    GPS_CHECK(p->sendEos());  // at once, while it is still starting: it ends
                              // all the same
    GPS_CHECK(p->waitForEos(5000, &error));
    p->stop();
    EndWhilePaused(*p);
    GPS_CHECK(p->start());
    std::string told;
    bool ended = true;
    std::thread waiting([&] { ended = p->waitForEos(10000, &told); });
    Pause(200);
    const auto asked = std::chrono::steady_clock::now();
    p->stop();
    waiting.join();
    GPS_CHECK(std::chrono::steady_clock::now() - asked <
              std::chrono::seconds(5));
    GPS_CHECK(!ended);
    GPS_CHECK_EQ(told, std::string("The pipeline was stopped."));
  }

  // Frames in and out; what the host set stays over a stop.
  if (auto p = Open("filter")) {
    GPS_CHECK_EQ(p->manifest().ports.size(), size_t(2));
    if (p->manifest().ports.size() == 2) {
      GPS_CHECK(p->manifest().ports[0].direction == GPS_PORT_SINK &&
                p->manifest().ports[1].direction == GPS_PORT_SRC);
      GPS_CHECK_EQ(
          p->manifest().ports[1].name + "|" + p->manifest().ports[1].caps,
          std::string("id_src|video/x-raw"));
    }
    std::mutex mutex;
    std::vector<std::string> got;
    p->setFrameCallback("id_src", [&](const std::string& port,
                                      const gps::runtime::FrameView& f) {
      std::lock_guard<std::mutex> lock(mutex);
      got.push_back(port + "|" +
                    std::string(reinterpret_cast<const char*>(f.data), f.size) +
                    "|" + std::to_string(f.ptsNs) + "|" + f.caps);
    });
    for (int round = 0; round < 2; ++round) {
      got.clear();
      GPS_CHECK(p->start(&error));
      GPS_CHECK(Give(*p, "a", 5, &error));
      GPS_CHECK(Give(*p, "bc", 6, &error));
      GPS_CHECK(p->sendEos());  // at once: the two frames still come out
      GPS_CHECK(p->waitForEos(5000, &error));
      GPS_CHECK_EQ(got.size(), size_t(2));
      if (got.size() == 2) {
        GPS_CHECK_EQ(got[0], std::string("id_src|a|5|application/x-test"));
        GPS_CHECK_EQ(got[1], std::string("id_src|bc|6|application/x-test"));
      }
      p->stop();
    }
    GPS_CHECK(!p->pushFrame("id_src", nullptr, 0, 0, {}, &error));
    GPS_CHECK_EQ(error, std::string("Unknown sink port: id_src"));
  }

  // What cannot be built is told when it is opened, what cannot start when it
  // is started.
  error.clear();
  GPS_CHECK(!Pipeline::open(folder + "/libgpspkgmissing.so", &error));
  GPS_CHECK(Contains(error, "There is no element no_such_factory"));
  GPS_CHECK(!Pipeline::open(folder + "/libgpspkgrefused.so", &error));
  GPS_CHECK(Contains(error, "v.src -> a.sink was refused"));
  GPS_CHECK(!Pipeline::open(folder + "/libgpspkgbroken.so", &error));
  GPS_CHECK(Contains(error, "invalid"));
  if (auto p = Open("nofile")) {
    GPS_CHECK(!p->start(&error));
    GPS_CHECK(Contains(error, "s: "));
    GPS_CHECK(Contains(error, "/no/such/file"));
  }

  // A failure while it runs reaches who waits and the log; nobody has to wait
  // for it.
  if (auto p = Open("fail")) {
    std::mutex mutex;
    std::vector<std::string> log;
    p->setLogCallback([&](int level, const std::string& text) {
      std::lock_guard<std::mutex> lock(mutex);
      log.push_back(std::to_string(level) + " " + text);
    });
    GPS_CHECK(p->start(&error));
    auto said = [&] {
      std::lock_guard<std::mutex> lock(mutex);
      return log.size();
    };
    for (int i = 0; i < 200 && said() == 0; ++i) Pause(20);
    error.clear();
    GPS_CHECK(!p->waitForEos(5000, &error));
    GPS_CHECK(Contains(error, "i: "));
    GPS_CHECK_EQ(log.size(), size_t(1));
    if (!log.empty()) GPS_CHECK_EQ(log[0], "3 " + error);
    p->stop();
    GPS_CHECK(p->start(&error));
    GPS_CHECK(!p->waitForEos(5000, &error));
  }
  if (auto p = Open("late")) {  // the same verdict as gps-run's
    GPS_CHECK(p->start(&error));
    GPS_CHECK(!p->waitForEos(5000, &error));
    GPS_CHECK_EQ(
        error,
        std::string(
            "t.src_%u#0 never came, and a link needs it. What comes into t may "
            "not hold it."));
  }

  // Plugins in the folder beside the module.
  if (auto p = Open("bundled")) {
    GPS_CHECK_EQ(p->getParam("care").value_or("?"), std::string("false"));
    GPS_CHECK(p->setParam("care", true));
    GPS_CHECK_EQ(p->getParam("care").value_or("?"), std::string("true"));
    GPS_CHECK(p->start(&error));
    GPS_CHECK(p->waitForEos(5000, &error));
  }

  // Two at once, each itself; the same one twice.
  {
    auto a = Open("run"), b = Open("filter"), c = Open("run");
    if (a && b && c) {
      GPS_CHECK(a->setParam("frames", "7"));
      GPS_CHECK_EQ(c->getParam("frames").value_or("?"), std::string("3"));
      GPS_CHECK(a->start() && b->start() && c->start());
      GPS_CHECK(a->waitForEos(5000) && c->waitForEos(5000));
      GPS_CHECK_EQ(b->manifest().name, std::string("gpspkgfilter"));
    }
  }
  for (int i = 0; i < 10; ++i) {
    auto p = Open("run");
    GPS_CHECK(p && p->start());
  }

  // Stops while a callback sets a parameter and another thread gives frames,
  // reads and waits.
  if (auto p = Open("filter")) {
    std::atomic<int> calls{0};
    p->setFrameCallback(
        "id_src", [&](const std::string&, const gps::runtime::FrameView&) {
          ++calls;
          p->setParam("sleep", calls % 2 ? "100" : "200");
        });
    std::atomic<bool> go{true};
    std::thread giver([&] {
      while (go) {
        Give(*p, "frame");
        p->metrics();
        p->getParam("sleep");
        Pause(1);
      }
    });
    std::thread waiter([&] {
      while (go) p->waitForEos(50);
    });
    for (int i = 0; i < 10; ++i) {
      GPS_CHECK(p->start(&error));
      const int before = calls;
      for (int w = 0; w < 200 && calls < before + 5; ++w) Pause(5);
      GPS_CHECK(calls >= before + 5);
      p->stop();
    }
    go = false;
    giver.join();
    waiter.join();
    const std::string last = p->getParam("sleep").value_or("?");
    GPS_CHECK(last == "100" || last == "200");
  }
  // A host that is not written in C++ calls the C functions itself: what it
  // forgets is refused, nothing falls over.
  if (void* lib = dlopen((folder + "/libgpspkgrun.so").c_str(), RTLD_NOW)) {
    const auto get = reinterpret_cast<GpsPipelineGetModuleV1Fn>(
        dlsym(lib, GPS_PIPELINE_MODULE_SYMBOL));
    const GpsPipelineModuleV1* face = get ? get() : nullptr;
    GPS_CHECK(face != nullptr);
    if (face) {
      GpsRuntimeMetrics m{};
      GPS_CHECK_EQ(face->get_metrics(nullptr, &m), 0);
      char why[128] = "";
      GpsPipelineHandle* h = face->create(why, sizeof why);
      GPS_CHECK(h != nullptr);
      GPS_CHECK_EQ(face->get_metrics(h, nullptr), 0);
      GPS_CHECK_EQ(face->get_metrics(h, &m), 1);
      GPS_CHECK(m.elements != nullptr && m.elapsed_ms == 0);  // not started
      face->destroy(h);
    }
  }
  return gps::testing::Finish("module_test");
}
