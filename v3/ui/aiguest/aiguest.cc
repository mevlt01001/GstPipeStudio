// aiguest.cc – see aiguest.h.
// SPDX-License-Identifier: MIT
#include "ui/aiguest/aiguest.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include <QApplication>
#include <QCoreApplication>
#include <QObject>
#include <QSocketNotifier>

#include "ai/bridge/bridge.h"
#include "doc/conffile/conffile.h"
#include "doc/session/session.h"
#include "doc/timeline/timeline.h"
#include "model/graph/graph.h"
#include "ui/document/document.h"

namespace gps::ui {
namespace {

using ai::Ask;
using ai::Refusal;
using Kind = ai::Refusal::Kind;

std::string FileOf(const std::string& path) {
  return path.substr(path.rfind('/') + 1);
}

}  // namespace

AiGuest::AiGuest(std::string socket, Window window)
    : window_(std::move(window)),
      host_(std::move(socket), [this](const Ask& ask) { return Answer(ask); }) {
}

AiGuest::~AiGuest() { Stop(); }

std::optional<std::string> AiGuest::Start() {
  if (notifier_) return std::nullopt;
  if (auto why = host_.Listen()) return why;
  notifier_ =
      std::make_unique<QSocketNotifier>(host_.fd(), QSocketNotifier::Read);
  connect(notifier_.get(), &QSocketNotifier::activated, this,
          [this] { host_.Serve(); });
  return std::nullopt;
}

void AiGuest::Stop() {
  notifier_.reset();
  host_.Close();
}

// The process is in it: a window opened later has other documents.
ai::Front AiGuest::Shown() const {
  const Document& d = window_.front();
  const doc::Session& s = d.session();
  return {std::to_string(QCoreApplication::applicationPid()) + "-" +
              std::to_string(d.serial()),
          s.at(), s.path(), doc::WriteConf(s.graph()), s.modified()};
}

ai::Answered AiGuest::Answer(const Ask& ask) {
  if (ask.what == Ask::What::kFront) {
    emit Did(ask.who, "");
    return Shown();
  }
  if (ask.what == Ask::What::kReread) {
    window_.reread();
    return Shown();
  }
  if (QApplication::activeModalWidget() != nullptr) {
    return Refusal{Kind::kNo,
                   "the studio's window waits for the user to answer a "
                   "question; ask them to"};
  }
  if (ask.what == Ask::What::kOpen) {
    window_.open(ask.path);
    if (window_.front().session().path() != ask.path) {
      return Refusal{Kind::kNo, "the window could not open " + ask.path};
    }
    emit Did(ask.who, "opened " + FileOf(ask.path));
    return Shown();
  }
  const ai::Front now = Shown();
  if (ask.id != now.id || ask.at != now.at) {
    return Refusal{Kind::kChanged,
                   "the user changed the document meanwhile: call "
                   "get_pipeline_state, then do this again"};
  }
  return ask.what == Ask::What::kPut ? Put(ask) : Save(ask);
}

ai::Answered AiGuest::Put(const Ask& ask) {
  Document& d = window_.front();
  if (d.running()) {
    return Refusal{Kind::kNo,
                   "the pipeline runs in the studio's window; ask the user to "
                   "press Stop"};
  }
  if (!d.CanChange()) return Refusal{Kind::kBusy, "the studio is busy"};
  auto read = doc::ReadConf(ask.text);
  if (const auto* e = std::get_if<doc::ConfError>(&read)) {
    return Refusal{Kind::kNo, e->text()};
  }
  const auto& graph = std::get<model::Graph>(read);
  const std::string what = doc::Difference(d.session().graph(), graph);
  d.Become(graph);
  emit Did(ask.who, what);
  return Shown();
}

ai::Answered AiGuest::Save(const Ask& ask) {
  Document& d = window_.front();
  if (const auto why = d.SaveTo(ask.path, ask.overwrite)) {
    return Refusal{Kind::kNo, *why};
  }
  emit Did(ask.who, "saved " + FileOf(d.session().path()));
  return Shown();
}

}  // namespace gps::ui
