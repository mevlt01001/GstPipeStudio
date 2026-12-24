// packages.h – how to get a GStreamer element that is not installed.
// Secret: which of Ubuntu's packages brings it, what needs a graphics card or
// comes from somewhere else, what NVIDIA's images leave out, when a name is
// only a slip of the pen, which elements most people need, and the words for
// each. It asks the computer nothing: the caller tells what is there.
// SPDX-License-Identifier: MIT
#ifndef GPS_OS_PACKAGES_PACKAGES_H_
#define GPS_OS_PACKAGES_PACKAGES_H_

#include <string>
#include <vector>

namespace gps::os {

// An element that a pipeline names and this computer does not have.
struct Absent {
  std::string element;
  std::string package;  // Ubuntu's, to be installed; "" when none brings it
  std::string similar;  // the element that was probably meant, or ""
  std::string text;     // all of that in a sentence or two, for a person
  std::string command;  // what a person types to get it; "" when nothing helps

  bool operator==(const Absent&) const = default;
};

// Those of `elements` that are not among the `installed`, each once.
std::vector<Absent> NotInstalled(const std::vector<std::string>& elements,
                                 const std::vector<std::string>& installed);

// What a person reads: the texts and one command for all of them.
std::string Say(const std::vector<Absent>& absent);

// That command, "sudo apt install <package> …"; "" when none of them has one.
std::string InstallCommand(const std::vector<Absent>& absent);

// Something most people need sooner or later, and one element that shows
// whether it is here.
struct Usual {
  std::string brings;  // "H.264 encoding (x264enc)"
  Absent absent;
};

// Those that are not here.
std::vector<Usual> UsualMissing(const std::vector<std::string>& installed);

}  // namespace gps::os

#endif  // GPS_OS_PACKAGES_PACKAGES_H_
