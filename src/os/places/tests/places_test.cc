// places_test.cc – which variable moves what.
// SPDX-License-Identifier: MIT
#include "os/places/places.h"

#include <stdlib.h>

#include <string>
#include <vector>

#include "testing/check.h"

using gps::os::Places;
using gps::os::places;
using S = std::string;

int main() {
  for (const char* name :
       {"GPS_USER_DIR", "GPS_MCP_AUDIT_DIR", "GPS_ELEMENT_SDK_DIR",
        "GPS_PACKAGE_KIT_DIR", "GPS_AGENT_PLUGIN_DIR", "GPS_TEMPLATE_PATH",
        "XDG_DATA_HOME", "XDG_STATE_HOME"}) {
    unsetenv(name);
  }
  setenv("HOME", "/home/someone", 1);

  Places p = places();
  GPS_CHECK_EQ(
      p.plugins,
      S("/home/someone/.local/share/GstPipeStudio/gstpipestudio/plugins"));
  GPS_CHECK_EQ(
      p.templates,
      S("/home/someone/.local/share/GstPipeStudio/gstpipestudio/templates"));
  GPS_CHECK_EQ(p.mcp_audit,
               S("/home/someone/.local/state/GstPipeStudio/gstpipestudio/mcp"));
  GPS_CHECK(p.template_path.empty());
  GPS_CHECK_EQ(p.trash, S("/home/someone/.local/share/Trash"));
  const S programs = p.worker.substr(0, p.worker.rfind('/'));
  GPS_CHECK(programs[0] == '/' && p.worker == programs + "/gps-engine-worker" &&
            p.mcp == programs + "/gps-mcp");
  GPS_CHECK(p.element_sdk == programs.substr(0, programs.rfind('/')) + "/sdk" &&
            p.package_kit == programs.substr(0, programs.rfind('/')) + "/kit");

  GPS_CHECK(
      p.examples == programs.substr(0, programs.rfind('/')) + "/examples" &&
      p.licenses == programs.substr(0, programs.rfind('/')) + "/licenses");
  GPS_CHECK(p.agent_plugin == programs.substr(0, programs.rfind('/')) +
                                  "/agent_plugin/gstpipestudio" &&
            p.home == "/home/someone");

  unsetenv("HOME");  // the user's own, from the system
  GPS_CHECK(places().plugins.size() >
                S("/.local/share/GstPipeStudio/gstpipestudio/plugins").size() -
                    1 &&
            places().plugins[0] == '/');

  setenv("XDG_DATA_HOME", "/data", 1);
  setenv("XDG_STATE_HOME", "/state/", 1);
  p = places();
  GPS_CHECK_EQ(p.plugins, S("/data/GstPipeStudio/gstpipestudio/plugins"));
  GPS_CHECK_EQ(p.mcp_audit, S("/state/GstPipeStudio/gstpipestudio/mcp"));
  GPS_CHECK_EQ(p.backups, S("/state/GstPipeStudio/gstpipestudio/backups"));
  GPS_CHECK_EQ(p.known, S("/state/GstPipeStudio/gstpipestudio/known"));
  setenv("XDG_CONFIG_HOME", "/config", 1);
  GPS_CHECK_EQ(places().settings,
               S("/config/GstPipeStudio/gstpipestudio/settings.ini"));

  setenv("GPS_USER_DIR", "/u", 1);
  setenv("GPS_ELEMENT_SDK_DIR", "/sdk/../kits", 1);
  setenv("GPS_PACKAGE_KIT_DIR", "", 1);  // empty: as if it were not there
  setenv("GPS_AGENT_PLUGIN_DIR", "/skills", 1);
  setenv("GPS_TEMPLATE_PATH", "/a::/b", 1);
  p = places();
  GPS_CHECK(p.plugins == "/u/plugins" && p.templates == "/u/data/templates" &&
            p.mcp_audit == "/u/state/mcp" && p.backups == "/u/state/backups");
  GPS_CHECK(p.TemplateLibraries().back() == "/u/data/templates");
  GPS_CHECK_EQ(p.trash, S("/u/trash"));  // a test's: never the user's
  GPS_CHECK_EQ(p.settings, S("/u/config/settings.ini"));
  GPS_CHECK(p.agent_plugin == "/skills" && p.element_sdk == "/kits" &&
            p.package_kit.rfind("/kit") == p.package_kit.size() - 4);
  GPS_CHECK(p.template_path == (std::vector<S>{"/a", "/b"}));
  setenv("GPS_MCP_AUDIT_DIR", "/audit", 1);
  GPS_CHECK_EQ(places().mcp_audit, S("/audit"));
  return gps::testing::Finish("places_test");
}
