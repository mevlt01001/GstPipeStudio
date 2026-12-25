// portal.h – what the desktop says of the user's settings.
// Secret: that it is asked over the desktop's portal (D-Bus), how its answers
// are wrapped, and that nobody waits for a desktop that has none.
// SPDX-License-Identifier: MIT
#ifndef GPS_QTUI_PORTAL_H_
#define GPS_QTUI_PORTAL_H_

#include <functional>
#include <utility>

#include <QDBusVariant>
#include <QObject>
#include <QString>
#include <QVariant>

namespace gps::qtui {

// As it is now; not valid when no desktop says.
QVariant DesktopSetting(const QString& group, const QString& key);

// changed: after a setting of the desktop did, for as long as this lives.
class DesktopWatch : public QObject {
  Q_OBJECT

 public:
  using Changed = std::function<void(const QString& group, const QString& key)>;
  DesktopWatch(Changed changed, QObject* parent);

 private slots:
  void Hear(const QString& group, const QString& key,
            const QDBusVariant& value) const;

 private:
  Changed changed_;
};

}  // namespace gps::qtui

#endif  // GPS_QTUI_PORTAL_H_
