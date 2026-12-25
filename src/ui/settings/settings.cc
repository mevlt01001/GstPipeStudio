// settings.cc – see settings.h.
// SPDX-License-Identifier: MIT
#include "ui/settings/settings.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QString>
#include <QVBoxLayout>

#include "ai/audit/audit.h"
#include "ai/clients/clients.h"
#include "ai/handoff/handoff.h"
#include "qtui/scale.h"
#include "qtui/theme.h"
#include "qtui/words.h"

namespace gps::ui {
namespace {

constexpr int kWidth = 560;
constexpr int kAgainMs = 2000;

using qtui::Q;
using qtui::Title;
using qtui::Words;

}  // namespace

SettingsDialog::SettingsDialog(qtui::Scheme scheme, int scale, bool ai,
                               Clients clients, QWidget* parent)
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

  all->addWidget(Title("SIZE"));
  auto* sizes = new QHBoxLayout;
  scale_ = new QComboBox;
  for (const int percent : qtui::kScales) {
    scale_->addItem(QString::number(percent) + "%", percent);
  }
  ShowScale(scale);
  connect(scale_, &QComboBox::activated, this,
          [this] { emit ScaleChosen(scale_->currentData().toInt()); });
  sizes->addWidget(scale_);
  sizes->addWidget(Words("Of all text and buttons. Or hold Ctrl and turn the "
                         "wheel, anywhere but over the pipeline."),
                   1);
  all->addLayout(sizes);
  all->addSpacing(10);

  all->addWidget(Title("AI HELPERS"));
  all->addWidget(
      Words("An AI app you connect here sees the pipeline you have open, and "
            "can check it, mend it or build one with you."));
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
  came_ = Words("");
  came_->setObjectName("Muted");
  all->addWidget(came_);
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
  Look();
  again_.setInterval(kAgainMs);
  connect(&again_, &QTimer::timeout, this, &SettingsDialog::Look);
  again_.start();
}

void SettingsDialog::ShowScale(int percent) {
  scale_->setCurrentIndex(scale_->findData(percent));
}

void SettingsDialog::Look() {
  const auto visit = clients_.came ? clients_.came() : std::nullopt;
  const bool connected = std::ranges::any_of(
      ai::Clients(clients_.places), [this](const ai::Client& c) {
        return !c.command.empty() && c.command == clients_.program;
      });
  if (visit) {
    came_->setText("Last here: " +
                   (visit->who.empty() ? QString("an AI app") : Q(visit->who)) +
                   ", " +
                   qtui::WhenText(QDateTime::fromSecsSinceEpoch(visit->at),
                                  QDateTime::currentDateTime()));
  } else {
    came_->setText(connected ? "None has come yet. This line tells when one "
                               "does."
                             : "");
  }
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
    said_->setText(
        out ? name + " is disconnected."
        : client == ai::kAppClient
            ? name +
                  " is connected. Now press Ask AI beside a problem, or "
                  "open a new session there and ask about your pipeline."
            : name +
                  " is connected. Start it again, then ask it about the "
                  "pipeline you have open here.");
  }
  Fill();
  Look();
}

}  // namespace gps::ui
