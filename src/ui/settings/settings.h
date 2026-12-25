// settings.h – the window where the user makes the choices the studio keeps.
// Secret: what there is to choose, and how an AI client that has the studio,
// another studio or none is shown and changed. Every choice is on at once;
// there is no OK. The program keeps them.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_SETTINGS_SETTINGS_H_
#define GPS_UI_SETTINGS_SETTINGS_H_

#include <functional>
#include <map>
#include <optional>
#include <string>

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QTimer>

#include "ai/audit/audit.h"
#include "ai/clients/clients.h"
#include "qtui/theme.h"

namespace gps::ui {

class SettingsDialog : public QDialog {
  Q_OBJECT

 public:
  struct Clients {
    ai::ClientPlaces places = {};
    std::string program = "";  // gps-mcp, a full path; "": it is not here
    // When a client last asked for anything; nullopt: none ever did.
    std::function<std::optional<ai::Visit>()> came = nullptr;
  };
  // A client on the list: what is said of it and its one button.
  struct Row {
    QLabel* state;
    QPushButton* button;
  };
  // scale: in percent. ai: AI clients may work in the window.
  SettingsDialog(qtui::Scheme scheme, int scale, bool ai, Clients clients,
                 QWidget* parent);

  QRadioButton* SchemeButton(qtui::Scheme scheme) const {
    return schemes_.at(scheme);
  }
  QComboBox* ScaleBox() const { return scale_; }
  void ShowScale(int percent);  // it was changed elsewhere
  QCheckBox* AiBox() const { return ai_; }
  const Row& RowOf(const std::string& client) const { return rows_.at(client); }
  QLabel* Came() const { return came_; }

 signals:
  void SchemeChosen(gps::qtui::Scheme scheme);
  void ScaleChosen(int percent);
  void AiLet(bool on);

 private:
  void Fill();  // the rows, as the clients' files are now
  void Look();  // whether one has come
  void Change(const std::string& client);

  Clients clients_;
  std::map<qtui::Scheme, QRadioButton*> schemes_;
  QComboBox* scale_;
  QCheckBox* ai_;
  std::map<std::string, Row> rows_;
  QLabel* said_;  // what the last button did, or why not
  QLabel* came_;
  QTimer again_;
};

}  // namespace gps::ui

#endif  // GPS_UI_SETTINGS_SETTINGS_H_
