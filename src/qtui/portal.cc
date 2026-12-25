// portal.cc – see portal.h.
// SPDX-License-Identifier: MIT
#include "qtui/portal.h"

#include <utility>

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QObject>
#include <QString>
#include <QVariant>

namespace gps::qtui {
namespace {

constexpr int kWaitMs = 100;  // it answers in one, or not at all
constexpr const char* kPortal = "org.freedesktop.portal.Desktop";
constexpr const char* kPath = "/org/freedesktop/portal/desktop";
constexpr const char* kSettings = "org.freedesktop.portal.Settings";

QVariant Bare(QVariant value) {  // the answer comes wrapped, twice
  while (value.canConvert<QDBusVariant>()) {
    value = value.value<QDBusVariant>().variant();
  }
  return value;
}

}  // namespace

QVariant DesktopSetting(const QString& group, const QString& key) {
  const QDBusConnection bus = QDBusConnection::sessionBus();
  // Not started for this: that would take seconds.
  if (!bus.isConnected() ||
      !bus.interface()->isServiceRegistered(kPortal).value()) {
    return {};
  }
  QDBusMessage ask =
      QDBusMessage::createMethodCall(kPortal, kPath, kSettings, "Read");
  ask << group << key;
  const QDBusMessage answer = bus.call(ask, QDBus::Block, kWaitMs);
  if (answer.type() != QDBusMessage::ReplyMessage ||
      answer.arguments().isEmpty()) {
    return {};
  }
  return Bare(answer.arguments().first());
}

DesktopWatch::DesktopWatch(Changed changed, QObject* parent)
    : QObject(parent), changed_(std::move(changed)) {
  QDBusConnection::sessionBus().connect(
      kPortal, kPath, kSettings, "SettingChanged", this,
      SLOT(Hear(QString, QString, QDBusVariant)));
}

void DesktopWatch::Hear(const QString& group, const QString& key,
                        const QDBusVariant& /*value*/) const {
  changed_(group, key);
}

}  // namespace gps::qtui
