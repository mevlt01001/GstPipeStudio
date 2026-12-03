#include "appservices.h"
#include "projecttarget.h"

#include "savetarget.h"

AppServices::AppServices(DocumentTiming timing, QObject* parent)
    : AppServices(timing, std::make_unique<CMakePluginBuilder>(CMakePluginBuilder::Options{
          qEnvironmentVariable("GPS_ELEMENT_SDK_DIR"), GPS_ELEMENT_SDK_BUILD_DIR}), parent) {}

AppServices::AppServices(DocumentTiming timing, std::unique_ptr<IPluginBuilder> builder, QObject* parent)
    : QObject(parent), timing_(timing), pluginBuilder_(std::move(builder)), plugins_(registry_, *pluginBuilder_) {
    connect(&catalog_, &FactoryCatalog::ready, &library_, &TemplateLibrary::reload);
    connect(&catalog_, &FactoryCatalog::ready, &plugins_, &PluginLibrary::changed);
}

std::unique_ptr<SaveTarget> AppServices::targetFor(const QString& sessionKey) {
    const QString kind = SaveTarget::kindOf(sessionKey), value = SaveTarget::valueOf(sessionKey);
    if (kind == UntitledTarget::kKind && value.toInt() > 0) return std::make_unique<UntitledTarget>(value.toInt());
    if (kind == ProjectConfTarget::kKind && !value.isEmpty()) return std::make_unique<ProjectConfTarget>(value);
    if (auto* found = provider(kind); found && !value.isEmpty())
        return found->documentTarget(value, ComponentProvider::DocumentAccess::Restore);
    return nullptr;
}
