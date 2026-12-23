// clients.h – the studio's MCP server registered with the AI clients of this
// machine. Secret (C15): which clients there are, how each is noticed, where it
// keeps its servers and in what form, what else it gets (the skills). Nothing
// else in a client's file is changed, and a file that cannot be read right is
// left alone.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_AI_CLIENTS_CLIENTS_H_
#define GPS_V3_AI_CLIENTS_CLIENTS_H_

#include <optional>
#include <string>
#include <vector>

namespace gps::ai {

struct ClientPlaces {        // absolute folders
  std::string home;          // the user's
  std::string agent_plugin;  // the skills' folder is in it; "": there are none
  bool search_path = true;   // a client's program on PATH counts as the client
};

struct Client {
  std::string id, display_name;  // "claude-code", "Claude Code"
  std::string config_path;
  bool detected = false;  // it is on this machine
  // The program it starts as the studio's server, maybe another studio's; "":
  // the studio is not registered with it.
  std::string command;
};

std::vector<Client> Clients(
    const ClientPlaces& places);  // all that are known, in their order

// The string says why not. id: one of Clients(); command: the server's program,
// a full path.
std::optional<std::string> Install(const std::string& id,
                                   const ClientPlaces& places,
                                   const std::string& command);
std::optional<std::string> Uninstall(const std::string& id,
                                     const ClientPlaces& places);

}  // namespace gps::ai

#endif  // GPS_V3_AI_CLIENTS_CLIENTS_H_
