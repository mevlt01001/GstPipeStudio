// packages_test.cc – os.packages: what is said of an element that is not here.
// SPDX-License-Identifier: MIT
#include "os/packages/packages.h"

#include <string>
#include <vector>

#include "testing/check.h"

namespace os = gps::os;
namespace testing = gps::testing;

namespace {

using Names = std::vector<std::string>;

// A computer with the packages base and good, and a piece of bad.
const Names kInstalled{
    "audioconvert", "autovideosink", "decodebin",   "filesrc",
    "h264parse",    "h265parse",     "matroskamux", "playbin",
    "playbin3",     "queue",         "queue2",      "rtph264pay",
    "rtspsrc",      "videoconvert",  "videoscale",  "videotestsrc"};

os::Absent About(const std::string& element,
                 const Names& installed = kInstalled) {
  const auto absent = os::NotInstalled({element}, installed);
  GPS_CHECK_EQ(absent.size(), 1U);
  return absent.empty() ? os::Absent{} : absent.front();
}

std::string Meant(const std::string& element) { return About(element).similar; }

}  // namespace

int main() {
  // What is here is not told, what is not is told once.
  GPS_CHECK(os::NotInstalled({"videotestsrc", "queue"}, kInstalled).empty());
  GPS_CHECK_EQ(os::Say({}), "");
  GPS_CHECK_EQ(os::InstallCommand({}), "");
  GPS_CHECK_EQ(
      os::NotInstalled({"queue", "x264enc", "x264enc"}, kInstalled).size(), 1U);

  // A package of Ubuntu.
  const os::Absent x264enc = About("x264enc");
  GPS_CHECK_EQ(x264enc.package, "gstreamer1.0-plugins-ugly");
  GPS_CHECK_EQ(os::Say({x264enc}),
               "x264enc is not installed. Ubuntu has it in "
               "gstreamer1.0-plugins-ugly: sudo apt install "
               "gstreamer1.0-plugins-ugly");
  // Ubuntu's own index does not name this one, and many pipelines need it.
  GPS_CHECK_EQ(About("souphttpsrc", {}).package, "gstreamer1.0-plugins-good");

  // Several: one command, each package once.
  const auto several = os::NotInstalled(
      {"x264enc", "avdec_h264", "mpeg2dec", "nvinfer"}, kInstalled);
  GPS_CHECK_EQ(
      os::Say(several),
      "x264enc is not installed. Ubuntu has it in gstreamer1.0-plugins-ugly.\n"
      "avdec_h264 is not installed. Ubuntu has it in gstreamer1.0-libav.\n"
      "mpeg2dec is not installed. Ubuntu has it in gstreamer1.0-plugins-ugly.\n"
      "nvinfer is not installed. It is part of NVIDIA DeepStream "
      "(https://developer.nvidia.com/deepstream-sdk).\n"
      "To install what can be installed: sudo apt install "
      "gstreamer1.0-plugins-ugly "
      "gstreamer1.0-libav");

  // A package that is here cannot bring it: only a newer Ubuntu's does.
  GPS_CHECK_EQ(os::Say({About("svtav1enc")}),
               "svtav1enc is not installed. Ubuntu 24.04 has it in "
               "gstreamer1.0-plugins-bad, but the version on this computer "
               "does not.");
  GPS_CHECK_EQ(About("svtav1enc", {}).package, "gstreamer1.0-plugins-bad");

  // Hardware first; the package only when it is not here.
  GPS_CHECK_EQ(os::Say({About("nvh264dec")}),
               "nvh264dec is not installed. It needs an NVIDIA graphics card "
               "with NVIDIA's driver.");
  GPS_CHECK_EQ(os::Say({About("nvh264dec", {})}),
               "nvh264dec is not installed. It needs an NVIDIA graphics card "
               "with NVIDIA's driver. Ubuntu has it in "
               "gstreamer1.0-plugins-bad: sudo apt install "
               "gstreamer1.0-plugins-bad");
  GPS_CHECK_EQ(About("vaapih264dec").package, "gstreamer1.0-vaapi");
  GPS_CHECK_EQ(About("vaapih264dec", {"vaapisink"}).package, "");
  GPS_CHECK(testing::Contains(About("nvvidconv").text, "Jetson"));
  GPS_CHECK(testing::Contains(About("webrtcsink").text, "Rust plugins"));

  // A slip of the pen, a name of another time.
  GPS_CHECK_EQ(os::Say({About("videoconvertt")}),
               "There is no element videoconvertt. Did you mean videoconvert?");
  GPS_CHECK_EQ(Meant("vidoeconvert"), "videoconvert");
  GPS_CHECK_EQ(Meant("videoconvet"), "videoconvert");
  GPS_CHECK_EQ(Meant("videosconvert"), "videoconvert");
  GPS_CHECK_EQ(Meant("videocomvert"), "videoconvert");
  GPS_CHECK_EQ(Meant("videoconverter"), "videoconvert");
  GPS_CHECK_EQ(Meant("Video-Convert"), "videoconvert");
  GPS_CHECK_EQ(Meant("decodebin2"), "decodebin");
  GPS_CHECK_EQ(Meant("playbin33"), "playbin3");
  GPS_CHECK_EQ(Meant("ffmpegcolorspace"), "videoconvert");
  GPS_CHECK_EQ(Meant("ffdec_h264"), "avdec_h264");  // not installed either
  GPS_CHECK_EQ(About("nvinfr", {"nvinfer"}).similar, "nvinfer");
  // Another number, or the other direction, is no slip.
  GPS_CHECK_EQ(Meant("rtph268pay"), "");
  GPS_CHECK_EQ(Meant("x264dec"), "");
  GPS_CHECK_EQ(os::Say({About("myfilter")}),
               "There is no element myfilter, and no package of Ubuntu brings "
               "one. Check its name, or install the plugin it comes from.");

  // The package is here, the element is not: something took it away.
  GPS_CHECK_EQ(os::Say({About("x264enc", {"asfdemux"})}),
               "x264enc is not installed. Its package "
               "gstreamer1.0-plugins-ugly is here, but not all of it: sudo apt "
               "install --reinstall gstreamer1.0-plugins-ugly");
  // NVIDIA did, in its images. One command puts all of it back.
  const Names nvidia{"asfdemux", "nvstreammux", "rtspsrc"};
  const auto left_out =
      os::NotInstalled({"x264enc", "vp8dec", "avdec_h264"}, nvidia);
  GPS_CHECK_EQ(left_out.front().text,
               "x264enc is not installed. NVIDIA's DeepStream images leave it "
               "out, and bring a script that puts it back.");
  GPS_CHECK_EQ(os::InstallCommand(left_out),
               "sudo apt install gstreamer1.0-libav && sudo bash "
               "/opt/nvidia/deepstream/deepstream/user_additional_install.sh");

  // What most people need.
  GPS_CHECK_EQ(os::UsualMissing({}).size(), 8U);
  std::vector<os::Absent> missing;
  for (const os::Usual& u : os::UsualMissing(kInstalled)) {
    missing.push_back(u.absent);
  }
  GPS_CHECK_EQ(missing.size(), 5U);
  GPS_CHECK_EQ(os::InstallCommand(missing),
               "sudo apt install gstreamer1.0-plugins-ugly gstreamer1.0-libav "
               "gstreamer1.0-x gstreamer1.0-gl gstreamer1.0-alsa");
  return testing::Finish("packages_test");
}
