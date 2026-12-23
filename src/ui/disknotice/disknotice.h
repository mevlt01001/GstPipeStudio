// disknotice.h – the strip over a document that says its file was changed by
// another program, and asks what to do.
// Secret (C37): when the file is looked at (it changed, the document can take
// a change again), and in which words what doc::Session::CheckDisk found is
// told: a strip while there is something to choose, else a word in passing.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_DISKNOTICE_DISKNOTICE_H_
#define GPS_V3_UI_DISKNOTICE_DISKNOTICE_H_

#include <functional>
#include <string>

#include <QFrame>
#include <QObject>

#include "doc/session/session.h"
#include "qtui/filewatch.h"

class QLabel;
class QPushButton;

namespace gps::ui {

class DiskNotice : public QFrame {
  Q_OBJECT

 public:
  // can_take: the document can be changed now (nothing runs).
  DiskNotice(doc::Session& session, std::function<bool()> can_take);
  DiskNotice(const DiskNotice&) = delete;
  DiskNotice& operator=(const DiskNotice&) = delete;
  ~DiskNotice() override;

  // The document's state changed: it may be in another file, saved, or free
  // to take what waited.
  void Follow();
  void Look();  // at the file, now: also when a save was refused
  QPushButton& take() const { return *take_; }
  QPushButton& keep() const { return *keep_; }

 signals:
  void Taken();    // the document is as the file now
  void Settled();  // it is as it was, but saved or not is another matter
  void Said(const std::string& text);

 private:
  void Ask(const std::string& text, bool can_take_it);

  doc::Session& session_;
  std::function<bool()> can_take_;
  std::string file_;  // followed
  bool waiting_ = false;
  QLabel* text_;
  QPushButton* take_;
  QPushButton* keep_;
  qtui::FileWatch watch_;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_DISKNOTICE_DISKNOTICE_H_
