// builtin_tools.cpp – see builtin_tools.h.
#include "builtin_tools.h"

#include <memory>
#include <utility>

#include "catalog_tools.h"
#include "export_tools.h"
#include "pipeline_tools.h"
#include "plugin_tools.h"

namespace {

void addTool(gps::core::ExtensionRegistry<IMcpTool>& registry, std::unique_ptr<IMcpTool> tool) {
    if (!tool) return;
    const std::string id = tool->name().toStdString();
    registry.registerItem(id, std::move(tool));
}

}  // namespace

void registerBuiltinMcpTools(gps::core::ExtensionRegistry<IMcpTool>& registry, const QString& driverManualText) {
    addTool(registry, std::make_unique<GetStudioManualTool>(driverManualText));
    addTool(registry, std::make_unique<SearchElementsTool>());
    addTool(registry, std::make_unique<InspectElementTool>());

    addTool(registry, std::make_unique<GetPipelineStateTool>());
    addTool(registry, std::make_unique<EditPipelineTool>());
    addTool(registry, std::make_unique<ValidatePipelineTool>());
    addTool(registry, std::make_unique<ProbePipelineMetricsTool>());

    addTool(registry, std::make_unique<ListCustomPluginsTool>());
    addTool(registry, std::make_unique<ScaffoldCustomPluginTool>());
    addTool(registry, std::make_unique<UpdateCustomPluginCodeTool>());
    addTool(registry, std::make_unique<BuildCustomPluginTool>());

    addTool(registry, std::make_unique<ExportPipelineSoTool>());
    addTool(registry, std::make_unique<GenerateHostIntegrationPromptTool>());
}
