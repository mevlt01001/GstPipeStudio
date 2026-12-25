// window_test.cc – the window's flows with a fake engine and written answers:
// add, link by dragging, a link's caps, a property, undo and redo, a check
// and the way to its problem, run and stop, save and save as template, delete,
// import, the question before closing, and Retry when the engine is not ready.
// SPDX-License-Identifier: MIT
#include "ui/window/window.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QComboBox>
#include <QDialog>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QObject>
#include <QPlainTextEdit>
#include <QPoint>
#include <QPointF>
#include <QPushButton>
#include <QScreen>
#include <QSize>
#include <QStackedWidget>
#include <QString>
#include <QTest>
#include <QThread>
#include <QToolButton>
#include <QWheelEvent>
#include <QWidget>
#include <Qt>

#include "ai/audit/audit.h"
#include "ai/bridge/bridge.h"
#include "commands/commands.h"
#include "doc/backups/backups.h"
#include "doc/environment/environment.h"
#include "doc/known/known.h"
#include "doc/panechoice/panechoice.h"
#include "doc/projectfile/projectfile.h"
#include "doc/sharelink/sharelink.h"
#include "engine/api/api.h"
#include "engine/api/tests/fake.h"
#include "forge/trial/trial.h"
#include "forge/workshop/workshop.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "qtui/prompt.h"
#include "qtui/scale.h"
#include "qtui/tests/shoot.h"
#include "qtui/theme.h"
#include "testing/check.h"
#include "ui/activity/activity.h"
#include "ui/beginpage/beginpage.h"
#include "ui/canvas/canvas.h"
#include "ui/codeview/codeview.h"
#include "ui/disknotice/disknotice.h"
#include "ui/dock/dock.h"
#include "ui/document/document.h"
#include "ui/drawing/drawing.h"
#include "ui/editflow/editflow.h"
#include "ui/elementlist/elementlist.h"
#include "ui/elementstudio/elementstudio.h"
#include "ui/explorer/explorer.h"
#include "ui/finder/finder.h"
#include "ui/history/history.h"
#include "ui/inspector/inspector.h"
#include "ui/menus/menus.h"
#include "ui/palette/palette.h"
#include "ui/panes/livepane.h"
#include "ui/panes/logpane.h"
#include "ui/panes/problemspane.h"
#include "ui/settings/settings.h"
#include "ui/sidebar/sidebar.h"
#include "ui/topbar/topbar.h"

namespace engine = gps::engine;
namespace model = gps::model;
using gps::commands::Command;
using gps::qtui::SaveAnswer;
using gps::testing::Contains;
using gps::testing::Shoot;
using gps::ui::Selection;
using gps::ui::Window;

namespace {

gps::ui::CanvasView& Canvas(const Window& w) { return w.document().canvas(); }
gps::ui::ElementList& Elements(const Window& w) { return w.finder().list(); }
gps::ui::Inspector& Properties(const Window& w) {
  return w.document().inspector();
}

void Wheel(QWidget& over, int notches, Qt::KeyboardModifiers held) {
  const QPointF at(5, 5);
  QWheelEvent turn(at, over.mapToGlobal(at), {}, {0, notches * 120},
                   Qt::NoButton, held, Qt::NoScrollPhase, false);
  QApplication::sendEvent(&over, &turn);
}

// Ctrl and the wheel: over the pipeline its zoom, elsewhere everything's size.
void Scales(Window& w) {
  std::puts("-- Ctrl and the wheel: the pipeline, or everything");
  std::vector<int> kept;
  const auto connection =
      QObject::connect(&w, &Window::ScaleChanged,
                       [&kept](int percent) { kept.push_back(percent); });
  const QSize room = w.screen()->availableSize();
  w.setMinimumSize(room / 4);
  Wheel(w.top(), 1, Qt::NoModifier);
  Wheel(*Canvas(w).viewport(), 1, Qt::ControlModifier);
  GPS_CHECK(gps::qtui::Scale() == 100 && kept.empty());
  Wheel(w.top(), 2, Qt::ControlModifier);
  GPS_CHECK_EQ(gps::qtui::Scale(), 125);
  Wheel(w.side(), -1, Qt::ControlModifier);
  GPS_CHECK_EQ(gps::qtui::Scale(), 110);
  GPS_CHECK((kept == std::vector<int>{125, 110}));
  w.setMinimumSize(room * 0.7);  // at 150% it would not fit
  w.SetScale(200);
  GPS_CHECK_EQ(gps::qtui::Scale(), 125);
  w.SetScale(100);
  w.setMinimumSize(760, 480);
  GPS_CHECK_EQ(gps::qtui::Scale(), 100);
  QObject::disconnect(connection);
}

// Answers written ahead; a question with none left fails the test.
struct Written : gps::qtui::Prompt {
  static constexpr const char* kCancel = "<cancel>";  // no answer
  std::deque<SaveAnswer> saves;
  std::deque<std::string> paths, names, lines;
  std::deque<gps::qtui::PackageAnswer> packages;
  std::deque<gps::qtui::ElementAnswer> elements;
  std::deque<std::string> choices;          // the answers
  std::vector<std::string> offered, shown;  // the choices asked, files shown
  std::vector<std::string> errors;
  std::string proposed;         // the last package name proposed
  std::string why, suggestion;  // for the lines last asked for

  SaveAnswer AskSave(const std::string&) override {
    GPS_CHECK(!saves.empty());
    if (saves.empty()) return SaveAnswer::kCancel;
    const SaveAnswer a = saves.front();
    saves.pop_front();
    return a;
  }
  void ShowError(const std::string& text) override { errors.push_back(text); }
  std::deque<bool> whether;  // the answers to AskWhether
  bool AskWhether(const std::string&, const std::string& text,
                  const std::string&) override {
    why = text;
    GPS_CHECK(!whether.empty());
    if (whether.empty()) return false;
    const bool yes = whether.front();
    whether.pop_front();
    return yes;
  }
  std::optional<std::string> AskName(const std::string&, const std::string&,
                                     const std::string&) override {
    return Next(names);
  }
  std::optional<std::string> AskLines(const std::string&,
                                      const std::string& text,
                                      const std::string& suggested) override {
    why = text;
    suggestion = suggested;
    return Next(lines);
  }
  std::optional<std::string> AskOpenPath() override { return Next(paths); }
  std::optional<std::string> AskSavePath() override { return Next(paths); }
  std::optional<std::string> AskPicturePath(const std::string&) override {
    return Next(paths);
  }
  std::optional<std::string> AskFolder(const std::string&) override {
    return Next(paths);
  }
  std::optional<std::string> AskProject(const std::string&) override {
    return Next(paths);
  }
  std::optional<gps::qtui::PackageAnswer> AskPackage(
      const gps::qtui::PackageAnswer& p) override {
    proposed = p.name;
    GPS_CHECK(!packages.empty());
    if (packages.empty()) return std::nullopt;
    auto a = packages.front();
    packages.pop_front();
    return a;
  }
  std::optional<gps::qtui::ElementAnswer> AskElement(
      const std::vector<std::string>& kinds) override {
    GPS_CHECK(!kinds.empty() && !elements.empty());
    if (elements.empty()) return std::nullopt;
    auto a = elements.front();
    elements.pop_front();
    return a;
  }
  std::optional<std::string> AskChoice(
      const std::string&, const std::string&,
      const std::vector<std::string>& from) override {
    offered = from;
    return Next(choices);
  }
  void ShowFile(const std::string& path) override { shown.push_back(path); }
  void ShowAddress(const std::string& a) override { shown.push_back(a); }

  static std::optional<std::string> Next(std::deque<std::string>& from) {
    GPS_CHECK(!from.empty());
    if (from.empty()) return std::nullopt;
    std::string a = from.front();
    from.pop_front();
    if (a == kCancel) return std::nullopt;
    return a;
  }
};

// A run that plays until it is stopped.
struct Playing : engine::RunControl {
  std::shared_ptr<engine::RunObserver> observer;
  std::atomic<bool> ended{false};
  bool finishes = false;  // asked to stop it goes on until End()
  void Stop() override {
    if (!finishes) End();
  }
  void End() {
    if (ended.exchange(true)) return;
    engine::RunResult r;
    r.end = engine::RunResult::End::kInterrupted;
    r.ms = 1500;
    observer->Finished(r);
  }
  bool WaitFor(std::int64_t) override { return ended; }
  engine::RunResult Wait() override { return {}; }
};

// Idle, and what that posted (a layout) done: a point on the canvas stays.
bool Settled(const Window& w) {
  return QTest::qWaitFor(
      [&] {
        if (!w.idle()) return false;
        QApplication::processEvents();
        return w.idle();
      },
      5000);
}

const model::Graph& Doc(const Window& w) { return w.session().graph(); }
gps::ui::EditFlow& Edits(const Window& w) { return w.document().edits(); }
QAction* SchemeAction(const Window& w, gps::qtui::Scheme scheme) {
  return w.menus().SchemeAction(scheme);
}

void Drag(Window& w, QPoint from, QPoint to) {
  QWidget* view = Canvas(w).viewport();
  QTest::mousePress(view, Qt::LeftButton, {}, from);
  QTest::mouseMove(view, to);
  QTest::mouseRelease(view, Qt::LeftButton, {}, to);
}

void Click(Window& w, const Selection& what) {
  const auto at = Canvas(w).Where(what);
  GPS_CHECK(at.has_value());
  if (at) QTest::mouseClick(Canvas(w).viewport(), Qt::LeftButton, {}, *at);
}

void Type(QLineEdit* line, const std::string& text) {
  line->selectAll();
  QTest::keyClicks(line, QString::fromStdString(text));
  QTest::keyClick(line, Qt::Key_Return);
}

// A document as another program writes it: one element, a fakesink.
std::string OneElement(const std::string& name) {
  return "[gstpipestudio]\nversion=1\n\n[element:" + name +
         "]\nfactory=fakesink\n";
}

// A window that lets AI clients in; file: a .conf that is there.
void AiClients(engine::Engine& engine, Window::Folders folders,
               const std::function<gps::doc::Readiness()>& check,
               Written& prompt, const std::string& file) {
  std::puts("-- an AI client: sees it, changes it, undone; asks, is refused");
  const std::string socket = gps::os::FolderOf(file) + "/ai.sock";
  folders.ai_socket = socket;
  Window ai(engine, folders, check, &prompt);
  ai.LetAi(true);
  ai.show();
  ai.Start();
  GPS_CHECK(Settled(ai) && ai.menus().AiAction()->isChecked());
  const auto say = [&socket](const gps::ai::Ask& ask) {
    auto answer = std::async(std::launch::async,
                             [&] { return gps::ai::Guest(socket).Say(ask); });
    while (answer.wait_for(std::chrono::milliseconds(1)) !=
           std::future_status::ready) {
      QTest::qWait(1);
    }
    return answer.get().value_or(gps::ai::Refusal{});
  };
  using What = gps::ai::Ask::What;
  using Kind = gps::ai::Refusal::Kind;
  gps::ai::Front front =
      std::get<gps::ai::Front>(say({What::kFront, "claude-code"}));
  GPS_CHECK(front.path.empty() && !front.modified);
  gps::ai::Ask put{What::kPut, "claude-code", front.id, front.at,
                   OneElement("fromai")};
  front = std::get<gps::ai::Front>(say(put));
  GPS_CHECK(Settled(ai));
  GPS_CHECK(Doc(ai).elements()[0].name == "fromai" && front.modified);
  GPS_CHECK(ai.dock().Guest().contains("claude-code"));
  Shoot(ai, "window-ai");
  const auto refused = [&](const gps::ai::Ask& ask, Kind kind) {
    const auto answer = say(ask);
    const auto* no = std::get_if<gps::ai::Refusal>(&answer);
    return no != nullptr && no->kind == kind && !no->why.empty();
  };
  GPS_CHECK(refused(put, Kind::kChanged));  // of a state that is gone
  ai.action(Command::kUndo)->trigger();
  GPS_CHECK(Settled(ai) && Doc(ai).elements().empty());
  put.at = front.at;
  GPS_CHECK(refused(put, Kind::kChanged));
  GPS_CHECK(refused({What::kSave, "a", front.id, ai.session().at(), "", "x"},
                    Kind::kNo));
  front = std::get<gps::ai::Front>(say({What::kOpen, "a", "", 0, "", file}));
  GPS_CHECK(Settled(ai) && ai.session().path() == file && front.path == file);
  put.id = front.id;
  put.at = front.at;
  {
    QDialog question(&ai);
    question.setModal(true);
    question.show();
    GPS_CHECK(refused(put, Kind::kNo));
  }
  GPS_CHECK(std::holds_alternative<gps::ai::Front>(say(put)));
  GPS_CHECK(Settled(ai));
  front = std::get<gps::ai::Front>(say({What::kFront, "a"}));
  front = std::get<gps::ai::Front>(
      say({What::kSave, "a", front.id, front.at, "", ""}));
  GPS_CHECK(!front.modified && Contains(*gps::os::ReadFile(file), "fromai"));
  GPS_CHECK(Settled(ai));
  ai.menus().AiAction()->trigger();  // off
  GPS_CHECK(!gps::ai::Guest(socket).Say({What::kFront, "a"}) &&
            ai.dock().Guest().isEmpty());
}

// Edit > Settings: each choice is on at once; a client that has another studio
// says so before it is given this one.
void Settings(engine::Engine& engine, Window::Folders folders,
              const std::function<gps::doc::Readiness()>& check,
              Written& prompt, const std::string& home) {
  std::puts("-- Settings: the theme, AI clients connected and not");
  const std::string claude = home + "/.claude.json";
  const std::string codex = home + "/.codex/config.toml";
  GPS_CHECK(!gps::os::WriteFileAtomic(
      claude,
      R"({"mcpServers": {"gstpipestudio": {"command": "/other/gps"}}})"));
  GPS_CHECK(!gps::os::WriteFileAtomic(codex, "model = \"o\"\n"));
  folders.clients = {{home, "", false}, "/here/gps-mcp"};
  Window w(engine, folders, check, &prompt);
  w.show();
  w.Start();
  GPS_CHECK(Settled(w));
  std::puts("-- the only tab, empty: closed, and again \"Untitled\"");
  for (int i = 0; i < 2; ++i) {
    w.action(Command::kCloseTab)->trigger();
    GPS_CHECK(Settled(w) && w.tabs().count() == 1);
    GPS_CHECK(w.windowTitle().startsWith("Untitled —"));
  }
  Scales(w);
  w.action(Command::kSettings)->trigger();
  auto* dialog = w.findChild<gps::ui::SettingsDialog*>();
  GPS_CHECK(dialog != nullptr && dialog->isVisible());
  if (dialog == nullptr) return;
  const auto state = [&](const char* id) {
    return dialog->RowOf(id).state->text().toStdString();
  };
  const auto press = [&](const char* id) {
    QTest::mouseClick(dialog->RowOf(id).button, Qt::LeftButton);
  };
  GPS_CHECK_EQ(state("claude-code"), "Uses another studio: /other/gps");
  GPS_CHECK_EQ(state("codex"), "Not connected");
  GPS_CHECK_EQ(state("antigravity"), "Not found on this computer");
  GPS_CHECK(!dialog->RowOf("antigravity").button->isEnabled());
  QTest::qWait(50);
  Shoot(*dialog, "settings");
  press("claude-code");
  press("codex");
  GPS_CHECK(state("claude-code") == "Connected" &&
            state("codex") == "Connected");
  GPS_CHECK(Contains(*gps::os::ReadFile(claude), "/here/gps-mcp") &&
            Contains(*gps::os::ReadFile(codex), "/here/gps-mcp"));
  press("codex");
  GPS_CHECK_EQ(state("codex"), "Not connected");
  GPS_CHECK_EQ(*gps::os::ReadFile(codex), "model = \"o\"\n");
  GPS_CHECK(!gps::os::WriteFileAtomic(claude, "{broken"));
  press("claude-code");  // it is not written over
  GPS_CHECK_EQ(*gps::os::ReadFile(claude), "{broken");

  std::puts("-- the size of everything, from there and from the wheel");
  dialog->ScaleBox()->setCurrentIndex(dialog->ScaleBox()->findData(90));
  emit dialog->ScaleBox()->activated(dialog->ScaleBox()->currentIndex());
  GPS_CHECK_EQ(gps::qtui::Scale(), 90);
  Wheel(*dialog, 1, Qt::ControlModifier);
  GPS_CHECK_EQ(gps::qtui::Scale(), 100);
  GPS_CHECK_EQ(dialog->ScaleBox()->currentData().toInt(), 100);

  std::vector<bool> let;
  QObject::connect(&w, &Window::AiLet, &w,
                   [&let](bool on) { let.push_back(on); });
  dialog->AiBox()->click();
  GPS_CHECK(let.size() == 1 && let[0] == w.menus().AiAction()->isChecked());
  dialog->SchemeButton(gps::qtui::Scheme::kLight)->click();
  GPS_CHECK(!gps::qtui::IsDark() &&
            SchemeAction(w, gps::qtui::Scheme::kLight)->isChecked());
  QTest::qWait(50);
  Shoot(*dialog, "settings-light");
  dialog->SchemeButton(gps::qtui::Scheme::kDark)->click();
  GPS_CHECK(dialog->Came()->text().isEmpty());  // none is connected
  QTest::keyClick(dialog, Qt::Key_Escape);
  GPS_CHECK(!dialog->isVisible());

  std::puts("-- Ask AI under a problem: connected on the way, then opened");
  GPS_CHECK(!gps::os::WriteFileAtomic(claude, "{}"));
  folders.ai_app = [] { return true; };
  Window asking(engine, folders, check, &prompt);
  asking.show();
  asking.Start();
  const std::string file = home + "/asking.conf";
  GPS_CHECK(!gps::os::WriteFileAtomic(file, OneElement("dec")));
  asking.Open(file);
  GPS_CHECK(Settled(asking));
  gps::ui::ProblemsPane& problems = asking.document().problems();
  problems.List({{false, "dec", "Open."}}, "");
  GPS_CHECK(problems.findChild<QPushButton*>("AskAi") == nullptr);
  problems.List({{true, "dec", "Stuck."}, {false, "k", "Open."}}, "");
  auto* ask = problems.findChild<QPushButton*>("AskAi");
  GPS_CHECK(ask != nullptr);
  if (ask == nullptr) return;
  asking.menus().AiAction()->setChecked(true);
  prompt.whether.push_back(true);
  prompt.shown.clear();
  ask->click();
  GPS_CHECK(Contains(*gps::os::ReadFile(claude), "/here/gps-mcp"));
  GPS_CHECK(prompt.shown.size() == 1 &&
            Contains(prompt.shown[0], "dec%3A%20Stuck.") &&
            !Contains(prompt.shown[0], "Open."));
  GPS_CHECK(asking.dock().Sentence().contains("Claude opens"));
  prompt.shown.clear();
}

// The left side: a project made, gone through and emptied; the way back to
// what a save went over.
void HelpMenu(engine::Engine& engine, Window::Folders folders,
              const std::function<gps::doc::Readiness()>& check,
              Written& prompt, const std::string& file) {
  std::puts("-- Help: an example is a new pipeline; a report knows this one");
  const std::string examples = gps::os::FolderOf(file) + "/examples";
  GPS_CHECK(!gps::os::MakeFolder(examples));
  const std::string example = examples + "/one.conf";
  const std::string text = "# The one\n\n" + *gps::os::ReadFile(file);
  GPS_CHECK(!gps::os::WriteFileAtomic(example, text));
  folders.help.examples = examples;
  Window w(engine, folders, check, &prompt);
  w.show();
  w.Start();
  GPS_CHECK(Settled(w));
  const auto said = [&w](Command command) {
    w.action(command)->trigger();
    QApplication::processEvents();
    std::string all;
    const QWidget* sheet = QApplication::activeModalWidget();
    for (const QLabel* l : sheet->findChildren<QLabel*>()) {
      all += l->text().toStdString() + "\n";
    }
    for (const QPlainTextEdit* t : sheet->findChildren<QPlainTextEdit*>()) {
      all += t->toPlainText().toStdString();
    }
    return all;
  };
  const auto key = [](Qt::Key with) {
    QTest::keyClick(QApplication::activeModalWidget(), with);
    QApplication::processEvents();
  };
  said(Command::kExample);
  key(Qt::Key_Return);
  GPS_CHECK(Settled(w));
  GPS_CHECK_EQ(w.tabs().count(), 1);  // the untouched one's
  GPS_CHECK(w.session().path().empty() && !w.session().modified());
  GPS_CHECK(!w.session().graph().elements().empty());
  GPS_CHECK(*gps::os::ReadFile(example) == text);  // as it was
  w.document().log().Append("a line of the log");
  GPS_CHECK(Contains(said(Command::kReport), "a line of the log"));
  key(Qt::Key_Escape);
  const std::string keys = said(Command::kShortcuts);
  GPS_CHECK(Contains(keys, "Open\n") && Contains(keys, "PIPELINE"));
  key(Qt::Key_Escape);
  GPS_CHECK(Contains(said(Command::kMissing), "GStreamer"));
  key(Qt::Key_Escape);
}

void Projects(engine::Engine& engine, const Window::Folders& folders,
              const std::function<gps::doc::Readiness()>& check,
              Written& prompt) {
  std::puts("-- a new project: made, shown on the left, its pipeline opened");
  Window w(engine, folders, check, &prompt);
  w.show();
  w.Start();
  GPS_CHECK(Settled(w));
  GPS_CHECK(w.side().Shows(&Elements(w)));
  const std::string yard = folders.project_location + "/yard";
  prompt.paths.push_back(yard);
  w.action(Command::kNewProject)->trigger();
  GPS_CHECK(Settled(w));
  gps::ui::Explorer& project = w.explorer();
  GPS_CHECK(w.side().Shows(&project) && project.folder() == yard);
  GPS_CHECK(w.session().path() == yard + "/yard.conf" && w.tabs().count() == 1);
  GPS_CHECK(gps::doc::Projects(folders.projects).size() == 1);

  std::puts("-- one more pipeline in it; a name taken says so");
  prompt.names = {"night", "night"};
  project.NewPipeline();
  GPS_CHECK(Settled(w));
  GPS_CHECK(w.session().path() == yard + "/night.conf" &&
            project.list().count() == 2 &&
            project.list().currentItem()->text() == "night");
  project.NewPipeline();
  GPS_CHECK(!prompt.errors.empty() &&
            Contains(prompt.errors.back(), "already"));
  prompt.errors.clear();

  std::puts("-- each save keeps what it went over; back to it, and undone");
  w.action(Command::kHistory)->trigger();
  GPS_CHECK(w.side().Shows(&w.history()));
  GPS_CHECK_EQ(w.history().list().count(), 0);
  for (int i = 0; i < 2; ++i) {
    Edits(w).AddFactory("fakesink");
    GPS_CHECK(Settled(w));
    w.action(Command::kSave)->trigger();
    GPS_CHECK(Settled(w));
  }
  GPS_CHECK_EQ(w.history().list().count(), 2);
  Shoot(w, "window-history");
  w.history().list().setCurrentRow(0);
  emit w.history().list().itemActivated(w.history().list().currentItem());
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).elements().size() == 1 && w.session().modified());
  w.action(Command::kUndo)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).elements().size() == 2 && !w.session().modified());

  std::puts("-- opened from the list; to the trash, not while it is open");
  w.side().Show(&project);
  Shoot(w, "window-project");
  GPS_CHECK_EQ(project.list().count(), 2);
  QTest::keyClick(&project.list(), Qt::Key_Delete);  // night, in front
  GPS_CHECK(gps::os::Exists(yard + "/night.conf"));
  w.action(Command::kCloseTab)->trigger();
  GPS_CHECK(Settled(w));
  project.list().setCurrentRow(0);
  QTest::keyClick(&project.list(), Qt::Key_Delete);
  GPS_CHECK(!gps::os::Exists(yard + "/night.conf") &&
            project.list().count() == 1);
  emit project.list().itemActivated(project.list().item(0));
  GPS_CHECK(Settled(w));
  GPS_CHECK(w.session().path() == yard + "/yard.conf");

  std::puts("-- a file put in the folder from outside is seen");
  GPS_CHECK(!gps::os::WriteFileAtomic(yard + "/west.conf", ""));
  GPS_CHECK(QTest::qWaitFor([&] { return project.list().count() == 2; }));

  std::puts("-- the file changed by another program: read again; undone");
  const std::string file = w.session().path();
  const std::string was = *gps::os::ReadFile(file);
  GPS_CHECK(!gps::os::WriteFileAtomic(file, OneElement("theirs")));
  GPS_CHECK(QTest::qWaitFor([&] { return Doc(w).elements().size() == 1; }));
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).elements()[0].name == "theirs" && !w.session().modified());
  w.action(Command::kUndo)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).elements().empty() && w.session().modified());

  std::puts("-- with changes of one's own: asked, and not saved over");
  gps::ui::DiskNotice& notice = w.document().disk();
  GPS_CHECK(!notice.isVisible());
  GPS_CHECK(!gps::os::WriteFileAtomic(file, OneElement("again")));
  w.action(Command::kSave)->trigger();  // before the watcher tells
  GPS_CHECK(Settled(w));
  GPS_CHECK(notice.isVisible() &&
            *gps::os::ReadFile(file) == OneElement("again"));
  Shoot(w, "window-disk");
  notice.take().click();
  GPS_CHECK(Settled(w));
  GPS_CHECK(!notice.isVisible() && !w.session().modified() &&
            Doc(w).elements()[0].name == "again");
  Edits(w).AddFactory("fakesink");
  GPS_CHECK(Settled(w));
  GPS_CHECK(!gps::os::WriteFileAtomic(file, was));
  GPS_CHECK(QTest::qWaitFor([&] { return notice.isVisible(); }));
  notice.keep().click();
  w.action(Command::kSave)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(!notice.isVisible() && !w.session().modified() &&
            Contains(*gps::os::ReadFile(file), "again"));
  gps::os::Remove(file);
  GPS_CHECK(QTest::qWaitFor([&] { return w.session().modified(); }));
  w.action(Command::kSave)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(gps::os::Exists(file));

  AiClients(engine, folders, check, prompt, file);
  Settings(engine, folders, check, prompt, gps::os::FolderOf(file) + "/home");
  HelpMenu(engine, folders, check, prompt, file);
  GPS_CHECK(Settled(w));

  std::puts("-- the projects known; a click on the shown one's button hides");
  project.ShowFolder("");
  GPS_CHECK_EQ(project.list().count(), 1);
  Shoot(w, "window-projects");
  emit project.list().itemActivated(project.list().item(0));
  GPS_CHECK(project.folder() == yard);
  const auto buttons = w.side().rail()->findChildren<QToolButton*>();
  buttons[1]->click();
  GPS_CHECK(!w.side().isVisible() && !w.side().Shows(&project));
  buttons[0]->click();
  GPS_CHECK(w.side().Shows(&Elements(w)));
  GPS_CHECK(w.close());
}

// The inspector comes with a selection, and changes what is selected.
void EditSelected(Window& w) {
  std::puts("-- a link's caps, an element's property; undo and redo");
  const Selection link = model::SrcPadKey{"videotestsrc_0", "src", -1};
  GPS_CHECK(!Properties(w).isVisible());
  Click(w, link);
  GPS_CHECK(Properties(w).isVisible());
  Type(Properties(w).findChild<QLineEdit*>("caps"), "video/x-raw");
  GPS_CHECK(Settled(w));
  GPS_CHECK_EQ(Doc(w).links()[0].caps, "video/x-raw");
  Click(w, Selection("videotestsrc_0"));
  Type(Properties(w).findChild<QLineEdit*>("pattern"), "ball");
  GPS_CHECK(Settled(w));
  GPS_CHECK_EQ(Doc(w).elements()[0].props.at("pattern"), "ball");
  Shoot(w, "window-property");
  {  // narrow: nothing goes off the side, the frame is the studio's own
    const QSize was = w.size();
    w.resize(760, 520);
    QApplication::processEvents();
    Shoot(w, "window-narrow");
    GPS_CHECK(w.windowFlags() & Qt::FramelessWindowHint);
    GPS_CHECK(Properties(w).width() <= Properties(w).parentWidget()->width());
    w.resize(was);
    QApplication::processEvents();
  }
  w.action(Command::kUndo)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).elements()[0].props.empty());
  w.action(Command::kRedo)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).elements()[0].props.contains("pattern"));
}

// With an element of a property "pattern" first in the document.
void Parameters(Window& w, Written& prompt) {
  std::puts("-- a property set from outside: named, listed, taken back");
  const Selection was = Canvas(w).selection();
  Canvas(w).Select(Selection(w.session().graph().elements()[0].name));
  emit Canvas(w).Selected(Canvas(w).selection());
  const auto press = [&w](const char* name) {
    auto* b = Properties(w).findChild<QToolButton*>(name);
    GPS_CHECK(b != nullptr);
    if (b != nullptr) b->click();
    GPS_CHECK(Settled(w));
  };
  prompt.names.emplace_back("look");
  press("outside:pattern");
  GPS_CHECK(Doc(w).exposed().size() == 1 && Doc(w).exposed()[0].name == "look");
  Canvas(w).Select(Selection());
  emit Canvas(w).Selected(Canvas(w).selection());
  GPS_CHECK(!Properties(w).isVisible());
  auto* listed = w.document().findChild<QToolButton*>("Outside");
  GPS_CHECK(listed->isVisible() && listed->text() == "1 set from outside");
  listed->click();
  GPS_CHECK(Properties(w).isVisible());
  Shoot(w, "window-parameters");
  press("remove:look");
  GPS_CHECK(Doc(w).exposed().empty() && !listed->isVisible());
  w.action(Command::kUndo)->trigger();
  GPS_CHECK(Doc(w).exposed().size() == 1);
  w.action(Command::kUndo)->trigger();
  GPS_CHECK(Doc(w).exposed().empty() && Settled(w));
  Canvas(w).Select(was);
  emit Canvas(w).Selected(was);
}

// Made, opened in its studio, built (there is no SDK here: it fails), closed
// and opened again.
void CustomElements(Window& w, Written& prompt) {
  std::puts(
      "-- a custom element: made, opened in its studio; no SDK builds it");
  const int list_width = Elements(w).width();
  prompt.elements.push_back({"My Filter", "My filter", 0});
  w.action(Command::kNewElement)->trigger();
  GPS_CHECK(Settled(w));
  const gps::ui::Document* pipeline = &w.document();
  GPS_CHECK(w.studio() != nullptr && w.studio()->id() == "my_filter");
  GPS_CHECK(Contains(w.studio()->script().Code(), "on frame("));
  GPS_CHECK(Contains(w.windowTitle().toStdString(), "My filter —"));
  GPS_CHECK(!Elements(w).isVisible());
  GPS_CHECK(!w.action(Command::kValidate)->isEnabled() &&
            w.action(Command::kValidate)->toolTip().contains("pipeline's tab"));
  GPS_CHECK(!w.action(Command::kUndo)->isEnabled());
  w.studio()->script().Replace("on frame(f):\n    print(f.width)\n");
  GPS_CHECK(Settled(w));
  Shoot(w, "window-studio");
  GPS_CHECK(w.action(Command::kUndo)->isEnabled());
  w.action(Command::kUndo)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(!Contains(w.studio()->script().Code(), "print"));
  w.action(Command::kBuildElement)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(!prompt.errors.empty() &&
            prompt.errors.back().starts_with("my_filter: "));
  GPS_CHECK(Contains(w.studio()->output().text(),
                     "Building the custom element my_filter"));

  const int studio_tab = w.tabs().currentIndex();
  w.tabs().setCurrentWidget(&w.document());
  GPS_CHECK(Settled(w));
  GPS_CHECK_EQ(Elements(w).width(), list_width);  // its tab stays open
  Shoot(w, "window-beside-studio");
  w.tabs().setCurrentIndex(studio_tab);

  std::puts("-- its tab closed, the pipeline is back; opened again, once");
  w.action(Command::kCloseTab)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(w.studio() == nullptr && &w.document() == pipeline);
  GPS_CHECK(Elements(w).isVisible());
  GPS_CHECK_EQ(Elements(w).width(), list_width);
  for (int i = 0; i < 2; ++i) {
    prompt.choices.push_back("my_filter");
    w.action(Command::kOpenElement)->trigger();
    GPS_CHECK(Settled(w));
  }
  GPS_CHECK(prompt.offered == std::vector<std::string>{"my_filter"});
  GPS_CHECK_EQ(w.tabs().count(), 2);
  w.action(Command::kCloseTab)->trigger();
  GPS_CHECK(Settled(w));
  prompt.choices.push_back("my_filter");
  w.action(Command::kBuildElement)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(Contains(w.document().log().text(),
                     "Building the custom element my_filter"));
  GPS_CHECK_EQ(prompt.errors.size(), 2U);
  prompt.errors.clear();
}

// What is open, as others can take it: a command, a link, a picture.
void GivenToOthers(Window& w, Written& prompt, const std::string& folder) {
  std::puts("-- given to others: a command, a link, a picture");
  const auto copied = [] {
    return QApplication::clipboard()->text().toStdString();
  };
  w.action(Command::kCopyLaunch)->trigger();
  GPS_CHECK(copied().starts_with("gst-launch-1.0 ") &&
            Contains(copied(), "videotestsrc ! ") &&
            Contains(copied(), "fakesink"));
  w.action(Command::kCopyLink)->trigger();
  const std::string link = copied();
  GPS_CHECK(gps::doc::IsLink(link));
  for (const char* file : {"/shown.svg", "/shown.png"}) {
    prompt.paths.push_back(folder + file);
    w.action(Command::kSavePicture)->trigger();
  }
  GPS_CHECK(
      Contains(*gps::os::ReadFile(folder + "/shown.svg"), "videotestsrc"));
  const QImage drawn(QString::fromStdString(folder + "/shown.png"));
  GPS_CHECK(drawn.width() > 400 && drawn.height() > 100);

  // What was copied is there already when one is asked for a pipeline.
  std::puts("-- the link, given to someone: the same pipeline, in a tab");
  prompt.lines.push_back(link + "\n");
  w.action(Command::kImport)->trigger();
  GPS_CHECK_EQ(prompt.suggestion, link);
  const auto in_a_tab = [&] {
    GPS_CHECK(Settled(w));
    GPS_CHECK_EQ(w.tabs().count(), 3);
    GPS_CHECK(Doc(w).elements().size() == 2 && Doc(w).links().size() == 1);
    prompt.saves.push_back(SaveAnswer::kDontSave);
    w.action(Command::kCloseTab)->trigger();
    GPS_CHECK(Settled(w));
    GPS_CHECK_EQ(w.tabs().count(), 2);
    GPS_CHECK(prompt.errors.empty());
  };
  in_a_tab();

  std::puts("-- a command, pasted on the canvas: the same");
  QApplication::clipboard()->setText("gst-launch-1.0 videotestsrc ! fakesink");
  w.action(Command::kPaste)->trigger();
  in_a_tab();
}

}  // namespace

// An empty tab: begun with the button, gone on with from a src pad, dropped
// onto from the list; closed again.
void Newcomer(Window& w, gps::testing::FakeEngine& engine, Written& prompt) {
  std::puts("-- the empty canvas's button begins a pipeline");
  const auto import_before = engine.on_import;
  engine.on_import = [](const std::string& text)
      -> std::variant<model::Imported, std::string> {
    GPS_CHECK(text.starts_with(gps::forge::TestPicture() + " !"));
    model::Imported imported;
    imported.plan.elements = {{"v", "videotestsrc", {}, {}}};
    return imported;
  };
  w.action(Command::kNew)->trigger();
  GPS_CHECK(Settled(w));
  Shoot(w, "window-empty");
  w.action(Command::kNew)->trigger();  // a second unnamed one says so
  GPS_CHECK(Settled(w));
  GPS_CHECK(w.windowTitle().startsWith("Untitled 2 —"));
  w.action(Command::kCloseTab)->trigger();
  GPS_CHECK(Settled(w));
  w.tabs().setCurrentIndex(w.tabs().count() - 1);
  prompt.elements.push_back({"my_filter", "", 0});  // there is one: told
  emit w.document().findChild<gps::ui::BeginPage*>()->OwnWanted();
  GPS_CHECK(Settled(w) && prompt.elements.empty());
  prompt.errors.clear();
  emit w.document().findChild<gps::ui::BeginPage*>()->TestPictureWanted();
  GPS_CHECK(Settled(w));
  GPS_CHECK_EQ(Doc(w).elements().size(), 1U);
  engine.on_import = import_before;

  std::puts("-- a click on a src pad: only what can follow is offered");
  engine.compatible = {"fakesink", "queue"};
  QTest::mouseClick(Canvas(w).viewport(), Qt::LeftButton, {},
                    *Canvas(w).PadPoint("v", "src"));
  GPS_CHECK(Settled(w));
  auto* palette = w.findChild<gps::ui::CommandPalette*>();
  GPS_CHECK(palette && palette->isVisible());
  GPS_CHECK_EQ(palette->shown(), 2);
  Shoot(w, "window-next");
  QTest::keyClicks(&palette->SearchField(), "fakesink");
  QTest::keyClick(&palette->SearchField(), Qt::Key_Return);
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).elements().size() == 2 && Doc(w).links().size() == 1);

  std::puts("-- dropped on the link: in between; where it cannot be: beside");
  emit Canvas(w).Dropped({"queue", false}, model::SrcPadKey{"v", "src", -1},
                         {});
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).elements().size() == 3 && Doc(w).links().size() == 2);
  emit Canvas(w).Dropped({"videotestsrc", false}, Selection("v"), {});
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).elements().size() == 4 && Doc(w).links().size() == 2);
  w.action(Command::kUndo)->trigger();
  w.action(Command::kUndo)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).elements().size() == 2 && Doc(w).links().size() == 1);

  std::puts("-- another one like the selected; the zoom's and the tabs' keys");
  GPS_CHECK(!w.action(Command::kDuplicate)->isEnabled());
  Click(w, Selection("v"));
  GPS_CHECK(Settled(w));
  w.action(Command::kDuplicate)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).elements().size() == 3 && Doc(w).links().size() == 1);
  w.action(Command::kUndo)->trigger();
  QTest::keyClick(&w, Qt::Key_Equal, Qt::ControlModifier);
  GPS_CHECK(Canvas(w).ZoomLevel() > 1);
  QTest::keyClick(&w, Qt::Key_0, Qt::ControlModifier);
  GPS_CHECK_EQ(Canvas(w).ZoomLevel(), 1.0);
  const int tab = w.tabs().currentIndex();
  QTest::keyClick(&w, Qt::Key_PageUp, Qt::ControlModifier);
  GPS_CHECK(w.tabs().currentIndex() != tab);
  w.tabs().setCurrentIndex(tab);
  GPS_CHECK(Settled(w));

  std::puts("-- a right click's menu");
  emit Canvas(w).MenuWanted(w.mapToGlobal(QPoint(300, 300)));
  auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
  GPS_CHECK(menu && !menu->actions().empty());
  if (menu) menu->close();

  engine.compatible.clear();
  prompt.saves.push_back(SaveAnswer::kDontSave);
  w.action(Command::kCloseTab)->trigger();
  GPS_CHECK(Settled(w));
}

// Boxes put by hand, several at once, copied to another tab.
void ByHand(Window& w, Written& prompt) {
  std::puts("-- a box moved: no change of the document, undone in its turn");
  w.action(Command::kNew)->trigger();
  GPS_CHECK(Settled(w));
  for (const char* factory : {"videotestsrc", "queue", "fakesink"}) {
    Edits(w).AddFactory(factory);
  }
  GPS_CHECK(Settled(w));
  const std::string v = Doc(w).elements()[0].name;
  const std::string q = Doc(w).elements()[1].name;
  const std::string k = Doc(w).elements()[2].name;
  const auto at = [&w](const std::string& box) {
    return *Canvas(w).Where(Selection(box));
  };
  Drag(w, *Canvas(w).PadPoint(v, "src"), at(q));
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).links().size() == 1);
  GPS_CHECK(!w.action(Command::kArrange)->isEnabled());
  const std::int64_t state = w.session().at();
  const QPoint laid = at(v) - at(q);
  Drag(w, at(q), at(q) + QPoint(60, 90));
  GPS_CHECK(Settled(w));
  GPS_CHECK(w.session().at() == state && at(v) - at(q) != laid);
  const QPoint moved = at(v) - at(q);
  Drag(w, *Canvas(w).PadPoint(q, "src"), at(k));
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).links().size() == 2);
  GPS_CHECK((at(v) - at(q) - moved).manhattanLength() <= 2);  // they stay
  w.action(Command::kUndo)->trigger();                        // the link
  GPS_CHECK(Doc(w).links().size() == 1 && at(v) - at(q) != laid);
  w.action(Command::kUndo)->trigger();  // the move
  GPS_CHECK(Doc(w).links().size() == 1);
  GPS_CHECK((at(v) - at(q) - laid).manhattanLength() <= 2);
  w.action(Command::kRedo)->trigger();
  w.action(Command::kRedo)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).links().size() == 2);
  GPS_CHECK((at(v) - at(q) - moved).manhattanLength() <= 2);

  std::puts("-- several: copied with their link, into another tab");
  w.activateWindow();  // the keys are the active window's; a menu was open
  Click(w, Selection(v));
  QTest::mouseClick(Canvas(w).viewport(), Qt::LeftButton, Qt::ControlModifier,
                    at(q));
  GPS_CHECK(Settled(w));
  Shoot(w, "window-several");
  QTest::keyClick(&w, Qt::Key_C, Qt::ControlModifier);
  QTest::keyClick(&w, Qt::Key_D, Qt::ControlModifier);
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).elements().size() == 5 && Doc(w).links().size() == 3);
  GPS_CHECK_EQ(gps::ui::BoxesIn(Canvas(w).selection()).size(), 2U);
  w.action(Command::kDelete)->trigger();  // the new ones: they are selected
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).elements().size() == 3 && Doc(w).Find(v) && Doc(w).Find(q));
  w.action(Command::kNew)->trigger();
  GPS_CHECK(Settled(w));
  QTest::keyClick(&w, Qt::Key_V, Qt::ControlModifier);
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).elements().size() == 2 && Doc(w).links().size() == 1);
  QTest::keyClick(&w, Qt::Key_A, Qt::ControlModifier);
  QTest::keyClick(&w, Qt::Key_X, Qt::ControlModifier);
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).elements().empty());
  QApplication::clipboard()->setText("just words");
  w.action(Command::kPaste)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).elements().empty() &&
            Contains(w.dock().Sentence().toStdString(), "Nothing to paste"));
  prompt.saves.push_back(SaveAnswer::kDontSave);
  w.action(Command::kCloseTab)->trigger();
  GPS_CHECK(Settled(w));

  std::puts("-- laid out again; dropped on a place, it goes there");
  Canvas(w).Select(std::monostate{});
  emit Canvas(w).Dropped({"queue", false}, {}, QPointF(300, 900));
  GPS_CHECK(Settled(w));
  const std::string dropped = Doc(w).elements().back().name;
  GPS_CHECK(at(dropped).y() > at(v).y() + 500);
  w.action(Command::kArrange)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(!w.action(Command::kArrange)->isEnabled());
  GPS_CHECK((at(v) - at(q) - laid).manhattanLength() <= 2);

  std::puts("-- a copy of words in the log is the log's");
  w.document().log().Append("these words");
  auto* words = w.document().log().findChild<QPlainTextEdit*>();
  GPS_CHECK(words != nullptr);
  if (words) {
    Canvas(w).SelectAll();
    GPS_CHECK(Settled(w));
    words->window()->activateWindow();
    emit w.dock().Pressed(gps::doc::Pane::kLog);
    GPS_CHECK(words->isVisible());
    words->setFocus();
    words->selectAll();
    QTest::keyClick(words, Qt::Key_C, Qt::ControlModifier);
    GPS_CHECK(Contains(QApplication::clipboard()->text().toStdString(),
                       "these words"));
  }
  prompt.saves.push_back(SaveAnswer::kDontSave);
  w.action(Command::kCloseTab)->trigger();
  GPS_CHECK(Settled(w));
}

// An element that loads a model takes minutes the first time: the window says
// what it waits for, and Cancel ends it.
void LongValidation(Window& w, gps::testing::FakeEngine& engine) {
  std::puts("-- a check that takes long says why, in the strip; Cancel");
  const auto usual = engine.on_validate;
  engine.on_validate = [](const model::Plan&, const engine::CancelToken& stop) {
    while (!stop.cancelled()) QThread::msleep(5);
    return engine::Report{};
  };
  const auto says = [&w](const char* text) {
    return w.dock().Sentence().contains(text);
  };
  w.action(Command::kValidate)->trigger();
  GPS_CHECK(QTest::qWaitFor([&] { return says("Checking…"); }));
  GPS_CHECK(!says("starting up"));
  GPS_CHECK(QTest::qWaitFor([&] { return says("starting up"); }, 8000));
  Shoot(w, "window-long-check");
  for (auto* b : w.dock().findChildren<QAbstractButton*>()) {
    if (b->text() == "Cancel") b->click();
  }
  GPS_CHECK(QTest::qWaitFor([&] { return !says("hecking"); }));
  engine.on_validate = usual;
  w.action(Command::kValidate)->trigger();
  GPS_CHECK(QTest::qWaitFor([&] { return !says("hecking"); }));
}

// What is wrong can be mended where it is said: at the problem, and above the
// numbers of a run, which then begins again.
void WaysOut(gps::testing::FakeEngine& engine, const Window::Folders& folders,
             const std::function<gps::doc::Readiness()>& check,
             Written& prompt) {
  std::puts("-- a problem's button puts in what the link lacks");
  const auto validate = engine.on_validate;
  const auto run = engine.on_run;
  engine.on_validate = [](const model::Plan& plan, const engine::CancelToken&) {
    engine::Report r;
    r.complete = plan.links.size() != 1;
    if (r.complete) return r;
    r.status = engine::Report::Status::kError;
    r.message = plan.elements[0].name + " gives I420, but the sink takes RGB.";
    r.diagnostics = {
        {plan.elements[0].name, "src", r.message, true, {"queue"}}};
    return r;
  };
  Window w(engine, folders, check, &prompt);
  w.show();
  w.Start();
  GPS_CHECK(Settled(w));
  Edits(w).AddFactory("videotestsrc");
  Edits(w).AddAfter("fakesink", "videotestsrc_0", "src", false);
  GPS_CHECK(Settled(w));
  const auto press = [&w](const QString& text) {
    for (auto* b : w.document().findChildren<QPushButton*>()) {
      if (b->isVisible() && b->text() == text) {
        b->click();
        return true;
      }
    }
    return false;
  };
  w.action(Command::kValidate)->trigger();  // asked for: its answer is shown
  GPS_CHECK(Settled(w));
  Shoot(w, "window-way-out");
  GPS_CHECK(press("Put queue there"));
  GPS_CHECK(QTest::qWaitFor([&] { return Doc(w).links().size() == 2; }));
  GPS_CHECK(Settled(w));
  GPS_CHECK(w.document().problems().shown().empty());

  std::puts("-- a run's button mends what holds it up, and runs it again");
  int runs = 0;
  engine.on_run = [&](const model::Plan&, const engine::RunOptions&,
                      std::shared_ptr<engine::RunObserver> observer) {
    engine::ElementMetrics src;
    src.element = "videotestsrc_0";
    src.output_buffers = 10;
    engine::ElementMetrics sink;
    sink.element = "fakesink_1";
    sink.input_buffers = 10;
    if (runs++ == 0) sink.qos_dropped = 5;
    sink.qos_processed = 5;
    for (const double at : {1000, 2000, 3000}) {
      observer->Sample(engine::MetricsSample{at, {src, sink}});
    }
    auto control = std::make_unique<Playing>();
    control->observer = std::move(observer);
    return engine::RunHandle(std::move(control));
  };
  w.action(Command::kRun)->trigger();
  const QString way = "Set sync to false and Run Again";
  GPS_CHECK(QTest::qWaitFor([&] { return press(way); }));
  GPS_CHECK(QTest::qWaitFor([&] { return runs == 2; }));
  GPS_CHECK_EQ(Doc(w).Find("fakesink_1")->props.at("sync"), "false");
  GPS_CHECK(QTest::qWaitFor([&] { return w.document().running(); }));
  QApplication::processEvents();
  GPS_CHECK(!press(way));
  Shoot(w, "window-goes-well");
  w.action(Command::kStop)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(w.action(Command::kRun)->isEnabled());  // checked after it ended
  engine.on_validate = validate;
  engine.on_run = run;
}

// What was begun is not lost: a value without its Enter, a line that cannot be
// read, the keyboard's place, work whose backup cannot be written.
void NothingLost(gps::testing::FakeEngine& engine, Window::Folders folders,
                 const std::function<gps::doc::Readiness()>& check,
                 Written& prompt) {
  std::puts("-- what is typed counts, though Enter was not pressed");
  folders.backups = folders.packaging.kit + "/a file/backups";  // cannot be
  GPS_CHECK(!gps::os::WriteFileAtomic(folders.packaging.kit + "/a file", ""));
  Window w(engine, folders, check, &prompt);
  w.show();
  w.activateWindow();
  w.Start();
  GPS_CHECK(Settled(w));
  auto* search = Elements(w).findChild<QLineEdit*>();
  search->setFocus();
  QTest::keyClicks(search, "fakesink");
  QTest::keyClick(search, Qt::Key_Return);
  GPS_CHECK(Settled(w) && Doc(w).elements().size() == 1);
  GPS_CHECK(QApplication::focusWidget() == search);  // the next one is typed
  Click(w, Selection("fakesink_0"));
  GPS_CHECK(Settled(w));
  auto* sync = Properties(w).findChild<QLineEdit*>("sync");
  sync->setFocus();
  sync->selectAll();
  QTest::keyClicks(sync, "false");
  prompt.paths.push_back(folders.packaging.kit + "/typed.conf");
  w.action(Command::kSave)->trigger();
  GPS_CHECK(Settled(w) && !w.session().modified());
  GPS_CHECK(Contains(*gps::os::ReadFile(folders.packaging.kit + "/typed.conf"),
                     "prop.sync=false"));

  std::puts("-- a line that cannot be read is shown again, with the reason");
  const auto import = engine.on_import;
  engine.on_import = [&](const std::string& text)
      -> std::variant<model::Imported, std::string> {
    if (Contains(text, "fakesnk")) return "no element \"fakesnk\"";
    model::Imported imported;
    imported.plan.elements = {{"s", "fakesink", {}, {}}};
    return imported;
  };
  prompt.lines = {"videotestsrc ! fakesnk", "videotestsrc ! fakesink"};
  w.action(Command::kImport)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(Contains(prompt.why, "fakesnk") &&
            prompt.suggestion == "videotestsrc ! fakesnk");
  GPS_CHECK(w.tabs().count() == 2 && Doc(w).elements().size() == 1);
  prompt.lines = {"videotestsrc ! fakesnk", Written::kCancel};
  w.action(Command::kImport)->trigger();
  GPS_CHECK(QTest::qWaitFor([&] { return prompt.lines.empty(); }));
  GPS_CHECK(Settled(w));
  GPS_CHECK_EQ(w.tabs().count(), 2);  // the tab made for it is gone
  // One that GStreamer hangs on does not hold up the tab it is read for.
  engine.import_hangs = true;
  prompt.lines = {"videotestsrc ! fakesink"};
  w.action(Command::kImport)->trigger();
  GPS_CHECK_EQ(w.tabs().count(), 3);
  w.action(Command::kCloseTab)->trigger();
  GPS_CHECK_EQ(w.tabs().count(), 2);
  // Cancel, below the canvas, does the same; it is no error.
  prompt.errors.clear();
  prompt.lines = {"videotestsrc ! fakesink"};
  w.action(Command::kImport)->trigger();
  GPS_CHECK_EQ(w.tabs().count(), 3);
  w.document().Cancel();
  GPS_CHECK(Settled(w));
  GPS_CHECK_EQ(w.tabs().count(), 2);
  GPS_CHECK(prompt.errors.empty());
  // Another way to begin, taken while one is read: the first one comes to its
  // end meanwhile and leaves nothing, and Cancel still ends the second.
  std::atomic<bool> reads{false}, holds{true};
  engine.import_hangs = false;
  engine.on_import = [&, reader = engine.on_import](const std::string& text) {
    reads = true;
    while (holds) QThread::msleep(2);
    return reader(text);
  };
  prompt.lines = {"videotestsrc ! fakesink"};
  w.action(Command::kImport)->trigger();
  GPS_CHECK_EQ(w.tabs().count(), 3);
  GPS_CHECK(QTest::qWaitFor([&] { return reads.load(); }));
  engine.import_hangs = true;
  emit w.document().findChild<gps::ui::BeginPage*>()->TestPictureWanted();
  holds = false;
  QTest::qWait(100);
  GPS_CHECK(Doc(w).elements().empty() && !w.document().idle());
  w.document().Cancel();
  GPS_CHECK(Settled(w));
  GPS_CHECK_EQ(w.tabs().count(), 2);
  engine.import_hangs = false;
  engine.on_import = import;

  std::puts("-- an edit while it is checked: another check, no word of a stop");
  const auto validate = engine.on_validate;
  std::atomic<bool> waits{true};
  std::atomic<int> began{0};
  engine.on_validate = [&](const model::Plan&,
                           const engine::CancelToken& stop) {
    ++began;
    while (waits && !stop.cancelled()) QThread::msleep(2);
    engine::Report r;
    r.complete = true;
    return r;
  };
  const auto stopped = [&w] {
    for (const auto* l : w.document().problems().findChildren<QLabel*>()) {
      if (l->text().contains("was stopped")) return true;
    }
    return false;
  };
  Edits(w).AddFactory("videotestsrc");  // what is played begins with a source
  GPS_CHECK(QTest::qWaitFor([&] { return Doc(w).elements().size() == 2; }));
  Edits(w).AddAfter("fakesink", "videotestsrc_1", "src", false);
  GPS_CHECK(QTest::qWaitFor([&] { return began > 0; }));
  const int first = began;
  Edits(w).AddAfter("queue", "videotestsrc_1", "src", true);
  Edits(w).SetProperty("pattern", "ball");
  GPS_CHECK(QTest::qWaitFor([&] { return began > first; }));
  GPS_CHECK(!stopped());

  std::puts("-- its tab closed while it is checked: nobody waits for that");
  prompt.saves.push_back(SaveAnswer::kDontSave);
  const auto before = std::chrono::steady_clock::now();
  w.action(Command::kCloseTab)->trigger();
  GPS_CHECK(std::chrono::steady_clock::now() - before <
            std::chrono::seconds(2));
  waits = false;
  engine.on_validate = validate;
  GPS_CHECK(Settled(w));

  std::puts("-- closed while it runs: what it writes is finished first");
  const auto run = engine.on_run;
  Playing* playing = nullptr;
  engine.on_run = [&](const model::Plan&, const engine::RunOptions&,
                      std::shared_ptr<engine::RunObserver> observer) {
    auto control = std::make_unique<Playing>();
    control->observer = std::move(observer);
    control->finishes = true;
    playing = control.get();
    return engine::RunHandle(std::move(control));
  };
  {
    folders.backups = "";
    Window other(engine, folders, check, &prompt);
    other.show();
    other.Start();
    GPS_CHECK(Settled(other));
    Edits(other).AddFactory("videotestsrc");
    Edits(other).AddAfter("fakesink", "videotestsrc_0", "src", false);
    GPS_CHECK(Settled(other));
    other.action(Command::kRun)->trigger();
    GPS_CHECK(QTest::qWaitFor([&] { return other.document().running(); }));
    GPS_CHECK(!other.close() && other.isVisible());
    GPS_CHECK(QTest::qWaitFor(
        [&] { return other.dock().Sentence().contains("finished first"); }));
    prompt.saves.push_back(SaveAnswer::kDontSave);
    playing->End();
    GPS_CHECK(QTest::qWaitFor([&] { return !other.isVisible(); }));
  }
  engine.on_run = run;

  std::puts("-- no backup can be written: quitting asks");
  Edits(w).AddFactory("fakesink");
  GPS_CHECK(Settled(w));
  prompt.saves.push_back(SaveAnswer::kCancel);
  GPS_CHECK(!w.close());
  prompt.saves.push_back(SaveAnswer::kDontSave);
  GPS_CHECK(w.close() && prompt.saves.empty());
}

// A file or a link from somewhere else starts nothing before Check is pressed.
void FromElsewhere(gps::testing::FakeEngine& engine, Window::Folders folders,
                   const std::function<gps::doc::Readiness()>& check,
                   Written& prompt, const std::string& folder) {
  std::puts("-- a file that is new here is shown, and not checked");
  folders.known = gps::doc::KnownFiles(folder + "/state/known");
  folders.backups = folder + "/elsewhere";
  const std::string file = folder + "/from-elsewhere.conf";
  GPS_CHECK(!gps::os::WriteFileAtomic(
      file,
      "[gstpipestudio]\nversion=1\n\n[element:cam]\nfactory=videotestsrc\n"
      "\n[element:out]\nfactory=fakesink\n"
      "\n[link:0]\nsrc=cam\nsrcpad=src\nsink=out\nsinkpad=sink\n"));
  const auto validate = engine.on_validate;
  int checks = 0;
  engine.on_validate = [&](const model::Plan&, const engine::CancelToken&) {
    ++checks;
    engine::Report r;
    r.complete = true;
    return r;
  };
  {
    Window w(engine, folders, check, &prompt);
    w.show();
    w.Start();
    GPS_CHECK(Settled(w));
    w.Open(file);
    GPS_CHECK(Settled(w));
    GPS_CHECK(Doc(w).elements().size() == 2 && checks == 0);
    GPS_CHECK(!w.action(Command::kRun)->isEnabled());
    GPS_CHECK(w.dock().Sentence().contains("New on this computer"));
    Shoot(w, "window-from-elsewhere");
    Edits(w).AddFactory("fakesink");  // to look at, to change: still nothing
    GPS_CHECK(Settled(w) && checks == 0);
    w.action(Command::kValidate)->trigger();
    GPS_CHECK(Settled(w));
    GPS_CHECK_EQ(checks, 1);

    std::puts("-- a link someone gave: the same, also after quitting");
    checks = 0;
    prompt.lines.push_back(gps::doc::LinkTo(Doc(w)).url);
    w.action(Command::kImport)->trigger();
    GPS_CHECK(Settled(w));
    GPS_CHECK(w.tabs().count() == 2 && Doc(w).elements().size() == 3);
    GPS_CHECK_EQ(checks, 0);
    GPS_CHECK(w.close());
  }
  Window again(engine, folders, check, &prompt);
  again.show();
  again.Start();
  GPS_CHECK(Settled(again));
  GPS_CHECK_EQ(again.tabs().count(), 2);
  GPS_CHECK_EQ(checks, 1);  // the file's: it was asked for once
  GPS_CHECK(again.session().path().empty() &&
            again.dock().Sentence().contains("New on this computer"));
  for (const SaveAnswer answer :
       {SaveAnswer::kDontSave, SaveAnswer::kDontSave}) {
    prompt.saves.push_back(answer);
    again.action(Command::kCloseTab)->trigger();
    GPS_CHECK(Settled(again));
  }

  std::puts("-- one made here is known from the start");
  Edits(again).AddFactory("fakesink");
  GPS_CHECK(Settled(again));
  prompt.paths.push_back(folder + "/made-here.conf");
  again.action(Command::kSave)->trigger();
  GPS_CHECK(Settled(again));
  GPS_CHECK(folders.known.Has(folder + "/made-here.conf"));
  GPS_CHECK(folders.known.Has(file) && again.close());
  engine.on_validate = validate;
}

// The command palette adds an element and runs a command; View > Theme
// changes the scheme at once and tells the program.
void PaletteAndTheme(Window& w) {
  std::puts("-- the palette: an element, typed, then Enter");
  const std::size_t had = Doc(w).elements().size();
  w.action(Command::kPalette)->trigger();
  auto* palette = w.findChild<gps::ui::CommandPalette*>();
  GPS_CHECK(palette && palette->isVisible());
  QTest::keyClicks(&palette->SearchField(), "fakesink");
  GPS_CHECK(palette->shown() >= 1);
  Shoot(w, "window-palette");
  QTest::keyClick(&palette->SearchField(), Qt::Key_Return);
  GPS_CHECK(Settled(w));
  GPS_CHECK(!palette->isVisible());
  GPS_CHECK_EQ(Doc(w).elements().size(), had + 1);
  w.action(Command::kPalette)->trigger();  // a command: undo it
  QTest::keyClicks(&palette->SearchField(), "undo");
  QTest::keyClick(&palette->SearchField(), Qt::Key_Return);
  GPS_CHECK(Settled(w));
  GPS_CHECK_EQ(Doc(w).elements().size(), had);

  std::puts("-- View > Theme: on at once, and said to the program");
  std::vector<gps::qtui::Scheme> chosen;
  QObject::connect(&w, &Window::SchemeChosen, &w,
                   [&chosen](gps::qtui::Scheme s) { chosen.push_back(s); });
  SchemeAction(w, gps::qtui::Scheme::kLight)->trigger();
  QApplication::processEvents();  // widgets hear of it in the event loop
  GPS_CHECK(!gps::qtui::IsDark());
  {  // the canvas is drawn on the light ground, between its dots
    const QImage ground = Canvas(w).viewport()->grab().toImage();
    const QColor light =
        gps::qtui::ColorsOf(gps::qtui::Scheme::kLight).background;
    int same = 0;
    for (int i = 0; i < 100; ++i) {
      same += ground.pixelColor(ground.width() * (i % 10) / 10 + 3,
                                ground.height() * (i / 10) / 10 + 3) == light;
    }
    GPS_CHECK(same > 80);
  }
  Shoot(w, "window-light");
  SchemeAction(w, gps::qtui::Scheme::kDark)->trigger();
  GPS_CHECK(gps::qtui::IsDark());
  GPS_CHECK(chosen ==
            (std::vector<gps::qtui::Scheme>{gps::qtui::Scheme::kLight,
                                            gps::qtui::Scheme::kDark}));
  w.ShowScheme(gps::qtui::Scheme::kSystem);
  GPS_CHECK(SchemeAction(w, gps::qtui::Scheme::kSystem)->isChecked());
}

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  gps::qtui::Apply();
  gps::os::TempFolder folder("gps-window");
  const std::string library = folder.path() + "/library";
  gps::os::WriteFileAtomic(
      library + "/cam.conf",
      "[gstpipestudio]\nversion=1\n\n[element:v]\nfactory=videotestsrc\n"
      "\n[expose:pattern]\ntarget=v.pattern\n");

  gps::testing::FakeEngine engine;
  engine.Knows("videotestsrc", "<src", {"pattern"});
  engine.Knows("fakesink", "sink", {"sync"});
  engine.Knows("queue", "sink|<src");
  int validations = 0;
  engine.on_validate = [&](const model::Plan&, const engine::CancelToken&) {
    ++validations;
    engine::Report r;
    r.complete = true;
    return r;
  };
  engine.on_run = [&](const model::Plan&, const engine::RunOptions& options,
                      std::shared_ptr<engine::RunObserver> observer) {
    observer->Log("Setting pipeline to PLAYING");
    GPS_CHECK(options.measure);
    engine::ElementMetrics src;
    src.element = "videotestsrc_0";
    src.processing_ms = 0.4;
    src.output_buffers = 30;
    engine::ElementMetrics sink;
    sink.element = "fakesink_1";
    sink.processing_ms = 1.5;
    sink.drop_rate_percent = 0;
    observer->Sample(engine::MetricsSample{1000, {src, sink}});
    auto control = std::make_unique<Playing>();
    control->observer = std::move(observer);
    return engine::RunHandle(std::move(control));
  };
  Written prompt;
  bool ready = true;
  auto check = [&] {
    return ready ? gps::doc::Readiness{true, "GStreamer 1.20.3"}
                 : gps::doc::Readiness{false, "GStreamer cannot start: test"};
  };

  const gps::forge::WorkshopOptions elements{folder.path() + "/plugins",
                                             folder.path() + "/no-sdk"};
  Window::Folders folders{{library}, {}, elements, ""};
  folders.ai_activity = folder.path() + "/ai";
  gps::ai::Entry done;
  done.client_name = "claude-code";
  done.told = "added queue_3";
  GPS_CHECK(!gps::ai::AuditLog(folders.ai_activity).Record(done));
  Window w(engine, folders, check, &prompt);
  std::vector<std::string> recent;
  QObject::connect(
      &w, &Window::RecentChanged,
      [&](const std::vector<std::string>& paths) { recent = paths; });
  w.show();
  w.Start();

  std::puts("-- ready: the elements and the library's templates are listed");
  GPS_CHECK(Settled(w));
  GPS_CHECK_EQ(Elements(w).shown(), 4);  // three everyday ones, and cam
  GPS_CHECK(!w.action(Command::kRun)->isEnabled());

  std::puts("-- add two elements, link them by a drag");
  Edits(w).AddFactory("videotestsrc");
  Edits(w).AddFactory("fakesink");
  GPS_CHECK(Settled(w));
  GPS_CHECK_EQ(Doc(w).elements().size(), 2U);
  Drag(w, *Canvas(w).PadPoint("videotestsrc_0", "src"),
       *Canvas(w).PadPoint("fakesink_1", "sink"));
  GPS_CHECK(Settled(w));
  GPS_CHECK_EQ(Doc(w).links().size(), 1U);
  GPS_CHECK(w.session().validation() &&
            w.session().validation()->report.complete);
  GPS_CHECK(w.action(Command::kRun)->isEnabled());
  GPS_CHECK(Contains(w.windowTitle().toStdString(), "Untitled —"));
  Shoot(w, "window");

  EditSelected(w);
  Parameters(w, prompt);

  std::puts("-- run: its log, stop, its end; editing waits for it");
  w.action(Command::kRun)->trigger();
  GPS_CHECK(QTest::qWaitFor(
      [&] { return Contains(w.document().log().text(), "PLAYING"); }, 5000));
  GPS_CHECK(
      QTest::qWaitFor([&] { return w.document().live().rows() == 2; }, 5000));
  QApplication::processEvents();
  GPS_CHECK(!w.action(Command::kDelete)->isEnabled() &&
            w.action(Command::kStop)->isEnabled());
  GPS_CHECK(w.document().live().isVisible());  // it opened by itself
  Shoot(w, "window-live");
  w.action(Command::kStop)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(Contains(w.document().log().text(), "Stopped after 1.5 s"));
  GPS_CHECK(!w.action(Command::kStop)->isEnabled());
  GPS_CHECK(w.document().live().isVisible());  // the numbers stay

  CustomElements(w, prompt);

  std::puts("-- export: no kit, so why; the folder stays as it was");
  GPS_CHECK(w.action(Command::kExport)->isEnabled());
  prompt.packages.push_back({"demo", "", "", folder.path() + "/pkg"});
  w.action(Command::kExport)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK_EQ(prompt.proposed, "pipeline");  // Untitled
  GPS_CHECK(!prompt.errors.empty() &&
            Contains(prompt.errors.back(), "package kit was not found"));
  GPS_CHECK(!gps::os::Exists(folder.path() + "/pkg/libdemo.so"));
  prompt.errors.clear();

  std::puts("-- save, then save as a template");
  prompt.paths.push_back(folder.path() + "/a.conf");
  w.action(Command::kSave)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(gps::os::Exists(folder.path() + "/a.conf") &&
            !w.session().modified());
  GPS_CHECK(Contains(w.windowTitle().toStdString(), "a.conf —"));
  prompt.names.push_back("mine");
  w.action(Command::kSaveTemplate)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK_EQ(Elements(w).shown(), 5);

  std::puts("-- a template reference; a problem leads to its element");
  // queue is fetched first, cam's videotestsrc is kept: still in this order.
  Edits(w).AddFactory("queue");
  Edits(w).AddTemplate("cam");
  GPS_CHECK(Settled(w));
  GPS_CHECK(Canvas(w).PadPoint("cam_3", "v.src").has_value());
  Click(w, Selection("cam_3"));
  GPS_CHECK(Properties(w).findChild<QLineEdit*>("pattern") != nullptr);
  GPS_CHECK(!w.document().problems().isVisible());  // nobody asked
  GPS_CHECK_EQ(w.top().Word().toStdString(), "Not finished");
  w.action(Command::kValidate)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(w.document().problems().isVisible());  // asked: it opens
  GPS_CHECK(!w.document().problems().shown().empty());
  emit w.document().problems().ElementClicked("queue_2");
  GPS_CHECK(Canvas(w).selection() == Selection("queue_2"));
  Shoot(w, "window-problems");

  std::puts("-- Delete on the canvas removes what is selected");
  Click(w, model::SrcPadKey{"videotestsrc_0", "src", -1});
  QTest::keyClick(Canvas(w).viewport(), Qt::Key_Delete);
  GPS_CHECK(Settled(w));
  GPS_CHECK(Doc(w).links().empty());

  Newcomer(w, engine, prompt);
  LongValidation(w, engine);
  ByHand(w, prompt);

  WaysOut(engine, {{library}, {}, elements, ""}, check, prompt);

  NothingLost(engine, {{library}, {folder.path() + "/lost", ""}, elements, ""},
              check, prompt);
  FromElsewhere(engine, {{library}, {}, elements, ""}, check, prompt,
                folder.path());

  std::puts("-- View > AI Activity: what the helpers did");
  w.action(Command::kActivity)->trigger();
  GPS_CHECK(w.side().Shows(&w.activity()));
  GPS_CHECK_EQ(w.activity().list().count(), 1);
  Shoot(w, "window-activity");
  w.action(Command::kHistory)->trigger();

  std::puts("-- import: into a tab of its own, nothing asked");
  engine.on_import = [](const std::string& text)
      -> std::variant<model::Imported, std::string> {
    GPS_CHECK(Contains(text, "videotestsrc") && Contains(text, "! fakesink"));
    model::Imported imported;
    imported.plan.elements = {{"videotestsrc0", "videotestsrc", {}, {}},
                              {"fakesink0", "fakesink", {}, {}}};
    imported.plan.links = {
        {{"videotestsrc0", "src", -1}, {"fakesink0", "sink"}, "", {}}};
    return imported;
  };
  prompt.lines.push_back("gst-launch-1.0 videotestsrc \\\n  ! fakesink");
  w.action(Command::kImport)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK_EQ(w.tabs().count(), 2);
  GPS_CHECK(Doc(w).elements().size() == 2 && Doc(w).links().size() == 1 &&
            w.session().path().empty() && w.session().modified());
  GPS_CHECK(prompt.errors.empty());

  GivenToOthers(w, prompt, folder.path());

  std::puts("-- tabs: an open file's is shown, an untouched one is taken");
  const std::string a = folder.path() + "/a.conf",
                    b = folder.path() + "/b.conf";
  prompt.paths.push_back(b);
  w.action(Command::kSaveAs)->trigger();
  GPS_CHECK(Settled(w));
  prompt.paths.push_back(a);
  w.action(Command::kOpen)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(w.tabs().count() == 2 && w.tabs().currentIndex() == 0 &&
            w.session().path() == a);
  w.tabs().setCurrentIndex(1);
  w.action(Command::kCloseTab)->trigger();  // saved: nothing asked
  GPS_CHECK(Settled(w));
  GPS_CHECK_EQ(w.tabs().count(), 1);
  w.action(Command::kNew)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(w.tabs().count() == 2 && w.document().untouched());
  prompt.paths.push_back(b);
  w.action(Command::kOpen)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK(w.tabs().count() == 2 && w.session().path() == b &&
            Doc(w).elements().size() == 2);
  GPS_CHECK_EQ(w.tabs().tabText(0).toStdString(), "a.conf");
  GPS_CHECK(!w.tabs().tabIcon(0).isNull());  // its dot: not saved
  Shoot(w, "window-tabs");

  std::puts(
      "-- a template opens in its tab; saved, its users are checked again");
  w.tabs().setCurrentIndex(0);  // a.conf: cam_3 refers to cam
  GPS_CHECK(Settled(w));
  const auto cam = Canvas(w).Where(Selection("cam_3"));
  GPS_CHECK(cam.has_value());
  if (cam) QTest::mouseDClick(Canvas(w).viewport(), Qt::LeftButton, {}, *cam);
  GPS_CHECK(Settled(w));
  GPS_CHECK(w.tabs().count() == 3 &&
            w.session().path() == library + "/cam.conf");
  int before = validations;
  w.action(Command::kSave)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK_EQ(validations, before);  // it is as it was
  Canvas(w).Select(Selection("v"));
  Edits(w).SetProperty("pattern", "snow");
  GPS_CHECK(Settled(w));
  before = validations;
  w.action(Command::kSave)->trigger();
  GPS_CHECK(Settled(w));
  GPS_CHECK_EQ(validations, before + 1);  // a.conf's; cam and b refer to none

  std::puts("-- the files used are the recent ones, the last first");
  GPS_CHECK(!recent.empty() && recent.front() == library + "/cam.conf");
  GPS_CHECK(std::ranges::count(recent, a) == 1 &&
            std::ranges::count(recent, b) == 1);

  std::puts("-- closing asks about each changed tab; Cancel stays");
  prompt.saves.push_back(SaveAnswer::kCancel);
  GPS_CHECK(!w.close() && w.isVisible());
  prompt.saves.push_back(SaveAnswer::kDontSave);
  GPS_CHECK(w.close());

  std::puts("-- hot exit: quitting asks nothing; the work comes back");
  const std::string backups = folder.path() + "/backups";
  std::size_t in_a = 0;
  {
    Window hot(engine, {{library}, {}, elements, backups}, check, &prompt);
    hot.show();
    hot.Start();
    GPS_CHECK(Settled(hot));
    Edits(hot).AddFactory("fakesink");
    GPS_CHECK(Settled(hot));
    prompt.paths.push_back(a);
    hot.action(Command::kOpen)->trigger();  // the changed one is not taken
    GPS_CHECK(Settled(hot));
    in_a = Doc(hot).elements().size();
    Edits(hot).AddFactory("fakesink");
    GPS_CHECK(Settled(hot));
    GPS_CHECK(hot.tabs().count() == 2 && hot.close());
    GPS_CHECK_EQ(gps::doc::Backups(backups).List().size(), 2U);
  }
  // Another program writes the file while the window is closed.
  GPS_CHECK(!gps::os::WriteFileAtomic(a, *gps::os::ReadFile(a) + "\n"));
  {
    Window again(engine, {{library}, {}, elements, backups}, check, &prompt);
    again.show();
    again.Start();
    GPS_CHECK(Settled(again));
    GPS_CHECK_EQ(again.tabs().count(), 2);
    GPS_CHECK(again.session().path() == a && again.session().modified() &&
              Doc(again).elements().size() == in_a + 1);
    const auto* notice =
        again.tabs().currentWidget()->findChild<gps::ui::DiskNotice*>();
    GPS_CHECK(notice != nullptr && notice->isVisible());
    Shoot(again, "window-hot-exit");
    prompt.saves.push_back(SaveAnswer::kDontSave);
    again.action(Command::kCloseTab)->trigger();  // its backup goes
    GPS_CHECK(Settled(again));
    GPS_CHECK(again.tabs().count() == 1 && again.session().path().empty() &&
              again.session().modified() && Doc(again).elements().size() == 1);
    GPS_CHECK_EQ(gps::doc::Backups(backups).List().size(), 1U);
    prompt.paths.push_back(folder.path() + "/c.conf");
    again.action(Command::kSaveAs)->trigger();
    GPS_CHECK(Settled(again));
    GPS_CHECK(again.close());  // saved: nothing kept
    GPS_CHECK(gps::doc::Backups(backups).List().empty());
  }

  Projects(engine,
           {{library},
            {},
            elements,
            "",
            folder.path() + "/known",
            folder.path() + "/trash",
            folder.path()},
           check, prompt);

  std::puts("-- the engine not ready: why, and Retry");
  ready = false;
  Window late(engine, {{library}, {}, elements, ""}, check, &prompt);
  late.show();
  late.Start();
  GPS_CHECK(Settled(late));
  auto* center = late.findChild<QStackedWidget*>("Center");
  GPS_CHECK_EQ(center->currentIndex(), 1);
  GPS_CHECK(!late.action(Command::kImport)->isEnabled());
  Shoot(late, "window-not-ready");
  ready = true;
  for (auto* button : late.findChildren<QPushButton*>()) {
    if (button->text() == "Look Again") button->click();
  }
  GPS_CHECK(Settled(late));
  GPS_CHECK_EQ(center->currentIndex(), 0);

  PaletteAndTheme(late);
  GPS_CHECK(prompt.saves.empty() && prompt.paths.empty() &&
            prompt.names.empty() && prompt.lines.empty());
  return gps::testing::Finish("window_test");
}
