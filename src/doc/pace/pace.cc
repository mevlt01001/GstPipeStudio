// pace.cc – see pace.h.
// SPDX-License-Identifier: MIT
#include "doc/pace/pace.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

#include "doc/trend/trend.h"

namespace gps::doc {
namespace {

constexpr double kEvenMs = 1000;  // numbers that jump cannot be read

// The mean of the last second; negative when nothing is known of it.
double Lately(const Trend& trend, const std::string& element, Metric metric) {
  const std::vector<Trend::Timed> all = trend.Series(element, metric);
  double sum = 0;
  int count = 0;
  for (auto it = all.rbegin();
       it != all.rend() && all.back().ms - it->ms < kEvenMs; ++it) {
    if (it->value < 0) continue;
    sum += it->value;
    ++count;
  }
  return count > 0 ? sum / count : -1;
}

struct Load {
  double works = -1;
  double waits = -1;  // a queue's pictures, not its work
  double rate = -1;

  double Share() const {
    return works < 0 || rate <= 0 ? -1 : std::min(works * rate / 1000, 1.0);
  }
};

Load LoadOf(const Trend& trend, const std::string& element) {
  Load load;
  const double out = Lately(trend, element, Metric::kOutputRate);
  load.rate = std::max(out, Lately(trend, element, Metric::kInputRate));
  load.waits = Lately(trend, element, Metric::kQueue);
  if (load.waits < 0) load.works = Lately(trend, element, Metric::kProcessing);
  return load;
}

// More to tell: the busier one, then the one that is known at all.
bool Before(const Load& a, const Load& b) {
  if (a.Share() != b.Share()) return a.Share() > b.Share();
  if (a.works != b.works) return a.works > b.works;
  return a.rate > b.rate;
}

Pace Told(const Load& load) {
  Pace pace;
  pace.works = load.waits >= 0 ? "waits " + Said(Metric::kQueue, load.waits)
                               : Said(Metric::kProcessing, load.works);
  if (pace.works.empty()) pace.works = "–";
  // Whole pictures: a tenth of one is noise.
  const double rate = load.rate < 10 ? load.rate : std::round(load.rate);
  pace.rate = Said(Metric::kOutputRate, rate);
  pace.share = load.Share();
  return pace;
}

}  // namespace

std::map<std::string, Pace> PacesOf(
    const Trend& trend, const std::map<std::string, std::string>& owners) {
  std::map<std::string, Load> boxes;
  for (const Row& row : trend.rows()) {
    const auto owner = owners.find(row.element);
    const std::string& box =
        owner == owners.end() ? row.element : owner->second;
    const Load load = LoadOf(trend, row.element);
    const auto [it, first] = boxes.try_emplace(box, load);
    if (!first && Before(load, it->second)) it->second = load;
  }
  std::map<std::string, Pace> paces;
  for (const auto& [box, load] : boxes) paces[box] = Told(load);
  return paces;
}

std::string PaceHelp() {
  return "Left: how long it works on one picture (or piece of sound).\n"
         "Right: how many pass in a second.\n"
         "The bar: how much of the time between two pictures it needs. Full "
         "means it cannot keep up, and the others wait for it.\n"
         "– means it is not known.";
}

}  // namespace gps::doc
