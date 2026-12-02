// conf.h – the .conf files of a Graph (SPEC 3): reading the text, the project form with its templates/ folder, and
// files. The graph writes itself (Graph::toConf, writeConf); this works out which template copies a project names by
// reference, and finds referenced templates when reading. Provisional format.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "graph.h"

namespace gps::conf {

// Finds a referenced template's content by its name; false (and why) when there is none.
using TemplateSource = std::function<bool(const std::string& templateName, Graph* tmpl, std::string* error)>;
// Can retain the previous version before the main conf is replaced.
using BeforeProjectWrite = std::function<bool(const std::string& replacement, std::string* error)>;
constexpr const char* kTemplatesFolder = "templates";

std::string write(const Graph& graph, Graph::Form form = Graph::Form::Inline);
bool read(const std::string& text, Graph* out, std::string* error, const TemplateSource& templates = {});
bool save(const Graph& graph, const std::string& path, std::string* error);  // inline
// A project's conf in the reference form, and beside it <folder>/templates/<template>.conf for every template it
// references: the content it uses, so the folder runs on its own (copied to another machine, for instance).
// A copy goes inline when its content differs from the shared file. Existing references keep their content.
bool saveProject(const Graph& graph, const std::string& path, std::string* error, const BeforeProjectWrite& beforeWrite = {});
std::string templatesFolder(const std::string& confPath);  // <folder of the conf>/templates
// References resolve from <folder of path>/templates, then the folders given, then GPS_TEMPLATE_PATH (':' between).
bool load(const std::string& path, Graph* out, std::string* error, const std::vector<std::string>& libraries = {});

}  // namespace gps::conf
