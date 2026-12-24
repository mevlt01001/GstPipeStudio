// mismatch.cc – see mismatch.h.
// SPDX-License-Identifier: MIT
#include "model/mismatch/mismatch.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "model/caps/caps.h"
#include "model/capswords/capswords.h"

namespace gps::model {
namespace {

// 640 -> 640, 30/1 -> 30; also what a range of a number type begins with.
double Number(const std::string& text) {
  char* rest = nullptr;
  const double value = std::strtod(text.c_str(), &rest);
  if (*rest != '/') return value;
  const double over = std::strtod(rest + 1, nullptr);
  return over == 0 ? 0 : value / over;
}

bool In(const std::string& value, const CapsField& field) {
  if (field.kind != "range") {
    return std::find(field.values.begin(), field.values.end(), value) !=
           field.values.end();
  }
  return field.values.size() < 2 || (Number(value) >= Number(field.values[0]) &&
                                     Number(value) <= Number(field.values[1]));
}

bool Meet(const CapsField& a, const CapsField& b) {
  if (a.kind == "range" && b.kind == "range") {
    return a.values.size() < 2 || b.values.size() < 2 ||
           (Number(a.values[0]) <= Number(b.values[1]) &&
            Number(b.values[0]) <= Number(a.values[1]));
  }
  const CapsField& listed = a.kind == "range" ? b : a;
  const CapsField& other = a.kind == "range" ? a : b;
  return listed.values.empty() ||
         std::any_of(listed.values.begin(), listed.values.end(),
                     [&](const std::string& v) { return In(v, other); });
}

const CapsField* Find(const CapsStructure& s, const std::string& name) {
  for (const CapsField& f : s.fields) {
    if (f.name == name) return &f;
  }
  return nullptr;
}

// The names of the fields that both have and that cannot be the same.
std::vector<std::string> Apart(const CapsStructure& a, const CapsStructure& b) {
  std::vector<std::string> out;
  for (const CapsField& f : a.fields) {
    const CapsField* other = Find(b, f.name);
    if (other && !Meet(f, *other)) out.push_back(f.name);
  }
  return out;
}

bool SameMemory(const CapsStructure& a, const CapsStructure& b) {
  return MayMeet({{"", a.features, {}}}, {{"", b.features, {}}});
}

// How far apart two are: another kind of data, another memory, other fields.
std::size_t Distance(const CapsStructure& a, const CapsStructure& b) {
  constexpr std::size_t kMedia = 1000, kMemory = 100;
  return (a.media == b.media ? 0 : kMedia) + (SameMemory(a, b) ? 0 : kMemory) +
         (a.media == b.media ? Apart(a, b).size() : 0);
}

// ---- in words

// "I420", "I420 or NV12", "I420, NV12 or 5 others"
std::string Listed(const std::vector<std::string>& values) {
  constexpr std::size_t kMost = 3;
  std::string out;
  const bool cut = values.size() > kMost;
  const std::size_t shown = cut ? kMost - 1 : values.size();
  for (std::size_t i = 0; i < shown; ++i) {
    if (i > 0) out += !cut && i + 1 == shown ? " or " : ", ";
    out += values[i];
  }
  return cut ? out + " or " + std::to_string(values.size() - shown) + " others"
             : out;
}

std::string ValueWords(const CapsField& f) {
  if (f.kind == "range" && f.values.size() >= 2) {
    return f.values[0] + " to " + f.values[1];
  }
  return Listed(f.values);
}

// One field of a structure as a person says it.
std::string FieldWords(const CapsStructure& s, const std::string& name) {
  const CapsField* f = Find(s, name);
  if (!f) return "";
  if (name == "width" || name == "height") {
    const CapsField *w = Find(s, "width"), *h = Find(s, "height");
    if (w && h && w->kind == "fixed" && h->kind == "fixed") {
      return w->values[0] + "×" + h->values[0];
    }
    return "a " + name + " of " + ValueWords(*f);
  }
  if (name == "framerate" || name == "rate") {
    if (f->kind != "fixed") return "a rate of " + ValueWords(*f);
    const std::vector<std::string> said =
        WordsOf(s.media + ", " + name + "=" + f->values[0]).brief;
    return said.empty() || Number(f->values[0]) == 0 ? "no fixed rate"
                                                     : said.back();
  }
  if (name == "format") return ValueWords(*f);
  if (name == "channels") {
    const std::string n = ValueWords(*f);
    return n + (n == "1" ? " channel" : " channels");
  }
  return name + " " + ValueWords(*f);
}

// In the middle of a sentence: "raw video".
std::string KindWords(const std::string& media) {
  std::string words = MediaWords(media);
  if (words.starts_with("Raw ")) words[0] = 'r';
  return words;
}

std::string MemoryWords(const CapsStructure& s) {
  constexpr std::string_view kPrefix = "memory:";
  for (const std::string& f : s.features) {
    if (!f.starts_with(kPrefix)) continue;
    const std::string kind = f.substr(kPrefix.size());
    if (kind == "NVMM" || kind == "CUDAMemory") return "NVIDIA's memory";
    if (kind == "GLMemory") return "OpenGL's memory";
    if (kind != "SystemMemory") return kind + " memory";
  }
  return "the computer's own memory";
}

// ---- what turns one into the other

using Names = std::vector<std::string>;

Names ForField(const CapsStructure& s, const std::string& name) {
  if (s.media == "video/x-raw") {
    if (name == "framerate" || name == "max-framerate") return {"videorate"};
    if (MemoryWords(s) == "NVIDIA's memory") return {"nvvideoconvert"};
    if (name == "width" || name == "height" || name == "pixel-aspect-ratio") {
      return {"videoscale"};
    }
    if (name == "interlace-mode") return {"deinterlace"};
    return {"videoconvert"};
  }
  if (s.media == "audio/x-raw") {
    return {name == "rate" ? "audioresample" : "audioconvert"};
  }
  // How it is cut into pieces, not what it is: its parser's work.
  static const std::map<std::string, std::string> kParsers{
      {"video/x-h264", "h264parse"},
      {"video/x-h265", "h265parse"},
      {"audio/mpeg", "aacparse"}};
  const auto parser = kParsers.find(s.media);
  const bool cut = name == "stream-format" || name == "alignment" ||
                   name == "parsed" || name == "framed";
  return cut && parser != kParsers.end() ? Names{parser->second} : Names{};
}

Names ForMemory(const CapsStructure& given, const CapsStructure& asked) {
  const std::string from = MemoryWords(given), to = MemoryWords(asked);
  if (from == "NVIDIA's memory" || to == "NVIDIA's memory") {
    return {"nvvideoconvert", "nvvidconv"};
  }
  if (from == "OpenGL's memory") return {"gldownload"};
  if (to == "OpenGL's memory") return {"glupload"};
  return {"vapostproc", "vaapipostproc"};
}

Names ForMedia(const CapsStructure& given, const CapsStructure& asked) {
  static const std::map<std::string, Names> kEncoders{
      {"video/x-h264", {"x264enc", "openh264enc"}},
      {"video/x-h265", {"x265enc"}},
      {"video/x-vp8", {"vp8enc"}},
      {"video/x-vp9", {"vp9enc"}},
      {"image/jpeg", {"jpegenc"}},
      {"image/png", {"pngenc"}}};
  static const std::map<std::string, Names> kSoundEncoders{
      {"audio/mpeg", {"avenc_aac", "voaacenc"}},
      {"audio/x-opus", {"opusenc"}},
      {"audio/x-vorbis", {"vorbisenc"}},
      {"audio/x-flac", {"flacenc"}}};
  static const std::map<std::string, Names> kDecoders{
      {"video/x-h264", {"avdec_h264", "openh264dec"}},
      {"video/x-h265", {"avdec_h265", "libde265dec"}},
      {"video/x-vp8", {"vp8dec"}},
      {"video/x-vp9", {"vp9dec"}},
      {"image/jpeg", {"jpegdec"}},
      {"image/png", {"pngdec"}},
      {"audio/mpeg", {"avdec_aac", "faad"}},
      {"audio/x-opus", {"opusdec"}},
      {"audio/x-vorbis", {"vorbisdec"}},
      {"audio/x-flac", {"flacdec"}}};
  static const std::map<std::string, Names> kDepayloaders{
      {"video/x-h264", {"rtph264depay"}}, {"video/x-h265", {"rtph265depay"}},
      {"video/x-vp8", {"rtpvp8depay"}},   {"video/x-vp9", {"rtpvp9depay"}},
      {"image/jpeg", {"rtpjpegdepay"}},   {"audio/x-opus", {"rtpopusdepay"}},
      {"audio/mpeg", {"rtpmp4gdepay"}}};
  static const std::map<std::string, Names> kPayloaders{
      {"video/x-h264", {"rtph264pay"}}, {"video/x-h265", {"rtph265pay"}},
      {"video/x-vp8", {"rtpvp8pay"}},   {"video/x-vp9", {"rtpvp9pay"}},
      {"image/jpeg", {"rtpjpegpay"}},   {"audio/x-opus", {"rtpopuspay"}},
      {"audio/mpeg", {"rtpmp4gpay"}}};
  const auto in = [](const std::map<std::string, Names>& from,
                     const std::string& key) {
    const auto it = from.find(key);
    return it == from.end() ? Names{} : it->second;
  };
  const bool sound = given.media.starts_with("audio/");
  if (given.media == "video/x-raw") return in(kEncoders, asked.media);
  if (given.media == "audio/x-raw") return in(kSoundEncoders, asked.media);
  if (asked.media == (sound ? "audio/x-raw" : "video/x-raw")) {
    return in(kDecoders, given.media);
  }
  if (given.media == "application/x-rtp") return in(kDepayloaders, asked.media);
  if (asked.media == "application/x-rtp") return in(kPayloaders, given.media);
  return {};
}

}  // namespace

Mismatch MismatchOf(const std::vector<CapsStructure>& given,
                    const std::vector<CapsStructure>& asked) {
  Mismatch out;
  const CapsStructure *from = nullptr, *to = nullptr;
  std::size_t nearest = 0;
  for (const CapsStructure& g : given) {
    for (const CapsStructure& a : asked) {
      const std::size_t far = Distance(g, a);
      if (from && far >= nearest) continue;
      from = &g;
      to = &a;
      nearest = far;
    }
  }
  if (!from || nearest == 0) return out;

  if (from->media != to->media) {
    // All that the other side takes, not only the closest.
    std::vector<std::string> kinds;
    for (const CapsStructure& a : asked) {
      const std::string words = KindWords(a.media);
      if (std::find(kinds.begin(), kinds.end(), words) == kinds.end()) {
        kinds.push_back(words);
      }
    }
    out.given = KindWords(from->media);
    out.asked = Listed(kinds);
    for (const CapsStructure& a : asked) {
      if (out.between.empty()) out.between = ForMedia(*from, a);
    }
    return out;
  }
  if (!SameMemory(*from, *to)) {
    out.given = "data in " + MemoryWords(*from);
    out.asked = "data in " + MemoryWords(*to);
    out.between = ForMemory(*from, *to);
    return out;
  }
  std::vector<std::string> said;
  for (const std::string& name : Apart(*from, *to)) {
    const std::string g = FieldWords(*from, name), a = FieldWords(*to, name);
    if (std::find(said.begin(), said.end(), g) == said.end()) {
      said.push_back(g);
      out.given += (out.given.empty() ? "" : ", ") + g;
      out.asked += (out.asked.empty() ? "" : ", ") + a;
    }
    for (const std::string& factory : ForField(*from, name)) {
      if (std::find(out.between.begin(), out.between.end(), factory) ==
          out.between.end()) {
        out.between.push_back(factory);
      }
    }
  }
  return out;
}

std::string Sentence(const Mismatch& m, const std::string& giver,
                     const std::string& taker, bool as_asked) {
  if (m.given.empty()) {
    return (taker.empty() ? "The link" : taker) + " refused what " + giver +
           " gives.";
  }
  std::string but = ", but " + taker + " takes only ";
  std::string where = " between them.";
  if (taker.empty()) {
    but = ", but the link behind it asks for ";
    where = " behind " + giver + ".";
  } else if (as_asked) {
    but = ", as the link behind it asks" + but;
    where = " in front of " + taker + ".";
  }
  std::string out = giver + " gives " + m.given + but + m.asked + ".";
  if (!m.between.empty()) out += " Put " + m.between.front() + where;
  return out;
}

}  // namespace gps::model
