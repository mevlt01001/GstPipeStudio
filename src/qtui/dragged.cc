// dragged.cc – see dragged.h.
// SPDX-License-Identifier: MIT
#include "qtui/dragged.h"

#include <optional>

#include <QByteArray>
#include <QMimeData>

namespace gps::qtui {
namespace {

const char* const kFactory = "application/x-gps-factory";
const char* const kTemplate = "application/x-gps-template";

}  // namespace

QMimeData* ToMime(const Dragged& dragged) {
  auto* mime = new QMimeData;
  mime->setData(dragged.is_template ? kTemplate : kFactory,
                QByteArray::fromStdString(dragged.name));
  return mime;
}

std::optional<Dragged> DraggedIn(const QMimeData& mime) {
  for (const bool is_template : {false, true}) {
    const char* const format = is_template ? kTemplate : kFactory;
    if (mime.hasFormat(format)) {
      return Dragged{mime.data(format).toStdString(), is_template};
    }
  }
  return std::nullopt;
}

}  // namespace gps::qtui
