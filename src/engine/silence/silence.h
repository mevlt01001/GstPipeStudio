// silence.h – names what a check, or a run, waits for in vain.
// Secret: how it is found from what came through each pad, what to ask about
// each kind of source that says nothing, when a run in which something says
// nothing is asked about it, and what a pipeline without a source is good for.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_SILENCE_SILENCE_H_
#define GPS_ENGINE_SILENCE_SILENCE_H_

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "engine/api/api.h"
#include "gst/pipeline/pipeline.h"
#include "model/catalog/catalog.h"
#include "model/plan/plan.h"

namespace gps::engine {

// pads: read with Options::meter, after waiting waited_ms for the first
// buffers, or until its end came. factories: those this computer has.
Silence SilenceOf(const model::Plan& plan,
                  const std::vector<gst::PadState>& pads,
                  const std::vector<model::FactoryEntry>& factories,
                  std::int64_t waited_ms, bool ended = false);

// What is said of a plan in which no element is a source: it is a part, whose
// free pads are named; or, at an element, what will keep it from playing where
// it is used. nullopt: one is, and is to be waited for.
std::optional<Silence> PartOf(const model::Plan& plan,
                              const std::vector<gst::PadState>& pads,
                              const std::vector<model::FactoryEntry>& factories);

// Hears the samples of one run.
class SilenceWatch {
 public:
  explicit SilenceWatch(const model::Plan& plan) : plan_(plan) {}
  // How long the run has waited, when that is to be told: something has given
  // nothing since the run began, for policy::kTellSilenceMs. It asks SilenceOf
  // what.
  std::optional<std::int64_t> Waited(const MetricsSample& sample);

 private:
  struct Seen {
    double first_in_ms = -1;
    bool out = false;
  };
  const model::Plan& plan_;
  double began_ms_ = -1;  // the elements had started
  double moved_ms_ = 0;
  std::map<std::string, Seen> seen_;
};

}  // namespace gps::engine

#endif  // GPS_ENGINE_SILENCE_SILENCE_H_
