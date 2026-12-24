// mending.cc – see mending.h.
// SPDX-License-Identifier: MIT
#include "doc/mending/mending.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/editrules/editrules.h"
#include "doc/problems/problems.h"
#include "doc/remedy/remedy.h"
#include "doc/session/session.h"
#include "engine/api/api.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"

namespace gps::doc {
namespace {

const PutBehind* PutOf(const Problem& problem) {
  return problem.remedy ? std::get_if<PutBehind>(&*problem.remedy) : nullptr;
}

class Mending {
 public:
  Mending(Session& session, engine::Catalog& catalog,
          const engine::CancelToken& cancel)
      : session_(session), catalog_(catalog), cancel_(cancel) {}

  // Each link once, and none that begins at an element put in: it ends.
  std::variant<Mended, std::string> All() {
    Check();
    while (const auto first = Next()) {
      begun_.insert(first->pad);
      MendLink(*first);
    }
    if (why_not_) return *why_not_;
    return std::move(now_);
  }

 private:
  void Check() {
    const auto checked = session_.Validate(cancel_);
    if (const auto* why = std::get_if<std::string>(&checked)) {
      why_not_ = *why;
    } else {
      now_.left = ProblemsOf(std::get<Validation>(checked));
    }
  }

  std::optional<PutBehind> Next() const {
    if (why_not_ || cancel_.cancelled()) return std::nullopt;
    for (const Problem& p : now_.left) {
      const PutBehind* put = PutOf(p);
      if (put && Fits(*put, session_.graph()) && !begun_.contains(put->pad) &&
          !put_in_.contains(put->pad.element)) {
        return *put;
      }
    }
    return std::nullopt;
  }

  // One link, until nothing is wrong there; else it is as it was. What is
  // asked for a second time did not help the first.
  void MendLink(const PutBehind& first) {
    const Mended before = now_;
    std::set<std::string> here;  // the elements put into it
    std::vector<PutBehind> asked;
    std::optional<PutBehind> next = first;
    while (next && !why_not_ && Put(*next, here)) {
      asked.push_back(*next);
      Check();
      const auto wrong = std::ranges::find_if(now_.left, [&](const Problem& p) {
        return p.is_error && (here.contains(p.element) ||
                              (p.element == first.pad.element &&
                               p.pad == model::PadText(first.pad)));
      });
      if (wrong == now_.left.end()) return;
      next = std::nullopt;
      const PutBehind* put = PutOf(*wrong);
      if (put && std::ranges::none_of(asked, [put](const PutBehind& a) {
            return a.factory == put->factory &&
                   a.before_caps == put->before_caps;
          })) {
        next = *put;
      }
    }
    for (std::size_t i = 0; i < asked.size(); ++i) session_.Undo();
    now_ = before;
  }

  bool Put(const PutBehind& put, std::set<std::string>& here) {
    const auto not_done = session_.Edit([&](model::Graph& graph) {
      Editor editor(graph, catalog_, session_.templates());
      return Do(editor, put);
    });
    if (not_done) return false;
    for (const model::Graph::Link& l : session_.graph().links()) {
      if (l.src != put.pad) continue;
      here.insert(l.sink.element);
      put_in_.insert(l.sink.element);
    }
    now_.made.push_back(WordOf(put));
    return true;
  }

  Session& session_;
  engine::Catalog& catalog_;
  const engine::CancelToken& cancel_;
  Mended now_;
  std::optional<std::string> why_not_;
  std::set<model::SrcPadKey> begun_;
  std::set<std::string> put_in_;
};

}  // namespace

std::variant<Mended, std::string> Mend(Session& session,
                                       engine::Catalog& catalog,
                                       const engine::CancelToken& cancel) {
  return Mending(session, catalog, cancel).All();
}

}  // namespace gps::doc
