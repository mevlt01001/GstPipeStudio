// workshop.cpp – see workshop.h.
#include "forge/workshop/workshop.h"

#include <algorithm>

#include "forge/codegen/codegen.h"
#include "model/catalog/catalog.h"

namespace gps::forge {

std::variant<Entry, std::string> Workshop::entry(const std::string& id) const {
    if (auto found = store_.find(id)) return std::move(*found);
    return "The plugin " + id + " is no longer in the library.";
}

std::variant<Entry, std::string> Workshop::create(const Spec& spec) {
    if (auto why = problem(spec)) return *why;
    const auto known = catalog_.factories();
    if (known.empty()) return std::string("GStreamer's elements could not be listed.");  // the name may be taken
    if (std::any_of(known.begin(), known.end(), [&](const model::FactoryEntry& f) { return f.factory == spec.id; }))
        return "The factory ID " + spec.id + " is already in use.";
    const Files files = generate(spec);
    if (auto why = store_.add(spec, {{sourceFile(spec.id), files.source}, {kCMakeFile, files.cmake}})) return *why;
    return entry(spec.id);
}

std::variant<Entry, std::string> Workshop::update(const std::string& id, const Spec& spec) {
    const auto now = store_.find(id);
    if (!now) return "There is no plugin " + id + ".";
    if (now->binaryOnly) return std::string("This plugin has no editable specification.");
    if (auto why = problem(spec)) return *why;
    if (spec.id != id || resolved(spec) != resolved(now->spec))
        return std::string("The factory ID and resolved C++ base class are fixed after creation.");
    const auto source = store_.text(id, sourceFile(id)), cmake = store_.text(id, kCMakeFile);
    if (!source || !cmake) return "cannot read " + now->folder + "/" + (source ? kCMakeFile : sourceFile(id));
    const auto next = regenerate(spec, {*source, *cmake});
    if (auto* why = std::get_if<std::string>(&next)) return *why;
    const Files& files = std::get<Files>(next);
    if (auto why = store_.replace(spec, {{sourceFile(id), files.source}, {kCMakeFile, files.cmake}})) return *why;
    return entry(id);
}

}  // namespace gps::forge
