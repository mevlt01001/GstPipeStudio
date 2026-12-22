// bridge.h – the document in front of the studio's window, for another program.
// Secret (C16): how the two meet: a socket in the user's folder that only the
// user's own programs may use, what is sent over it, and how long an answer is
// waited for. What a program may do to the document is the window's to say.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_AI_BRIDGE_BRIDGE_H_
#define GPS_V3_AI_BRIDGE_BRIDGE_H_

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>

namespace gps::ai {

struct Front {          // the document in front
  std::string id;       // which one: another when another tab is in front
  std::int64_t at = 0;  // its state: another number after every change
  std::string path;     // "": in no file
  std::string text;     // as a .conf
  bool modified = false;
};

struct Ask {
  enum class What {
    kFront,   // to see it
    kPut,     // text in place of document id, which is still at `at`
    kOpen,    // the file at path, in front
    kSave,    // document id, to path ("": its file)
    kReread,  // the custom elements or the templates are others now
  };
  What what = What::kFront;
  std::string who;  // the AI client's name
  std::string id = {};
  std::int64_t at = 0;
  std::string text = {}, path = {};
  bool overwrite = false;
};

struct Refusal {
  enum class Kind {
    kNo,
    kBusy,     // not now: ask again in a moment
    kChanged,  // it is not the document, or the state, that was asked about
  };
  Kind kind = Kind::kNo;
  std::string why;
};
using Answered = std::variant<Front, Refusal>;  // Front: as it is after it

// The window's end. It has no thread: when fd() can be read, Serve() answers
// what is there.
class Host {
 public:
  Host(std::string socket, std::function<Answered(const Ask&)> answer)
      : socket_(std::move(socket)), answer_(std::move(answer)) {}
  Host(const Host&) = delete;
  Host& operator=(const Host&) = delete;
  ~Host() { Close(); }

  // Why not: another window is there already, or the socket cannot be made.
  std::optional<std::string> Listen();
  void Close();
  int fd() const { return poll_; }  // -1: it does not listen
  void Serve();

 private:
  void Accept();
  bool Hear(int peer);  // false: it is gone
  void Drop(int peer);

  std::string socket_;
  std::function<Answered(const Ask&)> answer_;
  int listen_ = -1, poll_ = -1;
  std::map<int, std::string> peers_;  // each one's line so far
};

// The other program's end; each question is a visit of its own, so the window
// may come and go.
class Guest {
 public:
  explicit Guest(std::string socket) : socket_(std::move(socket)) {}
  std::optional<Answered> Say(const Ask& ask) const;  // nullopt: no window

 private:
  std::string socket_;
};

}  // namespace gps::ai

#endif  // GPS_V3_AI_BRIDGE_BRIDGE_H_
