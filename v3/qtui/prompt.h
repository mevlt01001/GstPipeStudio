// prompt.h – the questions the studio asks a person.
// Secret (C17, with theme.h and background.h): how a question is put (Qt's
// dialogs). Tests give a Prompt of their own, with answers written ahead.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_QTUI_PROMPT_H_
#define GPS_V3_QTUI_PROMPT_H_

#include <optional>
#include <string>

class QWidget;

namespace gps::qtui {

enum class SaveAnswer { kSave, kDontSave, kCancel };

// What a pipeline is packaged as, and where (ship.package's Order and
// folder).
struct PackageAnswer {
  std::string name, version, description;
  std::string folder;  // absolute
};

class Prompt {
 public:
  Prompt() = default;
  Prompt(const Prompt&) = delete;
  Prompt& operator=(const Prompt&) = delete;
  virtual ~Prompt() = default;

  // name: the document's; its changes are not saved.
  virtual SaveAnswer AskSave(const std::string& name) = 0;
  virtual void ShowError(const std::string& text) = 0;
  // nullopt: cancelled.
  virtual std::optional<std::string> AskName(const std::string& title,
                                             const std::string& label) = 0;
  virtual std::optional<std::string> AskLines(const std::string& title,
                                              const std::string& label) = 0;
  virtual std::optional<std::string> AskOpenPath() = 0;  // a .conf
  virtual std::optional<std::string> AskSavePath() = 0;  // may be there
  // proposed: what the fields start with. Taken only with a name and a folder.
  virtual std::optional<PackageAnswer> AskPackage(
      const PackageAnswer& proposed) = 0;
};

// Qt's dialogs, over parent.
class DialogPrompt : public Prompt {
 public:
  explicit DialogPrompt(QWidget* parent) : parent_(parent) {}

  SaveAnswer AskSave(const std::string& name) override;
  void ShowError(const std::string& text) override;
  std::optional<std::string> AskName(const std::string& title,
                                     const std::string& label) override;
  std::optional<std::string> AskLines(const std::string& title,
                                      const std::string& label) override;
  std::optional<std::string> AskOpenPath() override;
  std::optional<std::string> AskSavePath() override;
  std::optional<PackageAnswer> AskPackage(
      const PackageAnswer& proposed) override;

 private:
  QWidget* parent_;
  std::string folder_;  // where the last file was
};

}  // namespace gps::qtui

#endif  // GPS_V3_QTUI_PROMPT_H_
