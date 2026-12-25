// audit.h – the record of what AI clients asked and what they were told.
// Secret: the file (mcp_audit.jsonl, a JSON object a line), its keys, how
// several programs write it at once, and how its end is read when it is large.
// SPDX-License-Identifier: MIT
#ifndef GPS_AI_AUDIT_AUDIT_H_
#define GPS_AI_AUDIT_AUDIT_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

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
  std::string told;  // what was done, for the user: "built the element grey";
                     // "": the client only looked
};

// Something a client did.
struct Done {
  std::int64_t at = 0;  // seconds since 1970
  std::string who;      // the client's name
  std::string told;
  bool ok = true;
  bool in_window = false;  // to the document in the studio's window
  bool operator==(const Done&) const = default;
};

// The last time a client asked for anything, to look or to work.
struct Visit {
  std::int64_t at = 0;
  std::string who;
  bool operator==(const Visit&) const = default;
};

class AuditLog {
 public:
  explicit AuditLog(std::string folder) : folder_(std::move(folder)) {}
  // Adds it, under the next number, with the time and this process. nullopt, or
  // why it could not.
  std::optional<std::string> Record(const Entry& entry);
  // The last things that were done, the newest first.
  std::vector<Done> Last(size_t most) const;
  std::optional<Visit> LastVisit() const;  // nullopt: none ever came

 private:
  std::string folder_;
};

}  // namespace gps::ai

#endif  // GPS_AI_AUDIT_AUDIT_H_
