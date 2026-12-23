// blocks.h – a script shown as Scratch-like blocks, and blocks written back
// as the script.
// Secret (C63): which block each part of a script is (its kind, family, shape
// and words, the slots it holds) and the blocks' JSON, both ways. The script
// stays the truth under the C++: a change made with blocks is a change of the
// script, and so of the C++.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_FORGE_BLOCKS_BLOCKS_H_
#define GPS_V3_FORGE_BLOCKS_BLOCKS_H_

#include <string>
#include <string_view>
#include <vector>

#include "forge/script/script.h"
#include "forge/spec/spec.h"

namespace gps::forge {

struct ScriptBlocks {
  // {"hooks":[{"block":"hook",…,"body":[…]}],"notes":[…]}; "hooks" holds all
  // that stands at the left edge, in its order: also "keep" and "function"
  // blocks. "" when the script cannot be read.
  std::string json;
  std::vector<ScriptProblem> problems;  // why it cannot be read
};
// The script's blocks. Every block says its "block" kind, "family", "shape"
// and "words", the script "line" it stands on, and its slots: a statement's
// values and bodies, a value's parts. A block with slots says its "phrase",
// "set {target} to {value}": {…} is the slot at that JSON pointer from the
// block (an if, a phrase over each body: "phrases"); a value also its
// "script", as a person would write it.
ScriptBlocks BlocksOf(const Spec& spec, std::string_view script);

struct BlocksScript {
  std::string script;  // "" when the blocks are not one
  std::string why;     // "" when they are
};
// The script the blocks are: only "block" and the slots are read, the words
// are not. BlocksOf(spec, ScriptOf(BlocksOf(spec, s).json).script) gives the
// same blocks.
BlocksScript ScriptOf(std::string_view json);

// The blocks this kind's hook can be written with, as a JSON array: each with
// its family, shape, words, script, the line it stands under, and the block.
// A value that can be set also has "set", the step that sets it; a step that
// needs a loop, "wrapped", it in that loop (edit.h's PutWord reads both).
// script: with a block for what this one keeps and each of its functions.
std::string PaletteOf(const Spec& spec, std::string_view script = {});

}  // namespace gps::forge

#endif  // GPS_V3_FORGE_BLOCKS_BLOCKS_H_
