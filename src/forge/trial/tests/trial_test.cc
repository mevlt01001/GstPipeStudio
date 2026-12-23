// trial_test.cc – forge.trial: which elements it can try, the pipeline it
// plays, and what it says of the pictures; the engine is a fake that writes
// them. gui_smoke and cli_element play a real one.
// SPDX-License-Identifier: MIT
#include "forge/trial/trial.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "engine/api/tests/fake.h"
#include "forge/spec/spec.h"
#include "forge/store/store.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "testing/check.h"

using gps::forge::Archetype;
using gps::forge::Starter;
using gps::forge::Trial;
using gps::testing::Contains;

namespace {

namespace engine = gps::engine;

constexpr std::size_t kPixels =
    static_cast<std::size_t>(gps::forge::kTrialWidth) *
    gps::forge::kTrialHeight;

std::string Frame(const std::string& pixel) {
  std::string all;
  for (std::size_t i = 0; i < kPixels; ++i) all += pixel;
  return all;
}

// A run that is already over.
class Ended : public engine::RunControl {
 public:
  explicit Ended(engine::RunResult result) : result_(std::move(result)) {}
  void Stop() override {}
  bool WaitFor(std::int64_t) override { return true; }
  engine::RunResult Wait() override { return result_; }

 private:
  engine::RunResult result_;
};

std::string FileOf(const std::string& launch, const std::string& name) {
  const auto end = launch.find(name) + name.size();
  const auto start = launch.rfind('"', end - 1) + 1;
  return launch.substr(start, end - start);
}

gps::forge::Entry Element(Archetype kind) {
  gps::forge::Entry e;
  e.spec = Starter("el", "El", kind);
  e.state = gps::forge::State::kBuilt;
  e.installed = gps::forge::Installed::kCurrent;
  return e;
}

struct Fake {
  gps::testing::FakeEngine engine;
  std::string launch;
  std::string before, after;  // what it plays into the two files
  engine::RunResult result;

  Fake() {
    result.end = engine::RunResult::End::kEos;
    engine.on_import = [this](const std::string& text)
        -> std::variant<gps::model::Imported, std::string> {
      launch = text;
      return gps::model::Imported{};
    };
    engine.on_run = [this](const auto&, const auto&, auto) {
      if (Contains(launch, "before.raw")) {
        (void)gps::os::WriteFileAtomic(FileOf(launch, "before.raw"), before);
      }
      (void)gps::os::WriteFileAtomic(FileOf(launch, "after.raw"), after);
      return engine::RunHandle(std::make_unique<Ended>(result));
    };
  }
};

void Kinds() {
  std::puts("-- which elements");
  for (const auto& [kind, can] : {std::pair{Archetype::kVideoFilter, true},
                                  {Archetype::kTransform, true},
                                  {Archetype::kSource, true},
                                  {Archetype::kSink, false},
                                  {Archetype::kAudioFilter, false},
                                  {Archetype::kGeneralElement, false}}) {
    const auto spec = Starter("el", "El", kind);
    GPS_CHECK_EQ(!gps::forge::WhyNoTrial(spec), can);
    const std::string shown = gps::forge::ShowLaunch(Element(kind));
    GPS_CHECK_EQ(!shown.empty(), can);
    GPS_CHECK(!Contains(shown, "videotestsrc") ||
              shown.starts_with(gps::forge::TestPicture() + " !"));
  }
  {  // one that works on what detectors find is shown behind one
    const gps::os::TempFolder folder("gps-trial-test");
    gps::forge::Entry e = Element(Archetype::kVideoFilter);
    GPS_CHECK(!Contains(gps::forge::ShowLaunch(e), "pretenddetector"));
    e.source = folder.path() + "/el.cpp";
    (void)gps::os::WriteFileAtomic(e.source, "gps::elem::foundObjects(b);");
    GPS_CHECK(Contains(gps::forge::ShowLaunch(e),
                       "videoconvert ! pretenddetector ! el ! "));
  }
  Fake f;
  const Trial none = gps::forge::Try(f.engine, Element(Archetype::kSink), {});
  GPS_CHECK(Contains(none.why, "video picture") && f.launch.empty());
}

void Pictures() {
  std::puts("-- before and after");
  Fake f;
  auto spec = Element(Archetype::kVideoFilter);
  f.before = Frame("\x64\x0a\x0a\xff") + Frame("\x64\x0a\x0a\xff");
  f.after = Frame(std::string("\0\x0a\x0a\xff", 4)) +
            Frame("\x64\x0a\x0b\xff");  // the second: only a rounding
  const Trial t = gps::forge::Try(f.engine, spec, {});
  GPS_CHECK_EQ(t.why, std::string());
  GPS_CHECK(t.before.size() == 2 && t.after.size() == 2);
  GPS_CHECK(t.changed_percent > 49.9 && t.changed_percent < 50.1);
  const std::string summary = gps::forge::Summary(t);
  GPS_CHECK_EQ(summary, std::string("50% of the picture changed. On average "
                                    "red went from 100 to 50, blue went from "
                                    "10 to 11 (0 is none, 255 is full)"));
  const gps::os::TempFolder folder("gps-trial-test");
  const auto reply = gps::forge::ReplyTo(t, "el", folder.path());
  GPS_CHECK_EQ(reply.frames_out, 2);
  GPS_CHECK_EQ(reply.files.size(), 2U);
  const auto ppm = gps::os::ReadFile(folder.path() + "/el-after.ppm");
  GPS_CHECK(ppm && ppm->size() ==
                       std::string("P6\n320 240\n255\n").size() + kPixels * 3);

  f.after = f.before;
  GPS_CHECK_EQ(gps::forge::Summary(gps::forge::Try(f.engine, spec, {})),
               std::string("Nothing changed: the picture is as it came"));
  {  // what was found is not real, and that is said
    const gps::os::TempFolder made("gps-trial-test");
    auto finds = spec;
    finds.source = made.path() + "/el.cpp";
    (void)gps::os::WriteFileAtomic(finds.source, "foundObjects(b);");
    const std::string told =
        gps::forge::Summary(gps::forge::Try(f.engine, finds, {}));
    GPS_CHECK(told.starts_with("Nothing changed") &&
              Contains(told, "pretend detector"));
  }
  f.after = "";
  GPS_CHECK_EQ(gps::forge::Summary(gps::forge::Try(f.engine, spec, {})),
               std::string("No picture came out of it"));

  std::puts("-- a source has no before");
  f.after = Frame("\x01\x02\x03\xff");
  const Trial made = gps::forge::Try(f.engine, Element(Archetype::kSource), {});
  GPS_CHECK(made.before.empty() && made.after.size() == 1);
  GPS_CHECK(!Contains(f.launch, "videotestsrc"));
  GPS_CHECK_EQ(gps::forge::Summary(made),
               std::string("Pictures that came out of it: 1"));
}

void Failures() {
  std::puts("-- why not");
  Fake f;
  auto spec = Element(Archetype::kVideoFilter);
  f.result.end = engine::RunResult::End::kError;
  f.result.message = "el: no";
  GPS_CHECK_EQ(gps::forge::Try(f.engine, spec, {}).why, std::string("el: no"));
  f.result.end = engine::RunResult::End::kTimeout;
  GPS_CHECK(Contains(gps::forge::Try(f.engine, spec, {}).why, "15 s"));
  spec.state = gps::forge::State::kOutdated;
  GPS_CHECK(Contains(gps::forge::Try(f.engine, spec, {}).why, "Build and"));
  spec.state = gps::forge::State::kBuilt;
  f.engine.on_import = nullptr;
  const auto reply =
      gps::forge::ReplyTo(gps::forge::Try(f.engine, spec, {}), "el");
  GPS_CHECK_EQ(reply.status, std::string("error"));
  GPS_CHECK(Contains(reply.message, "fake"));
}

}  // namespace

int main() {
  Kinds();
  Pictures();
  Failures();
  return gps::testing::Finish("trial_test");
}
