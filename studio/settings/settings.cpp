// settings.cpp – see settings.h.
#include "settings.h"

#include <QDir>
#include <QFileInfo>
#include <utility>

namespace {
constexpr int kRecentKept = 10;
}  // namespace

Settings::Settings(Data initial, Persist persist) : data_(std::move(initial)), persist_(std::move(persist)) {}

QString Settings::projectsLocation() const {
    if (!data_.projectsLocation.isEmpty()) return data_.projectsLocation;
    return data_.defaultProjectsLocation.isEmpty() ? QDir::home().filePath("workspace/GstPipeStudio")
                                                   : data_.defaultProjectsLocation;
}

void Settings::setProjectsLocation(const QString& folder) {
    data_.projectsLocation = folder;
    save();
}

void Settings::addRecent(const QString& path) {
    const QString file = QFileInfo(path).absoluteFilePath();
    data_.recentFiles.removeAll(file);
    data_.recentFiles.prepend(file);
    data_.recentFiles = data_.recentFiles.mid(0, kRecentKept);
    data_.lastDir = QFileInfo(path).absolutePath();
    save();
}

void Settings::setSession(const Session& session) {
    data_.session = session;
    save();
}

void Settings::setWindow(const QByteArray& geometry, const QByteArray& state) {
    data_.windowGeometry = geometry;
    data_.windowState = state;
    save();
}

void Settings::setLinkRouting(layout::Routing routing) {
    data_.linkRouting = routing;
    save();
}

void Settings::setLightTheme(bool on) {
    data_.lightTheme = on;
    save();
}

void Settings::setAutoAlign(bool on) {
    data_.autoAlign = on;
    save();
}

void Settings::setOnboardingCompleted(bool done) {
    data_.onboardingCompleted = done;
    save();
}

void Settings::clear() {
    const QString defaultProj = data_.defaultProjectsLocation;
    data_ = Data{};
    data_.defaultProjectsLocation = defaultProj;
    save();
}

void Settings::save() {
    if (persist_) persist_(data_);
}
