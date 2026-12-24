// icons.h – the studio's icons, drawn as lines in the scheme's colours.
// Secret: their drawings, as path data (SVG's), and how one becomes a button's
// icon: sharp at every scale, in the colour of its button's state, other when
// the scheme is another. No picture files, no letters of a font.
// SPDX-License-Identifier: MIT
#ifndef GPS_QTUI_ICONS_H_
#define GPS_QTUI_ICONS_H_

#include <QColor>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QRectF>

namespace gps::qtui {

enum class Icon {
  // What the window has.
  kElements,
  kFolder,
  kHistory,
  kSettings,
  kHelp,
  kUndo,
  kRedo,
  kSearch,
  kChoices,  // what is shown, chosen
  kCheck,
  kDot,  // it runs, or it is not saved
  kRun,
  kStop,
  kProblem,
  kWarning,
  kClose,
  kPlus,
  kMinus,
  kUp,
  kDown,
  kRight,
  kReset,    // back to how it was
  kOutside,  // set from outside
  kPencil,   // yours to change
  kLock,
  kPipeline,  // a file
  kMinimize,
  kMaximize,
  kRestore,
  // What an element is.
  kSource,
  kSink,
  kFilter,
  kCodec,
  kQueue,
  kBranch,
  kAi,
  kSound,
  kOwn,
  kTemplate,
};
inline constexpr double kIconSize = 18;  // as they were drawn

// What an icon is drawn in: a role of the scheme (qtui.theme), looked up when
// it is drawn.
enum class Ink {
  kText,
  kMuted,
  kAccent,
  kLive,
  kWarning,
  kError,
  kOnRun,
  kSink,
  kCodec,
  kNvidia
};
QColor ColorOf(Ink ink);

// Of lines 1.6 wide, unless it is filled, in a square of kIconSize.
QPainterPath PathOf(Icon icon);
void DrawIcon(QPainter& painter, Icon icon, const QRectF& in,
              const QColor& color);
// On a small rounded square: what a row or a box is.
void DrawBadge(QPainter& painter, Icon icon, Ink ink, const QRectF& square);
// A button's: off it has the scheme's `disabled`, checked its accent.
QIcon IconOf(Icon icon, Ink ink = Ink::kText);
QIcon Mark();  // GstPipeStudio's own, on its tile: the same in both schemes

}  // namespace gps::qtui

#endif  // GPS_QTUI_ICONS_H_
