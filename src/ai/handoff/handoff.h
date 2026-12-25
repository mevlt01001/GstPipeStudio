// handoff.h – a question about the open pipeline, put into an AI app.
// Secret: the question's words, how much of a trouble goes into it, which app
// can be opened with a question, and the address that does it. The app only
// shows the question: the user reads it and sends it.
// SPDX-License-Identifier: MIT
#ifndef GPS_AI_HANDOFF_HANDOFF_H_
#define GPS_AI_HANDOFF_HANDOFF_H_

#include <string>
#include <vector>

namespace gps::ai {

struct Trouble {
  std::string where;  // an element; "": the whole pipeline
  std::string what;
};
// troubles: what the studio found; none: the user will say what they want.
// language: the one to answer in, by its English name; "": not said.
std::string QuestionOf(const std::vector<Trouble>& troubles,
                       const std::string& language);

// The app that takes a question: its client in Clients(), and its name.
extern const char* const kAppClient;
extern const char* const kAppName;
bool AppIsHere();  // it is installed; asks the desktop, some hundredths of a
                   // second
std::string AppAddress(const std::string& question);

}  // namespace gps::ai

#endif  // GPS_AI_HANDOFF_HANDOFF_H_
