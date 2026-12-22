// explorer.h – the project panel: a folder's pipelines, or the projects to
// open.
// Secret (C37, the drawer): how a project is shown and gone through (its
// pipelines, then its template copies; with none open, the projects known),
// which project is shown (the one of the document in front, until another is
// chosen), and when the folder is read again. What a project is, and what is
// made or removed, is doc.projectfile's.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_EXPLORER_EXPLORER_H_
#define GPS_V3_UI_EXPLORER_EXPLORER_H_

#include <functional>
#include <string>

#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QWidget>

#include "qtui/prompt.h"

class QEvent;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;

namespace gps::ui {

class Explorer : public QWidget {
  Q_OBJECT

 public:
  struct Options {
    std::string projects;  // the user's list (doc::Projects)
    std::string trash;
    std::string location;  // where a first project is proposed
    std::function<bool(const std::string& path)> open;  // in a tab
  };
  Explorer(qtui::Prompt& prompt, Options options);
  Explorer(const Explorer&) = delete;
  Explorer& operator=(const Explorer&) = delete;
  ~Explorer() override;

  // The document in front is this file ("": in none): its project is shown, if
  // it has one, and its row is chosen.
  void Follow(const std::string& file);
  void ShowFolder(const std::string& folder);  // "": the projects known
  void Refresh();                              // read again
  // Asked, then made or found, and shown; a new one's pipeline is opened.
  // false: the question was left, or it could not be.
  bool NewProject();
  bool OpenProject();
  void NewPipeline();
  const std::string& folder() const { return folder_; }
  QListWidget& list() const { return *list_; }

 protected:
  void changeEvent(QEvent* event) override;  // the colours: again
  bool eventFilter(QObject* watched, QEvent* event) override;  // Delete

 signals:
  void OpenWanted(const std::string& path);  // a pipeline, in a tab
  void Said(const std::string& text);

 private:
  void ListProjects();
  void ListFolder();
  void Add(const std::string& path, const QString& name, const QString& what,
           bool accent);
  void Activate(const QListWidgetItem* item);
  void Remove(const QListWidgetItem* item);
  void ShowMenu(const QPoint& at);

  qtui::Prompt& prompt_;
  Options options_;
  std::string folder_;    // shown; "": the projects known
  std::string followed_;  // the document in front
  QLabel* name_;
  QLabel* note_;
  QListWidget* list_;
  QPushButton* first_;   // New Pipeline, or New Project
  QPushButton* second_;  // All Projects, or Open Folder
  QFileSystemWatcher watcher_;
  QTimer settle_;  // a burst of changes is read once
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_EXPLORER_EXPLORER_H_
