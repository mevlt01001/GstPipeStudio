// templates_test.cc – opening references: placement, parameters, member ends,
// nesting, cycles, the search order.
// SPDX-License-Identifier: MIT
#include "doc/templates/templates.h"

#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>

#include <gst/gst.h>

#include "doc/conffile/conffile.h"
#include "testing/check.h"

using namespace gps;
using gps::testing::contains;
using model::Graph;

namespace {

Graph conf(const std::string& text) {
  auto r = doc::readConf("[gstpipestudio]\nversion=1\n" + text);
  if (auto* e = std::get_if<doc::ConfError>(&r))
    std::printf("conf: %s\n", e->text().c_str());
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

doc::TemplateSource library(std::map<std::string, std::string> files) {
  return [files](const std::string& name) -> std::variant<Graph, std::string> {
    auto f = files.find(name);
    if (f == files.end()) return std::string("not found");
    return conf(f->second);
  };
}

std::string expandError(const Graph& g, const doc::TemplateSource& s) {
  auto r = doc::expand(g, s);
  return std::holds_alternative<std::string>(r) ? std::get<std::string>(r) : "";
}

void write(const std::string& path, const std::string& text) {
  std::ofstream(path) << "[gstpipestudio]\nversion=1\n" << text;
}

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);
  std::puts(
      "-- a reference is placed: new names, parameters applied, member ends "
      "reached");
  Graph doc = conf(
      "[element:k]\nfactory=fakesink\n\n[template:cam#1]\ntemplate=cam\nprop."
      "frames=30\nprop.width=640\n\n"
      "[link:0]\nsrc=cam#1\nsrcpad=f.src\nsink=k\nsinkpad=sink\n\n[expose:n]"
      "\ntarget=cam#1.v.num-buffers\n");
  auto r = doc::expand(doc, library({{"cam", kCam}}));
  CHECK(std::holds_alternative<Graph>(r));
  if (auto* g = std::get_if<Graph>(&r)) {
    CHECK_EQ(g->elements().size(), size_t(3));
    CHECK(g->templates().empty());  // the reference became its content
    const auto* v = g->find("videotestsrc_0");
    CHECK(v && v->props.at("num-buffers") == "30" && v->group.empty());
    CHECK(g->find("capsfilter_1"));
    bool inner = false, border = false;
    for (const auto& l : g->links()) {
      inner |= l.src.element == "videotestsrc_0" &&
               l.caps == "video/x-raw, width=(int)640";
      border |= l.src.element == "capsfilter_1" &&
                l.src.templateName == "src" && l.sink.element == "k";
    }
    CHECK(inner && border);
    CHECK(g->exposed().size() == 1 &&
          g->exposed()[0].element == "videotestsrc_0" &&
          g->exposed()[0].property == "num-buffers");
    CHECK_EQ(g->header().next, 2);
  }

  std::puts(
      "-- an empty value removes; the element's own caps property is a caps "
      "target too");
  const char* own =
      "[element:f]\nfactory=capsfilter\nprop.caps=video/x-raw, width=(int)320, "
      "height=(int)240\n\n[expose:h]\ntarget=f.caps.height\n";
  r = doc::expand(conf("[template:c#1]\ntemplate=own\nprop.h=\n"),
                  library({{"own", own}}));
  if (auto* g = std::get_if<Graph>(&r))
    CHECK_EQ(g->elements()[0].props.at("caps"),
             std::string("video/x-raw, width=(int)320"));
  CHECK(std::holds_alternative<Graph>(r));

  std::puts("-- problems are named after the template");
  CHECK(contains(
      expandError(conf("[template:x#1]\ntemplate=none\n"), library({})),
      "template none: not found"));
  CHECK(
      contains(expandError(conf("[template:c#1]\ntemplate=cam\nprop.nope=1\n"),
                           library({{"cam", kCam}})),
               "template cam: it has no parameter nope"));
  CHECK(contains(
      expandError(conf("[template:c#1]\ntemplate=cam\nprop.width=wide\n"),
                  library({{"cam", kCam}})),
      "is not a gint"));
  CHECK(contains(expandError(conf("[element:k]\nfactory=fakesink\n\n[template:"
                                  "c#1]\ntemplate=cam\n\n[link:0]\nsrc=c#"
                                  "1\nsrcpad=zz.src\nsink=k\nsinkpad=sink\n"),
                             library({{"cam", kCam}})),
                 "names a member its template does not have"));

  std::puts(
      "-- a copy whose members are in the document is bookkeeping, not a "
      "reference");
  Graph inline_ = conf(
      "[element:v]\nfactory=videotestsrc\ngroup=cam#1\n\n[template:cam#1]"
      "\ntemplate=cam\n");
  r = doc::expand(inline_, library({}));
  CHECK(std::holds_alternative<Graph>(r) &&
        std::get<Graph>(r).templates().size() == 1);

  std::puts(
      "-- files: <folder>/templates first, then the libraries; nested "
      "references from the template's folder; cycles");
  char base[] = "/tmp/gps-v3-templates-XXXXXX";
  CHECK(mkdtemp(base) != nullptr);
  const std::string project = std::string(base) + "/project",
                    lib = std::string(base) + "/lib";
  mkdir(project.c_str(), 0700);
  mkdir((project + "/templates").c_str(), 0700);
  mkdir(lib.c_str(), 0700);
  write(project + "/templates/cam.conf", kCam);
  write(
      lib + "/cam.conf",
      "[element:other]\nfactory=fakesink\n");  // shadowed by the project's own
  write(lib + "/my_rig.conf",
        "[template:c#1]\ntemplate=cam\n");  // "my rig" -> my_rig.conf; its cam:
                                            // lib/templates/, then lib
  write(lib + "/loop.conf", "[template:l#1]\ntemplate=loop\n");
  auto source = doc::fileSource(project, {lib});
  auto cam = source("cam");
  CHECK(std::holds_alternative<Graph>(cam) && std::get<Graph>(cam).find("v"));
  auto rig = source("my rig");
  CHECK(std::holds_alternative<Graph>(rig));
  if (auto* g = std::get_if<Graph>(&rig))
    CHECK(g->elements().size() == 1 &&
          g->elements()[0].factory == "fakesink");  // lib/cam.conf
  auto loop = source("loop");
  CHECK(std::holds_alternative<std::string>(loop) &&
        contains(std::get<std::string>(loop), "contains itself"));
  auto missing = source("nothing");
  CHECK(std::holds_alternative<std::string>(missing) &&
        contains(std::get<std::string>(missing),
                 "not found in " + project + "/templates, " + lib));
  auto unsaved =
      doc::fileSource("", {lib});  // the libraries only, not /templates
  CHECK(std::holds_alternative<Graph>(unsaved("cam")) &&
        std::get<std::string>(unsaved("nothing")) == "not found in " + lib);
  CHECK(contains(std::get<std::string>(doc::fileSource("", {})("cam")),
                 "not found, the document is not saved"));

  std::puts("-- the library: listed, saved into, kept beside a document");
  std::ofstream(lib + "/broken.conf") << "x\n";
  std::ofstream(lib + "/a b.conf") << "x\n";  // nothing finds it
  std::ofstream(lib + "/my_rig.conf")
      << "[gstpipestudio]\nversion=1\nname=my "
         "rig\n\n[template:c#1]\ntemplate=cam\n";
  auto listed = [&](const std::string& folder) {
    std::string out;
    for (const auto& f : doc::templateFiles(folder, {lib}))
      out += f.name + "=" + f.path.substr(std::string(base).size()) + " ";
    return out;
  };
  CHECK_EQ(
      listed(project),
      std::string("broken=/lib/broken.conf cam=/project/templates/cam.conf "
                  "loop=/lib/loop.conf my rig=/lib/my_rig.conf "));
  CHECK_EQ(listed(""),
           std::string("broken=/lib/broken.conf cam=/lib/cam.conf "
                       "loop=/lib/loop.conf my rig=/lib/my_rig.conf "));
  const Graph rigs = conf(
      "[element:k]\nfactory=fakesink\n\n[template:c#1]\ntemplate=cam\nprop."
      "frames=9\n\n"
      "[link:0]\nsrc=c#1\nsrcpad=f.src\nsink=k\nsinkpad=sink\n\n[template:x#1]"
      "\ntemplate=nothing\n");
  CHECK(contains(
      doc::saveTemplate(rigs, source, "whole", lib, false).value_or(""),
      "template nothing: not found"));
  Graph good = rigs;
  good.templates().pop_back();
  CHECK(!doc::saveTemplate(good, source, "whole rig", lib, false));
  auto whole = source("whole rig");
  CHECK(std::holds_alternative<Graph>(whole));
  if (auto* g = std::get_if<Graph>(&whole))
    CHECK(g->header().name == "whole rig" && g->templates().empty() &&
          g->find("videotestsrc_0") && g->links().size() == 2);
  CHECK_EQ(
      doc::saveTemplate(good, source, "whole/rig", lib, false).value_or(""),
      "there is a template at " + lib + "/whole_rig.conf already");
  CHECK(!doc::saveTemplate(good, source, "whole rig", lib, true));
  CHECK(
      contains(doc::saveTemplate(Graph{}, source, "x", lib, false).value_or(""),
               "nothing in the document"));
  CHECK(contains(doc::saveTemplate(good, source, "", lib, false).value_or(""),
                 "no name"));

  const std::string away = std::string(base) + "/away";
  CHECK(!doc::keepTemplates(rigs, source,
                            away));  // the one that is not found is left out
  CHECK(std::holds_alternative<Graph>(doc::fileSource(away, {})("cam")) &&
        std::get<Graph>(doc::fileSource(away, {})("cam")).exposed().size() ==
            2);
  write(away + "/templates/cam.conf", "[element:mine]\nfactory=fakesink\n");
  CHECK(!doc::keepTemplates(rigs, source, away) &&
        std::get<Graph>(doc::fileSource(away, {})("cam"))
            .find("mine"));  // what is there stays
  std::system(("rm -rf " + std::string(base)).c_str());
  return gps::testing::finish("templates_test");
}
