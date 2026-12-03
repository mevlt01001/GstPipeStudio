#include "appservices.h"
#include "projecttarget.h"

#include "savetarget.h"

AppServices::AppServices(DocumentTiming timing, QObject* parent)
    : AppServices(timing, std::make_unique<CMakePluginBuilder>(CMakePluginBuilder::Options{
          qEnvironmentVariable("GPS_ELEMENT_SDK_DIR"), GPS_ELEMENT_SDK_BUILD_DIR}), parent) {}

AppServices::AppServices(DocumentTiming timing, std::unique_ptr<IPluginBuilder> builder, QObject* parent)
    : DocumentContext(parent), timing_(timing), pluginBuilder_(std::move(builder)), plugins_(registry_, *pluginBuilder_) {
    connect(&catalog_, &FactoryCatalog::ready, &library_, &TemplateLibrary::reload);
    connect(&catalog_, &FactoryCatalog::ready, &plugins_, &PluginLibrary::changed);
    connect(&environment_, &EnvironmentService::checked, this, [this](const StartupResult& r) {
        emit environmentChecked(r.state == StartupResult::Ready ? r.statusText() : "GStreamer check: the environment is not ready");
    });
}

void AppServices::describeEnvironment(SupportInfo& info) const {
    const StartupResult& env = environment_.result();
    if (env.state == StartupResult::Ready || env.state == StartupResult::TooOld) info.gstreamer = env.version;
    if (env.state == StartupResult::Ready) info.nvidiaElements = env.nvidia ? env.nvidiaElements : 0;
}

std::unique_ptr<SaveTarget> AppServices::targetFor(const QString& sessionKey) {
    const QString kind = SaveTarget::kindOf(sessionKey), value = SaveTarget::valueOf(sessionKey);
    if (kind == UntitledTarget::kKind && value.toInt() > 0) return std::make_unique<UntitledTarget>(value.toInt());
    if (kind == ProjectConfTarget::kKind && !value.isEmpty()) return std::make_unique<ProjectConfTarget>(value);
    if (auto* found = provider(kind); found && !value.isEmpty())
        return found->documentTarget(value, ComponentProvider::DocumentAccess::Restore);
    return nullptr;
}
