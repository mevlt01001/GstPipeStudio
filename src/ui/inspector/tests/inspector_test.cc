// inspector_test.cc – an editor by kind for an element, a template and a link,
// what each tells, going back to the default, the search, what is set from
// outside, and only looked at while it runs.
// SPDX-License-Identifier: MIT
#include "ui/inspector/inspector.h"

#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QEvent>
#include <QLabel>
#include <QLineEdit>
#include <QString>
#include <QTest>
#include <QToolButton>
#include <QWidget>
#include <Qt>

#include "doc/view/view.h"
#include "model/catalog/catalog.h"
#include "qtui/tests/shoot.h"
#include "qtui/theme.h"
#include "testing/check.h"
#include "ui/inspector/field.h"

namespace doc = gps::doc;
namespace model = gps::model;
using gps::testing::Shoot;
using gps::ui::Inspector;

namespace {

model::PropertyInfo Property(const std::string& name, const std::string& kind,
                             const std::string& default_value,
                             const std::string& blurb = "",
                             bool writable = true) {
  model::PropertyInfo p;
  p.name = name;
  p.kind = kind;
  p.default_value = default_value;
  p.blurb = blurb;
  p.writable = writable;
  return p;
}

using Told = std::vector<std::pair<std::string, std::optional<std::string>>>;

// As avdec_h264's: long words under every kind of editor.
doc::ElementView Wordy(const std::string& name) {
  doc::ElementView v;
  v.name = name;
  v.info.entry.factory = "avdec_h264";
  const std::string words =
      "What it does is told here in more words than one line of it has room "
      "for, so they go on below";
  model::PropertyInfo list = Property("skip-frame", "enum", "none", words);
  list.enum_values = {{"none", "none", ""}, {"all", "all", ""}};
  v.info.properties = {list};
  for (int i = 0; i < 14; ++i) {
    v.info.properties.push_back(Property(
        "p" + std::to_string(i), i % 2 == 0 ? "boolean" : "int", "0", words));
  }
  return v;
}

// How many rows have less room than their words and editor need.
int Squeezed(const Inspector& form) {
  int squeezed = 0;
  for (const auto* f : form.findChildren<gps::ui::Field*>()) {
    if (f->isVisible() && f->height() < f->heightForWidth(f->width())) {
      ++squeezed;
    }
  }
  return squeezed;
}

}  // namespace

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  gps::qtui::Apply(gps::qtui::Scheme::kDark);
  Inspector form;
  form.resize(300, 560);
  form.show();
  const auto line = [&form](const char* name) {
    return form.findChild<QLineEdit*>(name);
  };
  const auto button = [&form](const char* name) {
    return form.findChild<QToolButton*>(name);
  };
  const auto cleared = [] {  // the rows shown before are gone
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  };

  Told changed;
  Told sink_pad;
  std::vector<std::string> caps;
  std::vector<std::string> outside;
  QObject::connect(
      &form, &Inspector::Changed,
      [&](const std::string& p, const std::optional<std::string>& v) {
        changed.emplace_back(p, v);
      });
  QObject::connect(
      &form, &Inspector::SinkPadChanged,
      [&](const std::string& p, const std::optional<std::string>& v) {
        sink_pad.emplace_back(p, v);
      });
  QObject::connect(&form, &Inspector::CapsChanged,
                   [&](const std::string& c) { caps.push_back(c); });
  QObject::connect(&form, &Inspector::ParameterWanted,
                   [&](const std::string& p) { outside.push_back("+" + p); });
  QObject::connect(&form, &Inspector::ParameterUnwanted,
                   [&](const std::string& n) { outside.push_back("-" + n); });

  std::puts("-- an element: an editor by kind; what cannot be typed left out");
  doc::ElementView v;
  v.name = "v";
  v.info.entry.factory = "videotestsrc";
  v.info.entry.klass = "Source/Video";
  model::PropertyInfo pattern = Property("pattern", "enum", "smpte");
  for (const char* nick : {"smpte", "snow", "ball"}) {
    pattern.enum_values.push_back({nick, nick, ""});
  }
  v.info.properties = {
      Property("is-live", "boolean", "false", "Act like a camera"), pattern,
      Property("num-buffers", "int", "-1", "How many pictures, then the end"),
      Property("name-only", "string", "", "", false),
      Property("thing", "object", "")};
  v.values = {{"num-buffers", "100"}};
  GPS_CHECK(form.Show(v));
  GPS_CHECK(form.findChild<QCheckBox*>("is-live") != nullptr);
  GPS_CHECK(form.findChild<QComboBox*>("pattern")->currentText() == "smpte");
  GPS_CHECK(line("num-buffers")->text() == "100");
  GPS_CHECK(!form.findChild<QWidget*>("name-only") &&
            !form.findChild<QWidget*>("thing"));
  GPS_CHECK(button("reset:is-live")->isHidden() &&
            !button("reset:num-buffers")->isHidden());
  Shoot(form, "inspector-element");

  std::puts("-- searched by name and words; only the changed; none like that");
  auto* sift = line("PropertySearch");
  const auto seen = [&form](const char* name) {
    return form.findChild<QWidget*>(name)->isVisible();
  };
  sift->setText("BUF");
  GPS_CHECK(seen("num-buffers") && !seen("is-live") && !seen("pattern"));
  v.values["num-buffers"] = "5";
  form.Show(v);  // an edit: the search is kept, and the editor
  cleared();
  GPS_CHECK(line("num-buffers")->text() == "5" && !seen("is-live"));
  sift->setText("camera");
  GPS_CHECK(seen("is-live") && !seen("num-buffers"));
  sift->clear();
  GPS_CHECK(button("Changed")->text() == "1 changed");
  button("Changed")->click();
  GPS_CHECK(seen("num-buffers") && !seen("pattern"));
  doc::ElementView other = v;
  other.name = "other";
  other.values.clear();
  form.Show(other);  // another one: all of it
  cleared();
  GPS_CHECK(seen("pattern") && button("Changed")->isHidden());

  std::puts("-- set from outside: asked for, shown, taken back, listed");
  button("outside:is-live")->click();
  v.outside = {{"pattern", "look"}};
  form.Show(v);
  cleared();
  GPS_CHECK(!button("outside:pattern")->isHidden() &&
            button("outside:is-live")->isHidden());
  Shoot(form, "inspector-outside");
  button("outside:pattern")->click();
  form.ShowOutside({{"look", "v.pattern"}});
  cleared();
  Shoot(form, "inspector-parameters");
  button("remove:look")->click();
  GPS_CHECK(outside ==
            std::vector<std::string>({"+is-live", "-look", "-look"}));
  v.outside.clear();
  form.Show(v);
  cleared();

  std::puts("-- what an editor tells; a reset goes back to the default");
  form.findChild<QCheckBox*>("is-live")->click();
  auto* combo = form.findChild<QComboBox*>("pattern");
  emit combo->activated(2);
  auto* buffers = line("num-buffers");
  emit buffers->editingFinished();  // only looked at
  buffers->clear();
  QTest::keyClicks(buffers, "10");
  QTest::keyClick(buffers, Qt::Key_Return);
  button("reset:num-buffers")->click();
  GPS_CHECK(changed == Told({{"is-live", "true"},
                             {"pattern", "ball"},
                             {"num-buffers", "10"},
                             {"num-buffers", std::nullopt}}));

  std::puts("-- while it runs it is looked at, not changed");
  form.SetCanEdit(false);
  GPS_CHECK(!buffers->isEnabled() && !combo->isEnabled());
  form.SetCanEdit(true);
  GPS_CHECK(buffers->isEnabled());

  std::puts("-- another one is shown from inside an editor's signal: no harm");
  const QMetaObject::Connection again = QObject::connect(
      &form, &Inspector::Changed, &form, [&] { form.Show(other); });
  form.findChild<QCheckBox*>("is-live")->click();
  cleared();
  GPS_CHECK_EQ(form.findChildren<QCheckBox*>("is-live").size(), 1);
  QObject::disconnect(again);

  std::puts("-- a reference: its template's parameters");
  changed.clear();
  form.Show(doc::ReferenceView{
      "cam#1", "cam", {"v.pattern", "k.sync"}, {{"v.pattern", "snow"}}, {}});
  auto* parameter = line("v.pattern");
  GPS_CHECK(parameter && parameter->text() == "snow");
  parameter->selectAll();
  QTest::keyClicks(parameter, "ball");
  QTest::keyClick(parameter, Qt::Key_Return);
  GPS_CHECK(changed == Told({{"v.pattern", "ball"}}));
  Shoot(form, "inspector-template");

  std::puts("-- a link: its caps and its sink pad's properties");
  form.Show(doc::LinkView{"v → mix",
                          "video/x-raw",
                          {Property("xpos", "int", "0")},
                          {{"xpos", "320"}},
                          "video/x-raw,format=NV12,width=1280,height=720"});
  cleared();
  const auto* format = form.findChild<QLabel*>("flowed:Format");
  GPS_CHECK(format && format->text() == "NV12");
  auto* only = line("caps");
  GPS_CHECK(only && only->text() == "video/x-raw");
  only->setCursorPosition(11);
  QTest::keyClicks(only, ",width=640");
  QTest::keyClick(only, Qt::Key_Return);
  button("reset:caps")->click();
  GPS_CHECK(caps == std::vector<std::string>({"video/x-raw,width=640", ""}));
  button("reset:xpos")->click();
  GPS_CHECK(sink_pad == Told({{"xpos", std::nullopt}}));
  Shoot(form, "inspector-link");

  GPS_CHECK(!form.Show(std::monostate{}));
  std::puts("-- every row has its room, however it came to be shown");
  QWidget stage;
  stage.resize(900, 620);
  auto* panel = new Inspector(&stage);
  panel->setGeometry(590, 10, 300, 560);
  panel->hide();
  stage.show();
  for (int way = 0; way < 4; ++way) {
    panel->setVisible(way == 1);
    panel->Show(Wordy("e" + std::to_string(way)));
    if (way == 2) panel->Show(Wordy("e" + std::to_string(way)));
    if (way != 1) panel->setVisible(true);
    if (way == 3) panel->setGeometry(590, 10, 299, 560);
    const int at_once = Squeezed(*panel);
    QApplication::processEvents();
    GPS_CHECK_EQ(at_once, 0);
    GPS_CHECK_EQ(Squeezed(*panel), 0);
    cleared();
  }
  return gps::testing::Finish("inspector_test");
}
