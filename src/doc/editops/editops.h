// editops.h – the document's edits as JSON calls: each operation's name and
// arguments, and a list of them run on a document.
// Secret: the operations (add_element, connect, set_property, …), the fields
// each takes and what they mean, the names a call gives new elements (an `id`),
// and what a run of them answers (the elements made, the warnings). What an
// edit may do is doc.editrules'; the MCP's edit_pipeline, gps-edit and any
// interface speak this.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_EDITOPS_EDITOPS_H_
#define GPS_DOC_EDITOPS_EDITOPS_H_

#include <functional>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "calls/calls.h"
#include "doc/editrules/editrules.h"
#include "doc/remedy/remedy.h"
#include "doc/templates/templates.h"
#include "engine/api/api.h"
#include "json/json.h"
#include "model/graph/graph.h"

namespace gps::doc {

struct Editing;  // one run of operations at work
struct Operation {
  std::string name, help;
  std::vector<calls::Argument> arguments;
  std::function<std::optional<std::string>(Editing&, const json::Value&)>
      run;  // why not
};
const std::vector<Operation>& Operations();

struct Edited {
  std::vector<std::string> created;  // the elements and references made, not
                                     // removed again
  std::vector<std::string> warnings;
};
// What each operation takes, for a program to list:
// {"operations":[{"name","help","fields":[{"name","help","required"}]}]}.
std::string OperationsJson();
// "created" and, when there are any, "warnings", in an object being written.
void Write(json::Writer& w, const Edited& edited);
// The operations that do it, in a list being written.
void Write(json::Writer& w, const Remedy& remedy);

// operations: a JSON list of {"op": .., fields}, run in order on graph; the
// first that cannot be done says why ("op[2] connect: …"), and what was done
// before it stays: the caller keeps all or nothing (Session::Edit). stop:
// asked between two, and while one waits for GStreamer; "cancelled".
std::variant<Edited, std::string> Apply(model::Graph& graph,
                                        engine::Engine& engine,
                                        TemplateSource templates,
                                        const json::Value& operations,
                                        const std::function<bool()>& stop);

}  // namespace gps::doc

#endif  // GPS_DOC_EDITOPS_EDITOPS_H_
