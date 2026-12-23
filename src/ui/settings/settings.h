// settings.h – the window where the user makes the choices the studio keeps.
// Secret (C70): what there is to choose, and how an AI client that has the
// studio, another studio or none is shown and changed. Every choice is on at
// once; there is no OK. The gate keeps them.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_SETTINGS_SETTINGS_H_
#define GPS_V3_UI_SETTINGS_SETTINGS_H_

#include <map>
#include <string>

#include <QCheckBox>
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>

#include "ai/clients/clients.h"
#include "qtui/theme.h"

namespace gps::ui {

class SettingsDialog : public QDialog {
  Q_OBJECT

 public:
  struct Clients {
    ai::ClientPlaces places = {};
    std::string program = "";  // gps-mcp, a full path; "": it is not here
  };
  // A client on the list: what is said of it and its one button.
  struct Row {
    QLabel* state;
    QPushButton* button;
  };
  // ai: AI clients may work in the window.
  SettingsDialog(qtui::Scheme scheme, bool ai, Clients clients,
                 QWidget* parent);

  QRadioButton* SchemeButton(qtui::Scheme scheme) const {
    return schemes_.at(scheme);
  }
  QCheckBox* AiBox() const { return ai_; }
  const Row& RowOf(const std::string& client) const { return rows_.at(client); }

 signals:
  void SchemeChosen(gps::qtui::Scheme scheme);
  void AiLet(bool on);

 private:
  void Fill();  // the rows, as the clients' files are now
  void Change(const std::string& client);

  Clients clients_;
  std::map<qtui::Scheme, QRadioButton*> schemes_;
  QCheckBox* ai_;
  std::map<std::string, Row> rows_;
  QLabel* said_;  // what the last button did, or why not
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_SETTINGS_SETTINGS_H_
