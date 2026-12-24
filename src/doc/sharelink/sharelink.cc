// sharelink.cc – see sharelink.h.
// SPDX-License-Identifier: MIT
#include "doc/sharelink/sharelink.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "doc/conffile/conffile.h"
#include "doc/privacy/privacy.h"
#include "model/graph/graph.h"

namespace gps::doc {
namespace {

constexpr std::string_view kPage =
    "https://mevlt01001.github.io/GstPipeStudio/view/";
constexpr std::string_view kMark = "#p=";  // the packed text is behind it

// The packed text: one byte that says the way of packing, three with the
// text's size, the smallest first, then the text as pieces of two kinds:
//   0..127      that many bytes and one more follow as they are;
//   128..255    that many bytes less 124 are the same as those this far back:
//               two bytes, the smaller first.
// What is "back" of the text's first byte is kBefore, so that a small pipeline
// packs well too. Links are out there: none of this can change without
// another kWay.
constexpr char kWay = 1;
constexpr std::string_view kBefore =
    "[gstpipestudio]\nversion=1\nname=pipeline\ncomplete=1\nnext=1\n\n"
    "[element:videoconvert_1]\nfactory=videoconvert\nprop.location=\n"
    "request.src_%u=2\nrequestsink.sink_%u=2\n\n[element:queue_1]\n"
    "factory=queue\n\n[link:0]\nsrc=videotestsrc_0\nsrcpad=src_%u#0\n"
    "sink=videoconvert_1\nsinkpad=sink\ncaps=video/x-raw, "
    "format=(string)NV12, width=(int)1280, height=(int)720, "
    "framerate=(fraction)30/1\n\n[link:1]\nsrc=queue_1\nsrcpad=src\n"
    "sink=autovideosink_2\nsinkpad=sink\n";
constexpr std::size_t kPlain = 128;            // the most bytes as they are
constexpr std::size_t kShortest = 4;           // the same as before, at least
constexpr std::size_t kLongest = 127 + kShortest;
constexpr std::size_t kFarthest = 0xFFFF;
constexpr int kTries = 64;  // earlier places looked at for the longest

unsigned Byte(char c) { return static_cast<unsigned char>(c); }

void Put(std::string& out, std::size_t number, int bytes) {
  for (; bytes > 0; --bytes, number >>= 8U) {
    out += static_cast<char>(number & 0xFFU);
  }
}

std::size_t Get(std::string_view from, int bytes) {
  std::size_t number = 0;
  while (bytes-- > 0) {
    number = number << 8U | Byte(from[static_cast<std::size_t>(bytes)]);
  }
  return number;
}

std::string Packed(const std::string& text) {
  const std::string all = std::string(kBefore) + text;
  std::unordered_map<std::string_view, std::size_t> last;  // of four bytes
  std::vector<std::size_t> earlier(all.size(), std::string::npos);
  const auto seen = [&](std::size_t at) {
    if (at + kShortest > all.size()) return;
    const std::string_view four(all.data() + at, kShortest);
    const auto [it, first] = last.try_emplace(four, at);
    if (!first) earlier[at] = std::exchange(it->second, at);
  };
  for (std::size_t i = 0; i < kBefore.size(); ++i) seen(i);

  std::string out(1, kWay);
  Put(out, text.size(), 3);
  std::size_t plain = 0;  // where the last piece as it is begins in out; 0:
                          // the last was no such piece
  for (std::size_t at = kBefore.size(); at < all.size();) {
    seen(at);
    std::size_t length = 0;
    std::size_t back = 0;
    int tries = kTries;
    for (std::size_t from = earlier[at];
         from != std::string::npos && at - from <= kFarthest && tries-- > 0;
         from = earlier[from]) {
      std::size_t same = 0;
      while (same < kLongest && at + same < all.size() &&
             all[from + same] == all[at + same]) {
        ++same;
      }
      if (same > length) {
        length = same;
        back = at - from;
      }
    }
    if (length < kShortest) {
      if (plain == 0 || Byte(out[plain]) == kPlain - 1) {
        plain = out.size();
        out += '\0';
      } else {
        ++out[plain];
      }
      out += all[at++];
      continue;
    }
    plain = 0;
    Put(out, length - kShortest + kPlain, 1);
    Put(out, back, 2);
    for (std::size_t end = at + length; ++at < end;) seen(at);
  }
  return out;
}

// None: it is not whole, or was changed.
std::optional<std::string> Unpacked(std::string_view packed) {
  if (packed.size() < 4) return std::nullopt;
  const std::size_t size = kBefore.size() + Get(packed.substr(1), 3);
  packed.remove_prefix(4);
  std::string all(kBefore);
  while (!packed.empty()) {
    const std::size_t what = Byte(packed[0]);
    packed.remove_prefix(1);
    const std::size_t length = what < kPlain ? what + 1
                                             : what - kPlain + kShortest;
    if (what < kPlain) {
      if (packed.size() < length) return std::nullopt;
      all += packed.substr(0, length);
      packed.remove_prefix(length);
    } else {
      if (packed.size() < 2) return std::nullopt;
      const std::size_t back = Get(packed, 2);
      packed.remove_prefix(2);
      if (back == 0 || back > all.size()) return std::nullopt;
      for (std::size_t i = 0; i < length; ++i) all += all[all.size() - back];
    }
    if (all.size() > size) return std::nullopt;
  }
  if (all.size() != size) return std::nullopt;
  return all.substr(kBefore.size());
}

// base64url (RFC 4648), without the "=" at the end.
constexpr std::string_view kLetters =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

std::string Letters(std::string_view bytes) {
  std::string out;
  unsigned bits = 0;
  int have = 0;
  for (const char c : bytes) {
    bits = (bits << 8U | Byte(c)) & 0xFFFFU;
    for (have += 8; have >= 6; have -= 6) {
      out += kLetters[bits >> static_cast<unsigned>(have - 6) & 63U];
    }
  }
  if (have > 0) out += kLetters[bits << static_cast<unsigned>(6 - have) & 63U];
  return out;
}

std::string Bytes(std::string_view letters) {
  std::string out;
  unsigned bits = 0;
  int have = 0;
  for (const char c : letters) {
    const std::size_t value = kLetters.find(c);
    if (value == std::string_view::npos) break;
    bits = (bits << 6U | static_cast<unsigned>(value)) & 0xFFFFU;
    have += 6;
    if (have < 8) continue;
    have -= 8;
    out += static_cast<char>(bits >> static_cast<unsigned>(have) & 0xFFU);
  }
  return out;
}

// Without the spaces, line ends and "<" ">" that a mail or a page puts round.
std::string_view Alone(std::string_view text) {
  constexpr std::string_view kRound = " \t\r\n<>\"'";
  const std::size_t first = text.find_first_not_of(kRound);
  if (first == std::string_view::npos) return {};
  return text.substr(first, text.find_last_not_of(kRound) + 1 - first);
}

}  // namespace

SharedLink LinkTo(const model::Graph& graph, const std::string& home) {
  Shareable shown = WithoutPrivate(graph, home);
  return {std::string(kPage) + std::string(kMark) +
              Letters(Packed(WriteConf(shown.graph))),
          std::move(shown.taken_out)};
}

bool IsLink(const std::string& text) {
  const std::string_view link = Alone(text);
  const std::size_t mark = link.find(kMark);
  return mark != std::string_view::npos &&
         (mark == 0 || link.starts_with("https://") ||
          link.starts_with("http://")) &&
         link.find_first_of(" \t\r\n") == std::string_view::npos;
}

std::variant<model::Graph, std::string> FromLink(const std::string& link) {
  const std::string_view alone = Alone(link);
  const std::size_t mark = alone.find(kMark);
  const std::string packed =
      mark == std::string_view::npos
          ? ""
          : Bytes(alone.substr(mark + kMark.size()));
  if (!packed.empty() && packed[0] > kWay) {
    return "This link was made by a newer GstPipeStudio: update yours to open "
           "it";
  }
  if (const auto text = Unpacked(packed); text && packed[0] == kWay) {
    auto read = ReadConf(*text);
    if (auto* graph = std::get_if<model::Graph>(&read)) {
      return std::move(*graph);
    }
  }
  return "This link is not whole: copy it again, to its last character";
}

}  // namespace gps::doc
