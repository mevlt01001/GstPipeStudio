// trial.cc – see trial.h.
// SPDX-License-Identifier: MIT
#include "forge/trial/trial.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "engine/policy/policy.h"
#include "forge/spec/spec.h"
#include "forge/store/store.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "wire/wire.h"

namespace gps::forge {
namespace {

constexpr int kFrames = 40;
constexpr int kStep = kTrialWidth / kFrames;  // pixels a frame: once round
constexpr std::int64_t kTimeoutMs = 15'000;   // an element that hangs
constexpr std::size_t kFrameBytes =
    static_cast<std::size_t>(kTrialWidth) * kTrialHeight * 4;
// What it says is found is there for whoever asks; others do not notice.
constexpr const char* kDetector = "pretenddetector ! ";
constexpr int kSame = 2;  // a conversion there and back may be this far off

bool Fits(const Port& port) {  // raw video goes through it
  return port.caps == Caps::kVideoRaw || port.caps == Caps::kAny;
}

std::string Picture() {
  return "video/x-raw,format=RGBA,width=" + std::to_string(kTrialWidth) +
         ",height=" + std::to_string(kTrialHeight);
}

std::string TrialLaunch(const Spec& spec, const std::string& before,
                        const std::string& after) {
  const std::string fit = "videoconvert ! videoscale ! ";
  const std::string end =
      " ! " + fit + Picture() + " ! filesink location=\"" + after + "\"";
  if (!Has(spec, Direction::kSink)) {
    // eos-after counts the one it ends at.
    return spec.id + " ! identity eos-after=" + std::to_string(kFrames + 1) +
           end;
  }
  return TestPicture() + " num-buffers=" + std::to_string(kFrames) + " ! " +
         Picture() + ",framerate=" + std::to_string(kTrialFps) +
         "/1 ! tee name=t " + "t. ! queue ! filesink location=\"" + before +
         "\" t. ! queue ! " + fit + kDetector + spec.id + end;
}

class Listener : public engine::RunObserver {
 public:
  void Log(const std::string& line) override {
    const std::scoped_lock lock(mutex_);
    lines_.push_back(line);
  }
  void Finished(const engine::RunResult& /*result*/) override {}
  std::vector<std::string> Take() {
    const std::scoped_lock lock(mutex_);
    return std::move(lines_);
  }

 private:
  std::mutex mutex_;
  std::vector<std::string> lines_;
};

std::vector<std::string> FramesIn(const std::string& path) {
  const std::string all = os::ReadFile(path).value_or("");
  std::vector<std::string> frames;
  for (std::size_t at = 0; at + kFrameBytes <= all.size(); at += kFrameBytes) {
    frames.push_back(all.substr(at, kFrameBytes));
  }
  return frames;
}

int Channel(const std::string& frame, std::size_t at) {
  return static_cast<unsigned char>(frame[at]);
}

std::array<double, 3> MeanOf(const std::vector<std::string>& frames) {
  std::array<double, 3> sum{};
  for (const std::string& f : frames) {
    for (std::size_t i = 0; i < f.size(); i += 4) {
      for (std::size_t c = 0; c < 3; ++c) sum.at(c) += Channel(f, i + c);
    }
  }
  const double pixels =
      static_cast<double>(frames.size()) * kTrialWidth * kTrialHeight;
  for (double& s : sum) s = pixels > 0 ? s / pixels : 0;
  return sum;
}

double ChangedPercent(const std::vector<std::string>& before,
                      const std::vector<std::string>& after) {
  const std::size_t both = std::min(before.size(), after.size());
  double changed = 0;
  for (std::size_t n = 0; n < both; ++n) {
    for (std::size_t i = 0; i < kFrameBytes; i += 4) {
      bool same = true;
      for (std::size_t c = 0; c < 4; ++c) {
        same = same && std::abs(Channel(before[n], i + c) -
                                Channel(after[n], i + c)) <= kSame;
      }
      if (!same) ++changed;
    }
  }
  return both == 0
             ? 0
             : 100 * changed /
                   (static_cast<double>(both) * kTrialWidth * kTrialHeight);
}

std::string PpmOf(const std::string& frame) {
  std::string ppm = "P6\n" + std::to_string(kTrialWidth) + " " +
                    std::to_string(kTrialHeight) + "\n255\n";
  for (std::size_t i = 0; i + 4 <= frame.size(); i += 4) {
    ppm.append(frame, i, 3);
  }
  return ppm;
}

// Writes the middle frame; its file, or none when it could not be.
std::optional<std::string> Saved(const std::vector<std::string>& frames,
                                 const std::string& path) {
  if (frames.empty() ||
      os::WriteFileAtomic(path, PpmOf(frames[frames.size() / 2]))) {
    return std::nullopt;
  }
  return path;
}

std::string Whole(double value) { return std::to_string(std::lround(value)); }

// It works on what a detector found, be it written as blocks or as C++.
bool Finds(const Entry& element) {
  return os::ReadFile(element.source).value_or("").find("foundObjects(") !=
         std::string::npos;
}

std::string WhyEnded(const engine::RunResult& result, bool stopped) {
  if (stopped) return "Stopped";
  if (result.end == engine::RunResult::End::kEos) return "";
  if (result.end == engine::RunResult::End::kTimeout) {
    return "It did not come to its end in " +
           std::to_string(kTimeoutMs / 1000) +
           " s: does its work wait or go round for ever?";
  }
  return result.message.empty() ? "It could not be played" : result.message;
}

}  // namespace

std::optional<std::string> WhyNoTrial(const Spec& spec) {
  const Archetype kind = Resolved(spec);
  const bool one_way =
      spec.ports.size() == (Has(spec, Direction::kSink) ? std::size_t{2} : 1);
  if (kind == Archetype::kSink || kind == Archetype::kGeneralElement ||
      !one_way || !Has(spec, Direction::kSrc) ||
      !std::all_of(spec.ports.begin(), spec.ports.end(), Fits)) {
    return "Only an element that makes or changes a video picture can be "
           "tried on one";
  }
  return std::nullopt;
}

Trial Try(engine::Runner& engine, const Entry& element,
          const std::function<bool()>& stop) {
  const Spec& spec = element.spec;
  Trial trial;
  if (const auto why = WhyNoTrial(spec)) {
    trial.why = *why;
    return trial;
  }
  if (element.installed != Installed::kCurrent ||
      (!element.binary_only && element.state != State::kBuilt)) {
    trial.why = "Build and install " + spec.id +
                " first: what is installed "
                "is not what its file says";
    return trial;
  }
  trial.pretended = Finds(element);
  const os::TempFolder folder("gps-trial");
  const std::string before = folder.path() + "/before.raw";
  const std::string after = folder.path() + "/after.raw";
  const auto made =
      engine.Import(TrialLaunch(spec, before, after), 0, engine::CancelToken{});
  if (const auto* why = std::get_if<std::string>(&made)) {
    trial.why = "It cannot be put in a pipeline: " + *why;
    return trial;
  }
  auto listener = std::make_shared<Listener>();
  engine::RunOptions options;
  options.timeout_ms = kTimeoutMs;
  bool stopped = false;
  engine::RunHandle run =
      engine.Run(std::get<model::Imported>(made).plan, {}, options, listener);
  const engine::RunResult result = run.WaitUntil(
      [&] {
        stopped = stopped || (stop && stop());
        return stopped;
      },
      engine::policy::kStopPollMs);
  trial.lines = listener->Take();
  trial.why = WhyEnded(result, stopped);
  if (!trial.why.empty()) return trial;
  trial.before = FramesIn(before);
  trial.after = FramesIn(after);
  trial.mean_before = MeanOf(trial.before);
  trial.mean_after = MeanOf(trial.after);
  trial.changed_percent = ChangedPercent(trial.before, trial.after);
  return trial;
}

namespace {

std::string Told(const Trial& trial) {
  if (trial.after.empty()) return "No picture came out of it";
  if (trial.before.empty()) {
    return "Pictures that came out of it: " +
           std::to_string(trial.after.size());
  }
  if (trial.changed_percent == 0) {
    return "Nothing changed: the picture is as it came";
  }
  std::string text =
      (trial.changed_percent < 1 ? "Less than 1"
                                 : Whole(trial.changed_percent)) +
      "% of the picture changed";
  const std::array<const char*, 3> names{"red", "green", "blue"};
  std::string means;
  for (std::size_t c = 0; c < names.size(); ++c) {
    const std::string was = Whole(trial.mean_before.at(c));
    const std::string is = Whole(trial.mean_after.at(c));
    if (was == is) continue;
    means += (means.empty() ? "" : ", ") + std::string(names.at(c)) +
             " went from " + was + " to " + is;
  }
  if (!means.empty()) {
    text += ". On average " + means + " (0 is none, 255 is full)";
  }
  if (trial.after.size() < trial.before.size()) {
    text += "; " + std::to_string(trial.after.size()) + " of " +
            std::to_string(trial.before.size()) + " pictures came out";
  }
  return text;
}

}  // namespace

std::string Summary(const Trial& trial) {
  if (!trial.why.empty()) return trial.why;
  return Told(trial) +
         (trial.pretended
              ? ". Nothing real was found in the test picture: a pretend "
                "detector says that two persons and a car move through it"
              : "");
}

wire::ElementTrial ReplyTo(const Trial& trial, const std::string& id,
                           const std::string& folder) {
  wire::ElementTrial reply;
  reply.status = trial.why.empty() ? "ok" : "error";
  reply.message = trial.why;
  reply.id = id;
  reply.summary = Summary(trial);
  reply.frames_in = static_cast<int>(trial.before.size());
  reply.frames_out = static_cast<int>(trial.after.size());
  reply.changed_percent = trial.changed_percent;
  reply.mean_before = {trial.mean_before.begin(), trial.mean_before.end()};
  reply.mean_after = {trial.mean_after.begin(), trial.mean_after.end()};
  if (folder.empty()) return reply;
  for (const auto& [frames, name] :
       {std::pair{&trial.before, "before"}, {&trial.after, "after"}}) {
    std::string path = folder + "/" + id;
    path += std::string("-") + name + ".ppm";
    if (auto file = Saved(*frames, path)) reply.files.push_back(*file);
  }
  return reply;
}

std::string TestPicture() {
  return "videotestsrc horizontal-speed=" + std::to_string(kStep);
}

std::string ShowLaunch(const Entry& element) {
  const Spec& spec = element.spec;
  if (WhyNoTrial(spec)) return "";
  const bool finds = Finds(element);
  return (Has(spec, Direction::kSink)
              ? TestPicture() + " ! videoconvert ! " + (finds ? kDetector : "")
              : "") +
         spec.id + " ! videoconvert ! autovideosink";
}

}  // namespace gps::forge
