// kinds.h – what each kind's hook is given and how it ends, and the pixel
// formats the language reads: inside forge.script (secret C62).
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_FORGE_SCRIPT_KINDS_H_
#define GPS_V3_FORGE_SCRIPT_KINDS_H_

#include <string_view>

#include "forge/spec/spec.h"

namespace gps::forge::script {

// What a value of the script is.
enum class Type {
  kInt,
  kFloat,
  kBool,
  kText,
  kFrame,
  kPixel,
  kBuffer,
  kRange,
  kPixels,
  kAudio,
  kSample,
  kSamples,
  kObject,
  kObjects,
  // Lists: of nothing known yet, and of each kind of value.
  kList,
  kInts,
  kFloats,
  kBools,
  kTexts,
  kError
};

// What a kind's hook is given and how it ends.
struct HookShape {
  const char* hook;   // "frame"
  Type param;         // what the script's name for it is
  const char* given;  // the C++ parameter: "frame"
  const char* given_type;
  const char* end;      // the C++ that ends the work
  const char* no_drop;  // why `drop` cannot be written; "" when it can
  const char* prelude;  // the C++ before the script's (a source's new buffer)
  const char* index;    // the C++ for b.index; "" when there is none
  const char* example;  // the hook's parameter as written: "(f)"
  const char* event;    // when the hook runs, in words
};

// nullptr for a kind the language does not write.
const HookShape* ShapeOf(Archetype kind);
// Detectors write what they found on pictures that come in.
bool FindsObjects(const HookShape& shape);

// Where a format keeps each channel in a pixel's bytes; -1: it has none.
struct Layout {
  const char* name;
  int r, g, b, a, gray;
};
inline constexpr Layout kLayouts[]{
    {"RGBA", 0, 1, 2, 3, -1},    {"BGRA", 2, 1, 0, 3, -1},
    {"ARGB", 1, 2, 3, 0, -1},    {"ABGR", 3, 2, 1, 0, -1},
    {"RGBx", 0, 1, 2, -1, -1},   {"BGRx", 2, 1, 0, -1, -1},
    {"xRGB", 1, 2, 3, -1, -1},   {"xBGR", 3, 2, 1, -1, -1},
    {"RGB", 0, 1, 2, -1, -1},    {"BGR", 2, 1, 0, -1, -1},
    {"GRAY8", -1, -1, -1, -1, 0}};
inline constexpr const char* kChannels[]{"r", "g", "b", "a", "gray"};

int ChannelIn(const Layout& l, std::string_view channel);
bool IsChannel(std::string_view member);

}  // namespace gps::forge::script

#endif  // GPS_V3_FORGE_SCRIPT_KINDS_H_
