// table.h – the tables inside ai.tools: each tool and each edit_pipeline
// operation, what it takes and who does it. The check of a call, the schema a
// client gets and the manual are all read from them.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_AI_TOOLS_TABLE_H_
#define GPS_V3_AI_TOOLS_TABLE_H_

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "ai/tools/tools.h"
#include "json/json.h"

namespace gps::ai {

using Stop = std::function<bool()>;

struct Argument {
  enum class Type {
    kText,
    kNumber,
    kFlag,
    kObject,
    kJson,
    kOperations
  };  // Text: a number, true and false are taken too; Object: texts by
      // name; Json: any object, also as a text
  std::string name;
  Type type = Type::kText;
  std::string help = {};  // "": taken and ignored, or another name of one;
                          // nobody is told about it
  bool required = false;
  bool nullable = false;  // null says something; otherwise it is as if the
                          // argument were not given
  std::vector<std::string> one_of = {};
};

struct Answer {
  std::string text;
  bool ok = true;
};
using Run = Answer(const Studio& studio, const json::Value& arguments,
                   const Stop& stop);

struct Tool {
  std::string name, help;
  std::vector<Argument> arguments;
  bool changes;  // the document or files; playing a pipeline may (a filesink)
  Run* run;
};
const std::vector<Tool>& Tools();

struct Editing;
struct Operation {
  std::string name, help;
  std::vector<Argument> arguments;
  std::function<std::optional<std::string>(Editing&, const json::Value&)>
      run;  // why not
};
const std::vector<Operation>& Operations();

// ---- a call

// Why it cannot be one, or nullopt: an argument nobody knows, a missing one, a
// wrong type.
std::optional<std::string> Problem(const std::vector<Argument>& takes,
                                   const json::Value& given);

const json::Value* Given(const json::Value& arguments,
                         const char* name);  // nullptr: not there, or null
std::string Text(const json::Value& arguments,
                 const char* name);  // "" when it is not given
std::string TextOf(const json::Value& value);
double Number(const json::Value& arguments, const char* name, double otherwise);
bool Flag(const json::Value& arguments, const char* name, bool otherwise);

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
    UpdateCustomPluginCode, BuildCustomPlugin,        // workshop.cc
    ExportPipelineSo, GenerateHostIntegrationPrompt;  // package.cc

// ---- the manual, the resources and the prompts (manual.cc)

std::string ElementGuide();  // guides.cc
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

#endif  // GPS_V3_AI_TOOLS_TABLE_H_
