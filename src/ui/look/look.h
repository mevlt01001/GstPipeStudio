// look.h – which icon and which colour stand for what the rules name.
// Secret: the sign of each kind of element and of each tone; the same in the
// lists, on the canvas, in the bars and in the inspector.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_LOOK_LOOK_H_
#define GPS_UI_LOOK_LOOK_H_

#include <optional>

#include "doc/standing/standing.h"
#include "model/kind/kind.h"
#include "qtui/icons.h"

namespace gps::ui {

struct Look {
  qtui::Icon icon;
  qtui::Ink ink;
};
Look LookOf(model::Kind kind);
std::optional<Look> LookOf(doc::Tone tone);  // none: it needs no sign

}  // namespace gps::ui

#endif  // GPS_UI_LOOK_LOOK_H_
