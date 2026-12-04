// environmentservice.cpp – see environmentservice.h.
#include "environmentservice.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QSysInfo>

#include "buildinfo.h"

namespace {

QString driverVersion() {
    QFile file("/proc/driver/nvidia/version");
    if (!file.open(QIODevice::ReadOnly)) return QString();
    QRegularExpressionMatch m = QRegularExpression("(\\d+\\.\\d+(?:\\.\\d+)?)").match(QString::fromUtf8(file.readLine()));
    return m.hasMatch() ? m.captured(1) : QString();
}

}  // namespace

EnvironmentService::EnvironmentService(const HelperPaths& helpers, QString userName, QObject* parent)
    : QObject(parent), check_(helpers, this), userName_(std::move(userName)) {
    connect(&check_, &StartupCheck::finished, this, &EnvironmentService::checked);
}

void EnvironmentService::check() { check_.start(); }

void EnvironmentService::describe(SupportInfo& info) const {
    info.appVersion = BuildInfo::version() + " (" + BuildInfo::channel() + ", " + BuildInfo::revision() + ")";
    info.os = QSysInfo::prettyProductName();
    info.arch = QSysInfo::currentCpuArchitecture();
    info.qt = qVersion();
    info.driver = driverVersion();
    info.home = QDir::homePath();
    info.user = userName_;
    info.host = QSysInfo::machineHostName();
    const StartupResult& env = result();
    if (env.state == StartupResult::Ready || env.state == StartupResult::TooOld) info.gstreamer = env.version;
    if (env.state == StartupResult::Ready) info.nvidiaElements = env.nvidia ? env.nvidiaElements : 0;
}
