// templates.h – opens the template references of a document: each becomes its template's content, placed.
// Secret (C22): what a reference is and how it is placed (new element names, parameter values, the links and exposes
// that name "<copy>" and "<member>.<pad>"), the caps-field parameter forms, where template files are looked for.
// Writing references, fingerprints and sync come with the GUI (step 7). Caps-field parameters are written by gst.value,
// so gst_init must have been called.
#pragma once

#include <functional>
#include <string>
#include <variant>
#include <vector>

#include "model/graph/graph.h"

namespace gps::doc {

// A template by its name, already opened itself; the string says why not.
using TemplateSource = std::function<std::variant<model::Graph, std::string>(const std::string& name)>;

// The document with every reference replaced by its template's content. A reference is a top-level [template:<id>]
// that holds nothing in the document; its prop.<param> values set the template's exposed parameters:
// "element.property", "element.caps.<field>" (the element's caps property, else its one src link's caps) or
// "element.<srcpad>.caps.<field>" (that pad's link); "" removes. Errors read "template <name>: <why>".
std::variant<model::Graph, std::string> expand(const model::Graph& doc, const TemplateSource& source);

// Template files: <folder>/templates/<safe name>.conf, then each library folder in order; folder "": the document is in
// no file yet, the libraries only. A template file's own
// references are looked for the same way from its own folder. A template that contains itself is an error.
TemplateSource fileSource(const std::string& folder, const std::vector<std::string>& libraries);

}  // namespace gps::doc
