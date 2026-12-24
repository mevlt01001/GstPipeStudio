// write.cc – a plan as the command a person would type.
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "doc/launchsyntax/launchsyntax.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"

namespace gps::doc {
namespace {

using model::Plan;

bool Digit(char c) { return c >= '0' && c <= '9'; }
bool Letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool HasAny(std::string_view text, std::string_view chars) {
  return text.find_first_of(chars) != std::string_view::npos;
}

// ---- for the shell

bool Plain(std::string_view word) {
  return std::ranges::all_of(word, [](char c) {
    return Letter(c) || Digit(c) || static_cast<unsigned char>(c) >= 0x80 ||
           std::string_view("_@%+=:,./-").find(c) != std::string_view::npos;
  });
}

std::string SingleQuoted(std::string_view text) {
  std::string out = "'";
  for (const char c : text) {
    if (c == '\'') {
      out += "'\\''";
    } else {
      out += c;
    }
  }
  return out + "'";
}

// What follows "property=", so that the shell and GStreamer's parser behind it
// give the value back; nothing when no way of writing does.
std::optional<std::string> ValueWord(const std::string& value) {
  if (value.empty()) return "'\"\"'";
  if (Plain(value)) return value;
  if (!HasAny(value, "\"\\$`!\t\n\r\v\f")) return "\"" + value + "\"";
  std::string escaped;
  for (const char c : value) {
    if (c == '"' || c == '\\') escaped += '\\';
    escaped += c;
  }
  if (value.back() != '\\') return SingleQuoted("\"" + escaped + "\"");
  // GStreamer takes a \ before the closing quote for that quote's own: without
  // quotes then, where only a space is written for it by gst-launch-1.0.
  if (HasAny(value, "\t\n\r\v\f") ||
      (HasAny(value, "\"") && HasAny(value, " "))) {
    return std::nullopt;
  }
  return SingleQuoted(escaped);
}

// ---- caps

// Whether GStreamer takes the word for a text when no type stands before it.
bool ReadAsString(std::string_view word) {
  if (word.empty() || !Letter(word.front())) return false;
  std::string lower;
  for (const char c : word) {
    if (!Letter(c) && !Digit(c) && c != '-' && c != '_') return false;
    lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  static const std::set<std::string> kOther{
      "true", "false", "yes", "no", "t", "f", "inf", "nan", "infinity"};
  return !kOther.contains(lower);
}

bool ReadAsInt(std::string_view word) {
  if (word.starts_with('-')) word.remove_prefix(1);
  return !word.empty() && word.size() < 10 &&
         std::ranges::all_of(word, Digit) &&
         (word.size() == 1 || word.front() != '0');
}

bool ReadAsFraction(std::string_view word) {
  const std::size_t slash = word.find('/');
  return slash != std::string_view::npos && ReadAsInt(word.substr(0, slash)) &&
         ReadAsInt(word.substr(slash + 1));
}

// "video/x-raw, width=(int)640" as people write it: "video/x-raw,width=640".
// A type stays where GStreamer would guess another one.
std::string ShortCaps(std::string_view caps) {
  std::string text;
  bool quoted = false;
  for (std::size_t i = 0; i < caps.size(); ++i) {
    if (caps[i] == '"' && (i == 0 || caps[i - 1] != '\\')) quoted = !quoted;
    if (quoted || caps[i] != ' ') text += caps[i];
  }
  std::string out;
  for (std::size_t i = 0; i < text.size();) {
    out += text[i++];
    if (out.back() != '=' || i >= text.size() || text[i] != '(') continue;
    const std::size_t close = text.find(')', i);
    if (close == std::string::npos) continue;
    const std::string_view type =
        std::string_view(text).substr(i + 1, close - i - 1);
    const std::size_t end =
        std::min(text.find_first_of(",;", close), text.size());
    const std::string_view word =
        std::string_view(text).substr(close + 1, end - close - 1);
    if ((type == "int" && ReadAsInt(word)) ||
        (type == "fraction" && ReadAsFraction(word)) ||
        (type == "boolean" && (word == "true" || word == "false")) ||
        (type == "string" && ReadAsString(word))) {
      i = close + 1;
    }
  }
  return out;
}

// Whether the caps can stand between two "!" as they are.
bool StandAlone(std::string_view caps) {
  const std::size_t slash = caps.find('/');
  return slash != std::string_view::npos && slash > 0 &&
         slash + 1 < caps.size() &&
         (Letter(caps[slash + 1]) || Digit(caps[slash + 1])) &&
         std::ranges::all_of(
             caps.substr(0, slash),
             [](char c) { return Letter(c) || Digit(c) || c == '-'; }) &&
         !HasAny(caps, "!\\\t\n\r\v\f");
}

// ---- the pipeline

class Writer {
 public:
  explicit Writer(const Plan& plan) : plan_(plan) {
    for (std::size_t i = 0; i < plan.elements.size(); ++i) {
      number_[plan.elements[i].name] = i;
    }
    nodes_.resize(plan.elements.size());
    model::SinkNames sink_names;
    for (std::size_t l = 0; l < plan.links.size(); ++l) {
      sink_pads_.push_back(sink_names.Next(plan.links[l].sink));
      nodes_[number_[plan.links[l].src.element]].out.push_back(l);
      nodes_[number_[plan.links[l].sink.element]].in.push_back(l);
    }
    for (Node& node : nodes_) {
      std::ranges::stable_sort(node.out, {}, [&](std::size_t l) {
        const model::SrcPadKey& src = plan.links[l].src;
        return std::pair{src.template_name, src.ordinal};
      });
    }
    for (std::size_t l = 0; l < plan.links.size(); ++l) {
      into_name_.push_back(IntoName(l));
      from_pad_.push_back(FromPad(l));
    }
    GiveNames();
  }

  LaunchText Write() {
    for (std::size_t i = 0; i < nodes_.size(); ++i) {
      const std::vector<std::size_t>& in = nodes_[i].in;
      if (in.empty() || into_name_[in.front()]) Chain("", i);
    }
    if (!plan_.params.empty()) {
      std::string names;
      for (const Plan::Param& p : plan_.params) {
        names += (names.empty() ? "" : ", ") + p.name;
      }
      out_.left_out.push_back("the names of the run-time parameters (" + names +
                              "); their values are written");
    }
    if (chains_.empty()) return std::move(out_);
    out_.text = "gst-launch-1.0";
    for (const std::vector<std::string>& chain : chains_) {
      for (std::size_t i = 0; i < chain.size(); ++i) {
        // Where there are several, each one's first line stands out.
        out_.text += i == 0 || chains_.size() == 1 ? " \\\n  " : " \\\n    ";
        out_.text += chain[i];
      }
    }
    return std::move(out_);
  }

 private:
  struct Node {
    std::vector<std::size_t> in, out;  // links; out by their pads
    std::string name;                  // "" when nothing refers to it
  };

  const Plan::Element& ElementAt(const std::string& name) {
    return plan_.elements[number_[name]];
  }
  // DeepStream's stream muxer and demuxer give a pad only when asked for it by
  // its number.
  bool WantsNumber(const std::string& element) {
    return ElementAt(element).factory.starts_with("nv");
  }

  // Whether the link has to end in "mix.sink_1" instead of the element itself.
  bool IntoName(std::size_t l) {
    const Plan::Link& link = plan_.links[l];
    if (nodes_[number_[link.sink.element]].in.size() > 1) return true;
    if (!link.sink_pad_props.empty()) return true;
    if (link.sink.name == "sink_%u" && WantsNumber(link.sink.element)) {
      return true;
    }
    static const std::set<std::string> kFound{
        "sink",     "video_sink", "sink_%u", "sink_%d",
        "video_%u", "audio_%u",   "video",   "audio"};
    return !kFound.contains(link.sink.name);
  }

  // The src pad's name where it has to be said, "" where gst-launch takes the
  // right one.
  std::string FromPad(std::size_t l) {
    const model::SrcPadKey& src = plan_.links[l].src;
    if (src.ordinal < 0) {
      return src.template_name == "src" ? "" : src.template_name;
    }
    const std::vector<std::size_t>& all = nodes_[number_[src.element]].out;
    const std::string numbered = model::ExpandSlot(
        src.template_name, static_cast<unsigned>(src.ordinal));
    if (numbered.empty()) {
      if (!model::IsTemplateName(src.template_name)) return src.template_name;
      if (all.size() > 1) {
        out_.left_out.push_back("which pad of " + src.element +
                                " each link leaves (" + PadText(src) +
                                "): gst-launch-1.0 takes the first that fits");
      }
      return "";
    }
    if (WantsNumber(src.element)) return numbered;
    const std::map<std::string, int>& requested =
        ElementAt(src.element).request_src;
    if (requested.contains(src.template_name)) {
      // Asked for one after the other they are 0, 1, 2, …
      for (std::size_t i = 0; i < all.size(); ++i) {
        const model::SrcPadKey& other = plan_.links[all[i]].src;
        if (other.template_name != src.template_name ||
            other.ordinal != static_cast<int>(i)) {
          return numbered;
        }
      }
      return "";
    }
    const bool only =
        all.size() == 1 && src.ordinal == 0 &&
        (src.template_name == "src_%u" || src.template_name == "stream_%u");
    return only ? "" : numbered;
  }

  // The document's names for the elements that are referred to.
  void GiveNames() {
    std::set<std::string> factories, used;
    for (const Plan::Element& e : plan_.elements) factories.insert(e.factory);
    for (std::size_t i = 0; i < nodes_.size(); ++i) {
      Node& node = nodes_[i];
      const bool referred =
          std::ranges::any_of(node.in,
                              [&](std::size_t l) { return into_name_[l]; }) ||
          std::ranges::any_of(node.out, [&](std::size_t l) {
            return l != node.out.front() || !from_pad_[l].empty();
          });
      if (!referred) continue;
      std::string name;
      for (const char c : plan_.elements[i].name) {
        name += Letter(c) || Digit(c) || c == '_' || c == '-' ? c : '_';
      }
      if (name.empty() || name.front() == '-') name.insert(0, "_");
      // "tee0" is what gst-launch-1.0 calls a tee without a name.
      const std::size_t digits = name.find_last_not_of("0123456789") + 1;
      if (digits < name.size() && factories.contains(name.substr(0, digits))) {
        name.insert(digits, "_");
      }
      std::string free = name;
      for (int n = 2; !used.insert(free).second; ++n) {
        free = name + "_" + std::to_string(n);
      }
      node.name = free;
    }
  }

  void Set(std::string& words, const std::string& element,
           const std::string& property, const std::string& value) {
    if (const auto word = ValueWord(value)) {
      words += " " + property + "=" + *word;
    } else {
      out_.left_out.push_back(element + ": " + property +
                              ", its text cannot be written in a command");
    }
  }

  std::string ElementWords(std::size_t i) {
    const Plan::Element& e = plan_.elements[i];
    std::string words = e.factory;
    if (!nodes_[i].name.empty()) words += " name=" + nodes_[i].name;
    for (const auto& [name, value] : e.props) Set(words, e.name, name, value);
    for (const std::size_t l : nodes_[i].in) {
      for (const auto& [name, value] : plan_.links[l].sink_pad_props) {
        Set(words, e.name, sink_pads_[l] + "::" + name, value);
      }
    }
    return words;
  }

  std::string CapsWords(const std::string& element, const std::string& caps) {
    const std::string text = ShortCaps(caps);
    if (StandAlone(text)) return Plain(text) ? text : SingleQuoted(text);
    std::string words = "capsfilter";
    Set(words, element, "caps", caps);
    return words;
  }

  // From an element on to the end of its first branch; the other branches
  // follow. start: "tee. ! " or "".
  void Chain(const std::string& start, std::size_t i) {
    std::vector<std::string> lines;
    std::vector<std::size_t> branches;  // links
    std::string line = start;
    while (true) {
      line += ElementWords(i);
      const std::vector<std::size_t>& out = nodes_[i].out;
      for (const std::size_t l : out) {
        if (l != out.front() || !from_pad_[l].empty()) branches.push_back(l);
      }
      if (out.empty() || !from_pad_[out.front()].empty()) break;
      const auto next = Follow(out.front(), false, line, lines);
      if (!next) break;
      i = *next;
    }
    lines.push_back(line);
    chains_.push_back(std::move(lines));
    for (const std::size_t l : branches) Branch(l);
  }

  void Branch(std::size_t l) {
    const Plan::Link& link = plan_.links[l];
    const std::string from =
        nodes_[number_[link.src.element]].name + "." + from_pad_[l];
    std::vector<std::string> lines;
    std::string line = from;
    if (link.caps.empty() && !into_name_[l]) {
      Chain(from + " ! ", number_[link.sink.element]);
      return;
    }
    const auto next = Follow(l, true, line, lines);
    if (!next) {
      lines.push_back(line);
      chains_.push_back(std::move(lines));
      return;
    }
    const std::size_t at = chains_.size();
    Chain("", *next);
    chains_[at].insert(chains_[at].begin(), lines.begin(), lines.end());
  }

  // Writes the link behind line; starts: line is only "tee." yet. The element
  // it goes on with, on a new line, or nothing when it ends in a name.
  std::optional<std::size_t> Follow(std::size_t l, bool starts,
                                    std::string& line,
                                    std::vector<std::string>& lines) {
    const Plan::Link& link = plan_.links[l];
    if (!link.caps.empty()) {
      const std::string caps = CapsWords(link.src.element, link.caps);
      if (starts) {
        line += " ! " + caps;
      } else {
        lines.push_back(line + " !");
        line = caps;
      }
    }
    if (into_name_[l]) {
      line +=
          " ! " + nodes_[number_[link.sink.element]].name + "." + IntoPad(l);
      return std::nullopt;
    }
    lines.push_back(line + " !");
    line.clear();
    return number_[link.sink.element];
  }

  // mpegtsmux takes the number for the stream's id, so it chooses itself.
  std::string IntoPad(std::size_t l) const {
    const std::string& name = plan_.links[l].sink.name;
    return name == "sink_%d" ? "" : sink_pads_[l];
  }

  const Plan& plan_;
  std::map<std::string, std::size_t> number_;  // element -> its place
  std::vector<Node> nodes_;
  std::vector<std::string> sink_pads_;  // of each link, "sink_1"
  std::vector<bool> into_name_;
  std::vector<std::string> from_pad_;
  std::vector<std::vector<std::string>> chains_;  // their lines
  LaunchText out_;
};

}  // namespace

LaunchText LaunchOf(const Plan& plan) { return Writer(plan).Write(); }

}  // namespace gps::doc
