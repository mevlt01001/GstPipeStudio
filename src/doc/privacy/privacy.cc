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
constexpr std::string_view kBlank = " \t\r\n";
constexpr std::string_view kRound = " \t\r\n\"'<>";  // ends an address in prose

// A text on its way out, and what was taken from it: "the password".
struct Cleaned {
  std::string text;
  bool prose = false;  // words and values, a log's line; else one value
  std::vector<std::string> taken_out;
};

bool Alnum(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; }
bool Digit(char c) { return c >= '0' && c <= '9'; }
bool Letter(char c) { return Alnum(c) && !Digit(c); }
bool Small(char c) { return c >= 'a' && c <= 'z'; }
bool InName(char c) { return Alnum(c) || c == '-' || c == '_'; }
bool Quote(char c) { return c == '"' || c == '\''; }

std::string Lower(std::string_view text) {
  std::string out(text);
  for (char& c : out) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return out;
}

bool Has(std::string_view text, char what) {
  return text.find(what) != std::string_view::npos;
}
bool Has(std::string_view text, std::string_view what) {
  return text.find(what) != std::string_view::npos;
}

// Where one of these characters is, or the text's end.
std::size_t Next(std::string_view text, std::string_view any,
                 std::size_t from) {
  return std::min(text.find_first_of(any, from), text.size());
}
std::size_t After(std::string_view text, std::string_view any,
                  std::size_t from) {
  return std::min(text.find_first_not_of(any, from), text.size());
}

// ---- the names of secrets

template <std::size_t N>
using Words = std::array<std::string_view, N>;

template <std::size_t N>
bool OneOf(const Words<N>& words, std::string_view word) {
  return std::ranges::find(words, word) != words.end();
}

// "user-pw", "SharedAccessKey" -> its words, in small letters.
std::vector<std::string> WordsIn(std::string_view name) {
  std::vector<std::string> words(1);
  for (std::size_t i = 0; i < name.size(); ++i) {
    const bool next =
        !Alnum(name[i]) ||
        (i > 0 && std::isupper(static_cast<unsigned char>(name[i])) != 0 &&
         Small(name[i - 1]));
    if (next && !words.back().empty()) words.emplace_back();
    if (Alnum(name[i])) words.back() += name[i];
  }
  for (std::string& w : words) w = Lower(w);
  return words;
}

std::string Joined(const std::vector<std::string>& words) {
  std::string out;
  for (const std::string& w : words) out += (out.empty() ? "" : "-") + w;
  return out;
}

// Whether what has that name is a secret, or says who one is. "key-int-max",
// "token-partitions" and x264enc's "pass" are not.
bool IsSecret(std::string_view name) {
  static constexpr Words<14> kWithin{
      "passw",      "passphrase", "passcode",  "secret",     "cookie",
      "credential", "authoriz",   "apikey",    "authkey",    "accesskey",
      "streamkey",  "privatekey", "authtoken", "accesstoken"};
  static constexpr Words<7> kAnyWord{"pw",   "pwd",   "psw",  "pem",
                                     "mail", "email", "phone"};
  static constexpr Words<5> kLast{"key", "token", "user", "username",
                                  "signature"};
  static constexpr Words<5> kWhole{"user-id", "proxy-id", "streamid",
                                   "playpath", "conn"};
  const std::vector<std::string> words = WordsIn(name);
  const std::string small = Lower(name);
  return OneOf(kLast, words.back()) || OneOf(kWhole, Joined(words)) ||
         std::ranges::any_of(
             kWithin, [&small](std::string_view w) { return Has(small, w); }) ||
         std::ranges::any_of(
             words, [](const std::string& w) { return OneOf(kAnyWord, w); });
}

// The same in an address, where cameras, recorders and streaming services have
// their own: "usr", "loginpas", "psw", "auth", "sig", a stream's "cid".
bool IsSecretInAddress(std::string_view name) {
  static constexpr Words<20> kEnd{"key",  "token", "user",    "usr", "pass",
                                  "pas",  "pwd",   "psw",     "pw",  "auth",
                                  "sig",  "hash",  "session", "sid", "pin",
                                  "code", "jwt",   "hmac",    "md5", "login"};
  static constexpr Words<7> kWhole{"loginuse", "account", "userid",   "uid",
                                   "cid",      "st",      "stream-id"};
  const std::string small = Lower(name);
  return OneOf(kWhole, small) || OneOf(kWhole, Joined(WordsIn(name))) ||
         std::ranges::any_of(
             kEnd,
             [&small](std::string_view w) { return small.ends_with(w); }) ||
         IsSecret(name);
}

// ---- an address

// "10.0.0.5", "cam.example.com", "[::1]": this can be nothing but a host.
bool IsHost(std::string_view name) {
  if (name.starts_with('[')) return name.ends_with(']');
  if (name == "localhost") return true;
  const std::size_t dot = name.rfind('.');
  if (dot == std::string_view::npos || dot == 0) return false;
  if (!std::ranges::all_of(name,
                           [](char c) { return InName(c) || c == '.'; })) {
    return false;
  }
  if (std::ranges::all_of(name, [](char c) { return Digit(c) || c == '.'; })) {
    return std::ranges::count(name, '.') == 3;
  }
  const std::string_view last = name.substr(dot + 1);
  return last.size() > 1 && std::ranges::all_of(last, &Letter);
}

// Without its ":554".
std::string_view WithoutPort(std::string_view at) {
  std::size_t digits = 0;
  while (digits < at.size() && Digit(at[at.size() - 1 - digits])) ++digits;
  const std::size_t rest = at.size() - digits;
  return digits <= 5 && rest > 0 && at[rest - 1] == ':' ? at.substr(0, rest - 1)
                                                        : at;
}

bool HostFollows(std::string_view text, std::size_t at) {
  const std::size_t end =
      Next(text,
           text.substr(at).starts_with('[') ? "/? \t\r\n\"'<>,;)"
                                            : ":/? \t\r\n\"'<>,;)",
           at);
  return IsHost(WithoutPort(text.substr(at, end - at)));
}

// How long the login is that begins at text[at], with its "@"; 0: none does. A
// password may have any character in it, so that "ana:1234/5@" begins like a
// host and its port: only a name that must be a host is taken for one. more:
// behind a login that was taken, "p@ss/w@" is.
std::size_t LoginAt(const Cleaned& in, std::size_t at, bool more) {
  const std::string_view text = in.text;
  std::string_view rest = text.substr(at, Next(text, "\r\n", at) - at);
  std::string_view first = rest.substr(0, Next(rest, "/? \t\"'<>", 0));
  if (const std::size_t who = first.rfind('@'); who != std::string_view::npos) {
    return who + 1;
  }
  if (std::size_t next = rest.find("://"); next != std::string_view::npos) {
    while (next > 0 && InName(rest[next - 1])) --next;
    if (next > 0 && Has(" \t,;|\"'=", rest[next - 1])) {  // another address
      rest = rest.substr(0, next);
      first = rest.substr(0, Next(rest, "/? \t\"'<>,;|", 0));
    }
  }
  // "rtsp://10.0.0.5:554: refused"
  if (const std::size_t end = first.find_last_not_of(".,:;)") + 1;
      in.prose && IsHost(WithoutPort(first.substr(0, end)))) {
    first = first.substr(0, end);
  }
  const std::string_view name = WithoutPort(first);
  if (!IsHost(name)) {
    const bool port = name.size() < first.size();
    if (port || more || !std::ranges::all_of(name, [](char c) {
          return InName(c) || c == '.';
        })) {
      return rest.rfind('@') + 1;
    }
  }
  if (in.prose) rest = rest.substr(0, Next(rest, kRound, 0));
  for (std::size_t who = rest.rfind('@'); who != std::string_view::npos;
       who = who == 0 ? who - 1 : rest.rfind('@', who - 1)) {
    if (HostFollows(rest, who + 1)) return who + 1;
  }
  return 0;
}

void TellLogin(Cleaned& in, std::string_view login) {
  in.taken_out.emplace_back(Has(login, ':') ? "the user name and password"
                                            : "the user name");
}

// "N9sQkXw2ZbT4rLmV", a camera's key in the path: small and capital letters and
// digits, by chance.
bool IsByChance(std::string_view part) {
  constexpr std::size_t kLong = 16;
  for (std::size_t from = 0; from < part.size();) {
    std::size_t end = from;
    std::size_t changes = 0;
    int kinds = 0;
    int last = 0;
    for (; end < part.size() && Alnum(part[end]); ++end) {
      const int kind = Digit(part[end]) ? 1 : Small(part[end]) ? 2 : 4;
      changes += end > from && kind != last ? 1 : 0;
      kinds |= kind;
      last = kind;
    }
    if (end - from >= kLong && kinds == 7 && changes * 3 >= end - from) {
      return true;
    }
    from = end + 1;
  }
  return false;
}

void CleanFields(Cleaned& in);

// "rtsp://ana:1234@10.0.0.5/door" -> "rtsp://10.0.0.5/door"; of an rtmp address
// what follows the server's part, the stream's key.
void CleanAddresses(Cleaned& in) {
  std::string& text = in.text;
  for (std::size_t at = 0; (at = text.find("://", at)) != std::string::npos;) {
    std::size_t scheme = at;
    while (scheme > 0 && InName(text[scheme - 1])) --scheme;
    const std::string kind =
        Lower(std::string_view(text).substr(scheme, at - scheme));
    at += 3;
    if (kind == "file") continue;
    std::string login;
    while (const std::size_t size = LoginAt(in, at, !login.empty())) {
      login += text.substr(at, size);
      text.erase(at, size);
    }
    if (!login.empty()) TellLogin(in, login);
    const auto end = [&] { return Next(text, in.prose ? kRound : kBlank, at); };
    std::size_t part = std::min(Next(text, "/", at) + 1, end());
    if (kind.starts_with("rtmp")) {
      const std::size_t key = Next(text, "/", part) + 1;
      if (key >= end() || text.compare(key, kKey.size(), kKey) == 0) continue;
      // What the key has behind it goes too, and is named.
      Cleaned fields{text.substr(key, end() - key), false, {}};
      CleanFields(fields);
      text.replace(key, end() - key, kKey);
      in.taken_out.emplace_back("the stream's key");
      in.taken_out.insert(in.taken_out.end(), fields.taken_out.begin(),
                          fields.taken_out.end());
      continue;
    }
    while (part < end() && text[part - 1] == '/') {
      const std::size_t size = std::min(Next(text, "/?#&", part), end()) - part;
      if (IsByChance(std::string_view(text).substr(part, size))) {
        text.replace(part, size, kKey);
        in.taken_out.emplace_back("the key");
      }
      part = Next(text, "/?#&", part) + 1;
    }
  }
}

// "ana:1234@proxy:3128", with no "http://" before it.
void CleanLogins(Cleaned& in) {
  std::string& text = in.text;
  for (std::size_t who = 0; (who = text.find('@', who)) != std::string::npos;) {
    const std::string_view all = text;
    std::size_t from = 0;
    if (in.prose) {
      from = all.substr(0, who).find_last_of(" \t\r\n\"'<>(") + 1;
      std::size_t name = from;
      while (InName(all[name])) ++name;
      if (all[name] == '=') from = name + 1;
    }
    const std::string_view login = all.substr(from, who - from);
    if (login.starts_with('/') || Has(login, "://") ||
        (!Has(login, ':') && !HostFollows(all, who + 1))) {
      ++who;
      continue;
    }
    TellLogin(in, login);
    text.erase(from, who + 1 - from);
    who = from;
  }
}

// ---- "name=value"

// Behind the quote that closes the one at text[at]; before a quote in a text
// that is itself quoted there are "\", in both the same.
std::size_t EndOfQuoted(std::string_view text, std::size_t at) {
  const std::size_t quote = After(text, "\\", at);
  std::size_t slashes = 0;
  for (std::size_t i = quote + 1; i < text.size(); ++i) {
    if (text[i] == text[quote] && slashes <= quote - at) return i + 1;
    slashes = text[i] == '\\' ? slashes + 1 : 0;
  }
  return text.size();
}

bool QuoteAt(std::string_view text, std::size_t at) {
  const std::size_t quote = After(text, "\\", at);
  return quote < text.size() && Quote(text[quote]);
}

// Whether at text[at] the next "name=" begins, or nothing more.
bool FieldFollows(std::string_view text, std::size_t at) {
  at = After(text, " \t\"'", at);
  std::size_t end = at;
  while (end < text.size() && InName(text[end])) ++end;
  return at == text.size() ||
         (end > at && end < text.size() && text[end] == '=');
}

// Where the value ends that begins at text[at].
std::size_t EndOfValue(const Cleaned& in, std::string_view text, std::size_t at,
                       bool in_address) {
  if (!in_address) {
    if (at < text.size() && text[at] == '(') {  // "(string)"
      if (const std::size_t type = text.find(')', at);
          type != std::string_view::npos) {
        at = After(text, " ", type + 1);
      }
    }
    if (QuoteAt(text, at)) return EndOfQuoted(text, at);
    constexpr std::string_view kOpen = "[{<";
    constexpr std::string_view kClose = "]}>";
    if (at < text.size() && Has(kOpen, text[at])) {  // several values
      const char close = kClose[kOpen.find(text[at])];
      at = std::min(text.find(close, at), text.size() - 1) + 1;
      if (at == text.size() || !InName(text[at])) return at;
    }
  }
  for (; at < text.size(); ++at) {
    const char c = text[at];
    if (Has(kBlank, c) || (in_address && c == '&')) break;
    if ((c == '&' || c == ';' || (c == ',' && !in_address)) &&
        FieldFollows(text, at + 1)) {
      break;
    }
    if (in.prose && (Quote(c) || c == '>') &&
        (at + 1 == text.size() || !InName(text[at + 1]))) {
      break;
    }
  }
  return at;
}

// A value without its type and quotes.
std::string_view Bare(std::string_view value) {
  if (value.starts_with('(') && Has(value, ')')) {
    value.remove_prefix(value.find(')') + 1);
  }
  const std::size_t from = After(value, " \\\"'", 0);
  const std::size_t end = value.find_last_not_of(" \\\"'") + 1;
  return from < end ? value.substr(from, end - from) : "";
}

bool SaysNothing(std::string_view bare) {
  static constexpr Words<8> kNothing{"",       "true", "false",    "null",
                                     "(null)", "NULL", "<hidden>", "<key>"};
  return OneOf(kNothing, bare);
}

// {"property": "user-pw", "value": "1234"}: the property of the value that ends
// at text[at]; "" when that says of none.
std::string PropertyOfValue(std::string_view text, std::size_t name,
                            std::size_t at) {
  const std::size_t from = text.rfind('{', name);
  if (from == std::string_view::npos) return "";
  const std::string_view object = text.substr(from, Next(text, "}", at) - from);
  constexpr std::string_view kProperty = "\"property";
  std::size_t value = object.find(kProperty);
  if (value == std::string_view::npos) return "";
  value = After(object, "\\\": ", value + kProperty.size());
  return std::string(object.substr(value, Next(object, "\\\"", value) - value));
}

// "Bearer abc", "Basic YWI6Y2Q=": how long the word behind it is.
std::size_t LoginWord(std::string_view text, std::string_view name,
                      std::size_t at) {
  const std::string small = Lower(name);
  if (small != "bearer" && small != "basic") return 0;
  std::string_view word =
      text.substr(at, Next(text, " \t\r\n\"'<>,;\\", at) - at);
  if (word.ends_with(':')) word.remove_suffix(1);
  // "basic settings" are none.
  const bool plain = std::ranges::all_of(word, &Small);
  return small == "basic" && plain ? 0 : word.size();
}

// "?token=abc&x=1" -> "?token=<hidden>&x=1", and so any "name=value" and
// "name: value" in a text; what follows a header's name to the line's end.
void CleanFields(Cleaned& in) {
  const std::string text = std::exchange(in.text, "");
  bool in_address = false;
  for (std::size_t i = 0; i < text.size();) {
    if (!InName(text[i])) {
      if (text[i] == '?' || text.compare(i, 3, "://") == 0) in_address = true;
      if (Has(kBlank, text[i])) in_address = false;
      in.text += text[i++];
      continue;
    }
    const std::size_t begin = i;
    while (i < text.size() && InName(text[i])) ++i;
    const std::string name = text.substr(begin, i - begin);
    in.text += name;
    std::size_t at = i;
    if (!in_address) {
      if (QuoteAt(text, at)) at = After(text, "\\", at) + 1;
      at = After(text, " \t", at);
      if (const std::size_t word = at > i ? LoginWord(text, name, at) : 0;
          word > 0) {
        in.text += text.substr(i, at - i) + std::string(kHidden);
        in.taken_out.push_back("what follows " + name);
        i = at + word;
        continue;
      }
    }
    if (at == text.size() ||
        !(text[at] == '=' || (text[at] == ':' && !in_address)) ||
        text.compare(at, 3, "://") == 0) {
      continue;
    }
    ++at;
    if (!in_address) at = After(text, " \t", at);
    std::size_t end = EndOfValue(in, text, at, in_address);
    const std::string value = text.substr(at, end - at);
    std::string secret;
    if (in_address) {
      // An address in the address has its login coded.
      if (IsSecretInAddress(name) || Has(value, "%40")) secret = name;
    } else if (IsSecret(name)) {
      secret = name;
    } else if (name == "value") {
      secret = PropertyOfValue(text, begin, end);
      if (!IsSecret(secret)) secret.clear();
    }
    if (secret.empty() || SaysNothing(Bare(value))) continue;
    const std::string small = Lower(name);
    if (!QuoteAt(text, at) && !value.starts_with('(') && !in_address &&
        (small.ends_with("authorization") || small.ends_with("cookie"))) {
      end = Next(text, "\r\n", at);
    }
    in.text += text.substr(i, at - i) + std::string(kHidden);
    in.taken_out.push_back("the " + secret);
    i = end;
  }
}

// nvmsgbroker's "host;port;user;password": what stands behind the port.
void CleanConnection(Cleaned& in) {
  const std::size_t port = Next(in.text, ";", 0) + 1;
  const std::size_t rest = Next(in.text, ";", port) + 1;
  if (rest >= in.text.size() || Has(in.text, '=')) return;
  in.text.replace(rest, in.text.size() - rest, kHidden);
  in.taken_out.emplace_back("what follows the port");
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
    if (SaysNothing(value)) return;
    // rtmp2sink has its address in parts: "stream" is the key.
    const bool key = factory.starts_with("rtmp2") && name == "stream";
    if (key || IsSecret(name)) {
      value = key ? kKey : kHidden;
      taken_out.push_back(box + "'s " + name);
      return;
    }
    Cleaned cleaned{value, false, {}};
    if (name.ends_with("conn-str")) CleanConnection(cleaned);
    CleanAddresses(cleaned);
    CleanLogins(cleaned);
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
    cleaner.Clean(l.src.element, "", "caps", l.caps);  // a srtp-key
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
  Cleaned cleaned{text, true, {}};
  CleanAddresses(cleaned);
  CleanLogins(cleaned);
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
