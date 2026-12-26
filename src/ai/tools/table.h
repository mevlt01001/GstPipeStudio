// table.h – the tables inside ai.tools: each tool and each edit_pipeline
// operation, what it takes and who does it. The check of a call, the schema a
// client gets and the manual are all read from them.
// SPDX-License-Identifier: MIT
#ifndef GPS_AI_TOOLS_TABLE_H_
#define GPS_AI_TOOLS_TABLE_H_

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "ai/tools/desk.h"
#include "ai/tools/tools.h"
#include "calls/calls.h"
#include "doc/editops/editops.h"
#include "json/json.h"

namespace gps::ai {

using Stop = std::function<bool()>;

using calls::Argument;

struct Answer {
  std::string text;
  bool ok = true;
  std::string told = {};  // what was done, when more can be said than its deed
  bool tried = true;  // false: the client looks first; nothing to tell the user
};
using Run = Answer(const Studio& studio, const json::Value& arguments,
                   const Stop& stop);

// What a tool does to the document or to files, for the user to read later:
// "built the element grey", "could not build the element grey: why".
struct Deed {
  std::string done, verb;  // "built", "build"
  std::string what;        // "the element {/id}": a JSON pointer into what the
                           // tool is asked with; of a path, the file's name
  bool None() const { return done.empty(); }
};

struct Tool {
  std::string name, help;
  std::vector<Argument> arguments;
  Deed deed;  // none: it only looks. Playing a pipeline is one: it may write
  Run* run;
  Use document = Use::kNothing;
};
const std::vector<Tool>& Tools();

using doc::Operation;  // edit_pipeline's
using doc::Operations;

// ---- a call

using calls::Flag;
using calls::Given;
using calls::Number;
using calls::Problem;
using calls::Text;
using calls::TextOf;

// ---- what a client is told

std::string ToolList();  // tools/list's result
std::string FieldsFor(
    const std::vector<Argument>&
        takes);  // for the manual: "`element`; optional `autoHeal`"

// ---- the tools

Run GetStudioManual, GetPipelineState, EditPipeline, ValidatePipeline,
    OpenPipeline, SavePipeline,                    // pipeline.cc
    ProbePipelineMetrics, InspectMedia,            // playing.cc
    SearchElements, InspectElement,                // catalog.cc
    ListTemplates, InspectTemplate, SaveTemplate,  // library.cc
    ListCustomPlugins, ScaffoldCustomPlugin, GetCustomPluginCode,
    UpdateCustomPluginCode, GetCustomPluginParts, SetCustomPluginHole,
    GetCustomPluginScript, SetCustomPluginScript, GetCustomPluginBlocks,
    SetCustomPluginBlocks, AnalyzeCustomPlugin, BuildCustomPlugin,
    TryCustomPlugin,                                  // workshop.cc
    ExportPipelineSo, GenerateHostIntegrationPrompt;  // package.cc

// ---- the manual, the resources and the prompts (manual.cc)

std::string ElementGuide();  // guides.cc; it leads to the next two
std::string ElementLanguage();
std::string ElementCode();
std::string RuntimeGuide();
std::vector<std::string> GuideTopics();  // what get_studio_manual takes

std::string
Briefing();  // what a client needs from the start; the manual has the rest
std::string ResourceList();
std::optional<std::string> resource(
    const Studio& studio, const std::string& uri,
    const Stop& stop);  // nullopt: there is none
std::string PromptList();
std::optional<std::string> prompt(const std::string& name,
                                  const json::Value& arguments);

}  // namespace gps::ai

#endif  // GPS_AI_TOOLS_TABLE_H_
