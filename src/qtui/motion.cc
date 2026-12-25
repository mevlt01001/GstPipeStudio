// motion.cc – see motion.h.
// SPDX-License-Identifier: MIT
#include "qtui/motion.h"

#include <QVariant>

#include "qtui/portal.h"

namespace gps::qtui {

bool MayMove() {
  const QVariant may =
      DesktopSetting("org.gnome.desktop.interface", "enable-animations");
  return !may.isValid() || may.toBool();
}

}  // namespace gps::qtui
