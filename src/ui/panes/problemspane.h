// problemspane.h – what is wrong, to read, to go to and to put right.
// Secret: how a problem looks, and that a press on it leads to where it is.
// What is one, and in which words, is doc.problems', or the caller's.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_PANES_PROBLEMSPANE_H_
#define GPS_UI_PANES_PROBLEMSPANE_H_

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <QObject>
#include <QWidget>

#include "doc/problems/problems.h"
#include "doc/remedy/remedy.h"

class QLabel;
class QScrollArea;
class QVBoxLayout;

namespace gps::ui {

class ProblemsPane : public QWidget {
  Q_OBJECT

 public:
  explicit ProblemsPane(QWidget* parent = nullptr);
  ProblemsPane(const ProblemsPane&) = delete;
  ProblemsPane& operator=(const ProblemsPane&) = delete;
  ~ProblemsPane() override;

  struct Entry {
    bool is_error = true;
    std::string where;  // an element, a line; "": it is of all of it
    std::string text;
    std::string more = "";  // smaller, under it
    // Ways out: a word for each, and what it does.
    std::vector<std::pair<std::string, std::function<void()>>> ways = {};
  };
  // otherwise: what is said when there are none. A problem's remedy and its
  // command become ways out.
  void List(std::vector<Entry> entries, const std::string& otherwise);
  void Show(const std::vector<doc::Problem>& problems,
            const std::string& otherwise = "No problems.");
  const std::vector<Entry>& shown() const { return entries_; }
  // Under a list with an error in it stands a way to ask an AI helper.
  void OfferAsking() { asking_ = true; }

 signals:
  void Clicked(int index);                          // an entry with a where
  void ElementClicked(const std::string& element);  // the same, by name
  void RemedyWanted(const doc::Remedy& remedy);
  void Said(const std::string& text);  // for the bar below
  void AskWanted();                    // an AI helper, about what is listed

 private:
  std::vector<Entry> entries_;
  bool asking_ = false;
  QLabel* none_;
  QScrollArea* scroll_;
  QVBoxLayout* rows_;
};

}  // namespace gps::ui

#endif  // GPS_UI_PANES_PROBLEMSPANE_H_
