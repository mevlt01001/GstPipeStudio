// partsview.h – an element's C++ file, part by part.
// Inside ui.elementstudio. The frozen parts are read, the holes written in.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_ELEMENTSTUDIO_PARTSVIEW_H_
#define GPS_V3_UI_ELEMENTSTUDIO_PARTSVIEW_H_

#include <map>
#include <string>
#include <vector>

#include <QScrollArea>

#include "ui/codeview/codeview.h"
#include "wire/wire.h"

class QFrame;
class QLabel;
class QToolButton;
class QVBoxLayout;
class QWidget;

namespace gps::ui {

class PartsView : public QScrollArea {
  Q_OBJECT

 public:
  // kCards: what each part does, its code when it is open. kFile: the whole
  // file; a part can be folded.
  enum class Look { kCards, kFile };
  explicit PartsView(Look look, QWidget* parent = nullptr);
  PartsView(const PartsView&) = delete;
  PartsView& operator=(const PartsView&) = delete;
  ~PartsView() override;

  // scripted: the work hole is made from a script, so it is only read here.
  // A hole's text that is there already keeps its cursor and its undo.
  void Show(const wire::ElementParts& parts, bool scripted);
  void Open(const std::string& part);                        // and seen
  void Light(const std::string& part, int first, int last);  // its lines
  void SetMarks(const std::map<std::string, std::vector<CodeView::Mark>>& all);
  CodeView* CodeOf(const std::string& part) const;  // nullptr: none
  CodeView* Written() const;  // the hole with the cursor in it, or nullptr

 signals:
  void HoleEdited(const std::string& hole);  // typed in: CodeOf(hole)->Code()
  void LineChosen(const std::string& part, int line);  // of the part

 private:
  struct Row {
    std::string name;
    bool hole = false;
    QFrame* frame;
    QToolButton* title;
    QLabel* what;
    CodeView* code;
  };
  void Make(const wire::ElementParts& parts);
  void SetOpen(const Row& row, bool open);
  const Row* Find(const std::string& part) const;

  Look look_;
  std::vector<Row> rows_;
  QVBoxLayout* column_ = nullptr;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_ELEMENTSTUDIO_PARTSVIEW_H_
