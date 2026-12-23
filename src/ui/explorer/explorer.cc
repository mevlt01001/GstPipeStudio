// explorer.cc – see explorer.h.
// SPDX-License-Identifier: MIT
#include "ui/explorer/explorer.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <QAction>
#include <QEvent>
#include <QFileSystemWatcher>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMenu>
#include <QObject>
#include <QPoint>
#include <QPushButton>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>
#include <QVariant>
#include <QWidget>
#include <Qt>

#include "doc/projectfile/projectfile.h"
#include "os/files/files.h"
#include "qtui/prompt.h"
#include "qtui/rows.h"
#include "qtui/theme.h"

namespace gps::ui {
namespace {

constexpr int kPathRole = Qt::UserRole;
constexpr int kTemplateRole = Qt::UserRole + 1;
constexpr int kSettleMs = 150;

QString Q(const std::string& text) { return QString::fromStdString(text); }

std::string NameOf(const std::string& path) {
  return path.substr(path.rfind('/') + 1);
}

// "cam.conf" as "cam".
QString Bare(const std::string& path) {
  const std::string name = NameOf(path);
  return Q(name.substr(0, name.rfind('.')));
}

std::string PathOf(const QListWidgetItem* item) {
  return item->data(kPathRole).toString().toStdString();
}

}  // namespace

Explorer::Explorer(qtui::Prompt& prompt, Options options)
    : prompt_(prompt),
      options_(std::move(options)),
      name_(new QLabel),
      note_(new QLabel),
      list_(new QListWidget),
      first_(new QPushButton),
      second_(new QPushButton) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(6);
  name_->setObjectName("ProjectName");
  note_->setObjectName("Muted");
  note_->setWordWrap(true);
  layout->addWidget(name_);
  layout->addWidget(note_);
  layout->addWidget(list_, 1);
  layout->addWidget(first_);
  layout->addWidget(second_);
  qtui::UseRows(*list_);
  list_->setMouseTracking(true);
  list_->setContextMenuPolicy(Qt::CustomContextMenu);
  list_->installEventFilter(this);
  connect(list_, &QListWidget::itemActivated, this,
          [this](const QListWidgetItem* item) { Activate(item); });
  connect(list_, &QListWidget::customContextMenuRequested, this,
          [this](const QPoint& at) { ShowMenu(at); });
  connect(first_, &QPushButton::clicked, this, [this] {
    if (folder_.empty()) {
      NewProject();
    } else {
      NewPipeline();
    }
  });
  connect(second_, &QPushButton::clicked, this, [this] {
    if (folder_.empty()) {
      OpenProject();
    } else {
      ShowFolder("");
    }
  });
  settle_.setSingleShot(true);
  settle_.setInterval(kSettleMs);
  connect(&settle_, &QTimer::timeout, this, [this] { Refresh(); });
  connect(&watcher_, &QFileSystemWatcher::directoryChanged, this,
          [this] { settle_.start(); });
  Refresh();
}

Explorer::~Explorer() = default;

void Explorer::changeEvent(QEvent* event) {
  QWidget::changeEvent(event);
  if (qtui::IsSchemeChange(*event)) list_->viewport()->update();
}

bool Explorer::eventFilter(QObject* watched, QEvent* event) {
  if (event->type() == QEvent::KeyPress &&
      static_cast<QKeyEvent*>(event)->key() == Qt::Key_Delete) {
    if (const QListWidgetItem* item = list_->currentItem()) Remove(item);
    return true;
  }
  return QWidget::eventFilter(watched, event);
}

void Explorer::Follow(const std::string& file) {
  if (file == followed_) return;
  followed_ = file;
  if (!file.empty() && doc::ProjectFile::Of(file)) {
    folder_ = os::FolderOf(file);
  }
  Refresh();
}

void Explorer::ShowFolder(const std::string& folder) {
  folder_ = folder;
  Refresh();
}

void Explorer::Refresh() {
  if (!folder_.empty() && !os::IsFolder(folder_)) folder_.clear();  // gone
  if (const QStringList watched = watcher_.directories(); !watched.empty()) {
    watcher_.removePaths(watched);
  }
  list_->clear();
  if (folder_.empty()) {
    ListProjects();
  } else {
    ListFolder();
  }
}

void Explorer::ListProjects() {
  for (const std::string& project : doc::Projects(options_.projects)) {
    const std::string folder = os::FolderOf(project);
    Add(folder, Bare(project), Q(folder), false);
  }
  name_->setText("Projects");
  name_->setToolTip("");
  note_->setText(
      list_->count() == 0
          ? "A project is a folder that keeps the pipelines of one job "
            "together. There is none yet."
          : "Double-click one to see its pipelines.");
  note_->show();
  first_->setText("New Project…");
  second_->setText("Open Folder…");
}

void Explorer::ListFolder() {
  const doc::ProjectContents contents = doc::ContentsOf(folder_);
  const std::string main = doc::ProjectFile::MainConf(folder_);
  for (const std::string& path : contents.pipelines) {
    Add(path, Bare(path), path == main ? "Main pipeline" : "Pipeline", false);
  }
  for (const std::string& path : contents.templates) {
    Add(path, "template " + Bare(path), "This project's copy", true);
    list_->item(list_->count() - 1)->setData(kTemplateRole, true);
  }
  name_->setText(Q(NameOf(folder_)));
  name_->setToolTip(Q(folder_));
  note_->setText("There is no pipeline in it yet.");
  note_->setVisible(contents.pipelines.empty());
  first_->setText("New Pipeline…");
  second_->setText("All Projects");
  watcher_.addPath(Q(folder_));
  if (os::IsFolder(folder_ + "/templates")) {
    watcher_.addPath(Q(folder_ + "/templates"));
  }
}

void Explorer::Add(const std::string& path, const QString& name,
                   const QString& what, bool accent) {
  auto* item = qtui::MakeRow({name, what, accent, false});
  item->setData(kPathRole, Q(path));
  item->setToolTip(Q(path));
  list_->addItem(item);  // the list owns it
  if (path == followed_) list_->setCurrentItem(item);
}

void Explorer::Activate(const QListWidgetItem* item) {
  const std::string path = PathOf(item);  // the list may go
  if (folder_.empty()) {
    ShowFolder(path);
  } else {
    emit OpenWanted(path);
  }
}

void Explorer::Remove(const QListWidgetItem* item) {
  if (folder_.empty()) return;  // a project is not removed from here
  const std::string path = PathOf(item);
  if (item->data(kTemplateRole).toBool()) {
    emit Said("A pipeline of this project uses it");
    return;
  }
  if (options_.open(path)) {
    emit Said("Close the tab of " + NameOf(path) + " first");
    return;
  }
  if (const auto why = doc::RemovePipeline(path, options_.trash)) {
    prompt_.ShowError(*why);
  } else {
    emit Said(NameOf(path) + " is in the trash now");
  }
  Refresh();
}

void Explorer::ShowMenu(const QPoint& at) {
  const QListWidgetItem* item = list_->itemAt(at);
  if (item == nullptr) return;
  auto* menu = new QMenu(this);
  menu->setAttribute(Qt::WA_DeleteOnClose);
  // By its path: the list may be read again while the menu is shown.
  const QString path = item->data(kPathRole).toString();
  const auto with = [this, path](auto does) {
    for (int i = 0; i < list_->count(); ++i) {
      if (list_->item(i)->data(kPathRole).toString() == path) {
        does(list_->item(i));
        return;
      }
    }
  };
  connect(menu->addAction("Open"), &QAction::triggered, this, [this, with] {
    with([this](const QListWidgetItem* i) { Activate(i); });
  });
  if (!folder_.empty() && !item->data(kTemplateRole).toBool()) {
    connect(menu->addAction("Move to Trash"), &QAction::triggered, this,
            [this, with] {
              with([this](const QListWidgetItem* i) { Remove(i); });
            });
  }
  menu->popup(list_->viewport()->mapToGlobal(at));
}

bool Explorer::NewProject() {
  // Beside the last one made.
  const std::vector<std::string> known = doc::Projects(options_.projects);
  const auto folder = prompt_.AskProject(
      known.empty() ? options_.location
                    : os::FolderOf(os::FolderOf(known.back())));
  if (!folder) return false;
  const doc::Made made = doc::NewProject(*folder, options_.projects);
  if (!made.why.empty()) {
    prompt_.ShowError(made.why);
    return false;
  }
  ShowFolder(*folder);
  emit OpenWanted(made.conf);
  return true;
}

bool Explorer::OpenProject() {
  const auto folder = prompt_.AskFolder("Open a project's folder");
  if (!folder) return false;
  const std::string project = doc::ProjectFile::PathFor(*folder);
  if (os::Exists(project)) {
    if (const auto why = doc::RememberProject(options_.projects, project)) {
      emit Said(*why);
    }
  }
  ShowFolder(*folder);
  return true;
}

void Explorer::NewPipeline() {
  const auto name = prompt_.AskName("New pipeline", "Its name", "");
  if (!name) return;
  const doc::Made made = doc::AddPipeline(folder_, *name, options_.projects);
  if (!made.why.empty()) {
    prompt_.ShowError(made.why);
    return;
  }
  Refresh();
  emit OpenWanted(made.conf);
}

}  // namespace gps::ui
