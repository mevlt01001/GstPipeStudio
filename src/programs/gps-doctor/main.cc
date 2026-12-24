// main.cc – gps-doctor: whether the studio can run here, and a problem report
// to send.
//   gps-doctor check
//   gps-doctor report [--title <text>] [--action <text>]
//                     [--validation <text>] [--log <file>]
// One JSON line. check: exit 0 ready, 1 not; what most people need and is not
// here. report: the issue's title, body
// and link, nothing private in them; it opens nothing. 2: usage. It reads
// arguments and the computer, wires the modules and holds no rule.
// SPDX-License-Identifier: MIT
#include <cstddef>
#include <cstdio>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "doc/environment/environment.h"
#include "doc/support/support.h"
#include "engine/supervisor/supervisor.h"
#include "forge/store/store.h"
#include "gst/base/init.h"
#include "json/json.h"
#include "model/catalog/catalog.h"
#include "os/cli/cli.h"
#include "os/files/files.h"
#include "os/machine/machine.h"
#include "os/places/places.h"
#include "os/toolchain/toolchain.h"
#include "wire/wire.h"

namespace {

namespace doc = gps::doc;
namespace os = gps::os;

const char* const kHelp = R"(Usage: gps-doctor check
       gps-doctor report [--title <text>] [--action <text>]
                         [--validation <text>] [--log <file>]

check    Whether the studio can run on this computer, and if not, why; which
         usual parts are not installed, and the one command that installs them
report   A problem report to send, without your name, folders or computer's
         name; nothing is sent

The answer is one line of JSON on stdout; what happens meanwhile is on stderr.
Exit: 0 ready, 1 not, 2 wrong arguments.
)";

const char* const kUsage =
    "gps-doctor check | report [--title <text>] [--action <text>] "
    "[--validation <text>] [--log <file>]";

int Usage(os::JsonOut& out) {
  std::fprintf(stderr, "%s\n", kUsage);
  out.Line(gps::wire::ToJson(gps::wire::ErrorReply{kUsage}));
  return 2;
}

struct Found {
  doc::Readiness readiness;
  gps::model::VersionInfo version;
  std::vector<doc::Lack> lacking;
};

Found Ask() {
  std::string init_error;
  gps::gst::Init(nullptr, nullptr, &init_error);
  const os::Places places = os::places();
  gps::engine::SupervisorEngine engine(
      {places.worker, {gps::forge::Binaries(places.plugins)}});
  Found found;
  if (init_error.empty()) {
    found.version = engine.Version();
    found.lacking =
        doc::Lacking(engine.Factories(), os::CanBuild({"gstreamer-1.0"}));
  }
  found.readiness = doc::Check(init_error, found.version);
  return found;
}

int Check(os::JsonOut& out) {
  const Found found = Ask();
  const os::Machine m = os::ReadMachine();
  gps::json::Writer w;
  w.BeginObject()
      .Key("ok")
      .Boolean(true)
      .Key("ready")
      .Boolean(found.readiness.ready)
      .Key("text")
      .String(found.readiness.text)
      .Key("app")
      .String(os::Version())
      .Key("system")
      .String(m.system)
      .Key("arch")
      .String(m.arch)
      .Key("driver")
      .String(m.driver)
      .Key("gstreamer")
      .String(found.version.gstreamer.version)
      .Key("minimum")
      .String(std::to_string(doc::kMinGst.major) + "." +
              std::to_string(doc::kMinGst.minor))
      .Key("nvidia_elements")
      .Integer(found.version.nvidia.elements)
      .Key("missing")
      .BeginArray();
  for (const doc::Lack& lack : found.lacking) {
    w.BeginObject()
        .Key("purpose")
        .String(lack.purpose)
        .Key("element")
        .String(lack.part.element)
        .Key("text")
        .String(lack.part.text)
        .Key("command")
        .String(lack.part.command)
        .End();
  }
  w.End().Key("install").String(doc::InstallCommand(found.lacking)).End();
  out.Line(w.str());
  return found.readiness.ready ? 0 : 1;
}

int Report(os::JsonOut& out, const std::map<std::string, std::string>& given) {
  const auto value = [&given](const char* key) {
    const auto it = given.find(key);
    return it == given.end() ? std::string() : it->second;
  };
  doc::SupportInfo info;
  info.title = value("--title");
  info.action = value("--action");
  info.validation = value("--validation");
  if (const std::string log = value("--log"); !log.empty()) {
    const auto text = os::ReadFile(log);
    if (!text) {
      gps::json::Writer w;
      out.Line(w.BeginObject()
                   .Key("ok")
                   .Boolean(false)
                   .Key("error")
                   .String("cannot read " + log)
                   .End()
                   .str());
      return 1;
    }
    std::istringstream lines(*text);
    for (std::string line; std::getline(lines, line);) info.log.push_back(line);
  }
  const Found found = Ask();
  const os::Machine m = os::ReadMachine();
  info.app = os::Version();
  info.system = m.system;
  info.arch = m.arch;
  info.driver = m.driver;
  info.gstreamer = found.version.gstreamer.version;
  if (found.readiness.ready) {
    info.nvidia_elements = found.version.nvidia.elements;
  }
  info.home = os::places().home;
  info.user = m.user;
  info.host = m.host;
  gps::json::Writer w;
  out.Line(w.BeginObject()
               .Key("ok")
               .Boolean(true)
               .Key("title")
               .String(doc::ReportTitle(info))
               .Key("body")
               .String(doc::ReportBody(info))
               .Key("url")
               .String(doc::ReportUrl(info))
               .End()
               .str());
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (os::Answered(argc, argv, kHelp, gps::gst::LibraryVersion())) return 0;
  os::JsonOut out;
  const std::vector<std::string> args(argv + 1, argv + argc);
  if (args.size() == 1 && args[0] == "check") return Check(out);
  if (args.empty() || args[0] != "report" || args.size() % 2 == 0) {
    return Usage(out);
  }
  std::map<std::string, std::string> given;
  for (std::size_t i = 1; i < args.size(); i += 2) {
    const std::string& key = args[i];
    if (key != "--title" && key != "--action" && key != "--validation" &&
        key != "--log") {
      return Usage(out);
    }
    given[key] = args[i + 1];
  }
  return Report(out, given);
}
