// drawer_test.cc – the element list's search and adding; the property form's
// editors for an element, a reference and a link, what they tell, and going
// back to the default. Saves what it drew to $GPS_SHOTS.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMetaObject>
#include <QString>
#include <QTest>
#include <QToolButton>
#include <QWidget>
#include <Qt>

#include "model/catalog/catalog.h"
#include "model/factoryfilter/factoryfilter.h"
#include "qtui/theme.h"
#include "testing/check.h"
#include "ui/drawer/elementlist.h"
#include "ui/drawer/propertyform.h"

namespace model = gps::model;
using gps::ui::ElementList;
using gps::ui::PropertyForm;

namespace {

model::FactoryEntry Entry(const std::string& name,
                          const std::string& long_name) {
  model::FactoryEntry e;
  e.factory = name;
  e.long_name = long_name;
  e.klass = "Source/Video";
  return e;
}

model::PropertyInfo Property(const std::string& name, const std::string& kind,
                             const std::string& default_value,
                             bool writable = true) {
  model::PropertyInfo p;
  p.name = name;
  p.kind = kind;
  p.default_value = default_value;
  p.writable = writable;
  return p;
}

void Shoot(QWidget& widget, const char* name) {
  const char* dir = std::getenv("GPS_SHOTS");
  if (!dir) return;
  QDir().mkpath(dir);
  QApplication::processEvents();  // the layout places new rows first
  widget.grab().save(QString(dir) + "/" + name + ".png");
}

using Told = std::vector<std::pair<std::string, std::optional<std::string>>>;

}  // namespace

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  gps::qtui::Apply();
  QWidget drawer;
  auto* layout = new QHBoxLayout(&drawer);
  auto* list = new ElementList;
  auto* form = new PropertyForm;
  layout->addWidget(list);
  layout->addWidget(form);
  drawer.resize(700, 420);
  drawer.show();

  std::puts("-- the list: templates, then factories; the search narrows it");
  std::vector<std::string> factories_added;
  std::vector<std::string> templates_added;
  QObject::connect(list, &ElementList::FactoryAdded,
                   [&](const std::string& f) { factories_added.push_back(f); });
  QObject::connect(list, &ElementList::TemplateAdded,
                   [&](const std::string& t) { templates_added.push_back(t); });
  model::FactoryEntry src = Entry("videotestsrc", "Video test source");
  src.is_source = true;
  model::FactoryEntry sink = Entry("fakesink", "Fake Sink");
  sink.is_sink = true;
  sink.klass = "Sink";
  model::FactoryEntry tee = Entry("tee", "Tee pipe fitting");
  tee.klass = "Generic";
  tee.has_request_src = true;
  list->Show({src, sink, tee}, {"cam"});
  GPS_CHECK_EQ(list->shown(), 4);
  auto* search = list->findChild<QLineEdit*>();
  QTest::keyClicks(search, "video test");
  GPS_CHECK_EQ(list->shown(), 1);  // by its long name
  QTest::keyClick(search, Qt::Key_Return);
  GPS_CHECK(factories_added == std::vector<std::string>{"videotestsrc"});
  search->clear();
  QTest::keyClicks(search, "CAM");
  GPS_CHECK_EQ(list->shown(), 1);
  QTest::keyClick(search, Qt::Key_Return);
  GPS_CHECK(templates_added == std::vector<std::string>{"cam"});
  search->clear();
  auto* items = list->findChild<QListWidget*>();
  emit items->itemActivated(items->item(2));  // a double click on fakesink
  GPS_CHECK(factories_added.back() == "fakesink");

  std::puts("-- the filters: role, pads, domain; a template only by text");
  auto* toggle = list->findChild<QToolButton*>("FilterToggle");
  auto* panel = list->findChild<QWidget*>("FilterPanel");
  GPS_CHECK(!panel->isVisible());
  toggle->click();
  GPS_CHECK(panel->isVisible());
  list->Choose(gps::model::RoleChoice::kSink, gps::model::PadsChoice::kAny,
               gps::model::DomainChoice::kAny);
  GPS_CHECK_EQ(list->shown(), 1);  // fakesink; the template is hidden
  GPS_CHECK_EQ(toggle->text().toStdString(), "Filter · 1");
  auto* domain = list->findChild<QComboBox*>("FilterDomain");
  domain->setCurrentIndex(static_cast<int>(gps::model::DomainChoice::kVideo));
  GPS_CHECK_EQ(list->shown(), 0);  // no video sink here
  GPS_CHECK(list->findChild<QLabel*>("FilterCount")->text().startsWith("0 of"));
  list->findChild<QToolButton*>("FilterClear")->click();
  GPS_CHECK_EQ(list->shown(), 4);
  GPS_CHECK_EQ(toggle->text().toStdString(), "Filter");
  list->Choose(gps::model::RoleChoice::kSource, gps::model::PadsChoice::kAny,
               gps::model::DomainChoice::kAny);
  Shoot(drawer, "drawer-filters");
  list->Choose(gps::model::RoleChoice::kAny, gps::model::PadsChoice::kAny,
               gps::model::DomainChoice::kAny);
  toggle->click();

  std::puts("-- an element: an editor by kind; read-only and object left out");
  Told changed;
  Told sink_pad;
  std::vector<std::string> caps;
  QObject::connect(
      form, &PropertyForm::Changed,
      [&](const std::string& p, const std::optional<std::string>& v) {
        changed.emplace_back(p, v);
      });
  QObject::connect(
      form, &PropertyForm::SinkPadChanged,
      [&](const std::string& p, const std::optional<std::string>& v) {
        sink_pad.emplace_back(p, v);
      });
  QObject::connect(form, &PropertyForm::CapsChanged,
                   [&](const std::string& c) { caps.push_back(c); });
  model::FactoryInfo info;
  info.entry = Entry("videotestsrc", "Video test source");
  model::PropertyInfo pattern = Property("pattern", "enum", "smpte");
  for (const char* nick : {"smpte", "snow", "ball"}) {
    pattern.enum_values.push_back({nick, nick, ""});
  }
  info.properties = {Property("is-live", "boolean", "false"), pattern,
                     Property("num-buffers", "int", "-1"),
                     Property("name-only", "string", "", false),
                     Property("thing", "object", "")};
  form->ShowElement("v", info, {{"num-buffers", "100"}});
  GPS_CHECK(form->findChild<QCheckBox*>("is-live") != nullptr);
  GPS_CHECK(form->findChild<QComboBox*>("pattern")->currentText() == "smpte");
  GPS_CHECK(form->findChild<QLineEdit*>("num-buffers")->text() == "100");
  GPS_CHECK(!form->findChild<QWidget*>("name-only") &&
            !form->findChild<QWidget*>("thing"));
  GPS_CHECK(!form->findChild<QToolButton*>("reset:is-live")->isEnabled() &&
            form->findChild<QToolButton*>("reset:num-buffers")->isEnabled());
  Shoot(drawer, "drawer-element");

  std::puts("-- searched by name and words; only the changed; none like that");
  auto* sift = form->findChild<QLineEdit*>("PropertySearch");
  const auto seen = [form](const char* name) {
    return form->findChild<QWidget*>(name)->isVisible();
  };
  const auto cleared = [] {  // the rows shown before are gone
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  };
  sift->setText("BUF");
  GPS_CHECK(seen("num-buffers") && !seen("is-live") && !seen("pattern"));
  form->ShowElement("v", info, {{"num-buffers", "100"}});  // an edit: kept
  cleared();
  GPS_CHECK(seen("num-buffers") && !seen("is-live"));
  sift->clear();
  auto* only = form->findChild<QToolButton*>("FilterToggle");
  only->click();
  GPS_CHECK(seen("num-buffers") && !seen("pattern"));
  form->ShowElement("other", info, {});  // another one: all of it
  cleared();
  GPS_CHECK(!only->isChecked() && seen("pattern"));

  std::puts("-- set from outside: asked for, shown, taken back");
  std::vector<std::string> outside;
  QObject::connect(form, &PropertyForm::ParameterWanted,
                   [&](const std::string& p) { outside.push_back("+" + p); });
  QObject::connect(form, &PropertyForm::ParameterUnwanted,
                   [&](const std::string& n) { outside.push_back("-" + n); });
  form->findChild<QToolButton*>("outside:is-live")->click();
  form->ShowElement("v", info, {{"num-buffers", "100"}}, {{"pattern", "look"}});
  cleared();
  GPS_CHECK(form->findChild<QToolButton*>("outside:pattern")->isChecked());
  Shoot(drawer, "drawer-outside");
  form->findChild<QToolButton*>("outside:pattern")->click();
  form->ShowNothing({{"look", "v.pattern"}});
  cleared();
  Shoot(drawer, "drawer-parameters");
  form->findChild<QToolButton*>("remove:look")->click();
  GPS_CHECK(outside ==
            std::vector<std::string>({"+is-live", "-look", "-look"}));
  form->ShowElement("v", info, {{"num-buffers", "100"}});
  cleared();

  std::puts("-- what an editor tells; a reset goes back to the default");
  form->findChild<QCheckBox*>("is-live")->click();
  auto* combo = form->findChild<QComboBox*>("pattern");
  emit combo->activated(2);
  auto* buffers = form->findChild<QLineEdit*>("num-buffers");
  buffers->setText("10");
  emit buffers->editingFinished();
  buffers->clear();
  emit buffers->editingFinished();
  form->findChild<QToolButton*>("reset:num-buffers")->click();
  GPS_CHECK(changed == Told({{"is-live", "true"},
                             {"pattern", "ball"},
                             {"num-buffers", "10"},
                             {"num-buffers", std::nullopt},
                             {"num-buffers", std::nullopt}}));

  std::puts("-- shown anew from inside an editor's signal: no harm");
  const QMetaObject::Connection again =
      QObject::connect(form, &PropertyForm::Changed, form,
                       [&] { form->ShowElement("v", info, {}); });
  form->findChild<QCheckBox*>("is-live")->click();
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  GPS_CHECK(form->findChildren<QCheckBox*>("is-live").size() == 1);
  QObject::disconnect(again);

  std::puts("-- a reference: its template's parameters");
  changed.clear();
  form->ShowTemplate("cam#1", "cam", {"v.pattern", "k.sync"},
                     {{"v.pattern", "snow"}});
  auto* parameter = form->findChild<QLineEdit*>("v.pattern");
  GPS_CHECK(parameter && parameter->text() == "snow");
  parameter->setText("ball");
  emit parameter->editingFinished();
  GPS_CHECK(changed == Told({{"v.pattern", "ball"}}));
  Shoot(drawer, "drawer-template");

  std::puts("-- a link: its caps and its sink pad's properties");
  form->ShowLink("v.src → mix.sink_0", "video/x-raw",
                 {Property("xpos", "int", "0")}, {{"xpos", "320"}},
                 {{"Size", "1280×720"}, {"Format", "NV12"}});
  auto* size = form->findChild<QLabel*>("flowed:Size");
  GPS_CHECK(size && size->text() == "1280×720");
  auto* caps_line = form->findChild<QLineEdit*>("caps");
  GPS_CHECK(caps_line && caps_line->text() == "video/x-raw");
  caps_line->setText("video/x-raw,width=640");
  emit caps_line->editingFinished();
  form->findChild<QToolButton*>("reset:caps")->click();
  GPS_CHECK(caps == std::vector<std::string>({"video/x-raw,width=640", ""}));
  form->findChild<QToolButton*>("reset:xpos")->click();
  GPS_CHECK(sink_pad == Told({{"xpos", std::nullopt}}));
  Shoot(drawer, "drawer-link");

  form->ShowNothing();
  GPS_CHECK(!form->findChild<QLineEdit*>("caps") ||
            !form->findChild<QLineEdit*>("caps")->isVisible());
  return gps::testing::Finish("drawer_test");
}
