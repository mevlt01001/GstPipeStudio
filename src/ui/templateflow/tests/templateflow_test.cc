// templateflow_test.cc – ui.templateflow: what a template's menu does to its
// file.
// SPDX-License-Identifier: MIT
#include "ui/templateflow/templateflow.h"

#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QPoint>
#include <QString>
#include <QWidget>

#include "doc/templates/templates.h"
#include "model/graph/graph.h"
#include "os/files/files.h"
#include "qtui/prompt.h"
#include "testing/check.h"

namespace {

// Only a name and a file are asked for here.
struct Written : gps::qtui::DialogPrompt {
  Written() : DialogPrompt(nullptr) {}
  std::optional<std::string> name, path;
  std::vector<std::string> errors;
  std::optional<std::string> AskName(const std::string&, const std::string&,
                                     const std::string&) override {
    return name;
  }
  std::optional<std::string> AskSavePath() override { return path; }
  void ShowError(const std::string& text) override { errors.push_back(text); }
};

}  // namespace

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  namespace doc = gps::doc;
  const gps::os::TempFolder temp("templateflow");
  const std::string& folder = temp.path();
  const std::string library = folder + "/library";
  gps::model::Graph graph;
  graph.Add(gps::model::Graph::Element{"end", "fakesink", "", {}, {}, {}});
  GPS_CHECK(!doc::SaveTemplate(graph, doc::FileSource("", {library}), "end",
                               library, false));

  Written prompt;
  std::string project, opened, said;
  int changed = 0;
  QWidget window;
  gps::ui::TemplateFlow flow(
      &window, prompt, {{library}, folder + "/trash"},
      {.folder = [&] { return project; },
       .open = [&](const std::string& path) { opened = path; },
       .say = [&](const std::string& text) { said = text; },
       .changed = [&] { ++changed; }});
  const auto names = [&] {
    std::vector<std::string> all;
    for (const auto& f : doc::TemplateFiles("", {library})) {
      all.push_back(f.name);
    }
    return all;
  };
  // How many things its menu offers; the one with this text is done.
  const auto choose = [&](const std::string& name, const QString& text) {
    QMenu* menu = flow.ShowMenu(name, QPoint(0, 0));
    if (menu == nullptr) return qsizetype{0};
    const qsizetype offered = menu->actions().size();
    for (QAction* a : menu->actions()) {
      if (a->text() == text) a->trigger();
    }
    menu->close();
    return offered;
  };

  std::puts("-- opened, and a copy written out");
  choose("end", "Open");
  GPS_CHECK(gps::os::Exists(opened));
  prompt.path = folder + "/copy.conf";
  choose("end", "Save a Copy…");
  GPS_CHECK(gps::os::Exists(*prompt.path) && prompt.errors.empty());
  choose("end", "Save a Copy…");  // never over a file
  GPS_CHECK_EQ(prompt.errors.size(), 1U);

  std::puts("-- renamed; cancelled: as it was");
  choose("end", "Rename…");
  GPS_CHECK(names() == std::vector<std::string>{"end"});
  prompt.name = "finish";
  choose("end", "Rename…");
  GPS_CHECK(names() == std::vector<std::string>{"finish"});
  GPS_CHECK_EQ(said, "end is called finish now");

  std::puts("-- to the trash; what is gone is told");
  const int before = changed;
  choose("finish", "Move to Trash");
  GPS_CHECK(names().empty() && changed > before);
  GPS_CHECK(!gps::os::FilesIn(folder + "/trash/files", ".conf").empty());
  prompt.errors.clear();
  GPS_CHECK_EQ(choose("finish", "Open"), 0);
  GPS_CHECK_EQ(prompt.errors.size(), 1U);

  std::puts("-- the copy a project keeps is opened, not changed");
  project = folder + "/project";
  GPS_CHECK(!gps::os::CopyFile(folder + "/copy.conf",
                               project + "/templates/end.conf"));
  opened.clear();
  GPS_CHECK_EQ(choose("end", "Open"), 1);
  GPS_CHECK_EQ(opened, project + "/templates/end.conf");
  return gps::testing::Finish("templateflow_test");
}
