// desk.h – inside ai.tools: whose document the tools work on, and what is done
// so that nobody's work is lost by it. While the studio's window is open it is
// the one in front there; the session is then a mirror of it, brought up to
// date before each tool. Otherwise it is this program's own, and it stays so
// while that has work that is not saved.
// SPDX-License-Identifier: MIT
#ifndef GPS_AI_TOOLS_DESK_H_
#define GPS_AI_TOOLS_DESK_H_

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "ai/bridge/bridge.h"
#include "doc/session/session.h"

namespace gps::ai {

enum class Use {  // what a tool does with the document
  kNothing,
  kLooks,   // tells the client what it is: get_pipeline_state
  kChecks,  // changes nothing: the first one the client meets, or, later, the
            // one it knows
  kWorks,   // on the one the client knows, and no other
};

class Desk {
 public:
  // socket: where the window is met (os::Places::window); "": never.
  Desk(doc::Session& session, const std::string& socket) : session_(session) {
    if (!socket.empty()) window_.emplace(socket);
  }

  void set_client(std::string name) { client_ = std::move(name); }
  bool live() const { return live_.has_value(); }  // it is the window's

  // Before a tool; why it cannot be done now.
  std::optional<std::string> Take(Use use);
  // After the session was changed: the same in the window.
  enum class Given {
    kDone,
    kAgain,  // the user changed it meanwhile: Take, and do it again
    kNo,     // why() says
  };
  Given Give(const std::function<bool()>& stop);
  const std::string& why() const { return why_; }

  // In the window; why not.
  std::optional<std::string> Open(const std::string& path);
  std::optional<std::string> Save(const std::string& path, bool overwrite);
  void Reread();  // the custom elements or the templates are others now

 private:
  std::optional<Answered> Say(Ask ask) const;
  std::optional<std::string> Know(const Answered& answered);
  std::string here() const { return live_ ? live_->id : ""; }

  doc::Session& session_;
  std::optional<Guest> window_;
  std::string client_ = "an AI client";
  std::optional<Front> live_;  // the document in front, as last heard
  std::string known_;          // which one the client was told of; "": its own
  bool had_own_ = false;       // it worked on a document of its own before
  std::string why_;
};

}  // namespace gps::ai

#endif  // GPS_AI_TOOLS_DESK_H_
