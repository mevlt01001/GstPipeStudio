// projectfile_test.cc – doc.projectfile: a project's layout, what it records,
// v2's file read back, and the user's list.
// SPDX-License-Identifier: MIT
#include "doc/projectfile/projectfile.h"

#include <cstdio>
#include <string>
#include <variant>
#include <vector>

#include "doc/templates/templates.h"
#include "doc/versions/versions.h"
#include "model/graph/graph.h"
#include "os/files/files.h"
#include "testing/check.h"

using gps::doc::ProjectFile;
using gps::model::Graph;

int main() {
  const gps::os::TempFolder tmp("gps-v3-project");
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

  std::puts("-- a save in a project: the old file kept, then recorded");
  const std::string c = folder + "/c.conf";
  GPS_CHECK(!gps::os::WriteFileAtomic(c, "old"));
  GPS_CHECK(!gps::doc::BeforeSave(c, "new"));
  GPS_CHECK(gps::doc::Versions(c).size() == 1);
  GPS_CHECK(!gps::doc::AfterSave(c, doc, source, tmp.path() + "/list"));
  GPS_CHECK(ProjectFile::Load(p.path()).TemplatesOf("c.conf").size() == 2);
  GPS_CHECK(gps::doc::Projects(tmp.path() + "/list").size() == 1);
  const std::string out = tmp.path() + "/out.conf";  // no project: nothing
  GPS_CHECK(!gps::os::WriteFileAtomic(out, "old"));
  GPS_CHECK(!gps::doc::BeforeSave(out, "new") &&
            gps::doc::Versions(out).empty());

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
