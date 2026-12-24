// support.cc – see support.h.
// SPDX-License-Identifier: MIT
#include "doc/support/support.h"

#include <cctype>
#include <cstddef>
#include <cstdio>
#include <regex>
#include <string>
#include <vector>

#include "doc/privacy/privacy.h"
#include "os/machine/machine.h"

namespace gps::doc {
namespace {

constexpr const char* kIssueUrl =
    "https://github.com/mevlt01001/GstPipeStudio/issues/new";
constexpr std::size_t kMaxLine = 300;
constexpr std::size_t kMaxTitle = 120;
constexpr std::size_t kMaxUrl = 6000;  // the whole link, encoded

std::string Clip(const std::string& text, std::size_t max) {
  return text.size() <= max ? text : text.substr(0, max - 1) + "…";
}

// Kept as it is: RFC 3986's unreserved characters.
std::string Encoded(const std::string& text) {
  std::string out;
  for (const unsigned char c : text) {
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += static_cast<char>(c);
    } else {
      char hex[4];
      std::snprintf(hex, sizeof hex, "%%%02X", c);
      out += hex;
    }
  }
  return out;
}

// The report's parts, nothing private in a line, then the line clipped: a cut
// address would not be known as one.
struct Parts {
  std::string head;              // what happened and the details
  std::vector<std::string> log;  // newest last
};

Parts PartsOf(const SupportInfo& info) {
  const auto hide = [&info](const std::string& t) {
    return Clip(HidePrivate(t, info), kMaxLine);
  };
  Parts parts;
  parts.head = "**What happened**\n" +
               hide(info.action.empty() ? "(not recorded)" : info.action) +
               "\n\n**Details**\n- GstPipeStudio: " + info.app +
               "\n- OS: " + info.system + " (" + info.arch + ")";
  std::string gst = info.gstreamer.empty() ? "not started" : info.gstreamer;
  if (info.nvidia_elements >= 0) {
    gst += " (NVIDIA elements: " + std::to_string(info.nvidia_elements) + ")";
  }
  parts.head += "\n- GStreamer: " + gst;
  if (!info.driver.empty()) parts.head += "\n- NVIDIA driver: " + info.driver;
  if (!info.validation.empty()) {
    parts.head += "\n- Last validation: " + hide(info.validation);
  }
  for (const std::string& line : info.log) parts.log.push_back(hide(line));
  return parts;
}

// The log's frame and each of its lines, as they are joined.
constexpr const char* kLogStart = "\n\n**Log (last lines)**\n```";
constexpr const char* kLogEnd = "\n```";

std::string BodyOf(const Parts& parts, std::size_t from) {
  std::string out = parts.head;
  if (from >= parts.log.size()) return out;
  out += kLogStart;
  for (std::size_t i = from; i < parts.log.size(); ++i) {
    out += "\n" + parts.log[i];
  }
  return out + kLogEnd;
}

}  // namespace

SupportInfo ReportFrom(const os::Machine& machine, const std::string& app,
                       const std::string& gstreamer, const std::string& home) {
  SupportInfo info;
  info.app = app;
  info.system = machine.system;
  info.arch = machine.arch;
  info.driver = machine.driver;
  info.gstreamer = gstreamer;
  info.home = home;
  info.user = machine.user;
  info.host = machine.host;
  return info;
}

// Secrets are doc.privacy's. A home folder becomes ~, whoever's it is (a
// container or sudo has another HOME): what is in it helps to find the problem.
// The host's and the user's name anywhere else are replaced as whole words.
std::string HidePrivate(const std::string& text, const SupportInfo& info) {
  std::string out = WithoutSecrets(text);
  for (std::size_t at = 0; at < out.size(); ++at) {
    const std::size_t folder = HomeFolderAt(out, at, info.home);
    if (folder > 0) out.replace(at, folder, "~");
  }
  const auto word = [&out](const std::string& name, const char* with) {
    if (name.size() < 3) return;
    const std::string escaped = std::regex_replace(
        name, std::regex(R"([.^$|()\[\]{}*+?\\])"), R"(\$&)");
    out = std::regex_replace(out, std::regex("\\b" + escaped + "\\b"), with);
  };
  word(info.host, "<host>");  // first: it often holds the user's name
  word(info.user, "<user>");
  return out;
}

std::string ReportTitle(const SupportInfo& info) {
  return Clip(
      HidePrivate(info.title.empty() ? "Problem report" : info.title, info),
      kMaxTitle);
}

std::string ReportBody(const SupportInfo& info) {
  return BodyOf(PartsOf(info), 0);
}

std::string ReportUrl(const SupportInfo& info) {
  const Parts parts = PartsOf(info);
  const std::string start = std::string(kIssueUrl) +
                            "?title=" + Encoded(ReportTitle(info)) + "&body=";
  // Measured once, encoded: the oldest lines go until the link fits.
  std::size_t size = start.size() + Encoded(parts.head).size();
  std::vector<std::size_t> line_sizes;
  for (const std::string& line : parts.log) {
    line_sizes.push_back(Encoded("\n" + line).size());
    size += line_sizes.back();
  }
  const std::size_t frame = Encoded(kLogStart).size() + Encoded(kLogEnd).size();
  std::size_t from = 0;
  while (from < parts.log.size() && size + frame > kMaxUrl) {
    size -= line_sizes[from++];
  }
  return start + Encoded(BodyOf(parts, from));
}

}  // namespace gps::doc
