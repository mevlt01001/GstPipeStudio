// templates.cc – see templates.h. v2 pipeline/conf/conf.cpp read() and
// pipeline/templates/templates.cpp placeReference(), insertCopy(), setParam().
// SPDX-License-Identifier: MIT
#include "doc/templates/templates.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/conffile/conffile.h"
#include "doc/versions/versions.h"
#include "gst/value/caps.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "os/files/files.h"

namespace gps::doc {
namespace {

using model::Graph;

const char* const kTemplatesFolder = "templates";

struct Placed {
  std::vector<Graph::Element> elements;
  std::vector<Graph::Link> links;
  std::map<std::string, std::string>
      by_inside;  // the name in the template -> the placed name
};

// The caps text a caps-field parameter reads and writes; nullptr when it names
// none.
std::string* CapsTextOf(Placed& p, const std::string& element,
                        const std::string& pad) {
  if (pad.empty()) {
    for (auto& e : p.elements) {
      if (e.name != element) continue;
      if (auto own = e.props.find("caps"); own != e.props.end()) {
        return &own->second;
      }
    }
    std::string* only = nullptr;
    int count = 0;
    for (auto& l : p.links) {
      if (l.src.element == element && ++count == 1) only = &l.caps;
    }
    return count == 1 ? only : nullptr;
  }
  const auto key = model::SrcFromText(element, pad);
  for (auto& l : p.links) {
    if (key && l.src == *key) return &l.caps;
  }
  return nullptr;
}

// One parameter value onto the placed content: "property", "caps.<field>" or
// "<srcpad>.caps.<field>".
std::optional<std::string> SetParam(Placed& p, const Graph::Expose& param,
                                    const std::string& value) {
  const std::string& prop = param.property;
  const size_t at = prop.rfind("caps.");
  if (at != std::string::npos && (at == 0 || prop[at - 1] == '.') &&
      at + 5 < prop.size()) {
    const std::string pad = at == 0 ? "" : prop.substr(0, at - 1);
    std::string* caps = CapsTextOf(p, param.element, pad);
    if (!caps) {
      return "parameter " + param.name + ": " + param.element +
             " has no caps to hold " + prop;
    }
    if (auto why = gst::SetCapsField(*caps, prop.substr(at + 5), value)) {
      return "parameter " + param.name + ": " + *why;
    }
    return std::nullopt;
  }
  for (auto& e : p.elements) {
    if (e.name != param.element) continue;
    if (value.empty()) {
      e.props.erase(prop);
    } else {
      e.props[prop] = value;
    }
    return std::nullopt;
  }
  return "parameter " + param.name + ": its element " + param.element +
         " is not in the template";
}

std::variant<Placed, std::string> Place(const Graph& tmpl,
                                        const Graph::Template& ref,
                                        model::ElementNames& names) {
  Placed p;
  for (const auto& e : tmpl.elements()) {
    Graph::Element copy = e;
    copy.name = names.Fresh(e.factory);
    copy.group.clear();
    p.by_inside[e.name] = copy.name;
    p.elements.push_back(std::move(copy));
  }
  for (const auto& l : tmpl.links()) {
    Graph::Link copy = l;
    copy.src.element = p.by_inside[l.src.element];
    copy.sink.element = p.by_inside[l.sink.element];
    p.links.push_back(std::move(copy));
  }
  for (const auto& [key, value] : ref.keys) {
    if (key.rfind("prop.", 0) != 0) continue;
    const std::string name = key.substr(5);
    auto param = std::find_if(tmpl.exposed().begin(), tmpl.exposed().end(),
                              [&](const auto& x) { return x.name == name; });
    if (param == tmpl.exposed().end()) return "it has no parameter " + name;
    Graph::Expose placed = *param;
    placed.element = p.by_inside[param->element];
    if (auto why = SetParam(p, placed, value)) return *why;
  }
  return p;
}

}  // namespace

std::variant<Graph, std::string> Expand(
    const Graph& doc, const TemplateSource& source,
    std::map<std::string, std::string>* owners) {
  model::ElementNames names(doc);
  std::map<std::string, Placed> placed;  // reference id -> what it became
  std::vector<Graph::Template> kept;
  for (const auto& t : doc.templates()) {
    if (!doc.IsReference(t)) {
      kept.push_back(t);
      continue;
    }
    const std::string& name =
        *t.Get("template");  // doc.conffile made sure it is there
    auto tmpl = source(name);
    if (auto* why = std::get_if<std::string>(&tmpl)) {
      return "template " + name + ": " + *why;
    }
    auto p = Place(std::get<Graph>(tmpl), t, names);
    if (auto* why = std::get_if<std::string>(&p)) {
      return "template " + name + ": " + *why;
    }
    placed[t.id] = std::get<Placed>(std::move(p));
  }

  // "<copy>" with "<member>.<rest>" reaches the member it placed.
  auto reach = [&](std::string& element, std::string& rest) {
    auto copy = placed.find(element);
    if (copy == placed.end()) return true;
    const auto split = model::SplitMember(rest);
    if (!split) return false;
    auto member = copy->second.by_inside.find(split->first);
    if (member == copy->second.by_inside.end()) return false;
    element = member->second;
    rest = split->second;
    return true;
  };

  Graph out;
  Graph::Header header = doc.header();
  header.next = names.next();
  out.SetHeader(header);
  for (const auto& e : doc.elements()) out.Add(e);
  for (const auto& [id, p] : placed) {
    for (const auto& e : p.elements) {
      out.Add(e);
      if (owners) (*owners)[e.name] = id;
    }
    for (const auto& l : p.links) out.Add(l);
  }
  for (Graph::Link l : doc.links()) {
    if (!reach(l.src.element, l.src.template_name) ||
        !reach(l.sink.element, l.sink.name)) {
      return "link " + model::DisplayName(l.src) + " -> " +
             model::DisplayName(l.sink) +
             " names a member its template does not have";
    }
    out.Add(l);
  }
  for (Graph::Expose x : doc.exposed()) {
    if (!reach(x.element, x.property)) {
      return "expose '" + x.name +
             "' names a member its template does not have";
    }
    out.Add(x);
  }
  for (const auto& t : kept) out.Add(t);
  return out;
}

namespace {

// Where a template is, when it is in that folder.
std::string FileOf(const std::string& folder, const std::string& name) {
  return folder + "/" + os::SafeName(name) + ".conf";
}

// The folders that are looked in, the first one first.
std::vector<std::string> Searched(const std::string& folder,
                                  const std::vector<std::string>& libraries) {
  std::vector<std::string> out;
  if (!folder.empty()) out.push_back(folder + "/" + kTemplatesFolder);
  out.insert(out.end(), libraries.begin(), libraries.end());
  return out;
}

TemplateSource FileSourceIn(const std::string& folder,
                            const std::vector<std::string>& libraries,
                            std::shared_ptr<std::vector<std::string>> opening) {
  return [=](const std::string& name) -> std::variant<Graph, std::string> {
    if (std::find(opening->begin(), opening->end(), name) != opening->end()) {
      return std::string("it contains itself");
    }
    const std::vector<std::string> folders = Searched(folder, libraries);
    for (const std::string& dir : folders) {
      const std::string path = FileOf(dir, name);
      const auto text = os::ReadFile(path);
      if (!text) continue;
      auto read = ReadConf(*text);
      if (auto* e = std::get_if<ConfError>(&read)) {
        return path + ": " + e->text();
      }
      opening->push_back(name);
      auto opened =
          Expand(std::get<Graph>(read),
                 FileSourceIn(os::FolderOf(path), libraries, opening));
      opening->pop_back();
      return opened;
    }
    std::string looked;
    for (const std::string& dir : folders) {
      looked += (looked.empty() ? "" : ", ") + dir;
    }
    return "not found" +
           (looked.empty()
                ? ", the document is not saved and there is no library"
                : " in " + looked);
  };
}

}  // namespace

TemplateSource FileSource(const std::string& folder,
                          const std::vector<std::string>& libraries) {
  return FileSourceIn(folder, libraries,
                      std::make_shared<std::vector<std::string>>());
}

std::vector<TemplateFile> TemplateFiles(
    const std::string& folder, const std::vector<std::string>& libraries) {
  std::map<std::string, TemplateFile>
      found;  // by file name: the one in the first folder is it
  for (const std::string& dir : Searched(folder, libraries)) {
    for (const std::string& path : os::FilesIn(dir, ".conf")) {
      const auto read = ReadConf(os::ReadFile(path).value_or(""));
      std::string name =
          path.substr(dir.size() + 1, path.size() - dir.size() - 1 -
                                          std::string(".conf").size());
      if (auto* g = std::get_if<Graph>(&read);
          g && FileOf(dir, g->header().name) == path) {
        name = g->header().name;
      }
      if (FileOf(dir, name) == path) {
        found.emplace(FileOf("", name), TemplateFile{name, path});
      }
    }
  }
  std::vector<TemplateFile> out;
  for (const auto& [file, f] : found) out.push_back(f);
  return out;
}

std::optional<std::string> SaveTemplate(const Graph& doc,
                                        const TemplateSource& source,
                                        const std::string& name,
                                        const std::string& library,
                                        bool overwrite) {
  if (name.empty()) return "the template has no name";
  auto opened = Expand(doc, source);
  if (auto* why = std::get_if<std::string>(&opened)) return *why;
  Graph& content = std::get<Graph>(opened);
  if (content.elements().empty()) return "there is nothing in the document";
  const std::string path = FileOf(library, name);
  if (!overwrite && os::Exists(path)) {
    return "there is a template at " + path + " already";
  }
  Graph::Header header = content.header();
  header.name = name;
  content.SetHeader(header);
  const std::string text = WriteConf(content);
  if (auto why = KeepVersion(path, text)) return why;  // what it goes over
  return os::WriteFileAtomic(path, text);
}

std::optional<std::string> KeepTemplates(const Graph& doc,
                                         const TemplateSource& source,
                                         const std::string& folder) {
  const std::string to = folder + "/" + kTemplatesFolder;
  for (const Graph::Template& t : doc.templates()) {
    if (!doc.IsReference(t)) continue;
    const std::string& name = *t.Get("template");
    const auto content = source(name);
    const std::string path = FileOf(to, name);
    if (!std::holds_alternative<Graph>(content) || os::Exists(path)) continue;
    if (auto why =
            os::WriteFileAtomic(path, WriteConf(std::get<Graph>(content)))) {
      return why;
    }
  }
  return std::nullopt;
}

}  // namespace gps::doc
