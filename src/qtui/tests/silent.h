// silent.h – a Prompt for tests: a question it is asked fails the test.
// SPDX-License-Identifier: MIT
#ifndef GPS_QTUI_TESTS_SILENT_H_
#define GPS_QTUI_TESTS_SILENT_H_

#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "qtui/prompt.h"
#include "testing/check.h"

namespace gps::testing {

// A test overrides the questions it has an answer to.
struct Silent : qtui::Prompt {
  using Text = std::optional<std::string>;

  std::vector<std::string> errors, shown;

  qtui::SaveAnswer AskSave(const std::string& name) override {
    Unexpected("AskSave " + name);
    return qtui::SaveAnswer::kCancel;
  }
  void ShowError(const std::string& text) override { errors.push_back(text); }
  bool AskWhether(const std::string& title, const std::string&,
                  const std::string&) override {
    Unexpected("AskWhether " + title);
    return false;
  }
  Text AskName(const std::string& title, const std::string&,
               const std::string&) override {
    return Unexpected("AskName " + title);
  }
  Text AskLines(const std::string& title, const std::string&,
                const std::string&) override {
    return Unexpected("AskLines " + title);
  }
  Text AskOpenPath() override { return Unexpected("AskOpenPath"); }
  Text AskSavePath() override { return Unexpected("AskSavePath"); }
  Text AskPicturePath(const std::string&) override {
    return Unexpected("AskPicturePath");
  }
  Text AskFolder(const std::string& title) override {
    return Unexpected("AskFolder " + title);
  }
  Text AskProject(const std::string&) override {
    return Unexpected("AskProject");
  }
  std::optional<qtui::PackageAnswer> AskPackage(
      const qtui::PackageAnswer&) override {
    Unexpected("AskPackage");
    return std::nullopt;
  }
  std::optional<qtui::ElementAnswer> AskElement(
      const std::vector<std::string>&) override {
    Unexpected("AskElement");
    return std::nullopt;
  }
  Text AskChoice(const std::string& title, const std::string&,
                 const std::vector<std::string>&) override {
    return Unexpected("AskChoice " + title);
  }
  void ShowFile(const std::string& path) override { shown.push_back(path); }
  void ShowAddress(const std::string& a) override { shown.push_back(a); }

 private:
  static Text Unexpected(const std::string& question) {
    std::printf("   asked: %s\n", question.c_str());
    GPS_CHECK(false);
    return std::nullopt;
  }
};

}  // namespace gps::testing

#endif  // GPS_QTUI_TESTS_SILENT_H_
