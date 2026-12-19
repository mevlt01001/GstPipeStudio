// codegen.h – the C++ and CMake text of a custom element, made from its
// definition. Secret (C30): the text: how gps_elem (sdk/element) is used by
// each kind of element, what each frozen part (forge.parts) holds, and where
// the author begins in each hole. A hole is the author's and is never changed;
// a frozen part is always the definition's. Files made before step 11a keep
// v2's marked regions and are changed only inside them.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_FORGE_CODEGEN_CODEGEN_H_
#define GPS_V3_FORGE_CODEGEN_CODEGEN_H_

#include <string>
#include <variant>
#include <vector>

#include "forge/spec/spec.h"

namespace gps::forge {

struct Files {
  std::string source;  // SourceFile(id)
  std::string cmake;   // kCMakeFile
};

Files Generate(const Spec& spec);
// The same files for a changed definition: only the marked regions are new. The
// string says what is wrong with the markers. The id and the kind of element
// must be those the files were made with.
std::variant<Files, std::string> Regenerate(const Spec& spec, const Files& now);

// The field a property's current value is kept in: "prop_my_gain_".
std::string MemberOf(const Property& p);

// The frozen parts of a file that are not what the definition makes: changed
// by hand, or missing. Every one when the file is not in parts.
std::vector<std::string> ChangedFrozen(const Spec& spec,
                                       const std::string& source);

// What the CMake file needs to be built: a CMake package, and what that one
// asks pkg-config for.
constexpr const char* kSdkPackage = "GpsElementSdk";
const std::vector<std::string>& PkgConfigPackages();

}  // namespace gps::forge

#endif  // GPS_V3_FORGE_CODEGEN_CODEGEN_H_
