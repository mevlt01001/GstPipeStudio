// explain_real_test.cc – the sentences for pipelines that really play, and that
// the edit one of them offers helps. An identity that sleeps is the slow
// element; the source is live and gives 30 pictures a second.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "engine/explain/explain.h"
#include "engine/local/local.h"
#include "gst/base/init.h"
#include "model/plan/plan.h"
#include "testing/check.h"

namespace engine = gps::engine;
using gps::model::Plan;
using Kind = engine::Explanation::Kind;

namespace {

// Each leads to the next; "slow=identity 20" sleeps 20 ms for every picture.
Plan Chain(const std::vector<std::string>& elements) {
  Plan plan;
  for (const std::string& text : elements) {
    const std::size_t is = text.find('=');
    const std::size_t space = text.find(' ');
    Plan::Element e{
        text.substr(0, is), text.substr(is + 1, space - is - 1), {}, {}};
    if (e.factory == "videotestsrc") e.props["is-live"] = "true";
    if (e.factory == "fakesink") e.props["sync"] = "false";
    if (space != std::string::npos) {
      const std::string value = text.substr(space + 1);
      if (e.factory == "identity") {
        e.props["sleep-time"] = value + "000";
      } else {
        e.props = {{"leaky", "downstream"}, {"max-size-buffers", value}};
      }
    }
    if (!plan.elements.empty()) {
      plan.links.push_back(
          {{plan.elements.back().name, "src", -1}, {e.name, "sink"}, "", {}});
    }
    plan.elements.push_back(std::move(e));
  }
  return plan;
}

class Listens : public engine::RunObserver {
 public:
  explicit Listens(const Plan& plan) : explainer_(plan) {}
  void Log(const std::string&) override {}
  void Sample(const engine::MetricsSample& sample) override {
    const std::lock_guard<std::mutex> lock(mutex_);
    explainer_.Add(sample);
  }
  void Finished(const engine::RunResult&) override {}
  engine::Explanation Said() {
    const std::lock_guard<std::mutex> lock(mutex_);
    return explainer_.Now().value_or(engine::Explanation{});
  }

 private:
  std::mutex mutex_;
  engine::Explainer explainer_;
};

// All at the same time: they sleep more than they work.
std::vector<engine::Explanation> Played(const std::vector<Plan>& plans) {
  engine::LocalEngine engine;
  engine::RunOptions options;
  options.measure = true;
  options.timeout_ms = 3500;
  std::vector<std::shared_ptr<Listens>> listen;
  std::vector<engine::RunHandle> runs;
  for (const Plan& plan : plans) {
    listen.push_back(std::make_shared<Listens>(plan));
    runs.push_back(engine.Run(plan, {}, options, listen.back()));
  }
  std::vector<engine::Explanation> said;
  for (std::size_t i = 0; i < runs.size(); ++i) {
    runs[i].WaitUntil([] { return false; }, 20);
    said.push_back(listen[i]->Said());
    std::printf("   %s | %s\n", said.back().what.c_str(),
                said.back().help.c_str());
  }
  return said;
}

}  // namespace

int main(int argc, char** argv) {
  std::string why;
  GPS_CHECK(gps::gst::Init(&argc, &argv, &why));
  const std::vector<Plan> plans = {
      Chain({"cam=videotestsrc", "easy=identity 4", "out=fakesink"}),
      Chain({"cam=videotestsrc", "slow=identity 80", "out=fakesink"}),
      Chain({"cam=videotestsrc", "q=queue 2", "slow=identity 80",
             "out=fakesink"}),
      Chain({"cam=videotestsrc", "one=identity 22", "two=identity 22",
             "out=fakesink"}),
  };
  const auto said = Played(plans);

  std::puts("-- it keeps up");
  GPS_CHECK(said[0].kind == Kind::kFine);
  GPS_CHECK(said[0].what.find("The busiest is easy") != std::string::npos);

  std::puts("-- one is too slow, without a queue and behind a leaky one");
  for (const int i : {1, 2}) {
    GPS_CHECK(said[i].kind == Kind::kTrouble && said[i].element == "slow");
    GPS_CHECK(said[i].what.find("at most 12 a second") != std::string::npos);
  }
  GPS_CHECK(said[2].what.find("q throws 1") != std::string::npos);

  std::puts("-- it waits on purpose: the edit offered helps");
  const auto* set = std::get_if<engine::SetProperty>(&said[1].remedy);
  GPS_CHECK(set != nullptr && set->element == "slow");
  if (set != nullptr) {
    Plan mended = plans[1];
    mended.elements[1].props[set->property] = set->value;
    GPS_CHECK(Played({mended})[0].kind == Kind::kFine);
  }

  std::puts("-- two are too slow together: the queue between them helps");
  GPS_CHECK(said[3].kind == Kind::kTrouble);
  GPS_CHECK(said[3].what.find("one and two cannot keep up") == 0);
  const auto* queue = std::get_if<engine::QueueAfter>(&said[3].remedy);
  GPS_CHECK(queue != nullptr && queue->pad.element == "one");
  const auto after =
      Played({Chain({"cam=videotestsrc", "one=identity 22", "q=queue",
                     "two=identity 22", "out=fakesink"})});
  GPS_CHECK(after[0].kind == Kind::kFine);
  return gps::testing::Finish("explain_real_test");
}
