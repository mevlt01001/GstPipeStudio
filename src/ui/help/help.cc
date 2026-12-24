// help.cc – see help.h.
// SPDX-License-Identifier: MIT
#include "ui/help/help.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>
#include <QtGlobal>

#include "commands/commands.h"
#include "doc/environment/environment.h"
#include "doc/examples/examples.h"
#include "doc/support/support.h"
#include "os/files/files.h"
#include "qtui/words.h"
#include "ui/installrow/installrow.h"

namespace gps::ui {
namespace {

using commands::Command;
using qtui::Q;
using qtui::Title;
using qtui::Words;

constexpr const char* kProject = "https://github.com/mevlt01001/GstPipeStudio";
constexpr const char* kGuide =
    "https://mevlt01001.github.io/GstPipeStudio/guide/";
constexpr int kMark = 64;

// What is done with the mouse has no action to take it from.
constexpr std::pair<const char*, const char*> kMouse[] = {
    {"Link two elements", "Drag from one's output to the other"},
    {"Choose what comes next", "Click an output"},
    {"Select several", "Drag over them, or Ctrl+Click each"},
    {"Zoom", "Ctrl+Wheel"},
    {"Move the view", "Wheel, or drag with the middle button"},
};

// A window over the main one; it goes when it is closed.
struct Sheet {
  QDialog* dialog;
  QVBoxLayout* all;
  QDialogButtonBox* buttons;

  Sheet(QWidget* parent, const char* title, QSize size)
      : dialog(new QDialog(parent)),
        all(new QVBoxLayout(dialog)),
        buttons(new QDialogButtonBox(QDialogButtonBox::Close)) {
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(title);
    dialog->resize(size);
    all->setSpacing(10);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog,
                     &QDialog::reject);
  }
  QPushButton* Button(const char* text) const {
    return buttons->addButton(text, QDialogButtonBox::ActionRole);
  }
  void Open() const {
    all->addWidget(buttons);
    dialog->open();
  }
};

QScrollArea* Scrolled(QWidget* inside) {
  auto* area = new QScrollArea;
  area->setFrameShape(QFrame::NoFrame);
  area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  area->setWidgetResizable(true);
  area->setWidget(inside);
  return area;
}

QListWidget* NamesList(const char* what) {
  auto* list = new QListWidget;
  list->setAccessibleName(what);
  list->ensurePolished();  // a row is as high as the theme says, at once
  return list;
}

QPlainTextEdit* TextShown() {
  auto* text = new QPlainTextEdit;
  text->setReadOnly(true);
  text->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  return text;
}

QString Bare(QString text) { return text.remove('&').remove("…"); }

}  // namespace

Help::Help(From from, Asks asks, const QMenuBar& menus, QWidget* window)
    : QObject(window),
      from_(std::move(from)),
      asks_(std::move(asks)),
      menus_(menus),
      window_(window) {}

void Help::Do(Command command) {
  switch (command) {
    case Command::kGuide:
      Browse(kGuide);
      break;
    case Command::kExample:
      Examples();
      break;
    case Command::kShortcuts:
      Shortcuts();
      break;
    case Command::kMissing:
      Missing();
      break;
    case Command::kReport:
      Report();
      break;
    case Command::kLicenses:
      Licenses();
      break;
    case Command::kAbout:
      About();
      break;
    default:  // the window's
      break;
  }
}

void Help::Browse(const std::string& url) const {
  if (from_.browser) {
    from_.browser(url);
  } else {
    QDesktopServices::openUrl(
        QUrl::fromEncoded(QByteArray::fromStdString(url)));
  }
}

void Help::Examples() {
  const Sheet sheet(window_, "Open an Example", {680, 420});
  const std::vector<doc::Example> all = doc::Examples(from_.examples);
  auto* list = NamesList("Examples");
  for (const doc::Example& e : all) list->addItem(Q(e.title));
  auto* words = Words("");
  words->setAlignment(Qt::AlignTop);
  auto* sides = new QHBoxLayout;
  sides->setSpacing(16);
  sides->addWidget(list, 1);
  sides->addWidget(words, 1);
  sheet.all->addLayout(sides, 1);
  sheet.all->addWidget(Words(all.empty()
                                 ? "No examples were found: they are on the "
                                   "website, with the guide."
                                 : "It opens as a new pipeline of yours. "
                                   "Change it, play it, save it anywhere."));
  auto* open = sheet.buttons->addButton("Open", QDialogButtonBox::AcceptRole);
  open->setDefault(true);
  open->setEnabled(!all.empty());
  connect(list, &QListWidget::currentRowChanged, words, [words, all](int row) {
    if (row < 0) return;
    const doc::Example& e = all[static_cast<std::size_t>(row)];
    std::string text = e.words;
    if (!e.parameters.empty()) text += "\n\nWhat you can set:";
    for (const doc::Example::Parameter& p : e.parameters) {
      text += "\n" + p.name + " – " + p.what;
    }
    words->setText(Q(text));
  });
  const auto take = [this, list, all, dialog = sheet.dialog] {
    const int row = list->currentRow();
    if (row < 0) return;
    dialog->accept();
    emit ExampleWanted(all[static_cast<std::size_t>(row)].path);
  };
  connect(sheet.buttons, &QDialogButtonBox::accepted, this, take);
  connect(list, &QListWidget::itemDoubleClicked, this, take);
  list->setCurrentRow(0);
  sheet.Open();
  list->setFocus();
}

void Help::Shortcuts() {
  const Sheet sheet(window_, "Keyboard Shortcuts", {520, 560});
  auto* keys = new QWidget;
  auto* grid = new QGridLayout(keys);
  grid->setColumnStretch(0, 1);
  grid->setHorizontalSpacing(24);
  const auto row = [grid](const QString& what, const QString& how) {
    const int at = grid->rowCount();
    grid->addWidget(new QLabel(what), at, 0);
    grid->addWidget(new QLabel(how), at, 1);
  };
  const auto title = [grid](const QString& text) {
    const int at = grid->rowCount();
    if (at > 1) grid->setRowMinimumHeight(at, 10);
    grid->addWidget(Title(text), at + 1, 0, 1, 2);
  };
  for (const QAction* top : menus_.actions()) {
    if (top->menu() == nullptr) continue;
    bool first = true;
    for (const QAction* a : top->menu()->actions()) {
      if (a->shortcuts().isEmpty() || !a->isVisible()) continue;
      if (std::exchange(first, false)) title(Bare(top->text()).toUpper());
      QStringList all;
      for (const QKeySequence& k : a->shortcuts()) {
        all.append(k.toString(QKeySequence::NativeText));
      }
      row(Bare(a->text()), all.join("  or  "));
    }
  }
  title("ON THE CANVAS");
  for (const auto& [what, how] : kMouse) row(what, how);
  grid->setRowStretch(grid->rowCount(), 1);
  sheet.all->addWidget(Scrolled(keys));
  sheet.Open();
}

void Help::Missing() {
  const Sheet sheet(window_, "What Is Missing Here?", {600, 420});
  sheet.all->addWidget(Words(Q(asks_.gstreamer())));
  const std::vector<doc::Lack> lacking = asks_.lacking();
  if (lacking.empty()) {
    sheet.all->addWidget(Words("Nothing that most people need is missing."));
    sheet.all->addStretch(1);
  } else {
    auto* inside = new QWidget;
    auto* list = new QVBoxLayout(inside);
    list->setContentsMargins(0, 0, 0, 0);
    list->setSpacing(10);
    list->addWidget(Title("NOT INSTALLED"));
    for (const doc::Lack& lack : lacking) {
      list->addWidget(Words(Q(lack.purpose + "\n" + lack.part.text)));
    }
    list->addStretch(1);
    sheet.all->addWidget(Scrolled(inside), 1);
    sheet.all->addWidget(
        Words("You need them only if you use them. To install them all, type "
              "this in a terminal, then start GstPipeStudio again:"));
    auto* install = new InstallRow;
    sheet.all->addWidget(install);
    install->Show(doc::InstallCommand(lacking));
  }
  sheet.Open();
}

void Help::Report() {
  const Sheet sheet(window_, "Report a Problem", {640, 560});
  doc::SupportInfo info = from_.computer();
  asks_.pipeline(info);
  auto* title = new QLineEdit(Q(info.title));
  title->setPlaceholderText("The run ends after a second");
  title->setAccessibleName("What went wrong");
  auto* action = new QPlainTextEdit(Q(info.action));
  action->setPlaceholderText("I pressed Run. I expected to see the camera.");
  action->setAccessibleName("What you did, and what you expected");
  action->setTabChangesFocus(true);
  action->setMaximumHeight(80);
  auto* report = TextShown();
  report->setAccessibleName("The report");
  sheet.all->addWidget(Title("WHAT WENT WRONG"));
  sheet.all->addWidget(title);
  sheet.all->addWidget(Title("WHAT YOU DID, AND WHAT YOU EXPECTED"));
  sheet.all->addWidget(action);
  sheet.all->addWidget(Title("THE REPORT"));
  sheet.all->addWidget(report, 1);
  sheet.all->addWidget(
      Words("Nothing is sent from here. The button opens GitHub in your "
            "browser with this filled in: read it there, and send it if you "
            "agree. Everyone can read it. Your name, this computer's name and "
            "your home folder's are left out."));
  const auto now = [info, title, action] {
    doc::SupportInfo said = info;
    said.title = title->text().trimmed().toStdString();
    said.action = action->toPlainText().trimmed().toStdString();
    return said;
  };
  const auto show = [now, report] {
    report->setPlainText(Q(doc::ReportBody(now())));
  };
  connect(title, &QLineEdit::textChanged, report, show);
  connect(action, &QPlainTextEdit::textChanged, report, show);
  show();
  auto* go = sheet.Button("Open on GitHub");
  auto* copy = sheet.Button("Copy the Report");
  go->setAutoDefault(false);
  copy->setAutoDefault(false);
  connect(go, &QPushButton::clicked, this,
          [this, now] { Browse(doc::ReportUrl(now())); });
  connect(copy, &QPushButton::clicked, copy, [now, copy] {
    QApplication::clipboard()->setText(Q(doc::ReportBody(now())));
    copy->setText("Copied");
  });
  sheet.Open();
  title->setFocus();
}

void Help::Licenses() {
  const Sheet sheet(window_, "Licences", {760, 560});
  const std::vector<std::string> files = os::FilesIn(from_.licenses, ".txt");
  auto* list = NamesList("Licences");
  for (const std::string& file : files) {
    QString name = Q(file.substr(file.rfind('/') + 1));
    name.chop(4);
    list->addItem(name.replace('-', ' '));
  }
  auto* text = TextShown();
  text->setAccessibleName("The licence");
  connect(list, &QListWidget::currentRowChanged, text, [text, files](int row) {
    if (row < 0) return;
    text->setPlainText(Q(os::ReadFile(files[static_cast<std::size_t>(row)])
                             .value_or("This file cannot be read.")));
  });
  sheet.all->addWidget(
      Words("GstPipeStudio is free software under the MIT licence. It comes "
            "with Qt, which is under the LGPL, version 3: you may put another "
            "build of Qt in its place. GStreamer and its plugins are the "
            "system's, each under its own licence."));
  auto* sides = new QHBoxLayout;
  list->setFixedWidth(180);
  sides->addWidget(list);
  sides->addWidget(text, 1);
  sheet.all->addLayout(sides, 1);
  list->setCurrentRow(0);
  sheet.Open();
}

void Help::About() {
  const Sheet sheet(window_, "About GstPipeStudio", {420, 0});
  const doc::SupportInfo info = from_.computer();
  const QIcon mark = QApplication::windowIcon();
  if (!mark.isNull()) {
    auto* picture = new QLabel;
    picture->setPixmap(
        mark.pixmap(QSize(kMark, kMark), window_->devicePixelRatio()));
    picture->setAlignment(Qt::AlignCenter);
    sheet.all->addWidget(picture);
  }
  auto* name = new QLabel("GstPipeStudio " + Q(info.app));
  QFont large = name->font();
  large.setPointSizeF(large.pointSizeF() * 1.5);
  large.setBold(true);
  name->setFont(large);
  name->setAlignment(Qt::AlignCenter);
  name->setTextInteractionFlags(Qt::TextSelectableByMouse);
  sheet.all->addWidget(name);
  auto* words = Words(
      "Build, check, measure and ship GStreamer pipelines.\n\n"
      "GStreamer " +
      Q(info.gstreamer) + ", Qt " + qVersion() +
      "\nFree software, under the MIT licence");
  words->setAlignment(Qt::AlignCenter);
  sheet.all->addWidget(words);
  sheet.all->addStretch(1);
  connect(sheet.Button("Project Page"), &QPushButton::clicked, this,
          [this] { Browse(kProject); });
  sheet.Open();
}

}  // namespace gps::ui
