// dragged.h – an element or a template on its way from a list to a canvas.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_QTUI_DRAGGED_H_
#define GPS_V3_QTUI_DRAGGED_H_

#include <optional>
#include <string>

class QMimeData;

namespace gps::qtui {

struct Dragged {
  std::string name;  // the factory's, or the template's
  bool is_template = false;
};
QMimeData* ToMime(const Dragged& dragged);                // the caller's
std::optional<Dragged> DraggedIn(const QMimeData& mime);  // nullopt: no such

}  // namespace gps::qtui

#endif  // GPS_V3_QTUI_DRAGGED_H_
