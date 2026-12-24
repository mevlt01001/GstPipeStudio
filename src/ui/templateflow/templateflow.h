// templateflow.h – what can be done with a kept template, from its menu.
// Secret: which questions each needs, and how the answer is told.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_TEMPLATEFLOW_TEMPLATEFLOW_H_
#define GPS_UI_TEMPLATEFLOW_TEMPLATEFLOW_H_

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <QMenu>
#include <QObject>
#include <QPoint>
#include <QWidget>

namespace gps::qtui {
class Prompt;
}  // namespace gps::qtui

namespace gps::ui {

class TemplateFlow : public QObject {
  Q_OBJECT

 public:
  struct Kept {
    std::vector<std::string> libraries;  // the folders they are in
    std::string trash;                   // where a removed one goes
  };
  struct Hooks {
    std::function<std::string()> folder;  // of the pipeline in front, or ""
    std::function<void(const std::string& path)> open;
    std::function<void(const std::string& text)> say;
    std::function<void()> changed;  // there are others now
  };
  TemplateFlow(QWidget* window, qtui::Prompt& prompt, Kept kept, Hooks hooks);

  // At a place of the screen; it goes when it is closed. The copy a project
  // keeps for its pipelines can only be opened.
  QMenu* ShowMenu(const std::string& name, const QPoint& at);

  void Open(const std::string& name);  // as a document of its own
  void Rename(const std::string& name);
  void Export(const std::string& name);
  void Remove(const std::string& name);

 private:
  bool InLibrary(const std::string& file) const;
  // Its file, or nullopt and it was told.
  std::optional<std::string> FileOf(const std::string& name);
  void Done(const std::optional<std::string>& why, const std::string& text);

  QWidget* window_;
  qtui::Prompt& prompt_;
  Kept kept_;
  Hooks hooks_;
};

}  // namespace gps::ui

#endif  // GPS_UI_TEMPLATEFLOW_TEMPLATEFLOW_H_
