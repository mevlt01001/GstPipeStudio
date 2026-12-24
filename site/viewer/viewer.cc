// viewer.cc – reads a pipeline and draws it, as WebAssembly for the website.
// The program's own modules do it: a page shows what the window would show.
// SPDX-License-Identifier: MIT
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>

#include "doc/conffile/conffile.h"
#include "doc/importing/importing.h"
#include "doc/launchsyntax/launchsyntax.h"
#include "doc/launchtext/launchtext.h"
#include "doc/picture/picture.h"
#include "doc/planning/planning.h"
#include "doc/sharelink/sharelink.h"
#include "json/json.h"
#include "model/graph/graph.h"
#include "model/plan/plan.h"

namespace {

using gps::json::Writer;
using gps::model::Graph;

std::string answer;

const char *Answer(Writer &w) {
  answer = w.str();
  return answer.c_str();
}

const char *Problem(const std::string &text) {
  Writer w;
  w.BeginObject().Key("error").String(text).End();
  return Answer(w);
}

// A .conf begins with a section; everything else is meant as a command.
bool IsConf(std::string_view text) {
  while (!text.empty()) {
    const std::size_t end = text.find('\n');
    const std::string_view line = text.substr(0, end);
    const std::size_t first = line.find_first_not_of(" \t\r");
    if (first != std::string_view::npos && line[first] != '#') {
      return line[first] == '[';
    }
    if (end == std::string_view::npos)
      break;
    text.remove_prefix(end + 1);
  }
  return false;
}

const char *Drawn(const Graph &graph) {
  const auto plan = gps::doc::PlanOf(graph);
  if (const auto *wrong = std::get_if<gps::model::PlanError>(&plan)) {
    return Problem(wrong->message);
  }
  const auto launch = gps::doc::LaunchOf(std::get<gps::model::Plan>(plan));
  Writer w;
  w.BeginObject();
  w.Key("svg").String(gps::doc::PictureOf(graph));
  w.Key("conf").String(gps::doc::WriteConf(graph));
  w.Key("launch").String(launch.text);
  const gps::doc::SharedLink link = gps::doc::LinkTo(graph);
  w.Key("link").String(link.url);
  w.Key("private").BeginArray();
  for (const std::string &what : link.left_out)
    w.String(what);
  w.End();
  w.Key("elements").Integer(static_cast<std::int64_t>(graph.elements().size()));
  w.End();
  return Answer(w);
}

} // namespace

extern "C" {

__attribute__((export_name("alloc"))) char *Alloc(unsigned size) {
  return new char[size];
}

// A gst-launch command, a .conf file's text or a link to a pipeline; the answer
// is JSON: {"svg","conf","launch","link","private","elements"} (private: what
// the link leaves out) or {"error"}. The text is freed.
__attribute__((export_name("draw"))) const char *Draw(char *text,
                                                      unsigned size) {
  const std::string given(text, size);
  delete[] text;
  if (gps::doc::IsLink(given)) {
    const auto shown = gps::doc::FromLink(given);
    if (const auto *wrong = std::get_if<std::string>(&shown)) {
      return Problem(*wrong);
    }
    return Drawn(std::get<Graph>(shown));
  }
  if (IsConf(given)) {
    const auto read = gps::doc::ReadConf(given);
    if (const auto *wrong = std::get_if<gps::doc::ConfError>(&read)) {
      return Problem(wrong->text());
    }
    return Drawn(std::get<Graph>(read));
  }
  const auto read = gps::doc::ReadLaunch(gps::doc::NormalizeLaunch(given));
  if (const auto *wrong = std::get_if<gps::doc::LaunchMistake>(&read)) {
    return Problem(wrong->text);
  }
  return Drawn(gps::doc::GraphOf(
      gps::doc::ImportedOf(std::get<gps::doc::Described>(read))));
}

// The library is built without exceptions, yet its operator new names these.
void *__cxa_allocate_exception(unsigned long) noexcept { __builtin_trap(); }
void __cxa_throw(void *, void *, void (*)(void *)) { __builtin_trap(); }

} // extern "C"
