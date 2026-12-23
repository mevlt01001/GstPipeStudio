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
// (`pass`) takes it in its place: the hint a new element begins with goes, a
// note of the author's stays, over it.
BlocksScript PutBlock(std::string_view blocks, const std::string& body,
                      int index, std::string_view block);
// entry: a palette entry's JSON, put as a person means it: a value that can be
// set becomes the step that sets it, and a step that needs a loop over the
// frame's pixels (or the samples) brings it when it is put outside of one; in
// a function, that is given the pixel instead. Pixels are those of the object
// that is walked there, if one is.
BlocksScript PutWord(std::string_view blocks, const std::string& body,
                     int index, std::string_view entry);
BlocksScript TakeBlock(std::string_view blocks, const std::string& statement);
// index: among the body's blocks as they stand now. Not into itself. A step
// that works on a pixel works on the one there is where it comes to, as
// PutWord's do.
BlocksScript MoveBlock(std::string_view blocks, const std::string& statement,
                       const std::string& body, int index);
// text: a value as the script writes it ("p.r + amount"); for a name, a
// note, a text or an operation, that; for a C++ block's "lines", the lines.
// A name at the left edge, or of what is given there, changes where it is used.
BlocksScript ChangeSlot(std::string_view blocks, const std::string& slot,
                        const std::string& text);

}  // namespace gps::forge

#endif  // GPS_V3_FORGE_BLOCKS_EDIT_H_
