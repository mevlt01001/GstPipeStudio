// prompt.h – the questions the studio asks a person.
// Secret: how a question is put (Qt's dialogs). Tests give a Prompt of their
// own, with answers written ahead.
// SPDX-License-Identifier: MIT
#ifndef GPS_QTUI_PROMPT_H_
#define GPS_QTUI_PROMPT_H_

#include <optional>
#include <string>
#include <vector>

class QWidget;

namespace gps::qtui {

enum class SaveAnswer { kSave, kDontSave, kCancel };

// A new custom element: its factory id, its name, the kind it starts as (an
// index into the kinds asked with).
struct ElementAnswer {
  std::string id, name;
  int kind = 0;
};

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
  // text: what will be done; yes: the word on the button that does it.
  virtual bool AskWhether(const std::string& title, const std::string& text,
                          const std::string& yes) = 0;
  // nullopt: cancelled.
  // suggested: what the field holds at first.
  virtual std::optional<std::string> AskName(const std::string& title,
                                             const std::string& label,
                                             const std::string& suggested) = 0;
  virtual std::optional<std::string> AskLines(const std::string& title,
                                              const std::string& label,
                                              const std::string& suggested) = 0;
  virtual std::optional<std::string> AskOpenPath() = 0;  // a .conf
  virtual std::optional<std::string> AskSavePath() = 0;  // may be there
  // A drawing's: .svg or .png; it may be there.
  virtual std::optional<std::string> AskPicturePath(
      const std::string& suggested) = 0;
  virtual std::optional<std::string> AskFolder(const std::string& title) = 0;
  // A new project's folder, which is not there yet: a name, in location or
  // where the answer says.
  virtual std::optional<std::string> AskProject(
      const std::string& location) = 0;
  // proposed: what the fields start with. Taken only with a name and a folder.
  virtual std::optional<PackageAnswer> AskPackage(
      const PackageAnswer& proposed) = 0;
  // kinds: what a new element may start as, by name.
  virtual std::optional<ElementAnswer> AskElement(
      const std::vector<std::string>& kinds) = 0;
  virtual std::optional<std::string> AskChoice(
      const std::string& title, const std::string& label,
      const std::vector<std::string>& choices) = 0;
  // Not a question: the file in the editor the desktop opens it with.
  virtual void ShowFile(const std::string& path) = 0;
  // The same with an address, in the app that takes it.
  virtual void ShowAddress(const std::string& address) = 0;
};

// Qt's dialogs, over parent.
class DialogPrompt : public Prompt {
 public:
  explicit DialogPrompt(QWidget* parent) : parent_(parent) {}

  SaveAnswer AskSave(const std::string& name) override;
  void ShowError(const std::string& text) override;
  bool AskWhether(const std::string& title, const std::string& text,
                  const std::string& yes) override;
  std::optional<std::string> AskName(const std::string& title,
                                     const std::string& label,
                                     const std::string& suggested) override;
  std::optional<std::string> AskLines(const std::string& title,
                                      const std::string& label,
                                      const std::string& suggested) override;
  std::optional<std::string> AskOpenPath() override;
  std::optional<std::string> AskSavePath() override;
  std::optional<std::string> AskPicturePath(
      const std::string& suggested) override;
  std::optional<std::string> AskFolder(const std::string& title) override;
  std::optional<std::string> AskProject(const std::string& location) override;
  std::optional<PackageAnswer> AskPackage(
      const PackageAnswer& proposed) override;
  std::optional<ElementAnswer> AskElement(
      const std::vector<std::string>& kinds) override;
  std::optional<std::string> AskChoice(
      const std::string& title, const std::string& label,
      const std::vector<std::string>& choices) override;
  void ShowFile(const std::string& path) override;
  void ShowAddress(const std::string& address) override;

 private:
  QWidget* parent_;
  std::string folder_;  // where the last file was
};

}  // namespace gps::qtui

#endif  // GPS_QTUI_PROMPT_H_
