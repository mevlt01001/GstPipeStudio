// transport.h – carries requests from an AI client and the answers back: MCP's
// stdio transport. Secret (C14): how a message is framed (one JSON-RPC 2.0
// object a line), the two threads that keep a long request from making the
// client wait for anything else, cancelling, and what is still answered when
// the client goes away. What the methods mean is ai.tools'.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_AI_TRANSPORT_TRANSPORT_H_
#define GPS_V3_AI_TRANSPORT_TRANSPORT_H_

#include <functional>
#include <string>

#include "json/json.h"

namespace gps::ai {

struct Request {
  std::string method;
  json::Value params;  // always an object
  std::string line;    // the message as it came
};
struct Reply {
  std::string result;  // JSON
  int code = 0;        // not 0: an error, JSON-RPC's number
  std::string why;
};
// Answers one request. stop() turns true when nobody waits for the answer any
// more: the client cancelled it, or the server ends. An exception becomes an
// error answer.
using Handler = std::function<Reply(const Request& request,
                                    const std::function<bool()>& stop)>;

// Answers the requests that come on `in`, one at a time and in order, on a
// thread of its own; ping at once. `out` gets each answer, a line without its
// newline, never two at a time. Returns when the input ended and everything
// asked was answered, or, after stop() turned true, when the request being
// answered is.
void serve(int in, const std::function<void(const std::string&)>& out,
           const Handler& handler, const std::function<bool()>& stop);

}  // namespace gps::ai

#endif  // GPS_V3_AI_TRANSPORT_TRANSPORT_H_
