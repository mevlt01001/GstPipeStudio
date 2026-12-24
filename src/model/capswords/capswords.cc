// capswords.cc – see capswords.h.
// SPDX-License-Identifier: MIT
#include "model/capswords/capswords.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gps::model {
namespace {

std::string Trimmed(std::string_view text) {
  const auto first = text.find_first_not_of(" \t\n");
  if (first == std::string_view::npos) return "";
  return std::string(
      text.substr(first, text.find_last_not_of(" \t\n") - first + 1));
}

// The first structure's parts: its media type, then each "name=value".
std::vector<std::string> Parts(const std::string& caps) {
  std::vector<std::string> parts(1);
  int depth = 0;
  bool quoted = false;
  for (std::size_t i = 0; i < caps.size(); ++i) {
    const char c = caps[i];
    if (quoted && c == '\\' && i + 1 < caps.size()) {
      parts.back() += c;
      parts.back() += caps[++i];
      continue;
    }
    if (c == '"') quoted = !quoted;
    if (!quoted) {
      if (std::string_view("({[<").find(c) != std::string_view::npos) ++depth;
      if (std::string_view(")}]>").find(c) != std::string_view::npos) --depth;
      if (c == ';' && depth == 0) break;
      if (c == ',' && depth == 0) {
        parts.emplace_back();
        continue;
      }
    }
    parts.back() += c;
  }
  for (std::string& p : parts) p = Trimmed(p);
  return parts;
}

// "(string)\"a b\"" -> "a b"
std::string Value(std::string text) {
  if (text.starts_with('(')) {
    const auto end = text.find(')');
    if (end != std::string::npos) text = Trimmed(text.substr(end + 1));
  }
  if (text.size() >= 2 && text.front() == '"' && text.back() == '"') {
    text = text.substr(1, text.size() - 2);
  }
  return text;
}

}  // namespace

std::string MediaWords(const std::string& type) {
  static const std::map<std::string, std::string> kKnown{
      {"video/x-raw", "Raw video"}, {"audio/x-raw", "Raw audio"},
      {"video/x-h264", "H.264"},    {"video/x-h265", "H.265"},
      {"video/x-av1", "AV1"},       {"video/x-vp8", "VP8"},
      {"video/x-vp9", "VP9"},       {"image/jpeg", "JPEG"},
      {"image/png", "PNG"},         {"audio/x-opus", "Opus"},
      {"audio/mpeg", "MPEG audio"}, {"text/x-raw", "Text"},
      {"application/x-rtp", "RTP"}, {"video/quicktime", "MP4 file"},
      {"video/mpegts", "MPEG-TS"},  {"video/x-matroska", "Matroska file"},
      {"audio/x-flac", "FLAC"},     {"audio/x-vorbis", "Vorbis"}};
  const auto it = kKnown.find(type);
  return it == kKnown.end() ? type : it->second;
}

namespace {

// 30/1 -> "30", 30000/1001 -> "29.97"
std::string Rate(const std::string& fraction) {
  const auto slash = fraction.find('/');
  const double over = slash == std::string::npos
                          ? 1
                          : std::strtod(fraction.c_str() + slash + 1, nullptr);
  const double rate = std::strtod(fraction.c_str(), nullptr);
  if (rate <= 0 || over <= 0) return "";
  char text[32];
  std::snprintf(text, sizeof text, "%.2f", rate / over);
  std::string out = text;
  while (out.back() == '0') out.pop_back();
  if (out.back() == '.') out.pop_back();
  return out;
}

std::string Hertz(const std::string& rate) {
  const std::string khz = Rate(rate + "/1000");
  return khz.empty() ? "" : khz + " kHz";
}

std::string Joined(const std::string& a, const std::string& b) {
  return a + (a.empty() || b.empty() ? "" : " · ") + b;
}

std::string Memory(const std::string& features) {
  constexpr std::string_view kPrefix = "memory:";
  const auto at = features.find(kPrefix);
  if (at == std::string::npos) return "";
  const auto from = at + kPrefix.size();
  return Trimmed(features.substr(from, features.find(',', from) - from));
}

}  // namespace

CapsWords WordsOf(const std::string& caps) {
  CapsWords words;
  const std::vector<std::string> parts = Parts(caps);
  if (parts[0].empty()) return words;
  std::string type = parts[0];
  std::string memory;
  if (const auto open = type.find('('); open != std::string::npos) {
    memory = Memory(type.substr(open + 1, type.rfind(')') - open - 1));
    type = Trimmed(type.substr(0, open));
  }
  std::vector<std::pair<std::string, std::string>> fields;
  for (std::size_t i = 1; i < parts.size(); ++i) {
    const auto equals = parts[i].find('=');
    if (equals == std::string::npos) continue;
    fields.emplace_back(Trimmed(parts[i].substr(0, equals)),
                        Value(Trimmed(parts[i].substr(equals + 1))));
  }
  const auto take = [&fields](const std::string& name) {
    for (auto it = fields.begin(); it != fields.end(); ++it) {
      if (it->first != name) continue;
      std::string value = it->second;
      fields.erase(it);
      return value;
    }
    return std::string();
  };
  const auto say = [&words](const char* what, const std::string& value) {
    if (!value.empty()) words.all.emplace_back(what, value);
  };

  const std::string width = take("width");
  const std::string height = take("height");
  const std::string size = !width.empty() && !height.empty()
                               ? width + "×" + height
                           : !width.empty()  ? width + " wide"
                           : !height.empty() ? height + " high"
                                             : "";
  const std::string format = take("format");
  const bool video = !type.starts_with("audio/");
  const std::string fps = video ? Rate(take("framerate")) : "";
  const std::string hertz = video ? "" : Hertz(take("rate"));
  const std::string channels = video ? "" : take("channels");

  say("What", MediaWords(type));
  say("Size", size);
  say("Format", format);
  say("Frame rate", fps.empty() ? "" : fps + " fps");
  say("Sample rate", hertz);
  say("Channels", channels);
  say("Memory", memory);
  words.all.insert(words.all.end(), fields.begin(), fields.end());

  const bool raw = type.ends_with("/x-raw");
  std::vector<std::string> lines{
      raw ? "" : MediaWords(type),
      size,
      format,
      fps.empty() ? "" : fps + " fps",
      Joined(hertz, channels.empty() ? "" : channels + " ch"),
      memory.empty() || memory == "SystemMemory" ? "" : memory + " memory"};
  for (const std::string& line : lines) {
    if (!line.empty() && words.brief.size() < 4) words.brief.push_back(line);
  }
  if (words.brief.empty()) words.brief.push_back(MediaWords(type));
  return words;
}

}  // namespace gps::model
