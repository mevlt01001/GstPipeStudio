// explain.h – what sets a running pipeline's pace, in a plain sentence.
// Secret: which measured numbers mean which trouble, how sure they must be
// before anything is said, and what helps against it. The numbers themselves
// are engine.metrics's.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_EXPLAIN_EXPLAIN_H_
#define GPS_ENGINE_EXPLAIN_EXPLAIN_H_

#include <deque>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"

namespace gps::engine {

// One edit of the pipeline that should help.
struct QueueAfter {
  model::SrcPadKey pad;  // the queue goes between it and what it leads to
  bool operator==(const QueueAfter&) const = default;
};
struct SetProperty {
  std::string element;
  std::string property;
  std::string value;
  bool operator==(const SetProperty&) const = default;
};
using Remedy = std::variant<std::monostate, QueueAfter, SetProperty>;

struct Explanation {
  enum class Kind {
    kFine,     // it keeps up
    kPace,     // nothing is lost; this is why it does not go faster
    kTrouble,  // pictures are lost, come late or do not come
  };
  Kind kind = Kind::kFine;
  std::string element;  // the one it is about; empty: none more than another
  std::string what;     // what happens, one or two sentences
  std::string help;     // what to do about it; empty: nothing
  Remedy remedy;        // the same as an edit, when one edit does it
  bool operator==(const Explanation&) const = default;
};

// Hears the samples of one run; it looks at the last few seconds.
class Explainer {
 public:
  explicit Explainer(model::Plan plan);
  void Add(const MetricsSample& sample);
  // nullopt: too early to say.
  std::optional<Explanation> Now() const;

 private:
  struct Seen {  // of one element since the run began, in the run's time
    double first_in_ms = -1;
    double last_out_ms = -1;
  };
  model::Plan plan_;
  double begin_ms_ = 0;  // where the first kept sample began
  double moved_ms_ = 0;  // when something last went through any element
  std::deque<MetricsSample> kept_;
  std::map<std::string, Seen> seen_;
};

}  // namespace gps::engine

#endif  // GPS_ENGINE_EXPLAIN_EXPLAIN_H_
