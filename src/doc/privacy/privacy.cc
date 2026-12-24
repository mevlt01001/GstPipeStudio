// privacy.cc – see privacy.h.
// SPDX-License-Identifier: MIT
#include "doc/privacy/privacy.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "model/graph/graph.h"

namespace gps::doc {
namespace {

constexpr std::string_view kHidden = "<hidden>";
constexpr std::string_view kKey = "<key>";

// A text on its way out, and what was taken from it: "the password".
struct Cleaned {
  std::string text;
  std::vector<std::string> taken_out;
};

bool Alnum(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; }
bool InName(char c) { return Alnum(c) || c == '-' || c == '_'; }

std::string Lower(std::string_view text) {
  std::string out(text);
  for (char& c : out) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return out;
}

template <std::size_t N>
bool OneOf(const std::array<std::string_view, N>& words,
           std::string_view word) {
  return std::ranges::find(words, word) != words.end();
}

// "user-pw", "SharedAccessKey" -> its words, in small letters.
std::vector<std::string> WordsIn(std::string_view name) {
  std::vector<std::string> words(1);
  for (std::size_t i = 0; i < name.size(); ++i) {
    const bool next =
        !Alnum(name[i]) ||
        (i > 0 && std::isupper(static_cast<unsigned char>(name[i])) != 0 &&
         std::islower(static_cast<unsigned char>(name[i - 1])) != 0);
    if (next && !words.back().empty()) words.emplace_back();
    if (Alnum(name[i])) words.back() += name[i];
  }
  for (std::string& w : words) w = Lower(w);
  return words;
}

// Whether what has that name is a secret, or says who one is. "key-int-max",
// "token-partitions" and x264enc's "pass" are not.
bool IsSecret(std::string_view name) {
  static constexpr std::array<std::string_view, 10> kAnywhere{
      "password", "passwd", "passphrase",  "pw",      "pwd",
      "secret",   "cookie", "credentials", "cookies", "credential"};
  static constexpr std::array<std::string_view, 5> kLast{
      "key", "token", "user", "username", "signature"};
  static constexpr std::array<std::string_view, 2> kWhole{"user-id",
                                                          "proxy-id"};
  const std::vector<std::string> words = WordsIn(name);
  return OneOf(kLast, words.back()) || OneOf(kWhole, name) ||
         std::ranges::any_of(
             words, [](const std::string& w) { return OneOf(kAnywhere, w); });
}

// The same in an address, behind its "?", where nothing else has these names.
bool IsSecretInAddress(std::string_view name) {
  static constexpr std::array<std::string_view, 4> kToo{"pass", "auth", "sig",
                                                        "login"};
  return OneOf(kToo, Lower(name)) || IsSecret(name);
}

// "rtsp://ana:1234@10.0.0.5/door" -> "rtsp://10.0.0.5/door"; of an rtmp address
// the last part, the stream's key.
void CleanAddresses(Cleaned& in) {
  std::string& text = in.text;
  for (std::size_t at = 0; (at = text.find("://", at)) != std::string::npos;) {
    std::size_t scheme = at;
    while (scheme > 0 && InName(text[scheme - 1])) --scheme;
    const bool rtmp = Lower(std::string_view(text).substr(scheme, at - scheme))
                          .starts_with("rtmp");
    at += 3;
    const auto next = [&text](std::string_view any, std::size_t from) {
      return std::min(text.find_first_of(any, from), text.size());
    };
    const std::size_t host =
        std::min(next("/?#", at), next(" \t\r\n\"'<>", at));
    std::size_t who = std::string_view(text).substr(0, host).rfind('@');
    if (who == std::string::npos || who < at) {
      // A password with a "/" in it: what follows the ":" is no port then.
      const std::size_t colon = text.find(':', at);
      const std::size_t end = next(" \t\r\n\"'<>?", at);
      who = std::string_view(text).substr(0, end).rfind('@');
      if (who == std::string::npos || who < at || colon >= host ||
          std::all_of(
              text.begin() + static_cast<std::ptrdiff_t>(colon) + 1,
              text.begin() + static_cast<std::ptrdiff_t>(host),
              [](char c) { return c >= '0' && c <= '9'; })) {
        who = std::string::npos;
      }
    }
    if (who != std::string::npos) {
      const bool password = text.find(':', at) < who;
      in.taken_out.emplace_back(password ? "the user name and password"
                                         : "the user name");
      text.erase(at, who + 1 - at);
    }
    if (!rtmp) continue;
    const std::size_t end = next(" \t\r\n\"'<>?", at);
    const std::size_t app = next("/", at);
    const std::size_t key =
        std::string_view(text).substr(0, end).rfind('/') + 1;
    if (app + 1 < key && key < end) {
      text.replace(key, end - key, kKey);
      in.taken_out.emplace_back("the stream's key");
    }
  }
}

// Where a field's value ends that begins at from: a quoted one behind its
// quote.
std::size_t EndOfValue(std::string_view text, std::size_t from) {
  std::size_t begin = from;
  if (begin < text.size() && text[begin] == '(') {  // "(string)"
    const std::size_t type = text.find(')', begin);
    if (type != std::string_view::npos) begin = type + 1;
  }
  if (begin < text.size() && (text[begin] == '"' || text[begin] == '\'')) {
    for (std::size_t i = begin + 1; i < text.size(); ++i) {
      if (text[i] == '\\') {
        ++i;
      } else if (text[i] == text[begin]) {
        return i + 1;
      }
    }
    return text.size();
  }
  return std::min(text.find_first_of("&;,\"' \t\r\n", from), text.size());
}

// "?token=abc&x=1" -> "?token=<hidden>&x=1", and so any "name=value" in a text;
// an Authorization header to the line's end.
void CleanFields(Cleaned& in) {
  const std::string text = std::exchange(in.text, "");
  bool in_address = false;
  for (std::size_t i = 0; i < text.size();) {
    if (!InName(text[i])) {
      if (text[i] == '?') in_address = true;
      if (std::isspace(static_cast<unsigned char>(text[i])) != 0) {
        in_address = false;
      }
      in.text += text[i++];
      continue;
    }
    std::size_t end = i;
    while (end < text.size() && InName(text[end])) ++end;
    const std::string name = text.substr(i, end - i);
    in.text += name;
    i = end;
    const bool header = Lower(name) == "authorization";
    if (i == text.size() || !(text[i] == '=' || (header && text[i] == ':'))) {
      continue;
    }
    if (!header && !(in_address ? IsSecretInAddress(name) : IsSecret(name))) {
      continue;
    }
    const std::size_t value_end =
        header ? std::min(text.find('\n', i), text.size())
               : EndOfValue(text, i + 1);
    const std::string value = text.substr(i + 1, value_end - i - 1);
    if (value.empty() || value == "true" || value == "false") continue;
    in.text += text[i] + std::string(kHidden);
    in.taken_out.push_back("the " + name);
    i = value_end;
  }
}

// "/home/ana/videos/door.mp4" -> "door.mp4"
void CleanPaths(Cleaned& in, std::string_view home) {
  const std::string text = std::exchange(in.text, "");
  constexpr std::string_view kFile = "file://";
  for (std::size_t i = 0; i < text.size();) {
    const std::size_t folder = HomeFolderAt(text, i, home);
    if (folder == 0) {
      in.text += text[i++];
      continue;
    }
    // A value that is a path may have spaces in it; one among other words ends
    // at a space.
    const bool address = in.text.ends_with(kFile);
    const bool whole = in.text.empty() || in.text == kFile;
    const std::size_t end = std::min(
        text.find_first_of(whole ? ";,\"'<>|\t\r\n" : ";,\"'<>| \t\r\n", i),
        text.size());
    std::string_view path = std::string_view(text).substr(i, end - i);
    while (path.ends_with('/')) path.remove_suffix(1);
    if (address) in.text += '/';
    in.text += path.size() <= folder ? "~" : path.substr(path.rfind('/') + 1);
    in.taken_out.emplace_back("the folder");
    i = end;
  }
}

class Cleaner {
 public:
  explicit Cleaner(std::string_view home) : home_(home) {}

  // box, factory: whose value it is; name: its property.
  void Clean(const std::string& box, std::string_view factory,
             const std::string& name, std::string& value) {
    if (value.empty()) return;
    // rtmp2sink has its address in parts: "stream" is the key.
    const bool key = factory.starts_with("rtmp2") && name == "stream";
    if (key || (IsSecret(name) && value != "true" && value != "false")) {
      value = key ? kKey : kHidden;
      taken_out.push_back(box + "'s " + name);
      return;
    }
    Cleaned cleaned{value, {}};
    CleanAddresses(cleaned);
    CleanFields(cleaned);
    CleanPaths(cleaned, home_);
    value = cleaned.text;
    for (const std::string& what : cleaned.taken_out) {
      taken_out.push_back(what + " in " + box + "'s " + name);
    }
  }

  std::vector<std::string> taken_out;

 private:
  std::string_view home_;
};

}  // namespace

Shareable WithoutPrivate(const model::Graph& graph, const std::string& home) {
  Shareable out{graph, {}};
  Cleaner cleaner(home);
  for (model::Graph::Element& e : out.graph.elements()) {
    for (auto& [name, value] : e.props) {
      cleaner.Clean(e.name, e.factory, name, value);
    }
  }
  for (model::Graph::Link& l : out.graph.links()) {
    for (auto& [name, value] : l.sink_pad_props) {
      cleaner.Clean(l.sink.element, "", name, value);
    }
  }
  for (model::Graph::Template& t : out.graph.templates()) {
    for (auto& [key, value] : t.keys) {
      constexpr std::string_view kSet = "prop.";
      if (key.starts_with(kSet)) {
        cleaner.Clean(t.id, "", key.substr(kSet.size()), value);
      }
    }
  }
  out.taken_out = std::move(cleaner.taken_out);
  return out;
}

std::string WithoutSecrets(const std::string& text) {
  Cleaned cleaned{text, {}};
  CleanAddresses(cleaned);
  CleanFields(cleaned);
  return cleaned.text;
}

std::size_t HomeFolderAt(std::string_view text, std::size_t at,
                         std::string_view home) {
  const std::string_view rest = text.substr(at);
  if (!rest.starts_with('/')) return 0;
  if (at > 0 && !text.substr(0, at).ends_with("://")) {
    const char before = text[at - 1];  // the inside of another path
    if (InName(before) || before == '.' || before == '/') return 0;
  }
  const auto ends = [&rest](std::size_t size) {
    return size == rest.size() || !(InName(rest[size]) || rest[size] == '.');
  };
  if (home.size() > 1 && rest.starts_with(home) && ends(home.size())) {
    return home.size();
  }
  for (const std::string_view homes : {"/home/", "/Users/"}) {
    if (!rest.starts_with(homes)) continue;
    const std::size_t end = std::min(
        rest.find_first_of("/ \t\r\n\"'`);,<>|", homes.size()), rest.size());
    if (end > homes.size()) return end;
  }
  return 0;
}

}  // namespace gps::doc
