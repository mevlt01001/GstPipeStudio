// conffile_test.cc – the .conf syntax (v2 plan_test confRoundTrip and
// confErrors).
// SPDX-License-Identifier: MIT
#include "doc/conffile/conffile.h"

#include <dirent.h>

#include <fstream>
#include <sstream>

#include "testing/check.h"

using namespace gps;
using gps::testing::contains;

namespace {

const char* const kText =
    "[gstpipestudio]\nversion=1\nname=demo "
    "robot\ncomplete=1\nnext=4\nrevision=2\n"
    "\n[element:src]\nfactory=filesrc\nprop.location=/data/my "
    "file=1.avi\nprop.note=line1\\nline2\\\\end\n"
    "\n[element:tee_1]\nfactory=tee\nrequest.src_%u=2\n"
    "\n[element:mix]\nfactory=compositor\ngroup=t1\nrequestsink.sink_%u=2\n"
    "\n[link:0]\nsrc=src\nsrcpad=src\nsink=tee_1\nsinkpad=sink\ncaps=video/"
    "x-raw, format=(string)\"A B\"\n"
    "\n[link:1]\nsrc=tee_1\nsrcpad=src_%u#1\nsink=mix\nsinkpad=sink_%"
    "u\npadprop.alpha=0.5\n"
    "\n[expose:where]\ntarget=src.location\n"
    "\n[template:t1]\ntemplate=Mixer\nrevision=3\nlocal.mix=mixer\nparam.alpha="
    "mix.background\n";

model::Graph read(const std::string& text) {
  auto r = doc::readConf(text);
  if (auto* e = std::get_if<doc::ConfError>(&r)) {
    std::printf("unexpected error: %s\n", e->text().c_str());
    return {};
  }
  return std::get<model::Graph>(r);
}

std::string errorOf(const std::string& text) {
  auto r = doc::readConf(text);
  auto* e = std::get_if<doc::ConfError>(&r);
  return e ? e->text() : "";
}

std::string fileText(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

}  // namespace

int main() {
  // The text v2 writes is a fixed point; every field survives.
  const model::Graph g = read(kText);
  CHECK_EQ(doc::writeConf(g), std::string(kText));
  CHECK_EQ(g.header().name, std::string("demo robot"));
  CHECK(g.header().complete);
  CHECK_EQ(g.find("src")->props.at("note"), std::string("line1\nline2\\end"));
  CHECK_EQ(g.find("src")->props.at("location"),
           std::string("/data/my file=1.avi"));
  CHECK_EQ(g.find("tee_1")->requestSrc.at("src_%u"), 2);
  CHECK(g.links()[1].src == (model::SrcPadKey{"tee_1", "src_%u", 1}));
  CHECK_EQ(g.links()[1].sinkPadProps.at("alpha"), std::string("0.5"));
  CHECK_EQ(g.exposed()[0].property, std::string("location"));
  CHECK_EQ(*g.templates()[0].get("param.alpha"), std::string("mix.background"));

  // CRLF, comments, unknown keys and sections (old positions included) are
  // read.
  const model::Graph old = read(
      "# saved by "
      "v2\r\n[gstpipestudio]\r\nversion=1\r\n[element:a_7]\r\nfactory="
      "fakesink\r\nx=12\r\ny=3\r\n[future]\r\nk=v\r\n");
  CHECK_EQ(old.elements().size(), size_t(1));
  CHECK_EQ(old.header().next, 8);  // new names continue after a_7
  CHECK(!contains(doc::writeConf(old), "x="));

  // Errors name their line.
  CHECK(contains(errorOf("[gstpipestudio]\nversion=2\n"),
                 "line 1: unsupported version"));
  CHECK(contains(errorOf("[element:a]\nfactory=fakesink\n"),
                 "missing [gstpipestudio]"));
  CHECK(contains(errorOf("[gstpipestudio]\nversion=1\n[element:a\n"),
                 "line 3: unclosed"));
  CHECK(contains(errorOf("[gstpipestudio]\nversion=1\njunk\n"),
                 "line 3: expected key=value"));
  CHECK(contains(errorOf("k=v\n[gstpipestudio]\nversion=1\n"),
                 "line 1: key before"));
  CHECK(contains(
      errorOf("[gstpipestudio]\nversion=1\n[element:a-b]\nfactory=x\n"),
      "line 3: bad element name"));
  CHECK(contains(errorOf("[gstpipestudio]\nversion=1\n[element:a]\n"),
                 "element without factory"));
  CHECK(contains(errorOf("[gstpipestudio]\nversion=1\n[element:a]\nfactory=x\n["
                         "element:a]\nfactory=y\n"),
                 "line 5: a second element"));
  CHECK(contains(errorOf("[gstpipestudio]\nversion=1\n[link:0]\nsrc=a\n"),
                 "link needs"));
  CHECK(contains(
      errorOf("[gstpipestudio]\nversion=1\n[expose:p]\ntarget=nodot\n"),
      "expose needs"));
  CHECK(contains(errorOf("[gstpipestudio]\nversion=1\n[expose:p]\ntarget=a.b\n["
                         "expose:p]\ntarget=a.c\n"),
                 "line 5: a second parameter"));
  CHECK(contains(errorOf("[gstpipestudio]\nversion=1\n[template:t]\n"),
                 "needs a name"));

  // Every example the user keeps reads, and its written form is a fixed point.
  const std::string folder =
      std::string(GPS_REPO_ROOT) + "/examples/monitoring";
  int examples = 0;
  if (DIR* dir = opendir(folder.c_str())) {
    while (dirent* entry = readdir(dir)) {
      const std::string name = entry->d_name;
      if (name.size() < 5 || name.substr(name.size() - 5) != ".conf") continue;
      auto r = doc::readConf(fileText(folder + "/" + name));
      if (auto* e = std::get_if<doc::ConfError>(&r)) {
        std::printf("FAIL %s: %s\n", name.c_str(), e->text().c_str());
        ++gps::testing::failures();
        continue;
      }
      const std::string once = doc::writeConf(std::get<model::Graph>(r));
      CHECK_EQ(doc::writeConf(read(once)), once);
      ++examples;
    }
    closedir(dir);
  }
  CHECK(examples > 0);
  return gps::testing::finish("conffile_test");
}
