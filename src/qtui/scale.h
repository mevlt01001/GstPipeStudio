// scale.h – how large everything in the program's windows is drawn.
// Secret: the sizes there are to choose from, and how Qt is told of another
// while windows are open: as if they had come to a screen with finer dots. It
// has no public call for that. A window keeps its size on the screen; what is
// in it gets more room, or less.
// SPDX-License-Identifier: MIT
#ifndef GPS_QTUI_SCALE_H_
#define GPS_QTUI_SCALE_H_

#include <array>

namespace gps::qtui {

inline constexpr std::array<int, 8> kScales{80,  90,  100, 110,
                                            125, 150, 175, 200};

int Scale();  // now, in percent
// The nearest of kScales, on every window there is and will be.
void SetScale(int percent);
// The one that is steps larger (less than 0: smaller), or the last there is.
int ScaleFrom(int percent, int steps);

}  // namespace gps::qtui

#endif  // GPS_QTUI_SCALE_H_
