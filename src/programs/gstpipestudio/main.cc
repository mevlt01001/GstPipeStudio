// main.cc – gstpipestudio: the studio's window, one pipeline at work.
//   gstpipestudio [<pipeline.conf> ... | --example] [--gst-* ...] [Qt's
//   options]
// The window opens even when GStreamer cannot start: it says why, and Retry
// tries again. Exit: 0, 2 usage. It reads arguments and wires the modules; it
// holds no rule.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <string>
#include <vector>

#include <QAction>
#include <QApplication>
#include <QIcon>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QtEnvironmentVariables>

#include "commands/commands.h"
#include "doc/environment/environment.h"
#include "doc/known/known.h"
#include "doc/support/support.h"
#include "engine/supervisor/supervisor.h"
#include "forge/store/store.h"
#include "gst/base/init.h"
#include "model/catalog/catalog.h"
#include "os/cli/cli.h"
#include "os/files/files.h"
#include "os/machine/machine.h"
#include "os/places/places.h"
#include "qtui/theme.h"
#include "ui/window/window.h"

namespace {

namespace doc = gps::doc;
namespace gst = gps::gst;
namespace os = gps::os;

const char* const kUsage =
    "Usage: gstpipestudio [<pipeline.conf> ...]\n\n"
    "The window: build a GStreamer pipeline, see what does not fit, play it.\n"
    "Each file opens in a tab.\n\n"
    "  --example    Choose one of the pipelines that come with it\n"
    "  -h, --help   This text\n"
    "  --version    Which version this is\n";

}  // namespace

int main(int argc, char** argv) {
  // Before Qt, which needs a screen.
  if (os::Answered(argc, argv, kUsage, gst::LibraryVersion())) return 0;
  std::string init_error;
  gst::Init(&argc, &argv, &init_error);  // its --gst-* options go first
  // The desktop's own file dialog, and whether it is light or dark, come over
  // its portal; not to the programs this one starts.
  constexpr const char* kTheme = "QT_QPA_PLATFORMTHEME";
  const bool ours = !qEnvironmentVariableIsSet(kTheme);
  if (ours) qputenv(kTheme, "xdgdesktopportal");
  const QApplication app(argc, argv);  // then Qt's
  if (ours) qunsetenv(kTheme);
  QApplication::setWindowIcon(QIcon::fromTheme("gstpipestudio"));
  std::vector<std::string> paths;
  bool example = false;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--example") {
      example = true;
      continue;
    }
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
                           os::Exists(places.mcp) ? places.mcp : ""},
                          {places.examples, places.licenses,
                           [home = places.home] {
                             return doc::ReportFrom(
                                 os::ReadMachine(), os::Version(),
                                 gst::LibraryVersion(), home);
                           }},
                          places.mcp_audit,
                          places.home,
                          doc::KnownFiles(places.known, {places.examples,
                                                         places.templates})},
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
  if (example) window.action(gps::commands::Command::kExample)->trigger();
  return QApplication::exec();
}
