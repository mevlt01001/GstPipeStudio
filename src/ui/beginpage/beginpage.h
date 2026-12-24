// beginpage.h – what an empty pipeline says: how one begins.
// Secret: its words, and the ways it offers.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_BEGINPAGE_BEGINPAGE_H_
#define GPS_UI_BEGINPAGE_BEGINPAGE_H_

#include <QObject>
#include <QWidget>

namespace gps::ui {

class BeginPage : public QWidget {
  Q_OBJECT

 public:
  explicit BeginPage(QWidget* parent = nullptr);

 signals:
  void TestPictureWanted();  // a pipeline that shows one, to go on from
  void OpenWanted();         // a pipeline there is
  void OwnWanted();          // an element of one's own
};

}  // namespace gps::ui

#endif  // GPS_UI_BEGINPAGE_BEGINPAGE_H_
