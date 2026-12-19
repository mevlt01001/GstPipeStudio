// templates_test.cc – opening references: placement, parameters, member ends,
// nesting, cycles, the search order.
// SPDX-License-Identifier: MIT
#include "doc/templates/templates.h"

#include <stdlib.h>
#include <sys/stat.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <variant>

#include <gst/gst.h>

#include "doc/conffile/conffile.h"
#include "doc/versions/versions.h"
#include "model/graph/graph.h"
#include "os/files/files.h"
#include "testing/check.h"

namespace doc = gps::doc;
namespace model = gps::model;
using gps::testing::Contains;
using model::Graph;

namespace {

Graph Conf(const std::string& text) {
  auto r = doc::ReadConf("[gstpipestudio]\nversion=1\n" + text);
  if (auto* e = std::get_if<doc::ConfError>(&r)) {
    std::printf("conf: %s\n", e->text().c_str());
  }
  return std::get<Graph>(r);
}

// cam: a source with a caps choice on its one link, two parameters; its members
// are v and f.
const char* const kCam =
    "[element:v]\nfactory=videotestsrc\nprop.num-buffers=5\n\n[element:f]"
    "\nfactory=capsfilter\n\n"
    "[link:0]\nsrc=v\nsrcpad=src\nsink=f\nsinkpad=sink\ncaps=video/x-raw, "
    "width=(int)320\n\n"
    "[expose:frames]\ntarget=v.num-buffers\n\n[expose:width]\ntarget=v.src."
    "caps.width\n";

doc::TemplateSource Library(std::map<std::string, std::string> files) {
  return [files](const std::string& name) -> std::variant<Graph, std::string> {
    auto f = files.find(name);
    if (f == files.end()) return std::string("not found");
    return Conf(f->second);
  };
}

std::string ExpandError(const Graph& g, const doc::TemplateSource& s) {
  auto r = doc::Expand(g, s);
  return std::holds_alternative<std::string>(r) ? std::get<std::string>(r) : "";
}

void Write(const std::string& path, const std::string& text) {
  std::ofstream(path) << "[gstpipestudio]\nversion=1\n" << text;
}

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);
  std::puts(
      "-- a reference is placed: new names, parameters applied, member ends "
      "reached");
  Graph doc = Conf(
      "[element:k]\nfactory=fakesink\n\n[template:cam#1]\ntemplate=cam\nprop."
      "frames=30\nprop.width=640\n\n"
      "[link:0]\nsrc=cam#1\nsrcpad=f.src\nsink=k\nsinkpad=sink\n\n[expose:n]"
      "\ntarget=cam#1.v.num-buffers\n");
  std::map<std::string, std::string> owners;
  auto r = doc::Expand(doc, Library({{"cam", kCam}}), &owners);
  GPS_CHECK(std::holds_alternative<Graph>(r));
  GPS_CHECK((owners == std::map<std::string, std::string>{
                           {"videotestsrc_0", "cam#1"},
                           {"capsfilter_1", "cam#1"}}));  // k is its own
  if (auto* g = std::get_if<Graph>(&r)) {
    GPS_CHECK_EQ(g->elements().size(), size_t(3));
    GPS_CHECK(g->templates().empty());  // the reference became its content
    const auto* v = g->Find("videotestsrc_0");
    GPS_CHECK(v && v->props.at("num-buffers") == "30" && v->group.empty());
    GPS_CHECK(g->Find("capsfilter_1"));
    bool inner = false, border = false;
    for (const auto& l : g->links()) {
      inner |= l.src.element == "videotestsrc_0" &&
               l.caps == "video/x-raw, width=(int)640";
      border |= l.src.element == "capsfilter_1" &&
                l.src.template_name == "src" && l.sink.element == "k";
    }
    GPS_CHECK(inner && border);
    GPS_CHECK(g->exposed().size() == 1 &&
              g->exposed()[0].element == "videotestsrc_0" &&
              g->exposed()[0].property == "num-buffers");
    GPS_CHECK_EQ(g->header().next, 2);
  }

  std::puts(
      "-- an empty value removes; the element's own caps property is a caps "
      "target too");
  const char* own =
      "[element:f]\nfactory=capsfilter\nprop.caps=video/x-raw, width=(int)320, "
      "height=(int)240\n\n[expose:h]\ntarget=f.caps.height\n";
  r = doc::Expand(Conf("[template:c#1]\ntemplate=own\nprop.h=\n"),
                  Library({{"own", own}}));
  if (auto* g = std::get_if<Graph>(&r)) {
    GPS_CHECK_EQ(g->elements()[0].props.at("caps"),
                 std::string("video/x-raw, width=(int)320"));
  }
  GPS_CHECK(std::holds_alternative<Graph>(r));

  std::puts("-- problems are named after the template");
  GPS_CHECK(Contains(
      ExpandError(Conf("[template:x#1]\ntemplate=none\n"), Library({})),
      "template none: not found"));
  GPS_CHECK(
      Contains(ExpandError(Conf("[template:c#1]\ntemplate=cam\nprop.nope=1\n"),
                           Library({{"cam", kCam}})),
               "template cam: it has no parameter nope"));
  GPS_CHECK(Contains(
      ExpandError(Conf("[template:c#1]\ntemplate=cam\nprop.width=wide\n"),
                  Library({{"cam", kCam}})),
      "is not a gint"));
  GPS_CHECK(
      Contains(ExpandError(Conf("[element:k]\nfactory=fakesink\n\n[template:"
                                "c#1]\ntemplate=cam\n\n[link:0]\nsrc=c#"
                                "1\nsrcpad=zz.src\nsink=k\nsinkpad=sink\n"),
                           Library({{"cam", kCam}})),
               "names a member its template does not have"));

  std::puts(
      "-- a copy whose members are in the document is bookkeeping, not a "
      "reference");
  Graph inline_group = Conf(
      "[element:v]\nfactory=videotestsrc\ngroup=cam#1\n\n[template:cam#1]"
      "\ntemplate=cam\n");
  r = doc::Expand(inline_group, Library({}));
  GPS_CHECK(std::holds_alternative<Graph>(r) &&
            std::get<Graph>(r).templates().size() == 1);

  std::puts(
      "-- files: <folder>/templates first, then the libraries; nested "
      "references from the template's folder; cycles");
  char base[] = "/tmp/gps-v3-templates-XXXXXX";
  GPS_CHECK(mkdtemp(base) != nullptr);
  const std::string project = std::string(base) + "/project",
                    lib = std::string(base) + "/lib";
  mkdir(project.c_str(), 0700);
  mkdir((project + "/templates").c_str(), 0700);
  mkdir(lib.c_str(), 0700);
  Write(project + "/templates/cam.conf", kCam);
  Write(
      lib + "/cam.conf",
      "[element:other]\nfactory=fakesink\n");  // shadowed by the project's own
  Write(lib + "/my_rig.conf",
        "[template:c#1]\ntemplate=cam\n");  // "my rig" -> my_rig.conf; its cam:
                                            // lib/templates/, then lib
  Write(lib + "/loop.conf", "[template:l#1]\ntemplate=loop\n");
  auto source = doc::FileSource(project, {lib});
  auto cam = source("cam");
  GPS_CHECK(std::holds_alternative<Graph>(cam) &&
            std::get<Graph>(cam).Find("v"));
  auto rig = source("my rig");
  GPS_CHECK(std::holds_alternative<Graph>(rig));
  if (auto* g = std::get_if<Graph>(&rig)) {
    GPS_CHECK(g->elements().size() == 1 &&
              g->elements()[0].factory == "fakesink");  // lib/cam.conf
  }
  auto loop = source("loop");
  GPS_CHECK(std::holds_alternative<std::string>(loop) &&
            Contains(std::get<std::string>(loop), "contains itself"));
  auto missing = source("nothing");
  GPS_CHECK(std::holds_alternative<std::string>(missing) &&
            Contains(std::get<std::string>(missing),
                     "not found in " + project + "/templates, " + lib));
  auto unsaved =
      doc::FileSource("", {lib});  // the libraries only, not /templates
  GPS_CHECK(std::holds_alternative<Graph>(unsaved("cam")) &&
            std::get<std::string>(unsaved("nothing")) == "not found in " + lib);
  GPS_CHECK(Contains(std::get<std::string>(doc::FileSource("", {})("cam")),
                     "not found, the document is not saved"));

  std::puts("-- the library: listed, saved into, kept beside a document");
  std::ofstream(lib + "/broken.conf") << "x\n";
  std::ofstream(lib + "/a b.conf") << "x\n";  // nothing finds it
  std::ofstream(lib + "/my_rig.conf")
      << "[gstpipestudio]\nversion=1\nname=my "
         "rig\n\n[template:c#1]\ntemplate=cam\n";
  auto listed = [&](const std::string& folder) {
    std::string out;
    for (const auto& f : doc::TemplateFiles(folder, {lib})) {
      out += f.name + "=" + f.path.substr(std::string(base).size()) + " ";
    }
    return out;
  };
  GPS_CHECK_EQ(
      listed(project),
      std::string("broken=/lib/broken.conf cam=/project/templates/cam.conf "
                  "loop=/lib/loop.conf my rig=/lib/my_rig.conf "));
  GPS_CHECK_EQ(listed(""),
               std::string("broken=/lib/broken.conf cam=/lib/cam.conf "
                           "loop=/lib/loop.conf my rig=/lib/my_rig.conf "));
  const Graph rigs = Conf(
      "[element:k]\nfactory=fakesink\n\n[template:c#1]\ntemplate=cam\nprop."
      "frames=9\n\n"
      "[link:0]\nsrc=c#1\nsrcpad=f.src\nsink=k\nsinkpad=sink\n\n[template:x#1]"
      "\ntemplate=nothing\n");
  GPS_CHECK(Contains(
      doc::SaveTemplate(rigs, source, "whole", lib, false).value_or(""),
      "template nothing: not found"));
  Graph good = rigs;
  good.templates().pop_back();
  GPS_CHECK(!doc::SaveTemplate(good, source, "whole rig", lib, false));
  auto whole = source("whole rig");
  GPS_CHECK(std::holds_alternative<Graph>(whole));
  if (auto* g = std::get_if<Graph>(&whole)) {
    GPS_CHECK(g->header().name == "whole rig" && g->templates().empty() &&
              g->Find("videotestsrc_0") && g->links().size() == 2);
  }
  GPS_CHECK_EQ(
      doc::SaveTemplate(good, source, "whole/rig", lib, false).value_or(""),
      "there is a template at " + lib + "/whole_rig.conf already");
  GPS_CHECK(!doc::SaveTemplate(good, source, "whole rig", lib, true));
  GPS_CHECK(doc::Versions(lib + "/whole_rig.conf").empty());  // the same text
  good.Add(Graph::Element{"more", "fakesink", "", {}, {}, {}});
  GPS_CHECK(!doc::SaveTemplate(good, source, "whole rig", lib, true));
  GPS_CHECK_EQ(doc::Versions(lib + "/whole_rig.conf").size(), 1U);  // went over
  GPS_CHECK(
      Contains(doc::SaveTemplate(Graph{}, source, "x", lib, false).value_or(""),
               "nothing in the document"));
  GPS_CHECK(Contains(
      doc::SaveTemplate(good, source, "", lib, false).value_or(""), "no name"));

  std::puts("-- the library: rename, export, import, remove");
  GPS_CHECK(!doc::RenameTemplate(lib, "whole rig", "rig two"));
  GPS_CHECK(!gps::os::Exists(lib + "/whole_rig.conf"));
  const auto renamed = source("rig two");
  GPS_CHECK(std::holds_alternative<Graph>(renamed) &&
            std::get<Graph>(renamed).header().name == "rig two");
  GPS_CHECK(Contains(doc::RenameTemplate(lib, "none", "x").value_or(""),
                     "no template named none"));
  const std::string out = std::string(base) + "/out.conf";
  GPS_CHECK(!doc::ExportTemplate(lib, "rig two", out) &&
            gps::os::ReadFile(out) == gps::os::ReadFile(lib + "/rig_two.conf"));
  GPS_CHECK(Contains(doc::ExportTemplate(lib, "rig two", out).value_or(""),
                     "already"));  // not over a file
  GPS_CHECK(std::get<std::string>(doc::ImportTemplate(lib, out, "")) ==
            "there is a template at " + lib + "/rig_two.conf already");
  const auto imported = doc::ImportTemplate(lib, out, "rig three");
  GPS_CHECK(std::holds_alternative<doc::TemplateFile>(imported) &&
            std::get<doc::TemplateFile>(imported).path ==
                lib + "/rig_three.conf");
  const std::string trash = std::string(base) + "/trash";
  GPS_CHECK(!doc::RemoveTemplate(lib, "rig three", trash));
  GPS_CHECK(!gps::os::Exists(lib + "/rig_three.conf") &&
            gps::os::Exists(trash + "/files/rig_three.conf"));
  GPS_CHECK(!std::holds_alternative<Graph>(source("rig three")));

  const std::string away = std::string(base) + "/away";
  GPS_CHECK(
      !doc::KeepTemplates(rigs, source,
                          away));  // the one that is not found is left out
  GPS_CHECK(
      std::holds_alternative<Graph>(doc::FileSource(away, {})("cam")) &&
      std::get<Graph>(doc::FileSource(away, {})("cam")).exposed().size() == 2);
  Write(away + "/templates/cam.conf", "[element:mine]\nfactory=fakesink\n");
  GPS_CHECK(!doc::KeepTemplates(rigs, source, away) &&
            std::get<Graph>(doc::FileSource(away, {})("cam"))
                .Find("mine"));  // what is there stays
  std::system(("rm -rf " + std::string(base)).c_str());
  return gps::testing::Finish("templates_test");
}
