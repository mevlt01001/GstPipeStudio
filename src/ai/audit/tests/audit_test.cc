// audit_test.cc – one file, several writers.
// SPDX-License-Identifier: MIT
#include "ai/audit/audit.h"

#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <ctime>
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

std::vector<json::Value> Entries(const std::string& file) {
  std::vector<json::Value> out;
  std::istringstream in(os::ReadFile(file).value_or(""));
  for (std::string line; std::getline(in, line);) {
    auto v = json::Parse(line);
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
  ai::Entry e{"someone",
              "1.0",
              "headless",
              "tools/call",
              "edit_pipeline",
              "{\"a\":1}",
              "{\"b\":\"ç\"}",
              1.5,
              false,
              "why",
              "could not change it: why"};
  GPS_CHECK(!log.Record(e) && !log.Record(e));
  auto all = Entries(file);
  GPS_CHECK(all.size() == 2 && all[0].Find("seq")->number == 1 &&
            all[1].Find("seq")->number == 2);
  std::string keys;
  for (const auto& member : all[0].members) keys += member.first + " ";
  GPS_CHECK_EQ(keys,
               std::string("seq timestamp pid clientName clientVersion mode "
                           "method toolOrResource requestJson responseJson "
                           "durationMs ok errorSummary told "));
  GPS_CHECK(all[0].Find("responseJson")->text == e.response &&
            all[0].Find("pid")->number == getpid() &&
            !all[0].Find("ok")->boolean);
  const std::string time = all[0].Find("timestamp")->text;
  GPS_CHECK(time.size() == 24 && time[10] == 'T' && time[19] == '.' &&
            time[23] == 'Z');
  struct stat st{};
  GPS_CHECK(stat(file.c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);

  std::puts(
      "-- an older version's file: anybody could read it, its keys are sorted; "
      "a line "
      "that was cut off");
  os::WriteFileAtomic(file, "{\"ok\":true,\"seq\":41}\n{\"seq\":77,\"o");
  chmod(file.c_str(), 0644);
  GPS_CHECK(!log.Record(e) && stat(file.c_str(), &st) == 0 &&
            (st.st_mode & 0777) == 0600);
  all = Entries(file);
  GPS_CHECK(all.size() == 2 && all[1].Find("seq")->number == 42);

  std::puts("-- a line longer than one look at the end of the file");
  e.response = std::string(300'000, 'x');
  GPS_CHECK(!log.Record(e) && !log.Record(e));
  all = Entries(file);
  GPS_CHECK(all.size() == 4 && all[2].Find("seq")->number == 43 &&
            all[3].Find("seq")->number == 44);

  std::puts("-- what was done: the newest first, without what only looked");
  e.told = "";
  GPS_CHECK(!log.Record(e));
  e.told = "built the element\x1b\ngrey";
  e.ok = true;
  e.mode = "window";
  const std::int64_t now = std::time(nullptr);
  GPS_CHECK(!log.Record(e));
  const auto done = log.Last(3);
  GPS_CHECK(done.size() == 3 && done[0].told == "built the element  grey" &&
            done[0].ok && done[0].in_window && done[0].who == "someone" &&
            done[0].at >= now && done[0].at <= now + 5);
  GPS_CHECK(done.size() == 3 && done[1].told == "could not change it: why" &&
            !done[1].ok && !done[1].in_window);
  GPS_CHECK(log.Last(1).size() == 1 && log.Last(100).size() == 4);
  GPS_CHECK(ai::AuditLog("/not/there").Last(5).empty());

  std::puts("-- when a client last came: also one that only looked");
  e.told = "";
  e.client_name = "passer-by";
  GPS_CHECK(!log.Record(e));
  const auto visit = log.LastVisit();
  GPS_CHECK(visit && visit->who == "passer-by" && visit->at >= now);
  GPS_CHECK(!ai::AuditLog("/not/there").LastVisit());

  std::puts("-- several programs at once");
  e.response = std::string(5000, 'y');
  for (int child = 0; child < 4; ++child) {
    if (fork() == 0) {
      ai::AuditLog own(where);
      for (int i = 0; i < 25; ++i) own.Record(e);
      _exit(0);
    }
  }
  while (wait(nullptr) > 0) {
  }
  std::set<double> numbers;
  all = Entries(file);
  for (const auto& v : all) numbers.insert(v.Find("seq")->number);
  GPS_CHECK(all.size() == 107 && numbers.size() == 107 &&
            *numbers.rbegin() == 147);

  ai::AuditLog nowhere("/proc/none");
  GPS_CHECK(testing::Contains(nowhere.Record(e).value_or(""),
                              "cannot make /proc/none: "));
  return testing::Finish("audit_test");
}
