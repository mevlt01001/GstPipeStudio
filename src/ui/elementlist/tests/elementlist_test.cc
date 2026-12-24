// elementlist_test.cc – the groups open and close, a search finds by plain
// words, the choices narrow it, and a row is added by a double click or Enter.
// SPDX-License-Identifier: MIT
#include "ui/elementlist/elementlist.h"

#include <cstdio>
#include <string>
#include <vector>

#include <QApplication>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QTest>
#include <QToolButton>
#include <QWidget>
#include <Qt>

#include "model/catalog/catalog.h"
#include "model/factoryfilter/factoryfilter.h"
#include "model/stock/stock.h"
#include "qtui/rows.h"
#include "qtui/tests/shoot.h"
#include "qtui/theme.h"
#include "testing/check.h"

namespace model = gps::model;
using gps::testing::Shoot;
using gps::ui::ElementList;

namespace {

model::FactoryEntry Entry(const char* name, const char* long_name,
                          const char* klass) {
  model::FactoryEntry e;
  e.factory = name;
  e.long_name = long_name;
  e.klass = klass;
  return e;
}

QListWidgetItem* RowOf(const QListWidget& list, const QString& text) {
  for (int i = 0; i < list.count(); ++i) {
    if (list.item(i)->text() == text) return list.item(i);
  }
  return nullptr;
}

}  // namespace

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  gps::qtui::Apply(gps::qtui::Scheme::kDark);
  ElementList list;
  list.resize(248, 560);
  list.show();

  std::vector<std::string> added;
  QObject::connect(&list, &ElementList::FactoryAdded,
                   [&](const std::string& f) { added.push_back(f); });
  QObject::connect(&list, &ElementList::TemplateAdded,
                   [&](const std::string& t) { added.push_back("@" + t); });
  model::FactoryEntry camera =
      Entry("v4l2src", "Video (video4linux2) Source", "Source/Video");
  camera.is_source = true;
  model::FactoryEntry nothing = Entry("fakesink", "Fake Sink", "Sink");
  nothing.is_sink = true;
  const model::FactoryEntry rare = Entry("zebra", "A rare one", "Generic");
  list.Show(model::Stock({camera, nothing, rare}, {"cam"}, {"zebra"}));

  std::puts("-- groups: one's own first; all of them are closed at first");
  auto* rows = list.findChild<QListWidget*>();
  GPS_CHECK(gps::qtui::IsHead(*rows->item(0)) &&
            rows->item(0)->text() == "Your own elements");
  GPS_CHECK(RowOf(*rows, "zebra") && RowOf(*rows, "cam"));
  GPS_CHECK_EQ(list.shown(), 4);
  QListWidgetItem* all = RowOf(*rows, "All elements, A to Z");
  GPS_CHECK(all != nullptr);
  emit rows->itemClicked(all);
  GPS_CHECK_EQ(list.shown(), 7);
  emit rows->itemClicked(rows->item(0));  // one's own close
  GPS_CHECK_EQ(list.shown(), 6);
  Shoot(list, "elements");

  std::puts("-- found by what one would type; Enter adds the first");
  auto* search = list.findChild<QLineEdit*>();
  GPS_CHECK(search->placeholderText() == "Search all 4");
  QTest::keyClicks(search, "webcam");
  GPS_CHECK_EQ(list.shown(), 1);
  QTest::keyClick(search, Qt::Key_Return);
  search->clear();
  QTest::keyClicks(search, "CAM");
  GPS_CHECK(rows->item(0)->text() == "cam");  // one's own template first
  QTest::keyClick(search, Qt::Key_Return);
  search->clear();
  emit rows->itemActivated(RowOf(*rows, "fakesink"));
  GPS_CHECK(added == std::vector<std::string>({"v4l2src", "@cam", "fakesink"}));
  search->setText("no such thing");
  GPS_CHECK_EQ(list.shown(), 0);
  GPS_CHECK(gps::testing::Contains(
      list.findChild<QLabel*>("Muted")->text().toStdString(), "another word"));
  search->clear();

  std::puts("-- the choices, behind the button in the field");
  auto* panel = list.findChild<QWidget*>("FilterPanel");
  GPS_CHECK(!panel->isVisible());
  list.findChild<QToolButton*>("Choices")->click();
  GPS_CHECK(panel->isVisible());
  list.Choose(model::RoleChoice::kSink, model::PadsChoice::kAny,
              model::DomainChoice::kAny);
  GPS_CHECK_EQ(list.shown(), 1);
  list.findChild<QComboBox*>("FilterDomain")
      ->setCurrentIndex(static_cast<int>(model::DomainChoice::kVideo));
  GPS_CHECK_EQ(list.shown(), 0);  // no video sink here
  Shoot(list, "elements-choices");
  emit list.findChild<QLabel*>("Muted")->linkActivated("all");
  GPS_CHECK_EQ(list.shown(), 6);  // as the groups were
  return gps::testing::Finish("elementlist_test");
}
