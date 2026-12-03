#include "appservices.h"
#include "projecttarget.h"

#include "savetarget.h"

#include <limits>

#include "runtime.h"

namespace {

int positiveMilliseconds(const char* name, int fallback, int maximum = std::numeric_limits<int>::max()) {
    bool valid = false;
    const int value = qEnvironmentVariableIntValue(name, &valid);
    return valid && value > 0 && value <= maximum ? value : fallback;
}

}  // namespace

DocumentTiming AppServices::timingFromEnvironment() {
    DocumentTiming timing;
    timing.validationDebounceMs = positiveMilliseconds("GPS_VALIDATION_DEBOUNCE_MS", timing.validationDebounceMs);
    timing.validationTimeoutMs = positiveMilliseconds("GPS_UPDATE_TIMEOUT_MS", timing.validationTimeoutMs, gps::kMaxTimeoutMs);
    timing.backupDelayMs = positiveMilliseconds("GPS_BACKUP_DELAY_MS", timing.backupDelayMs);
    return timing;
}

AppServices::AppServices(DocumentTiming timing, QObject* parent)
    : AppServices(timing, std::make_unique<CMakePluginBuilder>(CMakePluginBuilder::Options{
          qEnvironmentVariable("GPS_ELEMENT_SDK_DIR"), GPS_ELEMENT_SDK_BUILD_DIR}), parent) {}

AppServices::AppServices(DocumentTiming timing, std::unique_ptr<IPluginBuilder> builder, QObject* parent)
    : DocumentContext(parent), timing_(timing), pluginBuilder_(std::move(builder)), plugins_(registry_, *pluginBuilder_) {
    connect(&catalog_, &FactoryCatalog::ready, &library_, &TemplateLibrary::reload);
    connect(&catalog_, &FactoryCatalog::ready, &plugins_, &PluginLibrary::changed);
    connect(&environment_, &EnvironmentService::checked, this, [this](const StartupResult& r) {
        if (r.state == StartupResult::Ready && !catalog_.loaded()) catalog_.load();  // GStreamer can answer now
        emit environmentChecked(r.state == StartupResult::Ready ? r.statusText() : "GStreamer check: the environment is not ready");
    });
}

AgentServices AppServices::agents() {
    return {{catalog_, plugins_, exporter_},
            [this]() -> std::unique_ptr<McpDocument> { return std::make_unique<Controller>(*this); },
            [this](const QString& source, const QString& text, bool warning) {
                if (warning) diagnosticLog_.warn(LogChannel::Mcp, source, text);
                else diagnosticLog_.info(LogChannel::Mcp, source, text);
            }};
}

void AppServices::describeEnvironment(SupportInfo& info) const { environment_.describe(info); }

std::unique_ptr<SaveTarget> AppServices::targetFor(const QString& sessionKey) {
    const QString kind = SaveTarget::kindOf(sessionKey), value = SaveTarget::valueOf(sessionKey);
    if (kind == UntitledTarget::kKind && value.toInt() > 0) return std::make_unique<UntitledTarget>(value.toInt());
    if (kind == ProjectConfTarget::kKind && !value.isEmpty()) return std::make_unique<ProjectConfTarget>(value);
    if (auto* found = provider(kind); found && !value.isEmpty())
        return found->documentTarget(value, ComponentProvider::DocumentAccess::Restore);
    return nullptr;
}
