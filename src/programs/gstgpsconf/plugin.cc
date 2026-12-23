// plugin.cc – libgstgpsconf.so: every *.conf in GPS_PIPELINE_PATH is a
// GStreamer element named after its file. tests/plugin/plugin_test.py is its
// acceptance test. A gate: it reads the environment, finds and plans the .conf
// files (templates from <conf folder>/templates, then GPS_TEMPLATE_PATH) and
// hands each plan to gst.pipeline's BinHost; a file that cannot be read or
// planned is skipped. It holds no rule and sees no GStreamer type.
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cstdlib>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/conffile/conffile.h"
#include "doc/planning/planning.h"
#include "gst/pipeline/bin_host.h"
#include "model/plan/plan.h"
#include "os/files/files.h"

namespace {

namespace doc = gps::doc;
namespace gst = gps::gst;
namespace model = gps::model;
namespace os = gps::os;

const char* const kSuffix = ".conf";

std::vector<std::string> Folders(const char* variable) {
  const char* value = std::getenv(variable);
  return os::PathList(value ? value : "");
}

void Load(gst::PluginLoad& plugin) {
  plugin.DependOnFiles("GPS_PIPELINE_PATH", kSuffix);
  const std::vector<std::string> libraries = Folders("GPS_TEMPLATE_PATH");
  std::vector<std::pair<std::string, std::string>> found;  // element name, file
  for (const std::string& dir : Folders("GPS_PIPELINE_PATH")) {
    for (const std::string& file : os::FilesIn(dir, kSuffix)) {
      const std::string name = file.substr(dir.size() + 1);
      found.emplace_back(
          name.substr(0, name.size() - std::string(kSuffix).size()), file);
    }
  }
  std::sort(found.begin(), found.end());
  for (const auto& [name, file] : found) {
    const auto text = os::ReadFile(file);
    auto planned = text ? doc::PlanOfConf(*text, os::FolderOf(file), libraries)
                        : std::string("cannot read the file");
    if (auto* why = std::get_if<std::string>(&planned)) {
      plugin.Warn(file + " skipped: " + *why);
      continue;
    }
    const std::string long_name = std::get<model::Graph>(doc::ReadConf(*text))
                                      .header()
                                      .name;  // read once already
    auto why = plugin.Define({name,
                              "GstGpsConf_" + name,
                              long_name,
                              "GstPipeStudio pipeline from " + file,
                              std::get<model::Plan>(planned),
                              {},
                              nullptr});
    if (why) plugin.Warn(file + " skipped: " + *why);
  }
}

}  // namespace

GPS_GST_PLUGIN(gpsconf, "GstPipeStudio .conf files as elements", "3.0", Load)
