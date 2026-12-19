// frame.h – a window without the desktop's title bar: moved by its own bar,
// resized by its edges.
// Secret (C17, with theme.h): how near an edge the mouse must be, and how the
// desktop is asked to move or resize (QWindow's startSystemMove and
// startSystemResize, so it snaps and tiles as a framed window does).
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_QTUI_FRAME_H_
#define GPS_V3_QTUI_FRAME_H_

class QWidget;

namespace gps::qtui {

// No title bar from now on; its edges resize it (not while maximized).
void Frameless(QWidget* window);
// A press on a bar: the desktop moves the bar's window with the mouse.
void MoveWindow(QWidget* bar);
// A double click on a bar: maximized, or back.
void ToggleMaximized(QWidget* bar);

}  // namespace gps::qtui

#endif  // GPS_V3_QTUI_FRAME_H_
