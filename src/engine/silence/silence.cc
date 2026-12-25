// silence.cc – see silence.h.
// SPDX-License-Identifier: MIT
#include "engine/silence/silence.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "engine/api/api.h"
#include "engine/policy/policy.h"
#include "gst/pipeline/pipeline.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/clock/clock.h"

namespace gps::engine {
namespace {

using Element = model::Plan::Element;

// What to ask about a source, or about several of its kind.
struct Question {
  std::string_view one, several;
  bool operator==(const Question&) const = default;
};
constexpr Question kCamera{
    " Is the camera on, and is its address right?",
    " Are the cameras on, and are their addresses right?"};
constexpr Question kNetwork{
    " Does the other side send, and are the address and the port right?",
    " Do the other sides send, and are the addresses and the ports right?"};
constexpr Question kDevice{
    " Is the device connected, and does no other program use it?",
    " Are the devices connected, and does no other program use them?"};
constexpr Question kNone{"", ""};

Question QuestionFor(const Element& e, const model::FactoryEntry* factory) {
  // The address tells more than the class: rtmpsrc's class says "File".
  bool address = false;
  for (const auto& [name, value] : e.props) {
    if (value.find("://") == std::string::npos) continue;
    if (value.starts_with("rtsp")) return kCamera;
    address = address || !value.starts_with("file:");
  }
  const std::string_view klass = factory ? factory->klass : std::string_view();
  if (address || klass.find("Network") != klass.npos) return kNetwork;
  if (klass == "Source/Video" || klass == "Source/Audio") return kDevice;
  return kNone;
}

// "a", "a and b", "a, b and c".
std::string Names(const std::vector<std::string>& names) {
  std::string out;
  for (std::size_t i = 0; i < names.size(); ++i) {
    if (i > 0) out += i + 1 == names.size() ? " and " : ", ";
    out += names[i];
  }
  return out;
}

// The sources first, each other element after those that lead to it.
std::vector<const Element*> WithTheStream(const model::Plan& plan) {
  std::vector<const Element*> order;
  std::set<std::string> done;
  while (order.size() < plan.elements.size()) {
    const std::size_t before = order.size();
    for (const Element& e : plan.elements) {
      const bool ready =
          !done.contains(e.name) &&
          std::ranges::none_of(plan.links, [&](const model::Plan::Link& l) {
            return l.sink.element == e.name && !done.contains(l.src.element);
          });
      if (ready) order.push_back(&e);
    }
    if (order.size() == before) break;  // a loop
    for (std::size_t i = before; i < order.size(); ++i) {
      done.insert(order[i]->name);
    }
  }
  return order;
}

// What came through an element's pads.
struct Passed {
  const gst::PadState* in = nullptr;      // an input something came in at
  const gst::PadState* silent = nullptr;  // an output nothing came out of
  bool out = false;                       // something came out of another
};

Passed PassedOf(const std::string& element,
                const std::vector<gst::PadState>& pads) {
  Passed p;
  for (const gst::PadState& pad : pads) {
    if (pad.element != element) continue;
    if (!pad.is_src) {
      if (pad.passed > 0 && !p.in) p.in = &pad;
    } else if (pad.passed > 0) {
      p.out = true;
    } else if ((pad.linked || pad.temporary_end) && !p.silent) {
      p.silent = &pad;
    }
  }
  return p;
}

std::string Data(const std::string& caps) {
  if (caps.starts_with("video/") || caps.starts_with("image/")) {
    return "pictures";
  }
  return caps.starts_with("audio/") ? "sound" : "data";
}

// An encoder that looks far ahead gives its first picture after dozens. Behind
// a tee nothing more comes by then: the other branch is full, and waits for it.
bool LooksAhead(const Element& e) {
  return (e.factory == "x264enc" || e.factory == "x265enc") &&
         !e.props.contains("tune");
}

// A closed valve lets nothing out because it was told to.
bool Shut(const Element& e) {
  const auto drop = e.props.find("drop");
  return e.factory == "valve" && drop != e.props.end() &&
         drop->second != "false";
}

// The element before it whose stream goes more than one way, "": none does.
std::string ForkBefore(const model::Plan& plan, std::string element) {
  for (std::size_t steps = 0; steps < plan.links.size(); ++steps) {
    const auto in = std::ranges::find(
        plan.links, element,
        [](const model::Plan::Link& l) { return l.sink.element; });
    if (in == plan.links.end()) return "";
    element = in->src.element;
    if (std::ranges::count(plan.links, element,
                           [](const auto& l) { return l.src.element; }) > 1) {
      return element;
    }
  }
  return "";
}

// Whether what comes out of `from` goes into `to`, however far on.
bool LeadsTo(const model::Plan& plan, const std::string& from,
             const std::string& to) {
  std::set<std::string> reached{from};
  for (bool more = true; more;) {
    more = false;
    for (const model::Plan::Link& l : plan.links) {
      if (reached.contains(l.src.element) &&
          reached.insert(l.sink.element).second) {
        more = true;
      }
    }
  }
  return reached.contains(to);
}

Silence QueueMissing(const std::vector<model::SrcPadKey>& branches) {
  const std::string& fork = branches.front().element;
  return {fork,
          "A queue is missing: the branches after " + fork +
              " wait for each other. Put a queue at the beginning of each.",
          branches};
}

// Sources of the same kind share a sentence and its question.
struct Sources {
  Question question;
  std::vector<std::string> names;
};

std::string SourcesText(const std::vector<Sources>& kinds,
                        const std::string& time) {  // "in 3 s"
  std::string text;
  for (const Sources& s : kinds) {
    if (!text.empty()) text += " ";
    text += "Nothing came from " + Names(s.names) + " " + time + ".";
    text += s.names.size() > 1 ? s.question.several : s.question.one;
  }
  return text;
}

}  // namespace

Silence SilenceOf(const model::Plan& plan,
                  const std::vector<gst::PadState>& pads,
                  const std::vector<model::FactoryEntry>& factories,
                  std::int64_t waited_ms, bool ended) {
  const std::string time = os::InWords(static_cast<double>(waited_ms));
  const std::vector<const Element*> order = WithTheStream(plan);

  Silence unfed;  // the first with an input nothing is linked to
  std::vector<Sources> kinds;
  std::string first;
  for (const Element* e : order) {
    const bool fed = std::ranges::any_of(
        plan.links,
        [e](const model::Plan::Link& l) { return l.sink.element == e->name; });
    if (fed || PassedOf(e->name, pads).out) continue;
    const auto known =
        std::ranges::find(factories, e->factory, &model::FactoryEntry::factory);
    const model::FactoryEntry* factory =
        known == factories.end() ? nullptr : &*known;
    if (factory && !factory->is_source) {
      if (unfed.element.empty()) {
        unfed = {e->name, "Nothing can come into " + e->name +
                              ": its input has no link. Link a source to it."};
      }
      continue;
    }
    if (first.empty()) first = e->name;
    const Question question = QuestionFor(*e, factory);
    auto kind = std::ranges::find(kinds, question, &Sources::question);
    if (kind == kinds.end()) kind = kinds.insert(kind, {question, {}});
    kind->names.push_back(e->name);
  }
  if (!kinds.empty()) {
    return {first, SourcesText(kinds, ended ? "before its end" : "in " + time)};
  }
  if (!unfed.element.empty()) return unfed;

  const std::vector<model::SrcPadKey> unqueued = policy::UnqueuedBranches(plan);
  for (const Element* e : order) {
    const Passed passed = PassedOf(e->name, pads);
    if (!passed.in || !passed.silent) continue;
    // The fork itself may have let something out at each output: one branch is
    // full, and what comes after another waits for more.
    if (!unqueued.empty() && LeadsTo(plan, unqueued.front().element, e->name)) {
      return QueueMissing(unqueued);
    }
    if (const std::string fork = ForkBefore(plan, e->name);
        !fork.empty() && LooksAhead(*e)) {
      return {e->name, e->name +
                           " wants dozens of pictures before it gives the "
                           "first, and the other branch of " +
                           fork +
                           " cannot wait for it. Set its tune to zerolatency."};
    }
    const std::string data = Data(passed.in->caps);
    if (passed.out) {
      return {e->name, e->name + " took " + data + " in but let none out at " +
                           passed.silent->pad + " in " + time +
                           ". What came in may hold nothing for that output."};
    }
    return {e->name,
            e->name + " took " + data + " in but let none out in " + time +
                (e->factory == "nvinfer"
                     ? ". The first time it makes its model ready for this "
                       "computer; that can take minutes."
                     : ". Look at its properties.")};
  }
  if (!unqueued.empty()) return QueueMissing(unqueued);
  return {"",
          "Every element let something through, but the pipeline was not "
          "ready to play in " +
              time + ". The log may say what it waits for."};
}

std::optional<Silence> PartOf(
    const model::Plan& plan, const std::vector<gst::PadState>& pads,
    const std::vector<model::FactoryEntry>& factories) {
  const bool sourced = std::ranges::any_of(plan.elements, [&](const auto& e) {
    const auto known =
        std::ranges::find(factories, e.factory, &model::FactoryEntry::factory);
    return known == factories.end() || known->is_source;
  });
  if (sourced) return std::nullopt;

  std::vector<std::string> in, out;
  for (const Element& e : plan.elements) {
    const std::size_t before = in.size();
    // A link from an output that comes with the stream is not made yet.
    const auto fed = [&](const std::string& pad) {
      return std::ranges::any_of(plan.links, [&](const model::Plan::Link& l) {
        return l.sink.element == e.name && (pad.empty() || l.sink.name == pad);
      });
    };
    for (const gst::PadState& pad : pads) {
      if (pad.element != e.name || pad.linked) continue;
      if (!pad.is_src && fed(pad.identity)) continue;
      (pad.is_src ? out : in).push_back(e.name + "." + pad.pad);
    }
    // A mixer makes an input when one is asked for.
    if (!fed("") && in.size() == before) in.push_back(e.name);
  }
  // A queue for a free output can stand where the part is used.
  if (const auto unqueued = policy::UnqueuedBranches(plan);
      !unqueued.empty() && out.empty()) {
    return QueueMissing(unqueued);
  }
  return Silence{
      "", "This is a part: " + Names(in) + (in.size() > 1 ? " are" : " is") +
              " free for what comes in" +
              (out.empty() ? "" : ", " + Names(out) + " for what goes out") +
              ". To play it, link a source to it, where pictures or sound come "
              "from. As it is, it can be an element of its own "
              "(GPS_PIPELINE_PATH) or be fed by a program (gps-ship)."};
}

std::optional<std::int64_t> SilenceWatch::Waited(const MetricsSample& sample) {
  const double now = sample.elapsed_ms;
  if (began_ms_ < 0) began_ms_ = moved_ms_ = now;
  for (const ElementMetrics& m : sample.elements) {
    Seen& seen = seen_[m.element];
    if (m.input_buffers > 0 && seen.first_in_ms < 0) seen.first_in_ms = now;
    seen.out = seen.out || m.output_buffers > 0;
    if (m.input_buffers + m.output_buffers > 0) moved_ms_ = now;
  }
  const auto long_since = [now](double ms) {
    return now - ms >= static_cast<double>(policy::kTellSilenceMs);
  };
  bool tell = false;
  for (const Element& e : plan_.elements) {
    const Seen& seen = seen_[e.name];
    bool fed = false, leads_on = false;
    for (const model::Plan::Link& l : plan_.links) {
      fed = fed || l.sink.element == e.name;
      leads_on = leads_on || l.src.element == e.name;
    }
    if (leads_on && !fed) {
      tell = tell || (!seen.out && long_since(began_ms_));
    } else if (leads_on) {
      tell = tell || (!seen.out && seen.first_in_ms >= 0 &&
                      long_since(seen.first_in_ms) && !Shut(e));
    } else if (fed && seen.first_in_ms < 0) {  // an end nothing came to
      tell = tell || long_since(moved_ms_);
    }
  }
  if (!tell) return std::nullopt;
  return static_cast<std::int64_t>(now - began_ms_);
}

}  // namespace gps::engine
