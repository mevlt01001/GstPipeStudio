// edit.h – one block put, taken, moved or changed among a script's blocks.
// Part of the secret C63 (blocks.h): where a block stands in the blocks' JSON.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_FORGE_BLOCKS_EDIT_H_
#define GPS_V3_FORGE_BLOCKS_EDIT_H_

#include <string>
#include <string_view>

#include "forge/blocks/blocks.h"

namespace gps::forge {

// Where: a JSON pointer into the blocks, "/hooks/0/body" (a body),
// "/hooks/0/body/2" (a statement), "/hooks/0/body/2/value" (a slot). Each
// answers the script the blocks then are, or why not. The script may still
// have a wrong name in it: the language says so (CompileScript).

// block: a statement's JSON (the palette's). A body that only does nothing
// (`pass`) takes it in its place.
BlocksScript PutBlock(std::string_view blocks, const std::string& body,
                      int index, std::string_view block);
BlocksScript TakeBlock(std::string_view blocks, const std::string& statement);
// index: among the body's blocks as they stand now. Not into itself.
BlocksScript MoveBlock(std::string_view blocks, const std::string& statement,
                       const std::string& body, int index);
// text: a value as the script writes it ("p.r + amount"); for a name, a
// note, a text or an operation, that; for a C++ block's "lines", the lines.
BlocksScript ChangeSlot(std::string_view blocks, const std::string& slot,
                        const std::string& text);

}  // namespace gps::forge

#endif  // GPS_V3_FORGE_BLOCKS_EDIT_H_
