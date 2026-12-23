// definitionform_test.cc – a definition shown, changed and read back.
// SPDX-License-Identifier: MIT
#include "ui/definitionform/definitionform.h"

#include <cstdio>
#include <string>

#include <QApplication>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QString>
#include <QToolButton>

#include "forge/spec/spec.h"
#include "qtui/theme.h"
#include "testing/check.h"

namespace forge = gps::forge;

namespace {

QToolButton* ButtonOf(const QWidget& in, const QString& text) {
  for (auto* b : in.findChildren<QToolButton*>()) {
    if (b->text() == text) return b;
  }
  GPS_CHECK(!"no such button");
  return nullptr;
}

}  // namespace

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  gps::qtui::Apply(gps::qtui::Scheme::kDark);
  gps::ui::DefinitionForm form;
  forge::Spec spec =
      forge::Starter("tint", "Tint", forge::Archetype::kVideoFilter);
  forge::Property p;
  p.name = "level";
  p.mutability = forge::Mutability::kReady;
  spec.properties.push_back(p);

  std::puts("-- untouched: the same definition, what is not shown too");
  form.Show(spec);
  form.resize(300, 760);
  form.show();
  GPS_CHECK_EQ(form.Filled().ports.size(), spec.ports.size());
  GPS_CHECK_EQ(form.Filled().long_name, spec.long_name);
  GPS_CHECK(form.Filled().properties[0].mutability ==
            forge::Mutability::kReady);

  std::puts("-- changed: a name, a port's caps, a new property");
  form.findChild<QLineEdit*>("DefinitionAuthor")->setText("Ada");
  ButtonOf(form, "+ Add a property")->click();
  forge::Spec now = form.Filled();
  GPS_CHECK_EQ(now.author, std::string("Ada"));
  GPS_CHECK_EQ(now.properties.size(), 2U);
  GPS_CHECK_EQ(now.properties[1].name, std::string("amount"));
  GPS_CHECK(!forge::Problem(now).has_value());
  form.ShowError("There is no name level.");
  form.grab().save(qEnvironmentVariable("GPS_SHOTS") + "/definition.png");

  std::puts("-- removed; Apply says so");
  ButtonOf(form, "×")->click();
  GPS_CHECK_EQ(form.Filled().properties.size(), 1U);
  int applied = 0;
  QObject::connect(&form, &gps::ui::DefinitionForm::Applied,
                   [&] { ++applied; });
  ButtonOf(form, "Apply")->click();
  GPS_CHECK_EQ(applied, 1);
  return gps::testing::Finish("definitionform_test");
}
