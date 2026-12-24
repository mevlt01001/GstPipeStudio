// hotexit_test.cc – doc.hotexit: due after the wait, written while not saved,
// gone once saved or dropped, the same backup after a reopen.
// SPDX-License-Identifier: MIT
#include "doc/hotexit/hotexit.h"

#include <chrono>
#include <cstdio>
#include <optional>
#include <string>

#include "doc/backups/backups.h"
#include "doc/session/session.h"
#include "engine/api/tests/fake.h"
#include "model/graph/graph.h"
#include "os/clock/clock.h"
#include "os/files/files.h"
#include "testing/check.h"

namespace {

using gps::model::Graph;

bool Add(gps::doc::Session& s, const std::string& name) {
  return !s.Edit([&](Graph& g) -> std::optional<std::string> {
    g.Add(Graph::Element{name, "fakesink", "", {}, {}, {}});
    return std::nullopt;
  });
}

}  // namespace

int main() {
  using std::chrono::milliseconds;
  const gps::os::TempFolder tmp("gps-hotexit");
  gps::doc::Backups backups(tmp.path() + "/backups");
  gps::testing::FakeEngine engine;
  gps::doc::Session session(engine, {});
  gps::doc::HotExit hot(backups);

  std::puts("-- nothing due until a change; then after the wait");
  const gps::os::Moment t = gps::os::Now();
  GPS_CHECK(!hot.DueIn(t));
  GPS_CHECK(Add(session, "a"));
  hot.Changed(t);
  GPS_CHECK(hot.DueIn(t) == gps::doc::HotExit::kWait);
  GPS_CHECK(hot.DueIn(t + milliseconds(400)) == milliseconds(600));
  GPS_CHECK(hot.DueIn(t + milliseconds(5000)) == milliseconds(0));

  std::puts("-- written while not saved, the same backup again");
  GPS_CHECK(!hot.Write(session) && !hot.DueIn(t));
  GPS_CHECK(Add(session, "b"));
  GPS_CHECK(!hot.Write(session));
  auto list = backups.List();
  GPS_CHECK(list.size() == 1 && list[0].path.empty());
  GPS_CHECK(gps::testing::Contains(list[0].text, "b") && !list[0].held);
  GPS_CHECK(!hot.Write(session, true) && backups.List()[0].held);

  std::puts("-- saved: the backup goes");
  GPS_CHECK(!session.Save(tmp.path() + "/a.conf", false));
  GPS_CHECK(!hot.Write(session) && backups.List().empty());

  std::puts("-- reopened from a backup: that one goes on, Drop takes it");
  GPS_CHECK(!backups.Write({"old", "/x/b.conf", "text"}));
  gps::doc::HotExit again(backups);
  again.ContinueFrom("old");
  GPS_CHECK(Add(session, "c"));
  GPS_CHECK(!again.Write(session));
  list = backups.List();
  GPS_CHECK(list.size() == 1 && list[0].id == "old");
  again.Drop();
  GPS_CHECK(backups.List().empty());
  return gps::testing::Finish("hotexit_test");
}
