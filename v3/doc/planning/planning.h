// planning.h – the Plan to run, taken out of a document.
// Secret (C23): which part of a document runs. Presentation (group, name, complete, revision, template copy
// bookkeeping) is dropped; run-time parameters become Plan::Param. Parameter values are not this module's:
// gst.pipeline applies run-time values; template parameters and template references arrive in step 2.
#pragma once

#include <string>
#include <string_view>
#include <variant>

#include "model/graph/graph.h"
#include "model/plan/plan.h"

namespace gps::doc {

std::variant<model::Plan, model::PlanError> planOf(const model::Graph& graph);
// A .conf text read (doc.conffile) and planned; the string says why not ("line 3: ..." or the plan's problem).
std::variant<model::Plan, std::string> planOfConf(std::string_view confText);

}  // namespace gps::doc
