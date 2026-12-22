// draft.cc – see draft.h.
// SPDX-License-Identifier: MIT
#include "forge/draft/draft.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "forge/parts/parts.h"
#include "forge/script/script.h"
#include "forge/workshop/workshop.h"
#include "wire/wire.h"

namespace gps::forge {
namespace {

// Without its last blank lines: editors differ in them.
std::string_view Ended(std::string_view text) {
  const size_t last = text.find_last_not_of(" \t\r\n");
  return text.substr(0, last == std::string_view::npos ? 0 : last + 1);
}

// What its author wrote in a hole: a script when there is one, as the C++ under
// it is made anew with the definition. nullopt: the file has no such part.
std::optional<std::string> WrittenIn(const std::string& file,
                                     const std::string& hole) {
  const auto read = ReadParts(file);
  const auto* parts = std::get_if<std::vector<Part>>(&read);
  const Part* part = parts == nullptr ? nullptr : Find(*parts, hole);
  if (part == nullptr) return std::nullopt;
  return std::string(Ended(ScriptIn(part->text).value_or(part->text)));
}

}  // namespace

void Draft::Hold(const std::string& hole, const std::string& text) {
  Held& h = held_[hole];
  h.text = text;
  h.script = false;
}

void Draft::HoldScript(const std::string& script) {
  Held& h = held_["work"];
  h.text = script;
  h.script = true;
}

bool Draft::Write() {
  Know();
  bool wrote = false;
  for (auto it = held_.begin(); it != held_.end();) {
    auto& [hole, h] = *it;
    if (h.theirs) {
      h.why = "another program changed " + hole + " in the file";
      ++it;
      continue;
    }
    const bool scripted = workshop_.Script(id_).language == "script";
    if ((hole != "work" || h.script == scripted) &&
        WrittenIn(seen_, hole) == Ended(h.text)) {
      it = held_.erase(it);  // there already
      continue;
    }
    if (h.script) {
      const wire::ElementScript reply = workshop_.SetScript(id_, h.text);
      h.why = reply.status == "ok" ? "" : reply.message;
    } else {
      const auto reply = workshop_.SetHole(id_, hole, h.text);
      const auto* why = std::get_if<std::string>(&reply);
      h.why = why == nullptr ? "" : *why;
    }
    if (h.why.empty()) {
      it = held_.erase(it);
      wrote = true;
    } else {
      ++it;
    }
  }
  if (wrote) Know();
  return wrote;
}

bool Draft::stuck() const {
  return std::any_of(held_.begin(), held_.end(),
                     [](const auto& h) { return !h.second.why.empty(); });
}

bool Draft::Changed() const {
  const auto now = workshop_.source(id_);
  const auto* file = std::get_if<Source>(&now);
  return file != nullptr && file->text != seen_;
}

void Draft::Know() {
  const auto now = workshop_.source(id_);
  const auto* file = std::get_if<Source>(&now);
  if (file == nullptr) return;
  for (auto& [hole, h] : held_) {
    const auto before = WrittenIn(base_, hole),
               after = WrittenIn(file->text, hole);
    if (before && after && *before != *after && *after != Ended(h.text)) {
      h.theirs = true;
    }
  }
  seen_ = file->text;
  if (Broken().empty()) base_ = seen_;
}

void Draft::KeepMine(const std::string& hole) {
  const auto it = held_.find(hole);
  if (it != held_.end()) it->second.theirs = false;
}

void Draft::TakeTheirs(const std::string& hole) { held_.erase(hole); }

std::string Draft::Broken() const {
  if (!HasParts(seen_)) return "";
  const auto read = ReadParts(seen_);
  const auto* why = std::get_if<std::string>(&read);
  return why == nullptr ? "" : *why;
}

}  // namespace gps::forge
