// templates.h – the templates: found, kept, and the references to them in a
// document opened. Secret (C22): what a reference is and how it is placed (new
// element names, parameter values, the links and exposes that name "<copy>" and
// "<member>.<pad>"), the caps-field parameter forms, where template files are
// and what a library is. Writing references, fingerprints and sync come with
// the GUI (step 7). Caps-field parameters are written by gst.value, so gst_init
// must have been called.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_DOC_TEMPLATES_TEMPLATES_H_
#define GPS_V3_DOC_TEMPLATES_TEMPLATES_H_

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "model/graph/graph.h"

namespace gps::doc {

// A template by its name, already opened itself; the string says why not.
using TemplateSource = std::function<std::variant<model::Graph, std::string>(
    const std::string& name)>;

// The document with every reference replaced by its template's content. A
// reference is a top-level [template:<id>] that holds nothing in the document;
// its prop.<param> values set the template's exposed parameters:
// "element.property", "element.caps.<field>" (the element's caps property, else
// its one src link's caps) or "element.<srcpad>.caps.<field>" (that pad's
// link); "" removes. The document's own links come last, in their order. Errors
// read "template <name>: <why>". owners, when given:
// each element a reference placed, and that reference's id.
std::variant<model::Graph, std::string> Expand(
    const model::Graph& doc, const TemplateSource& source,
    std::map<std::string, std::string>* owners = nullptr);

// Template files: <folder>/templates/<safe name>.conf, then each library folder
// in order; folder "": the document is in no file yet, the libraries only. A
// template file's own references are looked for the same way from its own
// folder. A template that contains itself is an error.
TemplateSource FileSource(const std::string& folder,
                          const std::vector<std::string>& libraries);

struct TemplateFile {
  std::string name, path;
};
std::vector<TemplateFile> TemplateFiles(
    const std::string& folder,
    const std::vector<std::string>& libraries);  // those it finds, by name

// Writes the document, its references opened, as a template of a library. The
// string says why not; overwrite: in place of one that has its file already.
std::optional<std::string> SaveTemplate(const model::Graph& doc,
                                        const TemplateSource& source,
                                        const std::string& name,
                                        const std::string& library,
                                        bool overwrite);

// The templates of one library folder, kept: renamed (references to the old
// name are not changed), moved to the trash, written out to a file (not over
// one), taken in from a file (name "": the name it holds, or its file's).
// Why not, or nullopt; Import says the template's name.
std::optional<std::string> RenameTemplate(const std::string& library,
                                          const std::string& from,
                                          const std::string& to);
std::optional<std::string> RemoveTemplate(const std::string& library,
                                          const std::string& name,
                                          const std::string& trash);
std::optional<std::string> ExportTemplate(const std::string& library,
                                          const std::string& name,
                                          const std::string& file);
std::variant<TemplateFile, std::string> ImportTemplate(
    const std::string& library, const std::string& file,
    const std::string& name);
// What a document in folder needs to be opened there without the libraries:
// each template it refers to, itself opened, in <folder>/templates when it is
// not there. One that is not found is left out.
std::optional<std::string> KeepTemplates(const model::Graph& doc,
                                         const TemplateSource& source,
                                         const std::string& folder);

}  // namespace gps::doc

#endif  // GPS_V3_DOC_TEMPLATES_TEMPLATES_H_
