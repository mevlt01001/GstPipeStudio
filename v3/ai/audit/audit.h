// audit.h – the record of what AI clients asked and what they were told.
// Secret (C35): the file (mcp_audit.jsonl, a JSON object a line), its keys, and
// how several programs write it at once.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_AI_AUDIT_AUDIT_H_
#define GPS_V3_AI_AUDIT_AUDIT_H_

#include <optional>
#include <string>
#include <utility>

namespace gps::ai {

struct Entry {
  std::string client_name, client_version;
  std::string mode;  // whose document it was about: "headless", this program's
                     // own; "window", the one in front of the studio's window
  std::string method,
      target;  // "tools/call" and the tool; "resources/read" and the uri
  std::string request, response;  // JSON
  double ms = 0;
  bool ok = true;
  std::string error;
};

class AuditLog {
 public:
  explicit AuditLog(std::string folder) : folder_(std::move(folder)) {}
  // Adds it, under the next number, with the time and this process. nullopt, or
  // why it could not.
  std::optional<std::string> Record(const Entry& entry);

 private:
  std::string folder_;
};

}  // namespace gps::ai

#endif  // GPS_V3_AI_AUDIT_AUDIT_H_
