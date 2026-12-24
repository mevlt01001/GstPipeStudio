// everyday.h – the elements one meets every day, by what one wants to do.
// Secret: which they are, their groups and the order of both (a pipeline's,
// from its beginning to its end), what each does in a few plain words, and
// what else one would type to find it.
// SPDX-License-Identifier: MIT
#ifndef GPS_MODEL_EVERYDAY_EVERYDAY_H_
#define GPS_MODEL_EVERYDAY_EVERYDAY_H_

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "model/catalog/catalog.h"

namespace gps::model {

struct Everyday {
  std::string_view factory;
  std::string_view words;   // "A camera on this computer"
  std::string_view search;  // "webcam usb"
};
struct EverydayGroup {
  std::string_view title;  // "Where it begins"
  std::span<const Everyday> elements;
};

std::span<const EverydayGroup> EverydayGroups();
const Everyday* EverydayOf(std::string_view factory);  // nullptr: it is none

// The groups with what is installed of them; an empty one is left out.
struct InstalledGroup {
  std::string_view title;
  std::vector<const FactoryEntry*> factories;  // of the ones given
};
std::vector<InstalledGroup> EverydayAmong(
    const std::vector<FactoryEntry>& installed);

// Everyday ones before the others, in the order above; the others as given.
void EverydayFirst(std::vector<std::string>& factories);

// What it does, for a line below its name: in plain words, else its long name.
std::string WhatItDoes(const FactoryEntry& factory);

}  // namespace gps::model

#endif  // GPS_MODEL_EVERYDAY_EVERYDAY_H_
