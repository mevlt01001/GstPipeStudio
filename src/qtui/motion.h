// motion.h – whether things on the screen may move.
// Secret: where the desktop keeps the user's wish that they do not (Settings >
// Accessibility), and how it is asked without waiting for it.
// SPDX-License-Identifier: MIT
#ifndef GPS_QTUI_MOTION_H_
#define GPS_QTUI_MOTION_H_

namespace gps::qtui {

// As it is wished now; true when no desktop says.
bool MayMove();

}  // namespace gps::qtui

#endif  // GPS_QTUI_MOTION_H_
