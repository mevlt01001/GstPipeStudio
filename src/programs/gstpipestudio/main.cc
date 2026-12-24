// main.cc – gstpipestudio: the studio's window, one pipeline at work.
//   gstpipestudio [<pipeline.conf> ...] [--gst-* ...] [Qt's options]
// The window opens even when GStreamer cannot start: it says why, and Retry
// tries again. Exit: 0, 2 usage. It reads arguments and wires the modules; it
// holds no rule.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <string>
#include <vector>

#include <QApplication>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QVariant>

#include "doc/environment/environment.h"
#include "engine/supervisor/supervisor.h"
#include "forge/store/store.h"
#include "gst/base/init.h"
#include "model/catalog/catalog.h"
#include "os/files/files.h"
#include "os/places/places.h"
#include "qtui/theme.h"
#include "ui/window/window.h"

namespace {

namespace doc = gps::doc;
namespace gst = gps::gst;
namespace os = gps::os;

const char* const kUsage =
    "Usage: gstpipestudio [<pipeline.conf> ...]\n\n"
    "Designs, checks and runs GStreamer pipelines, each file in a tab.\n"
    "  -h, --help   This text\n";

}  // namespace

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {  // before Qt, which needs a screen
    const std::string a = argv[i];
    if (a == "-h" || a == "--help") {
      std::fputs(kUsage, stdout);
      return 0;
    }
  }
  std::string init_error;
  gst::Init(&argc, &argv, &init_error);  // its --gst-* options go first
  const QApplication app(argc, argv);    // then Qt's
  std::vector<std::string> paths;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a.starts_with("-")) {
      std::fprintf(stderr, "%s: %s\n%s", argv[0], ("cannot use " + a).c_str(),
                   kUsage);
      return 2;
    }
    paths.push_back(a);
  }

  const os::Places places = os::places();
  // The user's choices: the theme, "system" until one is chosen.
  QSettings settings(QString::fromStdString(places.settings),
                     QSettings::IniFormat);
  const auto scheme =
      gps::qtui::SchemeNamed(
          settings.value("theme", "system").toString().toStdString())
          .value_or(gps::qtui::Scheme::kSystem);
  gps::qtui::Apply(scheme);
  gps::engine::SupervisorEngine engine(
      {places.worker, {gps::forge::Binaries(places.plugins)}});
  // Off the GUI thread, at the start and on Retry.
  auto check = [&engine, &init_error] {
    if (!init_error.empty() && gst::Init(nullptr, nullptr, &init_error)) {
      init_error.clear();
    }
    return doc::Check(init_error, init_error.empty()
                                      ? engine.Version()
                                      : gps::model::VersionInfo{});
  };
  gps::ui::Window window(engine,
                         {places.TemplateLibraries(),
                          {places.package_kit, places.plugins},
                          {places.plugins, places.element_sdk},
                          places.backups,
                          places.projects,
                          places.trash,
                          places.home + "/workspace/GstPipeStudio",
                          places.window,
                          {{places.home, places.agent_plugin},
                           os::Exists(places.mcp) ? places.mcp : ""}},
                         check);
  window.ShowScheme(scheme);
  QObject::connect(&window, &gps::ui::Window::SchemeChosen, &window,
                   [&settings](gps::qtui::Scheme chosen) {
                     settings.setValue(
                         "theme", QString::fromStdString(
                                      std::string(gps::qtui::NameOf(chosen))));
                   });
  std::vector<std::string> recent;
  for (const QString& p : settings.value("recent").toStringList()) {
    recent.push_back(p.toStdString());
  }
  window.ShowRecent(recent);
  QObject::connect(&window, &gps::ui::Window::RecentChanged, &window,
                   [&settings](const std::vector<std::string>& paths) {
                     QStringList list;
                     for (const std::string& p : paths) {
                       list.append(QString::fromStdString(p));
                     }
                     settings.setValue("recent", list);
                   });
  window.LetAi(settings.value("ai", true).toBool());
  QObject::connect(&window, &gps::ui::Window::AiLet, &window,
                   [&settings](bool on) { settings.setValue("ai", on); });
  window.show();
  window.Start();
  for (const std::string& path : paths) window.Open(os::AbsolutePath(path));
  return QApplication::exec();
}
