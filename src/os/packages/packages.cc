// packages.cc – see packages.h.
// SPDX-License-Identifier: MIT
#include "os/packages/packages.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "os/packages/table.h"

namespace gps::os {
namespace {

using Names = std::vector<std::string>;

struct Entry {
  std::string element, package;
  std::string release;  // "": every one
};

const std::vector<Entry>& Ubuntu() {
  static const std::vector<Entry> kEntries = [] {
    std::vector<Entry> entries;
    std::istringstream table(kElementsOfUbuntu);
    std::string package, release;
    for (std::string word; table >> word;) {
      if (word.back() == ':') {
        word.pop_back();
        const std::size_t slash = word.find('/');
        package = word.substr(0, slash);
        release = slash == std::string::npos ? "" : word.substr(slash + 1);
      } else {
        entries.push_back({word, package, release});
      }
    }
    return entries;
  }();
  return kEntries;
}

// What no package's list can tell: elements that are there only where their
// hardware is, and elements that Ubuntu does not have.
struct Family {
  const char* elements;  // a '*' at the end of a name: whatever follows
  const char* package;   // Ubuntu's, or ""
  const char* about;
};
constexpr Family kFamilies[] = {
    {"cuda* nvautogpu* nvav1dec nvcudah* nvh264* nvh265* nvjpegdec nvjpegenc "
     "nvmpeg* nvvp8* nvvp9*",
     "gstreamer1.0-plugins-bad",
     "It needs an NVIDIA graphics card with NVIDIA's driver."},
    {"vaav1* vacompositor vadeinterlace vah264* vah265* vajpeg* vampeg2* "
     "vapostproc vavp8* vavp9*",
     "gstreamer1.0-plugins-bad",
     "It needs Intel or AMD graphics with a VA-API driver."},
    {"vaapi*", "gstreamer1.0-vaapi",
     "It needs Intel or AMD graphics with a VA-API driver."},
    {"msdk* qsv*", "gstreamer1.0-plugins-bad",
     "It needs Intel graphics with Intel's media driver."},
    {"v4l2sl*", "gstreamer1.0-plugins-bad",
     "It needs a board with a video codec chip, as a Raspberry Pi has."},
    {"v4l2*", "gstreamer1.0-plugins-good",
     "It needs a board with a video codec chip, as a Raspberry Pi has."},
    {"nvarguscamerasrc nvcompositor nvdrmvideosink nveglstreamsrc "
     "nvegltransform nvivafilter nvoverlaysink nvv4l2camerasrc nvvidconv "
     "nvvideosink",
     "",
     "It is for NVIDIA's Jetson computers, where the package "
     "nvidia-l4t-gstreamer brings it."},
    {"awss3sink dav1ddec fallbacksrc fallbackswitch gtk4paintablesink hlssink3 "
     "livesync ndisink ndisrc ndisrcdemux rav1enc reqwesthttpsrc rtspsrc2 "
     "togglerecord uriplaylistbin webrtcsink webrtcsrc whepclientsrc "
     "whepserversink whepsrc whipclientsink whipserversrc whipsink",
     "",
     "It is one of GStreamer's Rust plugins, which Ubuntu does not have "
     "(https://gitlab.freedesktop.org/gstreamer/gst-plugins-rs)."},
};
constexpr Family kDeepStream = {
    "nv*", "",
    "It is part of NVIDIA DeepStream "
    "(https://developer.nvidia.com/deepstream-sdk)."};

bool Has(const Family& family, const std::string& element) {
  std::istringstream names(family.elements);
  for (std::string name; names >> name;) {
    if (name.back() != '*'
            ? element == name
            : element.starts_with(name.substr(0, name.size() - 1))) {
      return true;
    }
  }
  return false;
}

// Some of what the package brings is installed.
bool IsHere(const std::string& package, const Names& installed) {
  return std::ranges::any_of(Ubuntu(),
                             [&](const Entry& e) {
                               return e.package == package &&
                                      std::ranges::count(installed, e.element) >
                                          0;
                             }) ||
         std::ranges::any_of(kFamilies, [&](const Family& f) {
           return package == f.package &&
                  std::ranges::any_of(installed, [&](const std::string& name) {
                    return Has(f, name);
                  });
         });
}

// As it is said: capitals, '-' and '_' make no difference.
std::string Said(const std::string& name) {
  std::string said;
  for (const char c : name) {
    if (c == '-' || c == '_') continue;
    said += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return said;
}

bool Digit(char c) { return c >= '0' && c <= '9'; }

// One letter missing, too many, another or swapped with the next, or a few
// more at the end (decodebin2, videoconverter). h265 is no slip for h264.
bool Slip(const std::string& written, const std::string& meant) {
  if (written.starts_with(meant)) return written.size() <= meant.size() + 3;
  const auto [w, m] = std::ranges::mismatch(written, meant);
  const std::string_view x(w, written.end()), y(m, meant.end());
  if (x.empty() || y.empty()) return x.size() + y.size() == 1;
  if (x.substr(1) == y || x == y.substr(1)) return true;
  if (x.substr(1) == y.substr(1)) return !Digit(x[0]) || !Digit(y[0]);
  return x.size() == y.size() && x.size() > 1 && x[0] == y[1] && x[1] == y[0] &&
         x.substr(2) == y.substr(2);
}

// The one of `names` that was meant, or "".
std::string Meant(const std::string& element, const Names& names) {
  // Its name in GStreamer 0.10, which many pages still show.
  std::string written = Said(element);
  for (const auto& [old, since] :
       {std::pair{"ffmpegcolorspace", "videoconvert"},
        {"ffdec", "avdec"},
        {"ffenc", "avenc"}}) {
    if (written.starts_with(old)) {
      written.replace(0, std::string_view(old).size(), since);
    }
  }
  std::string meant;  // of several the longest: playbin33 is playbin3
  for (const std::string& name : names) {
    const std::string said = Said(name);
    if (said == written) return name;
    if (said.size() > 3 && name.size() > meant.size() && Slip(written, said)) {
      meant = name;
    }
  }
  return meant;
}

constexpr char kApt[] = "sudo apt install ";

// NVIDIA takes some of Ubuntu's codecs out of its images; their packages still
// count as installed.
constexpr char kNvidiaPutsBack[] =
    "sudo bash "
    "/opt/nvidia/deepstream/deepstream/user_additional_install.sh";

Absent About(const std::string& element, const Names& installed) {
  Absent a;
  a.element = element;
  a.text = element + " is not installed.";
  const auto brings = [&](const std::string& package,
                          const std::string& release) {
    if (!IsHere(package, installed)) {
      a.package = package;
      a.command = kApt + package;
      a.text += " Ubuntu" + (release.empty() ? "" : " " + release) +
                " has it in " + package + ".";
    } else if (!release.empty()) {
      a.text += " Ubuntu " + release + " has it in " + package +
                ", but the version on this computer does not.";
    } else if (std::ranges::count(installed, "nvstreammux") > 0) {
      a.command = kNvidiaPutsBack;
      a.text +=
          " NVIDIA's DeepStream images leave it out, and bring a script that "
          "puts it back.";
    } else {
      a.command = std::string("sudo apt install --reinstall ") + package;
      a.text += " Its package " + package + " is here, but not all of it.";
    }
  };
  bool known = false;
  for (const Entry& e : Ubuntu()) {
    if (e.element != element) continue;
    brings(e.package, e.release);
    known = true;
  }
  if (known) return a;
  for (const Family& f : kFamilies) {
    if (!Has(f, element)) continue;
    a.text += std::string(" ") + f.about;
    if (*f.package && !IsHere(f.package, installed)) brings(f.package, "");
    return a;
  }
  a.similar = Meant(element, installed);
  if (a.similar.empty() && Has(kDeepStream, element)) {
    a.text += std::string(" ") + kDeepStream.about;
    return a;
  }
  if (a.similar.empty()) {
    Names names;
    for (const Entry& e : Ubuntu()) names.push_back(e.element);
    a.similar = Meant(element, names);
  }
  a.text = "There is no element " + element;
  a.text += a.similar.empty()
                ? ", and no package of Ubuntu brings one. Check its name, or "
                  "install the plugin it comes from."
                : ". Did you mean " + a.similar + "?";
  return a;
}

}  // namespace

std::vector<Absent> NotInstalled(const Names& elements,
                                 const Names& installed) {
  std::vector<Absent> absent;
  for (const std::string& element : elements) {
    if (std::ranges::count(installed, element) > 0 ||
        std::ranges::count(absent, element, &Absent::element) > 0) {
      continue;
    }
    absent.push_back(About(element, installed));
  }
  return absent;
}

std::string InstallCommand(const std::vector<Absent>& absent) {
  Names packages, commands;
  for (const Absent& a : absent) {
    Names& all = a.package.empty() ? commands : packages;
    const std::string& one = a.package.empty() ? a.command : a.package;
    if (!one.empty() && std::ranges::count(all, one) == 0) all.push_back(one);
  }
  std::string text;
  for (const std::string& package : packages) {
    text += (text.empty() ? kApt : " ") + package;
  }
  for (const std::string& command : commands) {
    text += (text.empty() ? "" : " && ") + command;
  }
  return text;
}

std::string Say(const std::vector<Absent>& absent) {
  const std::string command = InstallCommand(absent);
  std::string text;
  for (const Absent& a : absent) text += (text.empty() ? "" : "\n") + a.text;
  if (command.empty()) return text;
  if (absent.size() > 1) {
    return text + "\nTo install what can be installed: " + command;
  }
  text.back() = ':';  // "Ubuntu has it in <package>: <command>"
  return text + " " + command;
}

std::vector<Usual> UsualMissing(const Names& installed) {
  constexpr struct {
    const char *element, *brings;
  } kUsual[] = {
      {"videoconvert", "test pictures, converters, sound"},
      {"rtspsrc", "cameras, network streams, MP4, Matroska and VP8"},
      {"h265parse", "H.265, HLS, SRT and WebRTC"},
      {"x264enc", "the H.264 encoder"},
      {"avdec_h264", "the decoders and encoders of FFmpeg"},
      {"ximagesink", "video in a window, and text over it"},
      {"glimagesink", "drawing with the graphics card"},
      {"alsasink", "sound cards"},
  };
  std::vector<Usual> missing;
  for (const auto& [element, brings] : kUsual) {
    for (Absent& a : NotInstalled({element}, installed)) {
      missing.push_back({brings, std::move(a)});
    }
  }
  return missing;
}

}  // namespace gps::os
