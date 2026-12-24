// read.cc – a description read word by word, as GStreamer's parser cuts it.
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "doc/launchsyntax/launchsyntax.h"
#include "utf8/utf8.h"

namespace gps::doc {
namespace {

bool Space(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }
bool Alnum(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; }
bool InName(char c) {
  return Alnum(c) || c == '_' || c == '-' || c == '%' || c == ':';
}

// A value as it is meant: without the quotes round it, and without the
// backslashes that are in no quotes.
std::string Unquoted(std::string_view word) {
  if (word.size() > 1 && word.front() == '"' && word.back() == '"') {
    word = word.substr(1, word.size() - 2);
  }
  std::string out;
  bool quoted = false;
  for (std::size_t i = 0; i < word.size(); ++i) {
    if (word[i] == '\\' && !quoted) {
      if (++i == word.size()) break;
    } else if (word[i] == '"' && (!quoted || word[i - 1] != '\\')) {
      quoted = !quoted;
    }
    out += word[i];
  }
  return out;
}

struct Token {
  enum class Kind {
    kElement,  // text: its factory
    kValue,    // name=text
    kEnd,      // "mix.sink_1": name.text
    kPad,      // ".sink_1": text
    kLink,     // text: the caps between two "!", or none
    kOpen,
    kClose,
    kNothing,  // the description's end
  };
  Kind kind = Kind::kNothing;
  std::size_t at = 0;
  std::string name = {};
  std::string text = {};
};

class Reader {
 public:
  explicit Reader(std::string_view text) : text_(text) {}

  std::variant<Described, LaunchMistake> Read() {
    std::vector<Group> open(1);
    while (!mistake_) {
      const Token token = Next();
      if (mistake_) break;
      Group& group = open.back();
      if (group.after_end && token.kind != Token::Kind::kLink) {
        Wrong(group.from->at, "This name with a dot needs a ! after it");
        break;
      }
      switch (token.kind) {
        case Token::Kind::kElement:
          out_.elements.push_back({"", token.text, {}});
          Arrive(group, {{out_.elements.size() - 1, ""}, "", token.at});
          break;
        case Token::Kind::kValue:
          Value(group, token);
          break;
        case Token::Kind::kEnd:
          NamedEnd(group, token);
          break;
        case Token::Kind::kPad:
          Pad(group, token);
          break;
        case Token::Kind::kLink:
          Link(group, token);
          break;
        case Token::Kind::kOpen:
          open.push_back(
              {{}, {}, true, false, true, token.at, out_.elements.size()});
          break;
        case Token::Kind::kClose:
          if (Close(open, token)) open.pop_back();
          break;
        case Token::Kind::kNothing:
          Whole(group);
          if (open.size() > 1) Wrong(group.at, "This ( is never closed");
          if (!mistake_) Resolve();
          if (mistake_) return *mistake_;
          return std::move(out_);
      }
    }
    return *mistake_;
  }

 private:
  // One end of a link. A name is looked up when all is read: it may come later.
  struct Place {
    Described::End end;  // its element is kNamed when it has a name
    std::string name;
    std::size_t at = 0;
  };
  struct Pending {  // a "!" that waits for what comes behind it
    Place from;
    std::string caps;
    std::string pad;  // the one named before the element
    std::size_t at = 0;
  };
  struct Group {                // what stands between "(" and ")", or outside
    std::optional<Place> from;  // what a "!" would leave
    std::optional<Pending> link;
    bool takes_values = true;  // a bracket's own come first
    bool after_end = false;
    bool bracket = false;
    std::size_t at = 0;
    std::size_t first = 0;  // its first element
  };
  struct Unresolved {  // an end of out_.links[link] that has a name
    std::size_t link = 0;
    bool is_src = false;
    std::string name;
    std::size_t at = 0;
  };
  static constexpr std::size_t kNamed = std::string::npos;  // its element

  void Wrong(std::size_t at, const std::string& what) {
    if (mistake_) return;
    std::string_view rest = text_.substr(std::min(at, text_.size()));
    while (!rest.empty() && Space(rest.back())) rest.remove_suffix(1);
    constexpr std::size_t kShown = 32;  // bytes
    std::size_t end = 0;
    while (end < rest.size() && end < kShown) {
      end += std::max<std::size_t>(1, utf8::LetterAt(rest, end).size);
    }
    end = std::min(end, rest.size());
    const std::string shown =
        std::string(rest.substr(0, end)) + (end < rest.size() ? "…" : "");
    mistake_ = {
        at, what + (shown.empty() ? ", at the end" : ", at \"" + shown + "\"")};
  }

  // ---- words

  char Here() const { return at_ < text_.size() ? text_[at_] : '\0'; }
  void SkipSpace() {
    while (at_ < text_.size() && Space(text_[at_])) ++at_;
  }
  std::string_view Name() {  // of an element, a property, a pad
    const std::size_t from = at_;
    if (Alnum(Here()) || Here() == '_') {
      while (InName(Here())) ++at_;
    }
    return text_.substr(from, at_ - from);
  }

  // What follows a "=": to the next space, or to the closing quote when that is
  // further. A space behind a \ is none, whatever stands before the \; a quote
  // behind one closes only when no other does.
  std::string Assigned() {
    const std::size_t from = at_;
    const char quote = Here();
    while (at_ < text_.size() &&
           (!Space(text_[at_]) || (at_ > from && text_[at_ - 1] == '\\'))) {
      ++at_;
    }
    if (quote == '"' || quote == '\'') {
      std::size_t closed = 0;
      for (std::size_t i = from + 1; i < text_.size(); ++i) {
        if (text_[i] != quote) continue;
        closed = i + 1;
        if (text_[i - 1] != '\\') break;
      }
      if (closed == 0 && quote == '"') {
        Wrong(from, "This quote is never closed");
      }
      at_ = std::max(at_, closed);
    }
    return Unquoted(text_.substr(from, at_ - from));
  }

  // The caps between two "!"; at_ stands behind the first.
  std::string Caps() {
    const std::size_t from = at_;
    std::size_t end = at_;
    while (end < text_.size() && (Alnum(text_[end]) || text_[end] == '-')) {
      ++end;
    }
    if (end == from || end + 1 >= text_.size() || text_[end] != '/' ||
        !Alnum(text_[end + 1])) {
      return "";
    }
    std::string caps;
    bool quoted = false;
    for (; at_ < text_.size() && (quoted || Here() != '!'); ++at_) {
      if (Here() == '\\' && !quoted && at_ + 1 < text_.size()) {
        ++at_;
      } else if (Here() == '"' && text_[at_ - 1] != '\\') {
        quoted = !quoted;
      }
      caps += Here();
    }
    if (at_ >= text_.size()) {
      Wrong(from,
            "These caps need another ! behind them, and an element after it");
    }
    ++at_;
    while (!caps.empty() && Space(caps.back())) caps.pop_back();
    return caps;
  }

  Token Next() {
    using Kind = Token::Kind;
    SkipSpace();
    const std::size_t from = at_;
    const auto token = [from](Kind kind, std::string_view text = "",
                              std::string_view name = "") {
      return Token{kind, from, std::string(name), std::string(text)};
    };
    if (from >= text_.size()) return token(Kind::kNothing);
    const char c = text_[at_++];
    if (c == '!' || c == ':') {
      SkipSpace();
      return token(Kind::kLink, Caps());
    }
    if (c == '(') return token(Kind::kOpen);
    if (c == ')') return token(Kind::kClose);
    if (c == '.') {
      const std::string_view pad = Name();
      if (pad.empty()) Wrong(from, "A pad's name is missing behind the dot");
      return token(Kind::kPad, pad);
    }
    --at_;
    const std::string_view name = Name();
    if (name.empty()) {
      Wrong(from, "This does not belong here");
      return {};
    }
    if (name.back() == ':' && text_.substr(at_).starts_with("//")) {
      Wrong(from,
            "An address alone is no element: write the one that opens it"
            " (filesrc, rtspsrc, …) and location=");
      return {};
    }
    if (Here() == '.') {
      ++at_;
      const std::size_t pad_at = at_;
      const std::string_view pad = Name();
      if (pad.empty() && name == "bin") {  // "bin.( … )"
        SkipSpace();
        if (Here() == '(') {
          ++at_;
          return token(Kind::kOpen);
        }
        at_ = pad_at;
      }
      if (Here() == ',') {
        Wrong(from, "Several pads at once: write a link for each of them");
      }
      return token(Kind::kEnd, pad, name);
    }
    const std::size_t behind = at_;
    SkipSpace();
    if (Here() == '=') {
      ++at_;
      SkipSpace();
      return token(Kind::kValue, Assigned(), name);
    }
    at_ = behind;
    if (Here() == '/') {
      Wrong(from, "Caps stand between two !");
    }
    return token(Kind::kElement, name);
  }

  // ---- what they make

  // place is where a waiting "!" leads; the next one leaves it.
  void Arrive(Group& group, const Place& place) {
    if (group.link) {
      Place to = place;
      if (to.end.pad.empty()) to.end.pad = group.link->pad;
      Join(group.link->from, to, group.link->caps);
      group.link.reset();
    }
    group.from = place;
    group.takes_values = true;
  }

  void Join(const Place& from, const Place& to, const std::string& caps) {
    const std::size_t link = out_.links.size();
    out_.links.push_back({from.end, to.end, caps});
    for (const Place* place : {&from, &to}) {
      if (place->end.element != kNamed) continue;
      unresolved_.push_back({link, place == &from, place->name, place->at});
    }
  }

  void Value(Group& group, const Token& token) {
    if (group.bracket && !group.from && group.takes_values) return;  // its own
    if (!group.takes_values || !group.from) {
      Wrong(token.at, "This sets a property, and no element stands before it");
      return;
    }
    Described::Element& element = out_.elements[group.from->end.element];
    if (token.name == "name") {
      element.name = token.text;
      named_at_[group.from->end.element] = token.at;
    } else {
      // GObject takes max_size_buffers for max-size-buffers; a pad's name
      // stays as it is.
      std::string name = token.name;
      const std::size_t pad = name.rfind("::");
      std::replace(name.begin() + static_cast<std::ptrdiff_t>(
                                      pad == std::string::npos ? 0 : pad),
                   name.end(), '_', '-');
      element.props[name] = token.text;
    }
  }

  void NamedEnd(Group& group, const Token& token) {
    const Place place{{kNamed, token.text}, token.name, token.at};
    const bool arrives = group.link.has_value();
    Arrive(group, place);
    group.takes_values = false;
    if (arrives) {
      group.from.reset();  // the chain ends in it
    } else {
      group.after_end = true;
    }
  }

  void Pad(Group& group, const Token& token) {
    if (group.link && group.link->pad.empty()) {
      group.link->pad = token.text;
    } else if (!group.link && group.from && group.from->end.pad.empty()) {
      group.from->end.pad = token.text;
      group.takes_values = false;
    } else {
      Wrong(token.at, "This names a pad, and no element stands beside it");
    }
  }

  void Link(Group& group, const Token& token) {
    if (group.link) {
      Wrong(group.link->at, "An element is missing between two !");
    } else if (!group.from) {
      Wrong(token.at, "Nothing stands before this ! that it could link");
    } else {
      group.link = Pending{*group.from, token.text, "", token.at};
      group.from.reset();
      group.after_end = false;
    }
  }

  void Whole(const Group& group) {
    if (group.link) {
      Wrong(group.link->at, "An element is missing behind this !");
    }
  }

  // What stood in the bracket takes the place of one element: a link into it
  // goes to its first free one, a link out of it leaves the last.
  bool Close(std::vector<Group>& open, const Token& token) {
    if (open.size() == 1) {
      Wrong(token.at, "This ) closes nothing");
      return false;
    }
    const Group inner = open.back();
    Whole(inner);
    Group& outer = open[open.size() - 2];
    if (inner.first == out_.elements.size()) {
      Wrong(inner.at, "Nothing stands between these brackets");
      return false;
    }
    const auto linked = [this](std::size_t element, auto end) {
      return std::ranges::any_of(out_.links, [&](const Described::Link& l) {
        return (l.*end).element == element;
      });
    };
    const std::size_t past = out_.elements.size();
    std::size_t first = inner.first;
    while (first + 1 < past && linked(first, &Described::Link::sink)) ++first;
    std::size_t last = past - 1;
    while (last > inner.first && linked(last, &Described::Link::src)) --last;
    Arrive(outer, {{first, ""}, "", token.at});
    outer.from = Place{{last, ""}, "", token.at};
    outer.takes_values = false;
    return true;
  }

  void Resolve() {
    std::map<std::string, std::size_t> by_name;
    for (std::size_t i = 0; i < out_.elements.size(); ++i) {
      const std::string& name = out_.elements[i].name;
      if (!name.empty() && !by_name.emplace(name, i).second) {
        Wrong(named_at_[i], "Two elements have this name");
      }
    }
    for (const Unresolved& u : unresolved_) {
      const auto found = by_name.find(u.name);
      if (found == by_name.end()) {
        Wrong(u.at,
              "No element has this name: give it to one with name=" + u.name);
        return;
      }
      Described::Link& link = out_.links[u.link];
      (u.is_src ? link.src : link.sink).element = found->second;
    }
  }

  std::string_view text_;
  std::size_t at_ = 0;
  Described out_;
  std::vector<Unresolved> unresolved_;
  std::map<std::size_t, std::size_t> named_at_;  // where its name= stands
  std::optional<LaunchMistake> mistake_;
};

}  // namespace

std::variant<Described, LaunchMistake> ReadLaunch(
    std::string_view description) {
  return Reader(description).Read();
}

}  // namespace gps::doc
