// explain.cc – see explain.h.
// SPDX-License-Identifier: MIT
#include "engine/explain/explain.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/api/api.h"
#include "model/plan/plan.h"

namespace gps::engine {
namespace {

constexpr double kWindowMs = 5000;  // what is looked at
constexpr double kSureMs = 2000;    // less says nothing yet
constexpr double kSilentMs = 5000;  // nothing for so long is told
constexpr double kAtLimit = 0.95;   // of its time a thread can work: no more
constexpr double kPressed = 0.8;    // enough when pictures wait for it or are
                                    // lost before it
constexpr double kFull = 0.9;       // of what a queue may hold
constexpr double kLost = 0.01;      // of the pictures; less is not worth a word
constexpr double kAlone = 0.7;      // one with this much of a thread's work is
                                    // the slow one, not the company
constexpr double kWorthwhile = 0.8;  // a queue is advised when what is left in
                                     // one thread is no more than this

bool Has(std::string_view text, std::initializer_list<std::string_view> any) {
  return std::ranges::any_of(any, [&](std::string_view word) {
    return text.find(word) != std::string_view::npos;
  });
}

// Its time from an input to an output is spent waiting for the other inputs or
// for the clock, not working.
bool Waits(const model::Plan::Element& e) {
  if (Has(e.factory, {"demux"})) return false;
  if (Has(e.factory, {"mux", "mixer", "compositor", "funnel", "selector",
                      "interleave", "clocksync"})) {
    return true;
  }
  const auto sync = e.props.find("sync");
  return e.factory == "identity" && sync != e.props.end() &&
         sync->second != "false";
}

// What goes through it, in one word.
std::string_view Thing(std::string_view factory) {
  return Has(factory, {"audio", "aac", "opus", "vorbis", "mp3", "flac", "speex",
                       "wav", "alsa", "pulse", "volume"})
             ? "piece of sound"
             : "picture";
}

// "48", "4.8": no more figures than anyone reads.
std::string Figure(double value) {
  if (value >= 9.95) return std::to_string(std::llround(value));
  const std::int64_t tenths = std::llround(value * 10);
  const std::string whole = std::to_string(tenths / 10);
  return tenths % 10 ? whole + "." + std::to_string(tenths % 10) : whole;
}

std::string Seconds(double ms) {
  return std::to_string(std::llround(ms / 1000)) + " seconds";
}

std::string Percent(double part) {
  return std::to_string(std::llround(100 * part)) + " %";
}

// A setting that makes an element faster; each was measured (1.20, a picture of
// 1080p or 720p). The first one that is not set yet is advised.
struct Setting {
  std::string_view factory;
  std::string_view property;
  std::string_view value;
  std::string_view enough;  // values that are as fast already, "|" around each
  std::string_view words;
};
constexpr std::array kSettings = {
    Setting{"x264enc", "speed-preset", "ultrafast", "|1|ultrafast|",
            "it then takes about a third of the time, and the video more room"},
    Setting{"x265enc", "speed-preset", "ultrafast", "|1|ultrafast|",
            "it then takes about a third of the time, and the video more room"},
    Setting{"vp8enc", "deadline", "1", "|1|", "it then works in real time"},
    Setting{"vp9enc", "cpu-used", "8", "|8|",
            "it then takes a fraction of the time, and the video more room"},
    Setting{"openh264enc", "complexity", "low", "|0|low|",
            "it then looks less far, and the video takes more room"},
    Setting{"videoconvert", "n-threads", "4", "|2|3|4|6|8|",
            "four threads then share its work"},
    Setting{"videoscale", "n-threads", "4", "|2|3|4|6|8|",
            "four threads then share its work"},
    Setting{"videoconvertscale", "n-threads", "4", "|2|3|4|6|8|",
            "four threads then share its work"},
    Setting{"nvinfer", "interval", "1", "|1|2|3|4|5|",
            "it then looks at every second picture"},
};

// ---- what the last seconds were like

struct Sum {
  std::uint64_t in = 0;
  std::uint64_t out = 0;
  std::uint64_t cycles = 0;
  std::uint64_t lost = 0;   // thrown away in a queue
  std::uint64_t late = 0;   // left out by a sink
  std::uint64_t shown = 0;  // and not left out
  double work_ms = 0;
  bool live = false;
  double full = -1;
  int in_thread = 0;
  int out_thread = 0;
};

// One thread's work, or that of an element with threads of its own.
struct Load {
  std::vector<std::string> elements;  // in the stream's order
  std::vector<double> work_ms;        // of each, in the whole time
  double share = 0;                   // of the time, 0 to 1
  bool own = false;                   // an element that hands on in a thread
                                      // of its own
};

class Look {
 public:
  Look(const model::Plan& plan, const std::deque<MetricsSample>& samples,
       double ms)
      : plan_(plan), ms_(ms) {
    for (const MetricsSample& s : samples) {
      for (const ElementMetrics& m : s.elements) {
        Sum& sum = sums_[m.element];
        sum.in += m.input_buffers;
        sum.out += m.output_buffers;
        sum.cycles += m.processing_cycles;
        if (m.lost_buffers > 0) sum.lost += m.lost_buffers;
        sum.late += m.qos_dropped;
        sum.shown += m.qos_processed;
        if (m.processing_ms > 0) {
          sum.work_ms += m.processing_ms * m.processing_cycles;
        }
        sum.live = sum.live || m.age_ms >= 0;
        if (m.queue_full >= 0) {
          sum.full = std::max(sum.full, 0.0) + m.queue_full / samples.size();
        }
        if (m.in_thread) sum.in_thread = m.in_thread;
        if (m.out_thread) sum.out_thread = m.out_thread;
      }
    }
  }

  bool live() const {
    return std::ranges::any_of(sums_,
                               [](const auto& s) { return s.second.live; });
  }
  const Sum& of(const std::string& element) const {
    static const Sum kNone;
    const auto it = sums_.find(element);
    return it == sums_.end() ? kNone : it->second;
  }
  double PerSecond(double count) const { return count * 1000 / ms_; }

  // The elements in the stream's order: each after those that lead to it.
  std::vector<std::string> Order() const {
    std::vector<std::string> order;
    std::set<std::string> done;
    while (order.size() < plan_.elements.size()) {
      const std::size_t before = order.size();
      for (const auto& e : plan_.elements) {
        const bool ready =
            !done.contains(e.name) &&
            std::ranges::none_of(plan_.links, [&](const auto& l) {
              return l.sink.element == e.name && !done.contains(l.src.element);
            });
        if (ready) order.push_back(e.name);
      }
      for (std::size_t i = before; i < order.size(); ++i) done.insert(order[i]);
      if (order.size() == before) break;  // a loop: a plan has none
    }
    return order;
  }

  // The busiest first.
  std::vector<Load> Loads() const {
    std::map<int, Load> threads;
    std::vector<Load> loads;
    for (const std::string& name : Order()) {
      const Sum& s = of(name);
      if (s.cycles == 0 || Waits(*plan_.Find(name))) continue;
      const bool own = s.in_thread != s.out_thread || s.in_thread == 0;
      Load& load = own ? loads.emplace_back() : threads[s.in_thread];
      load.own = own;
      load.elements.push_back(name);
      load.work_ms.push_back(s.work_ms);
      load.share += s.work_ms / ms_;
    }
    for (auto& [thread, load] : threads) loads.push_back(std::move(load));
    std::ranges::stable_sort(loads, std::ranges::greater{}, &Load::share);
    return loads;
  }

  // The queue pictures wait in before they come to it; empty: none.
  std::string QueueBefore(const std::string& element) const {
    std::string at = element;
    for (std::size_t steps = plan_.links.size(); steps > 0; --steps) {
      const auto link = std::ranges::find_if(
          plan_.links, [&](const auto& l) { return l.sink.element == at; });
      if (link == plan_.links.end()) return "";
      at = link->src.element;
      if (of(at).full >= 0) return at;
    }
    return "";
  }

  bool AtItsLimit(const Load& load) const {
    if (load.elements.empty()) return false;
    const std::string queue = QueueBefore(load.elements.front());
    const bool pressed =
        !queue.empty() && (of(queue).full >= kFull || Loses(of(queue)));
    if (load.share >= kPressed && (pressed || Late())) return true;
    // One with threads of its own may only wait for the clock or for a GPU; so
    // that is no proof while pictures come at a camera's pace.
    return load.share >= kAtLimit && (!load.own || (queue.empty() && !live()));
  }

  static bool Loses(const Sum& s) {
    return s.in > 0 && static_cast<double>(s.lost) / s.in > kLost;
  }
  static double LatePart(const Sum& s) {
    const double all = static_cast<double>(s.late) + s.shown;
    return all > 0 ? s.late / all : 0;
  }
  // The sink that leaves out most; empty: none does.
  std::string LateAt() const {
    std::string worst;
    for (const auto& e : plan_.elements) {
      const double part = LatePart(of(e.name));
      if (part > kLost && (worst.empty() || part > LatePart(of(worst)))) {
        worst = e.name;
      }
    }
    return worst;
  }
  bool Late() const { return !LateAt().empty(); }

  // Every element the stream comes to from this one.
  std::set<std::string> After(const std::string& element) const {
    std::set<std::string> after;
    std::vector<std::string> next = {element};
    while (!next.empty()) {
      const std::string at = std::move(next.back());
      next.pop_back();
      for (const auto& l : plan_.links) {
        if (l.src.element == at && after.insert(l.sink.element).second) {
          next.push_back(l.sink.element);
        }
      }
    }
    return after;
  }

 private:
  const model::Plan& plan_;
  double ms_;
  std::map<std::string, Sum> sums_;
};

// ---- what helps

struct Help {
  std::string words;
  Remedy remedy;
};

// A queue where the thread's work parts best; nullopt: it would not help much.
std::optional<Help> Part(const model::Plan& plan, const Look& look,
                         const Load& load, double pictures) {
  double all = 0;
  for (double ms : load.work_ms) all += ms;
  double best = kWorthwhile * all;
  const model::Plan::Link* at = nullptr;
  for (std::size_t i = 1; i < load.elements.size(); ++i) {
    const std::set<std::string> after = look.After(load.elements[i]);
    double behind = 0;
    for (std::size_t j = 0; j < load.elements.size(); ++j) {
      if (j == i || after.contains(load.elements[j])) behind += load.work_ms[j];
    }
    const double most = std::max(behind, all - behind);
    if (most >= best) continue;
    const model::Plan::Link* in = nullptr;
    int links = 0;
    for (const auto& l : plan.links) {
      if (l.sink.element != load.elements[i]) continue;
      in = &l;
      ++links;
    }
    if (links != 1) continue;
    best = most;
    at = in;
  }
  if (!at) return std::nullopt;
  return Help{"Put a queue between " + at->src.element + " and " +
                  at->sink.element +
                  ": both sides of it then work at the same time, and about " +
                  Figure(1000 * pictures / best) + " a second get through.",
              QueueAfter{at->src}};
}

Help Faster(const model::Plan::Element& e) {
  for (const Setting& s : kSettings) {
    if (s.factory != e.factory) continue;
    const auto now = e.props.find(std::string(s.property));
    if (now != e.props.end() &&
        s.enough.find("|" + now->second + "|") != std::string_view::npos) {
      continue;
    }
    return {"Set its " + std::string(s.property) + " to " +
                std::string(s.value) + ": " + std::string(s.words) + ".",
            SetProperty{e.name, std::string(s.property), std::string(s.value)}};
  }
  if (Thing(e.factory) != "picture") return {};
  if (Has(e.factory, {"avdec_"})) {
    return {
        "A decoder that uses the graphics card is faster; decodebin takes "
        "one when it is installed.",
        {}};
  }
  return {
      "Smaller pictures help: put a videoscale before it, with a smaller "
      "size on its link.",
      {}};
}

std::string Names(const std::vector<std::string>& names) {
  std::string text;
  for (std::size_t i = 0; i < names.size(); ++i) {
    if (i) text += i + 1 == names.size() ? " and " : ", ";
    text += names[i];
  }
  return text;
}

// ---- what is said

// The thread that can do no more.
Explanation Limited(const model::Plan& plan, const Look& look,
                    const Load& load) {
  double all = 0;
  std::size_t most = 0;
  for (std::size_t i = 0; i < load.work_ms.size(); ++i) {
    all += load.work_ms[i];
    if (load.work_ms[i] > load.work_ms[most]) most = i;
  }
  const std::string slowest = load.elements[most];
  const model::Plan::Element& e = *plan.Find(slowest);
  const double pictures = static_cast<double>(look.of(slowest).cycles);
  std::vector<std::string> heavy;  // those that matter
  for (std::size_t i = 0; i < load.elements.size(); ++i) {
    if (load.work_ms[i] >= 0.15 * all) heavy.push_back(load.elements[i]);
  }
  const bool alone = load.work_ms[most] >= kAlone * all || heavy.size() < 2;
  const double each_ms = (alone ? load.work_ms[most] : all) / pictures;

  Explanation said;
  said.element = slowest;
  const std::string queue = look.QueueBefore(load.elements.front());
  const bool loses = !queue.empty() && Look::Loses(look.of(queue));
  const std::string late = look.LateAt();
  said.kind = look.live() || loses || !late.empty()
                  ? Explanation::Kind::kTrouble
                  : Explanation::Kind::kPace;
  const bool trouble = said.kind == Explanation::Kind::kTrouble;
  const std::string who = alone ? slowest : Names(heavy);
  said.what = who +
              (trouble ? " cannot keep up: "
                       : (alone ? " sets the pace: " : " set the pace: ")) +
              (alone ? "it needs " : "they share a thread and need ") +
              Figure(each_ms) + " ms " + (alone ? "" : "together ") +
              "for each " + std::string(Thing(e.factory)) + ", so " +
              (trouble ? "at most " : "") + Figure(1000 / each_ms) +
              " a second get through.";
  if (loses) {
    said.what += " " + queue + " throws " +
                 Figure(look.PerSecond(look.of(queue).lost)) +
                 " a second away.";
  } else if (!late.empty()) {
    said.what += " " + late + " leaves out " +
                 Percent(Look::LatePart(look.of(late))) + " of them.";
  }
  std::optional<Help> help;
  if (!alone) help = Part(plan, look, load, pictures);
  if (!help) help = Faster(e);
  said.help = std::move(help->words);
  said.remedy = std::move(help->remedy);
  return said;
}

Explanation Fine(const model::Plan& plan, const std::vector<Load>& loads) {
  Explanation said;
  said.what = "It keeps up.";
  if (loads.empty()) return said;
  const Load& load = loads.front();
  const auto most = std::ranges::max_element(load.work_ms);
  const std::string& name =
      load.elements[static_cast<std::size_t>(most - load.work_ms.begin())];
  if (!plan.Find(name) || load.share < 0.01) return said;
  said.what += " The busiest is " + name + ": its thread works " +
               Percent(std::min(load.share, 1.0)) + " of the time.";
  return said;
}

}  // namespace

Explainer::Explainer(model::Plan plan) : plan_(std::move(plan)) {}

void Explainer::Add(const MetricsSample& sample) {
  for (const ElementMetrics& m : sample.elements) {
    Seen& seen = seen_[m.element];
    if (m.input_buffers && seen.first_in_ms < 0) {
      seen.first_in_ms = sample.elapsed_ms;
    }
    if (m.output_buffers) seen.last_out_ms = sample.elapsed_ms;
  }
  kept_.push_back(sample);
  while (kept_.size() > 1 &&
         kept_.back().elapsed_ms - kept_.front().elapsed_ms >= kWindowMs) {
    begin_ms_ = kept_.front().elapsed_ms;
    kept_.pop_front();
  }
}

std::optional<Explanation> Explainer::Now() const {
  if (kept_.empty()) return std::nullopt;
  const double now = kept_.back().elapsed_ms;
  const Look look(plan_, kept_, std::max(now - begin_ms_, 1.0));
  const auto trouble = [](const std::string& element, std::string what,
                          std::string help) {
    return Explanation{Explanation::Kind::kTrouble,
                       element,
                       std::move(what),
                       std::move(help),
                       {}};
  };

  // Nothing comes, or no longer.
  bool flows = false;
  for (const std::string& name : look.Order()) {
    const auto it = seen_.find(name);
    if (it == seen_.end()) continue;
    const Seen& seen = it->second;
    const auto leads = [&](bool out) {
      return std::ranges::any_of(plan_.links, [&](const auto& l) {
        return (out ? l.src.element : l.sink.element) == name;
      });
    };
    if (!leads(true)) {
      flows = flows || seen.first_in_ms >= 0;
      continue;
    }
    const model::Plan::Element& e = *plan_.Find(name);
    if (!leads(false)) {  // a source
      if (seen.last_out_ms < 0) {
        if (now < kSilentMs) return std::nullopt;
        return trouble(
            name, "Nothing has come from " + name + " in " + Seconds(now) + ".",
            Has(e.factory, {"rtsp", "http", "udp", "srt", "tcp"})
                ? "Is what sends it on, and is the address right?"
                : "");
      }
      if (look.live() && now - seen.last_out_ms >= kSilentMs) {
        return trouble(name,
                       "Nothing has come from " + name + " for " +
                           Seconds(now - seen.last_out_ms) + ".",
                       "");
      }
    } else if (seen.first_in_ms >= 0 && seen.last_out_ms < 0) {
      if (now - seen.first_in_ms < kSilentMs) return std::nullopt;
      const auto drop = e.props.find("drop");
      const bool shut = e.factory == "valve" && drop != e.props.end() &&
                        drop->second != "false";
      if (shut) continue;  // as it was set
      return trouble(
          name,
          name + " takes " + std::string(Thing(e.factory)) +
              "s in and has let nothing out for " +
              Seconds(now - seen.first_in_ms) + ".",
          e.factory == "nvinfer"
              ? "The first time it makes its model ready for this computer; "
                "that can take minutes."
              : "");
    }
  }
  if (!flows || now - begin_ms_ < kSureMs) return std::nullopt;

  const std::vector<Load> loads = look.Loads();
  for (const Load& load : loads) {
    if (look.AtItsLimit(load)) return Limited(plan_, look, load);
  }
  // Lost, though nothing measured is at its limit.
  for (const std::string& name : look.Order()) {
    const Sum& s = look.of(name);
    if (!Look::Loses(s)) continue;
    return trouble(name,
                   name + " throws away " + Figure(look.PerSecond(s.lost)) +
                       " of " + Figure(look.PerSecond(s.in)) +
                       " a second: what comes after it takes too few.",
                   "When that happens only at times, a longer queue helps: "
                   "raise its max-size-buffers.");
  }
  if (const std::string late = look.LateAt(); !late.empty()) {
    Explanation said =
        trouble(late,
                late + " leaves out " + Percent(Look::LatePart(look.of(late))) +
                    " of the pictures: they come too late to be shown.",
                "When every picture matters more than the right moment, set "
                "its sync to false.");
    said.remedy = SetProperty{late, "sync", "false"};
    return said;
  }
  return Fine(plan_, loads);
}

}  // namespace gps::engine
