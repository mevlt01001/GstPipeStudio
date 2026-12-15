// places.cc – see places.h.
// SPDX-License-Identifier: MIT
#include "os/places/places.h"

#include <pwd.h>
#include <unistd.h>

#include <cstdlib>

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
  return absolutePath(value.empty() ? otherwise : value);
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
  const std::string programs = programFolder();
  p.worker = programs + "/gps-engine-worker";
  p.elementSdk = folder("GPS_ELEMENT_SDK_DIR", programs + "/../sdk");
  p.packageKit = folder("GPS_PACKAGE_KIT_DIR", programs + "/../kit");
  p.agentPlugin = folder("GPS_AGENT_PLUGIN_DIR",
                         programs + "/../agent_plugin/gstpipestudio");
  p.home = absolutePath(home());

  const std::string user = variable("GPS_USER_DIR");
  const std::string app = "/GstPipeStudio/gstpipestudio";
  const std::string data =
      user.empty() ? folder("XDG_DATA_HOME", home() + "/.local/share") + app
                   : absolutePath(user) + "/data";
  const std::string state =
      user.empty() ? folder("XDG_STATE_HOME", home() + "/.local/state") + app
                   : absolutePath(user) + "/state";
  p.plugins = (user.empty() ? data : absolutePath(user)) + "/plugins";
  p.templates = data + "/templates";
  p.mcpAudit = folder("GPS_MCP_AUDIT_DIR", state + "/mcp");
  p.templatePath = pathList(variable("GPS_TEMPLATE_PATH"));
  return p;
}

}  // namespace gps::os
