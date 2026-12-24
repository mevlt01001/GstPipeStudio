// places.h – where the programs' own files and the user's are.
// Secret: the folders' names, the environment variables that move them, and
// what stands when none is set. Read from the environment at every call: only a
// program calls it, and passes down what the modules need. Makes no folder.
// SPDX-License-Identifier: MIT
#ifndef GPS_OS_PLACES_PLACES_H_
#define GPS_OS_PLACES_PLACES_H_

#include <string>
#include <vector>

namespace gps::os {

struct Places {  // full paths
  // Beside this program.
  std::string worker;        // gps-engine-worker
  std::string mcp;           // gps-mcp, which AI clients start
  std::string element_sdk;   // GPS_ELEMENT_SDK_DIR
  std::string package_kit;   // GPS_PACKAGE_KIT_DIR
  std::string agent_plugin;  // GPS_AGENT_PLUGIN_DIR: the skills for AI clients
  std::string examples;      // the pipelines that come with it
  std::string licenses;      // its own and of what it carries, as .txt
  std::string home;          // the user's own folder
  // The user's: GPS_USER_DIR/{plugins,data/templates,state/mcp}, otherwise in
  // XDG's data and state folders.
  std::string plugins;    // custom elements
  std::string templates;  // the template library
  std::string mcp_audit;  // GPS_MCP_AUDIT_DIR
  std::string window;     // the socket where other programs meet the open
                          // window; found by HOME alone: an AI client starts
                          // gps-mcp with few variables
  std::string backups;    // hot exit's: the documents not saved
  std::string known;      // the file that lists the pipelines started here
  std::string projects;   // the file that lists the user's projects
  std::string trash;      // what is removed goes here: the desktop's trash
  std::string settings;   // the window's choices (an INI file): the theme
  std::vector<std::string>
      template_path;  // GPS_TEMPLATE_PATH: template folders
                      // to look in, whoever the user is

  // Where a document looks for the templates it refers to, after its own
  // folder: template_path, then the user's library.
  std::vector<std::string> TemplateLibraries() const {
    std::vector<std::string> all = template_path;
    all.push_back(templates);
    return all;
  }
};

Places places();

}  // namespace gps::os

#endif  // GPS_OS_PLACES_PLACES_H_
