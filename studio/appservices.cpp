#include "appservices.h"
#include "projecttarget.h"

#include "savetarget.h"

#include <utility>

namespace {

StudioConfig withPluginDir(StudioConfig config) {
    if (config.helpers.pluginsDir.isEmpty()) config.helpers.pluginsDir = config.paths.plugins;
    config.pluginToolchain.helpers = config.helpers;
    return config;
}

}  // namespace

AppServices::AppServices(StudioConfig config, Settings& settings, QObject* parent)
    : AppServices(withPluginDir(std::move(config)), settings, nullptr, parent) {}

AppServices::AppServices(StudioConfig config, Settings& settings, std::unique_ptr<IPluginBuilder> builder,
                         QObject* parent)
    : DocumentContext(parent),
      config_(withPluginDir(std::move(config))),
      settings_(settings),
      catalog_(config_.helpers),
      environment_(config_.helpers, config_.userName),
      library_(templateCatalog_, config_.paths.templates, config_.paths.projectsRegistry()),
      pluginBuilder_(builder ? std::move(builder) : std::make_unique<CMakePluginBuilder>(config_.pluginToolchain)),
      plugins_(registry_, *pluginBuilder_, config_.helpers, config_.paths.plugins),
      view_(settings_),
      exporter_(config_.exportToolchain),
      backups_(config_.paths.backups),
      mcpAudit_(config_.paths.mcpAudit) {
    connect(&catalog_, &FactoryCatalog::ready, &library_, &TemplateLibrary::reload);
    connect(&catalog_, &FactoryCatalog::ready, &plugins_, &PluginLibrary::changed);
    connect(&environment_, &EnvironmentService::checked, this, [this](const StartupResult& r) {
        if (r.state == StartupResult::Ready && !catalog_.loaded()) catalog_.load();  // GStreamer can answer now
        emit environmentChecked(r.state == StartupResult::Ready ? r.statusText()
                                                                : "GStreamer check: the environment is not ready");
    });
}

AgentServices AppServices::agents() {
    return {{catalog_, plugins_, exporter_, config_.helpers},
            [this]() -> std::unique_ptr<McpDocument> { return std::make_unique<Controller>(*this); },
            [this](const QString& source, const QString& text, bool warning) {
                if (warning) diagnosticLog_.warn(LogChannel::Mcp, source, text);
                else diagnosticLog_.info(LogChannel::Mcp, source, text);
            }};
}

void AppServices::describeEnvironment(SupportInfo& info) const { environment_.describe(info); }

std::unique_ptr<ProjectConfTarget> AppServices::projectTarget(const QString& confPath) {
    return std::make_unique<ProjectConfTarget>(confPath, config_.paths.templates, config_.paths.projectsRegistry(),
                                               &settings_);
}

std::unique_ptr<SaveTarget> AppServices::targetFor(const QString& sessionKey) {
    const QString kind = SaveTarget::kindOf(sessionKey), value = SaveTarget::valueOf(sessionKey);
    if (kind == UntitledTarget::kKind && value.toInt() > 0) return std::make_unique<UntitledTarget>(value.toInt());
    if (kind == ProjectConfTarget::kKind && !value.isEmpty()) return projectTarget(value);
    if (auto* found = componentDocuments(kind); found && !value.isEmpty())
        return found->documentTarget(value, IComponentDocuments::DocumentAccess::Restore);
    return nullptr;
}

void AppServices::setPaths(const AppPaths& paths) {
    config_.paths = paths;
    config_.helpers.pluginsDir = paths.plugins;
    if (auto* cmakeBuilder = dynamic_cast<CMakePluginBuilder*>(pluginBuilder_.get()))
        cmakeBuilder->setHelpers(config_.helpers);
    backups_.setDirectory(paths.backups);
    library_.setPaths(paths.templates, paths.projectsRegistry());
    plugins_.setHelpers(config_.helpers);
    plugins_.setDirectory(paths.plugins);
}

void AppServices::setBinDir(const QString& binDir, const QString& gstInspect) {
    config_.helpers.binDir = binDir;
    config_.helpers.gstInspect = gstInspect;
    catalog_.setHelpers(config_.helpers);
    environment_.setHelpers(config_.helpers);
    plugins_.setHelpers(config_.helpers);
    if (auto* cmakeBuilder = dynamic_cast<CMakePluginBuilder*>(pluginBuilder_.get()))
        cmakeBuilder->setHelpers(config_.helpers);
}
