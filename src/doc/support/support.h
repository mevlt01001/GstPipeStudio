// support.h – a problem report the user sends as a GitHub issue.
// Secret: what a report holds and in what order, what never leaves the computer
// (the home folder, the user's and the host's name), how long a line may be,
// and how a report fits in an issue's link (the oldest log lines go first).
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_SUPPORT_SUPPORT_H_
#define GPS_DOC_SUPPORT_SUPPORT_H_

#include <string>
#include <vector>

#include "os/machine/machine.h"

namespace gps::doc {

struct SupportInfo {
  std::string title;             // what went wrong, in a few words
  std::string action;            // what the user was doing
  std::string validation;        // the last validation's state
  std::vector<std::string> log;  // newest last
  // The computer, filled by whoever knows it.
  std::string app, system, arch, gstreamer, driver;
  int nvidia_elements = -1;  // -1: not known
  // What must never leave the computer.
  std::string home, user, host;
};

// A report that knows its computer; home: the user's own folder.
SupportInfo ReportFrom(const os::Machine& machine, const std::string& app,
                       const std::string& gstreamer, const std::string& home);

std::string HidePrivate(const std::string& text, const SupportInfo& info);
std::string ReportTitle(const SupportInfo& info);
std::string ReportBody(const SupportInfo& info);  // Markdown, every log line
std::string ReportUrl(const SupportInfo& info);   // a new issue, filled in

}  // namespace gps::doc

#endif  // GPS_DOC_SUPPORT_SUPPORT_H_
