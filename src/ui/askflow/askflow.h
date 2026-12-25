// askflow.h – the way from a pipeline in trouble to an AI app that sees it.
// Secret: what has to be in place before one can be asked (the app, its
// connection, leave to work in the window), what the user is asked on the way,
// and what is done where no app takes a question.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_ASKFLOW_ASKFLOW_H_
#define GPS_UI_ASKFLOW_ASKFLOW_H_

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "ai/clients/clients.h"
#include "ai/handoff/handoff.h"
#include "qtui/prompt.h"

namespace gps::ui {

class AskFlow {
 public:
  struct Clients {
    ai::ClientPlaces places = {};
    std::string program = "";  // gps-mcp, a full path; "": it is not here
    std::function<bool()> app_here = nullptr;  // ai::AppIsHere
  };
  struct Hooks {
    std::function<bool()> let;       // AI clients may work in the window
    std::function<void()> let_them;  // from now on
    std::function<void()> settings;  // where a client is connected
    std::function<void(const std::string&)> say;
  };
  AskFlow(qtui::Prompt& prompt, Clients clients, Hooks hooks)
      : prompt_(prompt),
        clients_(std::move(clients)),
        hooks_(std::move(hooks)) {}
  AskFlow(const AskFlow&) = delete;
  AskFlow& operator=(const AskFlow&) = delete;
  ~AskFlow() = default;

  // About the document in front; troubles: what is listed as its problems.
  void Ask(const std::vector<ai::Trouble>& troubles);

 private:
  bool Connect();  // the app that takes a question; false: it is not
  bool LetIn();

  qtui::Prompt& prompt_;
  Clients clients_;
  Hooks hooks_;
};

}  // namespace gps::ui

#endif  // GPS_UI_ASKFLOW_ASKFLOW_H_
