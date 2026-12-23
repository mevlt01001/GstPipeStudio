// settings.cc – see settings.h.
// SPDX-License-Identifier: MIT
#include "ui/settings/settings.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include <QDialogButtonBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QString>
#include <QVBoxLayout>

#include "ai/clients/clients.h"
#include "qtui/theme.h"

namespace gps::ui {
namespace {

constexpr int kWidth = 560;

QString Q(const std::string& text) { return QString::fromStdString(text); }

QLabel* Title(const QString& text) {
  auto* title = new QLabel(text);
  title->setObjectName("PaneTitle");
  return title;
}

QLabel* Words(const QString& text) {
  auto* words = new QLabel(text);
  words->setWordWrap(true);
  words->setTextFormat(Qt::PlainText);
  return words;
}

}  // namespace

SettingsDialog::SettingsDialog(qtui::Scheme scheme, bool ai, Clients clients,
                               QWidget* parent)
    : QDialog(parent), clients_(std::move(clients)) {
  setWindowTitle("Settings");
  setMinimumWidth(kWidth);
  auto* all = new QVBoxLayout(this);
  all->setSpacing(10);

  all->addWidget(Title("THEME"));
  auto* themes = new QHBoxLayout;
  for (const auto& [s, text] :
       {std::pair{qtui::Scheme::kSystem, "As the desktop"},
        std::pair{qtui::Scheme::kDark, "Dark"},
        std::pair{qtui::Scheme::kLight, "Light"}}) {
    auto* button = new QRadioButton(text);
    button->setChecked(s == scheme);
    connect(button, &QRadioButton::clicked, this,
            [this, s = s] { emit SchemeChosen(s); });
    themes->addWidget(button);
    schemes_[s] = button;
  }
  themes->addStretch(1);
  all->addLayout(themes);
  all->addSpacing(10);

  all->addWidget(Title("AI CLIENTS"));
  all->addWidget(
      Words("An AI client you connect here can design and check pipelines, "
            "and work on the one you have open."));
  auto* grid = new QGridLayout;
  grid->setColumnStretch(1, 1);
  grid->setHorizontalSpacing(16);
  for (const ai::Client& client : ai::Clients(clients_.places)) {
    const int at = grid->rowCount();
    const Row row{Words(""), new QPushButton};
    row.button->setAutoDefault(false);
    connect(row.button, &QPushButton::clicked, this,
            [this, id = client.id] { Change(id); });
    grid->addWidget(new QLabel(Q(client.display_name)), at, 0);
    grid->addWidget(row.state, at, 1);
    grid->addWidget(row.button, at, 2);
    rows_[client.id] = row;
  }
  all->addLayout(grid);
  said_ = Words("");
  all->addWidget(said_);
  ai_ = new QCheckBox("Let them work in this window");
  ai_->setToolTip(
      "Off: they work on a document of their own. Each change they make here "
      "can be undone");
  ai_->setChecked(ai);
  connect(ai_, &QCheckBox::clicked, this, &SettingsDialog::AiLet);
  all->addWidget(ai_);
  all->addStretch(1);

  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  all->addWidget(buttons);
  Fill();
}

void SettingsDialog::Fill() {
  for (const ai::Client& client : ai::Clients(clients_.places)) {
    const Row& row = rows_.at(client.id);
    const bool ours = client.command == clients_.program;
    row.button->setEnabled(true);
    row.button->setToolTip(Q("Changes " + client.config_path));
    if (!client.command.empty() && ours) {
      row.state->setText("Connected");
      row.button->setText("Disconnect");
    } else if (clients_.program.empty()) {
      row.state->setText("gps-mcp, which it needs, is not installed");
      row.button->setText("Connect");
      row.button->setEnabled(false);
    } else if (!client.command.empty()) {
      row.state->setText("Uses another studio: " + Q(client.command));
      row.button->setText("Use this one");
    } else {
      row.state->setText(client.detected ? "Not connected"
                                         : "Not found on this computer");
      row.button->setText("Connect");
      row.button->setEnabled(client.detected);
    }
  }
}

void SettingsDialog::Change(const std::string& client) {
  // As its file is now, not as it was when the row was written.
  const std::vector<ai::Client> all = ai::Clients(clients_.places);
  const auto now = std::ranges::find(all, client, &ai::Client::id);
  const bool out = !now->command.empty() && now->command == clients_.program;
  const auto why = out ? ai::Uninstall(client, clients_.places)
                       : ai::Install(client, clients_.places, clients_.program);
  const QString name = Q(now->display_name);
  if (why) {
    said_->setText(name + " was not changed: " + Q(*why));
  } else {
    said_->setText(out ? name + " is disconnected."
                       : name +
                             " is connected. If it is open, start it again.");
  }
  Fill();
}

}  // namespace gps::ui
