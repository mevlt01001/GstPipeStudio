// audit_test.cc – one file, several writers.
// SPDX-License-Identifier: MIT
#include "ai/audit/audit.h"

#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "json/json.h"
#include "os/files/files.h"
#include "testing/check.h"

namespace ai = gps::ai;
namespace json = gps::json;
namespace os = gps::os;
namespace testing = gps::testing;

namespace {

std::vector<json::Value> entries(const std::string& file) {
  std::vector<json::Value> out;
  std::istringstream in(os::ReadFile(file).value_or(""));
  for (std::string line; std::getline(in, line);) {
    auto v = json::parse(line);
    if (v) out.push_back(*v);
  }
  return out;
}

}  // namespace

int main() {
  os::TempFolder folder("gps-audit");
  const std::string where = folder.path() + "/not/there/yet",
                    file = where + "/mcp_audit.jsonl";
  ai::AuditLog log(where);
  ai::Entry e{"someone",       "1.0",       "headless",      "tools/call",
              "edit_pipeline", "{\"a\":1}", "{\"b\":\"ç\"}", 1.5,
              false,           "why"};
  GPS_CHECK(!log.record(e) && !log.record(e));
  auto all = entries(file);
  GPS_CHECK(all.size() == 2 && all[0].find("seq")->number == 1 &&
            all[1].find("seq")->number == 2);
  std::string keys;
  for (const auto& member : all[0].members) keys += member.first + " ";
  GPS_CHECK_EQ(keys,
               std::string("seq timestamp pid clientName clientVersion mode "
                           "method toolOrResource requestJson responseJson "
                           "durationMs ok errorSummary "));
  GPS_CHECK(all[0].find("responseJson")->text == e.response &&
            all[0].find("pid")->number == getpid() &&
            !all[0].find("ok")->boolean);
  const std::string time = all[0].find("timestamp")->text;
  GPS_CHECK(time.size() == 24 && time[10] == 'T' && time[19] == '.' &&
            time[23] == 'Z');
  struct stat st{};
  GPS_CHECK(stat(file.c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);

  std::puts(
      "-- a file of v2's: anybody could read it, its keys are sorted; a line "
      "that was cut off");
  os::WriteFileAtomic(file, "{\"ok\":true,\"seq\":41}\n{\"seq\":77,\"o");
  chmod(file.c_str(), 0644);
  GPS_CHECK(!log.record(e) && stat(file.c_str(), &st) == 0 &&
            (st.st_mode & 0777) == 0600);
  all = entries(file);
  GPS_CHECK(all.size() == 2 && all[1].find("seq")->number == 42);

  std::puts("-- a line longer than one look at the end of the file");
  e.response = std::string(300'000, 'x');
  GPS_CHECK(!log.record(e) && !log.record(e));
  all = entries(file);
  GPS_CHECK(all.size() == 4 && all[2].find("seq")->number == 43 &&
            all[3].find("seq")->number == 44);

  std::puts("-- several programs at once");
  e.response = std::string(5000, 'y');
  for (int child = 0; child < 4; ++child) {
    if (fork() == 0) {
      ai::AuditLog own(where);
      for (int i = 0; i < 25; ++i) own.record(e);
      _exit(0);
    }
  }
  while (wait(nullptr) > 0) {
  }
  std::set<double> numbers;
  all = entries(file);
  for (const auto& v : all) numbers.insert(v.find("seq")->number);
  GPS_CHECK(all.size() == 104 && numbers.size() == 104 &&
            *numbers.rbegin() == 144);

  ai::AuditLog nowhere("/proc/none");
  GPS_CHECK(testing::contains(nowhere.record(e).value_or(""),
                              "cannot make /proc/none: "));
  return testing::finish("audit_test");
}
