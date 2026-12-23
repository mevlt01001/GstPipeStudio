// planning.h – the Plan to run, taken out of a document.
// Secret (C23): which part of a document runs. Presentation (group, name,
// complete, revision, template copy bookkeeping) is dropped; run-time
// parameters become Plan::Param. Run-time values are gst.pipeline's to apply;
// template references are opened by doc.templates before planning.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_DOC_PLANNING_PLANNING_H_
#define GPS_V3_DOC_PLANNING_PLANNING_H_

#include <functional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "model/graph/graph.h"
#include "model/plan/plan.h"

namespace gps::doc {

// A graph whose template references are still closed is refused (see
// PlanOfConf).
std::variant<model::Plan, model::PlanError> PlanOf(const model::Graph& graph);
// A document, its references opened (doc.templates: <folder>/templates/, then
// the libraries) and planned; the string says why not ("template cam: not found
// in ...", the plan's problem).
std::variant<model::Plan, std::string> PlanOfDocument(
    const model::Graph& graph, const std::string& folder,
    const std::vector<std::string>& libraries);
// The same from a .conf text ("line 3: ...").
std::variant<model::Plan, std::string> PlanOfConf(
    std::string_view conf_text, const std::string& folder,
    const std::vector<std::string>& libraries);
// PlanOfConf for a file, whose own folder holds its templates/; "cannot read
// <path>" when it cannot be read.
std::variant<model::Plan, std::string> PlanOfFile(
    const std::string& path, const std::vector<std::string>& libraries);

// The part of a plan that a source leads to: what is worth playing while the
// document is being edited. An element nothing reaches yet never gets a buffer,
// and the whole plan would wait for it.
model::Plan Reached(
    const model::Plan& plan,
    const std::function<bool(const std::string& factory)>& is_source);

}  // namespace gps::doc

#endif  // GPS_V3_DOC_PLANNING_PLANNING_H_
