// archetype.h – one kind of element as C++; forge.codegen's own part, not its
// face. Each kind is a file of its name; each field is a part's text
// (forge.parts).
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_FORGE_CODEGEN_ARCHETYPE_H_
#define GPS_V3_FORGE_CODEGEN_ARCHETYPE_H_

#include <string>

#include "forge/spec/spec.h"

namespace gps::forge::codegen {

struct ArchetypeCode {
  const char* base;                       // gps_elem's class it derives from
  std::string (*setup)(const Spec&);      // what the definition decides
  std::string (*machinery)(const Spec&);  // the kind's fixed methods
  const char* work_begin;                 // the work's first line
  std::string (*work)(const Spec&);       // where the author begins
};

extern const ArchetypeCode kVideoFilter, kAudioFilter, kTransform, kSource,
    kSink, kGeneral;

}  // namespace gps::forge::codegen

#endif  // GPS_V3_FORGE_CODEGEN_ARCHETYPE_H_
