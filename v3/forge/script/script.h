// script.h – the studio's element language: a Python-like text for a hole of
// an element's C++, checked and turned into that C++.
// Secret (C62): the language: its grammar, the names and types in scope in
// each kind's hook, the checks and their words, the C++ each line becomes,
// and how a script is kept in its hole above that C++.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_FORGE_SCRIPT_SCRIPT_H_
#define GPS_V3_FORGE_SCRIPT_SCRIPT_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "forge/spec/spec.h"

namespace gps::forge {

struct ScriptProblem {
  int line = 0, column = 0;  // in the script, from 1
  std::string severity;      // error|warning
  std::string message;       // for someone new to GStreamer
  std::string fix;           // a sure one ("amount"), or ""
};

struct CompiledScript {
  std::string cpp;  // the work hole's C++; "" when there is an error
  std::vector<std::string> includes;  // headers it needs: "<cmath>"
  std::vector<ScriptProblem> problems;
  bool Ok() const;  // no error
};

// The script of the work hole, for the element of this definition.
CompiledScript CompileScript(const Spec& spec, std::string_view script);

// A hook that does nothing, for this kind; "" for a kind the language does
// not write yet.
std::string StarterScript(const Spec& spec);

// A hole's script, when it was written in the language.
std::optional<std::string> ScriptIn(std::string_view hole);
// A hole that keeps the script above the C++ made from it.
std::string HoleWith(std::string_view script, const std::string& cpp);

}  // namespace gps::forge

#endif  // GPS_V3_FORGE_SCRIPT_SCRIPT_H_
