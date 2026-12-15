// places_test.cc – which variable moves what.
// SPDX-License-Identifier: MIT
#include "os/places/places.h"

#include <stdlib.h>

#include "testing/check.h"

using gps::os::Places;
using gps::os::places;
using S = std::string;

int main() {
  for (const char* name :
       {"GPS_USER_DIR", "GPS_MCP_AUDIT_DIR", "GPS_ELEMENT_SDK_DIR",
        "GPS_PACKAGE_KIT_DIR", "GPS_AGENT_PLUGIN_DIR", "GPS_TEMPLATE_PATH",
        "XDG_DATA_HOME", "XDG_STATE_HOME"})
    unsetenv(name);
  setenv("HOME", "/home/someone", 1);

  Places p = places();
  CHECK_EQ(p.plugins,
           S("/home/someone/.local/share/GstPipeStudio/gstpipestudio/plugins"));
  CHECK_EQ(
      p.templates,
      S("/home/someone/.local/share/GstPipeStudio/gstpipestudio/templates"));
  CHECK_EQ(p.mcpAudit,
           S("/home/someone/.local/state/GstPipeStudio/gstpipestudio/mcp"));
  CHECK(p.templatePath.empty());
  const S programs = p.worker.substr(0, p.worker.rfind('/'));
  CHECK(programs[0] == '/' && p.worker == programs + "/gps-engine-worker");
  CHECK(p.elementSdk == programs.substr(0, programs.rfind('/')) + "/sdk" &&
        p.packageKit == programs.substr(0, programs.rfind('/')) + "/kit");

  CHECK(p.agentPlugin == programs.substr(0, programs.rfind('/')) +
                             "/agent_plugin/gstpipestudio" &&
        p.home == "/home/someone");

  unsetenv("HOME");  // the user's own, from the system
  CHECK(places().plugins.size() >
            S("/.local/share/GstPipeStudio/gstpipestudio/plugins").size() - 1 &&
        places().plugins[0] == '/');

  setenv("XDG_DATA_HOME", "/data", 1);
  setenv("XDG_STATE_HOME", "/state/", 1);
  p = places();
  CHECK_EQ(p.plugins, S("/data/GstPipeStudio/gstpipestudio/plugins"));
  CHECK_EQ(p.mcpAudit, S("/state/GstPipeStudio/gstpipestudio/mcp"));

  setenv("GPS_USER_DIR", "/u", 1);
  setenv("GPS_ELEMENT_SDK_DIR", "/sdk/../kits", 1);
  setenv("GPS_PACKAGE_KIT_DIR", "", 1);  // empty: as if it were not there
  setenv("GPS_AGENT_PLUGIN_DIR", "/skills", 1);
  setenv("GPS_TEMPLATE_PATH", "/a::/b", 1);
  p = places();
  CHECK(p.plugins == "/u/plugins" && p.templates == "/u/data/templates" &&
        p.mcpAudit == "/u/state/mcp");
  CHECK(p.agentPlugin == "/skills" && p.elementSdk == "/kits" &&
        p.packageKit.rfind("/kit") == p.packageKit.size() - 4);
  CHECK(p.templatePath == (std::vector<S>{"/a", "/b"}));
  setenv("GPS_MCP_AUDIT_DIR", "/audit", 1);
  CHECK_EQ(places().mcpAudit, S("/audit"));
  return gps::testing::finish("places_test");
}
