// shareflow.cc – see shareflow.h.
// SPDX-License-Identifier: MIT
#include "ui/shareflow/shareflow.h"

#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <QApplication>
#include <QClipboard>
#include <QString>

#include "commands/commands.h"
#include "doc/launchsyntax/launchsyntax.h"
#include "doc/picture/picture.h"
#include "doc/privacy/privacy.h"
#include "doc/sharelink/sharelink.h"
#include "doc/templates/templates.h"
#include "doc/view/view.h"
#include "model/graph/graph.h"
#include "model/plan/plan.h"
#include "os/files/files.h"

namespace gps::ui {
namespace {

// " Left out: the password in rtspsrc_0's location, …."; "": nothing.
std::string Listed(const char* before, const std::vector<std::string>& what) {
  std::string text;
  for (const std::string& one : what) text += (text.empty() ? "" : ", ") + one;
  return text.empty() ? "" : before + text + ".";
}
std::string LeftOut(const std::vector<std::string>& what) {
  return Listed(" Left out: ", what);
}

void Copy(const std::string& text) {
  QApplication::clipboard()->setText(QString::fromStdString(text));
}

}  // namespace

bool ShareFlow::Do(commands::Command command) {
  switch (command) {
    case commands::Command::kSavePicture:
      SavePicture();
      return true;
    case commands::Command::kCopyLaunch:
      CopyLaunch();
      return true;
    case commands::Command::kCopyLink:
      CopyLink();
      return true;
    default:
      return false;
  }
}

void ShareFlow::SavePicture() {
  const auto path = prompt_.AskPicturePath(hooks_.name() + ".svg");
  if (!path) return;
  if (path->ends_with(".png")) {  // names and formats: nothing private
    if (!hooks_.drawn().save(QString::fromStdString(*path), "PNG")) {
      prompt_.ShowError("Cannot write " + *path);
      return;
    }
    hooks_.say("Saved the picture " + *path);
    return;
  }
  const doc::Shareable shown = doc::WithoutPrivate(session_.graph(), home_);
  if (auto why = os::WriteFileAtomic(
          *path, doc::PictureOf(shown.graph, doc::FlowsOf(session_)))) {
    prompt_.ShowError(*why);
    return;
  }
  hooks_.say("Saved the picture " + *path + "." + LeftOut(shown.taken_out));
}

void ShareFlow::CopyLaunch() {
  const auto plan = session_.Plan();
  if (const auto* why = std::get_if<std::string>(&plan)) {
    prompt_.ShowError(*why);
    return;
  }
  const doc::LaunchText launch = doc::LaunchOf(std::get<model::Plan>(plan));
  Copy(launch.text);
  hooks_.say("Copied the gst-launch-1.0 command: paste it into a terminal." +
             LeftOut(launch.left_out) +
             Listed(" Before you show it to others, take out ",
                    doc::WithoutPrivate(session_.graph(), home_).taken_out));
}

void ShareFlow::CopyLink() {
  // Whoever gets it has none of this user's templates.
  const auto opened = doc::Expand(session_.graph(), session_.templates());
  if (const auto* why = std::get_if<std::string>(&opened)) {
    prompt_.ShowError(*why);
    return;
  }
  const doc::SharedLink link =
      doc::LinkTo(std::get<model::Graph>(opened), home_);
  Copy(link.url);
  hooks_.say("Copied a link that shows the pipeline in a browser. The pipeline "
             "is in the link itself: nothing was sent." +
             LeftOut(link.left_out));
}

}  // namespace gps::ui
