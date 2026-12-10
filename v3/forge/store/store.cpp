// store.cpp – see store.h.
#include "forge/store/store.h"

#include <algorithm>
#include <regex>

#include "json/json.h"
#include "os/files/files.h"

namespace gps::forge {
namespace {

const char* const kManifest = "plugin.json";

std::string manifestOf(const Spec& spec) {
    json::Writer out;
    out.beginObject();
    write(out, spec);
    out.end();
    return json::indented(out.str());
}

// Takes one of the store's own keys out of plugin.json: the rest is the definition.
std::optional<json::Value> taken(json::Value& object, const char* key, json::Value::Type type) {
    for (auto member = object.members.begin(); member != object.members.end(); ++member) {
        if (member->first != key || member->second.type != type) continue;
        json::Value value = std::move(member->second);
        object.members.erase(member);
        return value;
    }
    return std::nullopt;
}

std::optional<Entry> entryIn(const std::string& folder) {
    static const std::regex moduleName("libgst[a-zA-Z0-9_]+\\.so");
    const auto text = os::readFile(folder + "/" + kManifest);
    auto object = text ? json::parse(*text) : std::nullopt;
    if (!object) return std::nullopt;
    Entry entry;
    const auto binaryOnly = taken(*object, "binaryOnly", json::Value::Type::Bool);
    const auto module = taken(*object, "module", json::Value::Type::String);
    auto spec = specOf(*object);
    if (!std::holds_alternative<Spec>(spec)) return std::nullopt;
    entry.spec = std::move(std::get<Spec>(spec));
    const std::string& id = entry.spec.id;
    entry.folder = folder;
    entry.binaryOnly = binaryOnly && binaryOnly->boolean;
    entry.module = module ? module->text : moduleFile(id);
    if (!entry.binaryOnly) entry.source = folder + "/" + sourceFile(id);
    const bool itsOwn = folder.substr(folder.find_last_of('/') + 1) == id;
    return itsOwn && std::regex_match(entry.module, moduleName) ? std::optional<Entry>(entry) : std::nullopt;
}

}  // namespace

std::string binaries(const std::string& root) { return root + "/.bin"; }

std::vector<Entry> Store::list() const {
    std::vector<Entry> out;
    for (const std::string& folder : os::foldersIn(root_))
        if (auto entry = entryIn(folder)) out.push_back(std::move(*entry));
    return out;
}

std::optional<Entry> Store::find(const std::string& id) const {
    for (Entry& entry : list())
        if (entry.spec.id == id) return std::move(entry);
    return std::nullopt;
}

std::optional<std::string> Store::text(const std::string& id, const std::string& file) const { return os::readFile(folderOf(id) + "/" + file); }

std::optional<std::string> Store::add(const Spec& spec, const FileTexts& files) {
    if (os::exists(folderOf(spec.id))) return "The factory ID " + spec.id + " is already in use.";
    const std::string module = moduleFile(spec.id);
    for (const Entry& entry : list())
        if (entry.module == module) return "The module name " + module + " is already in use.";
    os::TempFolder staged(".new", root_);
    if (staged.path().empty()) return "Unable to create a folder in " + root_;
    for (const auto& [name, text] : files)
        if (auto why = os::writeFileAtomic(staged.path() + "/" + name, text)) return why;
    if (auto why = os::writeFileAtomic(staged.path() + "/" + kManifest, manifestOf(spec))) return why;
    return staged.keepAs(folderOf(spec.id));
}

std::optional<std::string> Store::replace(const Spec& spec, const FileTexts& files) {
    FileTexts next = files, old;
    next.emplace_back(kManifest, manifestOf(spec));
    auto put = [&](const std::string& name, const std::string& text) { return os::writeFileAtomic(folderOf(spec.id) + "/" + name, text); };
    for (const auto& [name, text] : next) {
        const auto was = this->text(spec.id, name);
        auto why = was ? put(name, text) : "cannot read " + folderOf(spec.id) + "/" + name;
        if (!why) {
            old.emplace_back(name, *was);
            continue;
        }
        for (const auto& [before, bytes] : old)
            if (const auto also = put(before, bytes)) *why += "; " + *also;
        return why;
    }
    return std::nullopt;
}

}  // namespace gps::forge
