// planning.h – the Plan to run, taken out of a document.
// Secret (C23): which part of a document runs. Presentation (group, name, complete, revision, template copy
// bookkeeping) is dropped; run-time parameters become Plan::Param. Run-time values are gst.pipeline's to apply;
// template references are opened by doc.templates before planning.
#pragma once

#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "model/graph/graph.h"
#include "model/plan/plan.h"

namespace gps::doc {

// A graph whose template references are still closed is refused (see planOfConf).
std::variant<model::Plan, model::PlanError> planOf(const model::Graph& graph);
// A .conf text read (doc.conffile), its references opened (doc.templates: <folder>/templates/, then the libraries)
// and planned; the string says why not ("line 3: ...", "template cam: not found in ...", the plan's problem).
std::variant<model::Plan, std::string> planOfConf(std::string_view confText, const std::string& folder,
                                                  const std::vector<std::string>& libraries);
// planOfConf for a file, whose own folder holds its templates/; "cannot read <path>" when it cannot be read.
std::variant<model::Plan, std::string> planOfFile(const std::string& path, const std::vector<std::string>& libraries);

}  // namespace gps::doc
