// places.cc – see places.h.
// SPDX-License-Identifier: MIT
#include "os/places/places.h"

#include <pwd.h>
#include <unistd.h>

#include <cstdlib>
#include <string>

#include "os/cli/cli.h"
#include "os/files/files.h"

namespace gps::os {
namespace {

std::string variable(const char* name) {
  const char* value = std::getenv(name);
  return value ? value : "";
}

// The folder a variable names, or the one that stands when it is not set.
std::string folder(const char* name, const std::string& otherwise) {
  const std::string value = variable(name);
  return AbsolutePath(value.empty() ? otherwise : value);
}

std::string home() {
  const std::string value = variable("HOME");
  if (!value.empty()) return value;
  const passwd* user = getpwuid(getuid());
  return user ? user->pw_dir : "/";
}

}  // namespace

Places places() {
  Places p;
  const std::string programs = ProgramFolder();
  p.worker = programs + "/gps-engine-worker";
  p.element_sdk = folder("GPS_ELEMENT_SDK_DIR", programs + "/../sdk");
  p.package_kit = folder("GPS_PACKAGE_KIT_DIR", programs + "/../kit");
  p.agent_plugin = folder("GPS_AGENT_PLUGIN_DIR",
                          programs + "/../agent_plugin/gstpipestudio");
  p.home = AbsolutePath(home());

  const std::string user = variable("GPS_USER_DIR");
  const std::string app = "/GstPipeStudio/gstpipestudio";
  const std::string data =
      user.empty() ? folder("XDG_DATA_HOME", home() + "/.local/share") + app
                   : AbsolutePath(user) + "/data";
  const std::string state =
      user.empty() ? folder("XDG_STATE_HOME", home() + "/.local/state") + app
                   : AbsolutePath(user) + "/state";
  p.plugins = (user.empty() ? data : AbsolutePath(user)) + "/plugins";
  p.templates = data + "/templates";
  p.mcp_audit = folder("GPS_MCP_AUDIT_DIR", state + "/mcp");
  p.template_path = PathList(variable("GPS_TEMPLATE_PATH"));
  return p;
}

}  // namespace gps::os
