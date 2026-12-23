// projectfile_test.cc – doc.projectfile: a project's layout, what it records,
// an older version's file read back, and the user's list.
// SPDX-License-Identifier: MIT
#include "doc/projectfile/projectfile.h"

#include <cstdio>
#include <string>
#include <variant>
#include <vector>

#include "doc/templates/templates.h"
#include "model/graph/graph.h"
#include "os/files/files.h"
#include "testing/check.h"

using gps::doc::ProjectFile;
using gps::model::Graph;

int main() {
  const gps::os::TempFolder tmp("gps-project");
  const std::string folder = tmp.path() + "/cams";
  GPS_CHECK(!gps::os::MakeFolder(folder));

  std::puts("-- the layout");
  GPS_CHECK_EQ(ProjectFile::PathFor(folder), folder + "/cams.gpsproj");
  GPS_CHECK_EQ(ProjectFile::MainConf(folder), folder + "/cams.conf");
  GPS_CHECK(!ProjectFile::Of(folder + "/a.conf"));

  std::puts("-- recorded: the templates a pipeline uses, at their revision");
  const gps::doc::TemplateSource source =
      [](const std::string& name) -> std::variant<Graph, std::string> {
    if (name != "cam rig") return std::string("not found");
    Graph g;
    Graph::Header h = g.header();
    h.revision = 4;
    g.SetHeader(h);
    return g;
  };
  Graph doc;
  doc.Add(Graph::Template{"cam#1", {{"template", "cam rig"}}});
  doc.Add(Graph::Template{"lost#1", {{"template", "lost"}}});
  ProjectFile p = ProjectFile::Load(ProjectFile::PathFor(folder));
  p.Record(folder + "/a.conf", doc, source);
  p.Record(folder + "/b.conf", Graph{}, source);
  GPS_CHECK(!p.Save());
  GPS_CHECK(ProjectFile::Of(folder + "/a.conf") == p.path());
  const auto text = gps::os::ReadFile(p.path()).value_or("");
  GPS_CHECK(gps::testing::Contains(text, "[project]\nname=cams\nformat=1\n") &&
            gps::testing::Contains(
                text, "[conf a.conf]\nfile=a.conf\n63616d20726967=4\n"));

  const ProjectFile back = ProjectFile::Load(p.path());
  GPS_CHECK(back.name() == "cams" && back.Confs().size() == 2);
  GPS_CHECK(back.TemplatesOf("a.conf").at("cam rig") == 4 &&
            back.TemplatesOf("a.conf").at("lost") == 0);
  GPS_CHECK(back.Templates().size() == 2 && back.TemplatesOf("b.conf").empty());
  ProjectFile less = back;
  GPS_CHECK(less.Forget("b.conf") && !less.Forget("b.conf"));

  std::puts("-- a save in a project: recorded; outside of one: nothing");
  const std::string c = folder + "/c.conf";
  GPS_CHECK(!gps::os::WriteFileAtomic(c, "new"));
  GPS_CHECK(!gps::doc::AfterSave(c, doc, source, tmp.path() + "/list"));
  GPS_CHECK(ProjectFile::Load(p.path()).TemplatesOf("c.conf").size() == 2);
  GPS_CHECK(gps::doc::Projects(tmp.path() + "/list").size() == 1);
  GPS_CHECK(!gps::doc::AfterSave(tmp.path() + "/out.conf", doc, source, ""));

  std::puts("-- made, a pipeline more, one to the trash");
  const std::string yard = tmp.path() + "/sites/yard";
  const std::string made_list = tmp.path() + "/made";
  gps::doc::Made made = gps::doc::NewProject(yard, made_list);
  GPS_CHECK(made.why.empty() && made.conf == yard + "/yard.conf");
  GPS_CHECK(!gps::doc::NewProject(yard, made_list).why.empty());
  made = gps::doc::AddPipeline(yard, "night", made_list);
  GPS_CHECK(made.why.empty() && made.conf == yard + "/night.conf");
  for (const char* bad : {"night.conf", "", "a/b", ".."}) {
    GPS_CHECK(!gps::doc::AddPipeline(yard, bad, made_list).why.empty());
  }
  GPS_CHECK(!gps::os::WriteFileAtomic(yard + "/templates/cam.conf", ""));
  GPS_CHECK_EQ(gps::doc::ContentsOf(yard).pipelines.size(), 2U);
  GPS_CHECK_EQ(gps::doc::ContentsOf(yard).templates.size(), 1U);
  GPS_CHECK(gps::doc::Projects(made_list).size() == 1);
  GPS_CHECK(!gps::doc::RemovePipeline(made.conf, tmp.path() + "/trash"));
  GPS_CHECK(!gps::os::Exists(made.conf) &&
            gps::os::Exists(tmp.path() + "/trash/files/night.conf") &&
            ProjectFile::Load(ProjectFile::PathFor(yard)).Confs().size() == 1);
  GPS_CHECK(gps::doc::RemovePipeline(made.conf, tmp.path() + "/trash"));

  std::puts("-- the user's list: a project gone from the disk drops out");
  const std::string list = tmp.path() + "/state/projects";
  GPS_CHECK(!gps::doc::RememberProject(list, p.path()));
  GPS_CHECK(!gps::doc::RememberProject(list, p.path()));  // once
  GPS_CHECK(!gps::doc::RememberProject(list, tmp.path() + "/gone.gpsproj"));
  GPS_CHECK(gps::doc::Projects(list) == std::vector<std::string>{p.path()});
  GPS_CHECK(gps::doc::ProjectsUsing(list, "cam rig") ==
            std::vector<std::string>{p.path()});
  GPS_CHECK(gps::doc::ProjectsUsing(list, "other").empty());
  return gps::testing::Finish("projectfile_test");
}
