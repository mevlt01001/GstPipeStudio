// codeview.h – an editor for a script or C++.
// Secret (C37, the editor): how code is written and read on the screen: its
// colours, the line numbers, the lit lines, a problem under its words, the
// words offered while typing, and the indent Enter and Tab keep. It knows no
// element.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_CODEVIEW_CODEVIEW_H_
#define GPS_V3_UI_CODEVIEW_CODEVIEW_H_

#include <string>
#include <vector>

#include <QPlainTextEdit>
#include <QSize>
#include <QString>

class QCompleter;
class QEvent;
class QKeyEvent;
class QPaintEvent;
class QResizeEvent;
class QStandardItemModel;
class QWheelEvent;

namespace gps::ui {

class CodeColors;

class CodeView : public QPlainTextEdit {
  Q_OBJECT

 public:
  enum class Language { kScript, kCpp };
  struct Mark {                // a problem, in the view's own lines from 1
    int line = 0, column = 0;  // column 0: the whole line
    bool error = true;
    std::string message;
  };
  struct Word {  // offered while typing
    std::string word, about;
  };

  explicit CodeView(Language language, QWidget* parent = nullptr);
  CodeView(const CodeView&) = delete;
  CodeView& operator=(const CodeView&) = delete;
  ~CodeView() override;

  std::string Code() const;
  // Another text: nothing to undo, no Edited. The same text: nothing.
  void ShowCode(const std::string& code);
  // The text changed for the person, by something else than typing: one step
  // to undo, and Edited.
  void Replace(const std::string& code);

  void SetMarks(const std::vector<Mark>& marks);
  void Light(int first, int last);  // these lines; 0: none
  void SetFirstLine(int number);    // the number of the first line
  void SetWords(const std::vector<Word>& words);
  void SetNames(const std::vector<std::string>& names);  // coloured apart
  void SetDim();  // not the reader's to change: in one quiet colour
  // The cursor at this place, which is then seen; column from 1.
  void GoTo(int line, int column = 1);
  // These lines after the cursor's, indented as what follows it would be.
  void InsertAfterLine(const std::string& lines);
  // Another word in place of the one there.
  void ReplaceWord(int line, int column, const std::string& word);
  // As tall as its text, scrolled by what holds it.
  void SetGrows();

  // For the line numbers' own widget.
  int NumbersWidth() const;
  void PaintNumbers(QPaintEvent* event);

  QSize sizeHint() const override;
  QSize minimumSizeHint() const override;

 signals:
  void Edited();              // by the person
  void LineChosen(int line);  // the cursor's, when it changes

 protected:
  void changeEvent(QEvent* event) override;
  void keyPressEvent(QKeyEvent* event) override;
  void resizeEvent(QResizeEvent* event) override;
  void wheelEvent(QWheelEvent* event) override;
  bool viewportEvent(QEvent* event) override;  // a problem's words

 private:
  void Decorate();  // the lit lines and the marks
  void Offer(bool asked);
  void Take(const QString& word);

  CodeColors* colors_;
  QWidget* numbers_;
  QCompleter* completer_;
  QStandardItemModel* words_;
  std::vector<Mark> marks_;
  int lit_first_ = 0, lit_last_ = 0;
  int first_line_ = 1;
  int line_ = 1;  // the cursor's
  QString text_;  // as it was last: colouring it anew is not an edit
  bool grows_ = false;
  bool showing_ = false;  // ShowCode is at work
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_CODEVIEW_CODEVIEW_H_
