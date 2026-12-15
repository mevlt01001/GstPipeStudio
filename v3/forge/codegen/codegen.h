// codegen.h – the C++ and CMake text of a custom element, made from its
// definition. Secret (C30): the text: how gps_elem (sdk/element) is used by
// each kind of element, the marked regions the definition owns. What is outside
// them is the author's and is never changed.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_FORGE_CODEGEN_CODEGEN_H_
#define GPS_V3_FORGE_CODEGEN_CODEGEN_H_

#include <string>
#include <variant>
#include <vector>

#include "forge/spec/spec.h"

namespace gps::forge {

struct Files {
  std::string source;  // sourceFile(id)
  std::string cmake;   // kCMakeFile
};

Files generate(const Spec& spec);
// The same files for a changed definition: only the marked regions are new. The
// string says what is wrong with the markers. The id and the kind of element
// must be those the files were made with.
std::variant<Files, std::string> regenerate(const Spec& spec, const Files& now);

// What the CMake file needs to be built: a CMake package, and what that one
// asks pkg-config for.
constexpr const char* kSdkPackage = "GpsElementSdk";
const std::vector<std::string>& pkgConfigPackages();

}  // namespace gps::forge

#endif  // GPS_V3_FORGE_CODEGEN_CODEGEN_H_
