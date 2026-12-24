// motion.cc – see motion.h.
// SPDX-License-Identifier: MIT
#include "qtui/motion.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QString>
#include <QVariant>

namespace gps::qtui {
namespace {

constexpr int kWaitMs = 100;  // it answers in one, or not at all

QVariant Bare(QVariant value) {  // the answer comes wrapped, twice
  while (value.canConvert<QDBusVariant>()) {
    value = value.value<QDBusVariant>().variant();
  }
  return value;
}

}  // namespace

bool MayMove() {
  const QString portal = "org.freedesktop.portal.Desktop";
  const QDBusConnection bus = QDBusConnection::sessionBus();
  // Not started for this: that would take seconds.
  if (!bus.isConnected() ||
      !bus.interface()->isServiceRegistered(portal).value()) {
    return true;
  }
  QDBusMessage ask =
      QDBusMessage::createMethodCall(portal, "/org/freedesktop/portal/desktop",
                                     "org.freedesktop.portal.Settings", "Read");
  ask << QString("org.gnome.desktop.interface") << QString("enable-animations");
  const QDBusMessage answer = bus.call(ask, QDBus::Block, kWaitMs);
  if (answer.type() != QDBusMessage::ReplyMessage ||
      answer.arguments().isEmpty()) {
    return true;
  }
  const QVariant may = Bare(answer.arguments().first());
  return !may.isValid() || may.toBool();
}

}  // namespace gps::qtui
