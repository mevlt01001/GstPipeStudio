// desktop_test.cc – qtui.theme follows a desktop that changes from dark to
// light and back while the program runs, as GNOME tells it: "light" is "no
// wish", then another theme. A portal of the test's own says so.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <map>

#include <QApplication>
#include <QByteArray>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QEventLoop>
#include <QProcess>
#include <QString>
#include <QThread>
#include <QVariant>
#include <QtGlobal>

#include "qtui/motion.h"
#include "qtui/portal.h"
#include "qtui/theme.h"
#include "testing/check.h"

namespace {

constexpr const char* kPath = "/org/freedesktop/portal/desktop";
constexpr const char* kSettings = "org.freedesktop.portal.Settings";
constexpr const char* kLook = "org.freedesktop.appearance";
constexpr const char* kGnome = "org.gnome.desktop.interface";

class Portal : public QDBusVirtualObject {
 public:
  QString introspect(const QString& /*path*/) const override { return ""; }
  bool handleMessage(const QDBusMessage& message,
                     const QDBusConnection& connection) override {
    if (message.member() != "Read") return false;
    const auto it = says.find(message.arguments().at(1).toString());
    if (it == says.end()) {
      return connection.send(message.createErrorReply("x.NotFound", "no"));
    }
    // Wrapped twice, as the real one does.
    return connection.send(message.createReply(QVariant::fromValue(
        QDBusVariant(QVariant::fromValue(QDBusVariant(it->second))))));
  }
  void Say(const char* group, const QString& key, const QVariant& value) {
    says[key] = value;
    QDBusMessage changed =
        QDBusMessage::createSignal(kPath, kSettings, "SettingChanged");
    changed << QString(group) << key
            << QVariant::fromValue(QDBusVariant(value));
    QDBusConnection::sessionBus().send(changed);
  }

  std::map<QString, QVariant> says;
};

bool Becomes(bool dark) {
  for (int i = 0; i < 100 && gps::qtui::IsDark() != dark; ++i) {
    QApplication::processEvents(QEventLoop::AllEvents, 20);
    QThread::msleep(10);
  }
  return gps::qtui::IsDark() == dark;
}

}  // namespace

int main(int argc, char** argv) {
  using gps::qtui::Scheme;
  QProcess daemon;  // a bus of its own: the user's desktop is not asked
  daemon.start("dbus-daemon", {"--session", "--nofork", "--print-address"});
  if (!daemon.waitForStarted() || !daemon.waitForReadyRead()) {
    std::puts("dbus-daemon is not here: nothing was tested");
    return 0;
  }
  qputenv("DBUS_SESSION_BUS_ADDRESS", daemon.readLine().trimmed());
  const QApplication app(argc, argv);
  QDBusConnection bus = QDBusConnection::sessionBus();
  GPS_CHECK(bus.isConnected());

  std::puts("-- no portal: nothing is said, and nobody waits");
  GPS_CHECK(!gps::qtui::DesktopSetting(kLook, "color-scheme").isValid());
  GPS_CHECK(gps::qtui::MayMove());

  Portal portal;
  portal.says = {{"color-scheme", 1U},
                 {"gtk-theme", "Yaru-dark"},
                 {"enable-animations", false}};
  GPS_CHECK(bus.registerVirtualObject(kPath, &portal));
  GPS_CHECK(bus.registerService("org.freedesktop.portal.Desktop"));
  GPS_CHECK(!gps::qtui::MayMove());

  std::puts("-- dark, then light and dark again, while it runs");
  gps::qtui::Apply(Scheme::kSystem);
  GPS_CHECK(gps::qtui::IsDark());
  portal.Say(kLook, "color-scheme", 0U);
  portal.Say(kGnome, "gtk-theme", "Yaru");
  GPS_CHECK(Becomes(false));
  portal.Say(kLook, "color-scheme", 1U);
  GPS_CHECK(Becomes(true));
  portal.Say(kLook, "color-scheme", 2U);  // a desktop that says "light"
  GPS_CHECK(Becomes(false));

  std::puts("-- only a theme that is dark");
  portal.Say(kLook, "color-scheme", 0U);
  portal.Say(kGnome, "gtk-theme", "Adwaita-dark");
  GPS_CHECK(Becomes(true));

  std::puts("-- the user chose light: the desktop is not followed");
  gps::qtui::Apply(Scheme::kLight);
  portal.Say(kLook, "color-scheme", 0U);
  portal.Say(kLook, "color-scheme", 1U);
  GPS_CHECK(!Becomes(true));

  daemon.kill();
  daemon.waitForFinished();
  return gps::testing::Finish("desktop_test");
}
