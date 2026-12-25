// scale.cc – see scale.h.
// SPDX-License-Identifier: MIT
#include "qtui/scale.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <iterator>

#include <QGuiApplication>
#include <QMessageLogContext>
#include <QString>
#include <QWindow>
#include <QtLogging>
#include <private/qhighdpiscaling_p.h>
#include <qpa/qplatformwindow.h>
#include <qpa/qwindowsysteminterface.h>

namespace gps::qtui {
namespace {

int now = 100;

auto Nearest(int percent) {
  return std::ranges::min_element(
      kScales, {}, [percent](int scale) { return std::abs(scale - percent); });
}

// Qt warns that windows are open. They are told, below.
void Silent(QtMsgType /*type*/, const QMessageLogContext& /*from*/,
            const QString& /*text*/) {}

}  // namespace

int Scale() { return now; }

int ScaleFrom(int percent, int steps) {
  const auto at = std::distance(kScales.begin(), Nearest(percent));
  const auto last = std::ssize(kScales) - 1;
  const auto to = std::clamp<std::ptrdiff_t>(at + steps, 0, last);
  return kScales.at(static_cast<std::size_t>(to));
}

void SetScale(int percent) {
  const int scale = *Nearest(percent);
  if (scale == now) return;
  now = scale;
  const QtMessageHandler before = qInstallMessageHandler(Silent);
  QHighDpiScaling::setGlobalFactor(scale / 100.0);
  qInstallMessageHandler(before);
  using Now = QWindowSystemInterface::SynchronousDelivery;
  for (QWindow* window : QGuiApplication::allWindows()) {
    QPlatformWindow* on_screen = window->handle();
    if (!on_screen) continue;
    QWindowSystemInterface::handleWindowDevicePixelRatioChanged<Now>(window);
    if (!window->isTopLevel()) continue;
    on_screen->propagateSizeHints();
    QWindowSystemInterface::handleGeometryChange<Now>(window,
                                                      on_screen->geometry());
  }
}

}  // namespace gps::qtui
