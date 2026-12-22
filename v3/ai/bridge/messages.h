// messages.h – inside ai.bridge: what is sent, a JSON object a line, and the
// socket's address. Both ends use it.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_AI_BRIDGE_MESSAGES_H_
#define GPS_V3_AI_BRIDGE_MESSAGES_H_

#include <sys/un.h>

#include <optional>
#include <string>

#include "ai/bridge/bridge.h"

namespace gps::ai {

std::string ToLine(const Ask& ask);  // its newline included
std::string ToLine(const Answered& answered);
std::optional<Ask> AskIn(const std::string& line);
std::optional<Answered> AnsweredIn(const std::string& line);

std::optional<sockaddr_un> AddressOf(const std::string& socket);  // too long
// Connects within ms; -1: nobody is there.
int Connect(const std::string& socket, int ms);
bool SendAll(int fd, const std::string& bytes);

}  // namespace gps::ai

#endif  // GPS_V3_AI_BRIDGE_MESSAGES_H_
