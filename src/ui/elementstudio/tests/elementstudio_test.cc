// elementstudio_test.cc – an element made in the studio with the real workshop:
// blocks, script, parts and C++ follow each other and the file; problems and
// their fixes; the definition; another editor's change; and the compiler's word
// on it when there is one.
// SPDX-License-Identifier: MIT
#include "ui/elementstudio/elementstudio.h"

#include <cstdio>
#include <deque>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <QApplication>
#include <QEvent>
#include <QLabel>
#include <QListWidget>
#include <QScrollBar>
#include <QString>
#include <QTest>
#include <QToolButton>
#include <Qt>

#include "engine/api/tests/fake.h"
#include "forge/script/script.h"
#include "forge/spec/spec.h"
#include "forge/store/store.h"
#include "forge/trial/trial.h"
#include "forge/workshop/workshop.h"
#include "os/files/files.h"
#include "qtui/background.h"
#include "qtui/prompt.h"
#include "qtui/theme.h"
#include "testing/check.h"
#include "ui/blocksview/blocksview.h"
#include "ui/codeview/codeview.h"
#include "ui/definitionform/definitionform.h"
#include "ui/elementstudio/partsview.h"
#include "ui/elementstudio/wayview.h"
#include "ui/trialview/trialview.h"

namespace forge = gps::forge;
using gps::testing::Contains;
using gps::ui::ElementStudio;
using View = ElementStudio::View;

namespace {

struct Written : gps::qtui::Prompt {
  std::deque<int> choices;  // by index
  std::vector<std::string> errors, shown;
  gps::qtui::SaveAnswer AskSave(const std::string&) override {
    return gps::qtui::SaveAnswer::kCancel;
  }
  void ShowError(const std::string& text) override { errors.push_back(text); }
  std::optional<std::string> AskName(const std::string&, const std::string&,
                                     const std::string&) override {
    return std::nullopt;
  }
  std::optional<std::string> AskLines(const std::string&,
                                      const std::string&) override {
    return std::nullopt;
  }
  std::optional<std::string> AskOpenPath() override { return std::nullopt; }
  std::optional<std::string> AskSavePath() override { return std::nullopt; }
  std::optional<std::string> AskFolder(const std::string&) override {
    return std::nullopt;
  }
  std::optional<std::string> AskProject(const std::string&) override {
    return std::nullopt;
  }
  std::optional<gps::qtui::PackageAnswer> AskPackage(
      const gps::qtui::PackageAnswer&) override {
    return std::nullopt;
  }
  std::optional<gps::qtui::ElementAnswer> AskElement(
      const std::vector<std::string>&) override {
    return std::nullopt;
  }
  std::optional<std::string> AskChoice(
      const std::string&, const std::string&,
      const std::vector<std::string>& from) override {
    GPS_CHECK(!choices.empty());
    if (choices.empty()) return std::nullopt;
    const auto i = static_cast<std::size_t>(choices.front());
    choices.pop_front();
    return from.at(i);
  }
  void ShowFile(const std::string& path) override { shown.push_back(path); }
};

bool Settled(const ElementStudio& studio) {
  const bool idle = QTest::qWaitFor([&] { return studio.idle(); }, 120'000);
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  QApplication::processEvents();
  return idle;
}

void Shoot(QWidget& w, const char* name) {
  QApplication::processEvents();
  w.grab().save(qEnvironmentVariable("GPS_SHOTS") + "/" + name + ".png");
}

QToolButton* ButtonOf(const QWidget& in, const QString& text) {
  for (auto* b : in.findChildren<QToolButton*>()) {
    if (b->text() == text) return b;
  }
  return nullptr;
}

}  // namespace

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  gps::qtui::Apply(gps::qtui::Scheme::kDark);
  const gps::os::TempFolder folder("gps-studio");
  gps::testing::FakeEngine engine;
  engine.Knows("identity", "sink|<src");  // it can list what there is
  Written prompt;
  forge::Workshop shop(engine, {folder.path() + "/plugins",
                                qEnvironmentVariable("GPS_SDK").toStdString()});
  gps::qtui::Background background;
  forge::Spec spec =
      forge::Starter("tint", "Tint", forge::Archetype::kVideoFilter);
  for (forge::Port& p : spec.ports) p.caps_detail = "RGBA";
  forge::Property amount;
  amount.name = "amount";
  amount.default_value = "20";
  amount.min = "0";
  amount.max = "255";
  spec.properties.push_back(amount);
  const auto made = shop.Create(spec);
  if (const auto* why = std::get_if<std::string>(&made)) {
    std::printf("not made: %s\n", why->c_str());
    return 1;
  }
  const std::string first =
      "on frame(f):\n    # warmer: only the red channel\n"
      "    for p in f.pixels():\n"
      "        p.r = clamp(p.r + amount, 0, 255)\n"
      "    if amount > 200:\n        log(\"strong tint\", amount)\n";
  GPS_CHECK_EQ(shop.SetScript("tint", first).status, std::string("ok"));

  ElementStudio studio({shop, background, prompt}, "tint");
  studio.resize(1280, 760);
  studio.show();

  std::puts("-- opened: its blocks, its script, the way of a frame");
  GPS_CHECK_EQ(studio.script().Code(), first);
  GPS_CHECK(studio.blocks().RectOf("/hooks/0/body/1/body/0").has_value());
  GPS_CHECK_EQ(studio.way().steps(), 7);
  GPS_CHECK(!studio.CanUndo());
  emit studio.blocks().LineChosen(4);
  GPS_CHECK_EQ(studio.way().chosen(), 4);
  Shoot(studio, "studio-blocks");

  std::puts("-- a block changed: the script and the C++ file with it; undone");
  emit studio.blocks().Changed(
      QString::fromStdString(first).replace("0, 255", "0, 200").toStdString());
  GPS_CHECK(Contains(studio.script().Code(), "0, 200"));
  GPS_CHECK(Contains(shop.Script("tint").script, "0, 200"));
  GPS_CHECK(studio.CanUndo());
  studio.Undo();
  GPS_CHECK_EQ(shop.Script("tint").script, first);

  std::puts("-- a wrong name: told, marked, not written; its fix is a click");
  studio.ShowView(View::kScript);
  studio.script().GoTo(6, 32);
  QTest::keyClick(&studio.script(), Qt::Key_Backspace);
  GPS_CHECK(QTest::qWaitFor([&] { return studio.errors() == 1; }, 3000));
  GPS_CHECK(studio.unwritten());
  GPS_CHECK_EQ(shop.Script("tint").script, first);
  Shoot(studio, "studio-script");
  prompt.choices = {0};
  GPS_CHECK(!studio.AskLeave());
  auto* fix = ButtonOf(studio, "Change to amount");
  GPS_CHECK(fix != nullptr);
  if (fix != nullptr) fix->click();
  GPS_CHECK(QTest::qWaitFor([&] { return studio.errors() == 0; }, 3000));
  GPS_CHECK(studio.AskLeave());
  GPS_CHECK_EQ(studio.script().Code(), first);

  std::puts("-- the holes are written in, the frozen parts and the work not");
  studio.ShowView(View::kCpp);
  auto* includes = studio.file().CodeOf("includes");
  GPS_CHECK(!includes->isReadOnly());
  GPS_CHECK(studio.file().CodeOf("pads")->isReadOnly());
  GPS_CHECK(studio.file().CodeOf("work")->isReadOnly());
  includes->GoTo(1);
  QTest::keyClicks(includes, "#include <array>");
  QTest::keyClick(includes, Qt::Key_Return);
  GPS_CHECK(studio.CanUndo() || !includes->hasFocus());
  studio.Write();
  const auto source = shop.source("tint");
  GPS_CHECK(
      Contains(std::get<forge::Source>(source).text, "#include <array>\n"));
  GPS_CHECK(includes->Code().starts_with("#include <array>\n"));
  QApplication::processEvents();
  for (const char* part : {"class", "work"}) {  // all of it is seen
    const auto* code = studio.file().CodeOf(part);
    GPS_CHECK_EQ(code->height(), code->sizeHint().height());
    GPS_CHECK_EQ(code->verticalScrollBar()->maximum(), 0);
  }
  Shoot(studio, "studio-cpp");
  studio.ShowView(View::kParts);
  Shoot(studio, "studio-parts");

  std::puts("-- the definition: a property the script needs cannot go");
  forge::Spec without = spec;
  without.properties.clear();
  studio.form().Show(without);
  emit studio.form().Applied();
  auto* why = studio.form().findChild<QLabel*>("FormError");
  GPS_CHECK(Contains(why->text().toStdString(), "amount"));
  forge::Spec more = spec;
  forge::Property gain;
  gain.name = "gain";
  gain.max = "4";
  more.properties.push_back(gain);
  studio.form().Show(more);
  emit studio.form().Applied();
  GPS_CHECK(
      Contains(std::get<forge::Source>(shop.source("tint")).text, "gain"));

  std::puts("-- another editor's change is read");
  GPS_CHECK(Settled(studio));
  std::string text = std::get<forge::Source>(shop.source("tint")).text;
  const std::string other = forge::HoleWith(
      "on frame(f):\n    pass\n",
      forge::CompileScript(more, "on frame(f):\n    pass\n").cpp);
  forge::Workshop theirs(engine, {folder.path() + "/plugins", ""});
  GPS_CHECK(std::holds_alternative<forge::Entry>(
      theirs.SetHole("tint", "work", other)));
  GPS_CHECK(QTest::qWaitFor(
      [&] { return studio.script().Code() == "on frame(f):\n    pass\n"; },
      5000));

  std::puts("-- its change is not written over: one of the two is chosen");
  for (const bool mine : {false, true}) {
    const std::string theirs_too =
        std::string("on frame(f):\n    print(") + (mine ? "8" : "7") + ")\n";
    studio.ShowView(View::kScript);
    studio.script().Replace("on frame(f):\n    print(oops)\n");
    studio.Write();
    GPS_CHECK(studio.unwritten());
    GPS_CHECK_EQ(theirs.SetScript("tint", theirs_too).status, "ok");
    GPS_CHECK(QTest::qWaitFor(
        [&] { return ButtonOf(studio, "Keep mine") != nullptr; }, 5000));
    studio.script().Replace(first);
    studio.Write();
    GPS_CHECK(studio.unwritten());
    GPS_CHECK_EQ(shop.Script("tint").script, theirs_too);
    if (mine) Shoot(studio, "studio-theirs");
    ButtonOf(studio, mine ? "Keep mine" : "Take the file's")->click();
    GPS_CHECK(QTest::qWaitFor([&] { return !studio.unwritten(); }, 5000));
    GPS_CHECK_EQ(shop.Script("tint").script, mine ? first : theirs_too);
    GPS_CHECK_EQ(studio.script().Code(), mine ? first : theirs_too);
    GPS_CHECK(Settled(studio));
  }

  std::puts("-- a name the definition has not yet: added, the script stays");
  const std::string later = "on frame(f):\n    print(later)\n";
  studio.script().Replace(later);
  studio.Write();
  GPS_CHECK(studio.unwritten());
  forge::Property added;
  added.name = "later";
  more.properties.push_back(added);
  studio.form().Show(more);
  emit studio.form().Applied();
  GPS_CHECK_EQ(studio.script().Code(), later);
  GPS_CHECK(!studio.unwritten());
  GPS_CHECK_EQ(shop.Script("tint").script, later);

  std::puts("-- typed in Parts, then C++ at once: all of it is written");
  studio.ShowView(View::kParts);
  studio.cards().CodeOf("helpers")->Replace("int typed_ = 0;\n");
  studio.ShowView(View::kCpp);
  GPS_CHECK(Settled(studio));
  GPS_CHECK(Contains(std::get<forge::Source>(shop.source("tint")).text,
                     "int typed_ = 0;"));
  GPS_CHECK(
      Contains(studio.file().CodeOf("helpers")->Code(), "int typed_ = 0;"));

  std::puts("-- the file's own lines broken: told, nothing lost, repaired");
  text = std::get<forge::Source>(shop.source("tint")).text;
  const std::string mark = "// gps:hole work\n";
  text.erase(text.find(mark), mark.size());
  GPS_CHECK(!gps::os::WriteFileAtomic(
      std::get<forge::Source>(shop.source("tint")).path, text));
  studio.ShowView(View::kScript);
  studio.script().Replace(first);
  GPS_CHECK(QTest::qWaitFor(
      [&] { return ButtonOf(studio, "Repair the file") != nullptr; }, 5000));
  studio.Write();
  GPS_CHECK(studio.unwritten() && studio.errors() == 1);
  GPS_CHECK(!ButtonOf(studio, "Build and try")->isEnabled());
  Shoot(studio, "studio-broken");
  prompt.choices = {0};
  GPS_CHECK(!studio.AskLeave() && prompt.choices.empty());
  ButtonOf(studio, "Repair the file")->click();
  GPS_CHECK(QTest::qWaitFor([&] { return !studio.unwritten(); }, 5000));
  GPS_CHECK_EQ(shop.Script("tint").script, first);
  GPS_CHECK(shop.PartsOf("tint").changed.empty());
  GPS_CHECK(Settled(studio));
  GPS_CHECK_EQ(studio.errors(), 0);

  std::puts("-- a trial is shown, with room for it; it leads to a pipeline");
  forge::Trial trial;
  const std::string black(
      static_cast<std::size_t>(forge::kTrialWidth) * forge::kTrialHeight * 4,
      '\0');
  trial.before = trial.after = {black, black};
  studio.Tried(trial);
  GPS_CHECK(studio.Result().isVisible() && studio.Result().height() > 150);
  int used = 0;
  QObject::connect(&studio, &gps::ui::ElementStudio::UseWanted,
                   [&] { ++used; });
  ButtonOf(studio, "Use it in a pipeline")->click();
  GPS_CHECK_EQ(used, 1);

  std::puts("-- the compiler finds what the language does not read");
  studio.ShowView(View::kScript);
  studio.script().Replace("on frame(f):\n    cpp:\n        nonsense();\n");
  studio.Write();
  studio.Check();
  GPS_CHECK(Settled(studio));
  GPS_CHECK_EQ(studio.errors(), 1);

  std::puts("-- to C++ and back to blocks, each asked about");
  studio.script().Replace(first);
  studio.Write();
  prompt.choices = {0};
  ButtonOf(studio, "Go on in C++…")->click();
  GPS_CHECK_EQ(shop.Script("tint").language, std::string("cpp"));
  GPS_CHECK(!studio.file().CodeOf("work")->isReadOnly());
  studio.ShowView(View::kBlocks);
  Shoot(studio, "studio-start");
  prompt.choices = {0};
  ButtonOf(studio, "Begin with blocks")->click();
  GPS_CHECK_EQ(shop.Script("tint").language, std::string("script"));

  std::puts("-- an element made before the parts: its whole C++, to change");
  {
    gps::forge::Spec older = spec;
    older.id = "older";
    GPS_CHECK(shop.Create(older).index() == 0);
    const std::string path =
        std::get<gps::forge::Source>(shop.source("older")).path;
    GPS_CHECK(!gps::os::WriteFileAtomic(path, "// by hand\nint x;\n"));
    ElementStudio old({shop, background, prompt}, "older");
    old.resize(1200, 760);
    old.show();
    GPS_CHECK_EQ(old.file().CodeOf("file")->Code(),
                 std::string("// by hand\nint x;"));
    Shoot(old, "studio-older");
    old.file().CodeOf("file")->Replace("// by hand\nint y;\n");
    old.Write();
    const auto now = shop.source("older");  // outlives the check
    GPS_CHECK_EQ(std::get<gps::forge::Source>(now).text,
                 std::string("// by hand\nint y;\n"));
    GPS_CHECK(!old.unwritten() && Settled(old));
  }

  gps::qtui::Apply(gps::qtui::Scheme::kLight);
  studio.script().Replace(first);
  studio.Write();
  Shoot(studio, "studio-light");
  ButtonOf(studio, "Open in my editor")->click();
  GPS_CHECK_EQ(prompt.shown.size(), 1U);
  for (const auto& e : prompt.errors) GPS_CHECK_EQ(e, std::string());
  GPS_CHECK(Settled(studio));
  return gps::testing::Finish("elementstudio_test");
}
