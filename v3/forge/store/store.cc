// store.cc – see store.h.
// SPDX-License-Identifier: MIT
#include "forge/store/store.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <regex>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "forge/spec/spec.h"
#include "json/json.h"
#include "os/files/files.h"

namespace gps::forge {
namespace {

const char* const kManifest = "plugin.json";
const char* const kBinaryOnly = "binaryOnly";
const char* const kModule = "module";
const char* const kRecord = ".build-status.json";
constexpr size_t kOutputKept = 256 * 1024;  // of a build's output, the end

std::string NameOf(const std::string& path) {
  return path.substr(path.find_last_of('/') + 1);
}
bool ModuleNameValid(const std::string& name) {
  static const std::regex kValid("libgst[a-zA-Z0-9_]+\\.so");
  return std::regex_match(name, kValid);
}

// FNV-1a: it tells a change apart, it does not guard against someone who looks
// for the same hash.
class Hash {
 public:
  void add(const std::string& bytes) {
    for (const char c : bytes) {
      value_ = (value_ ^ static_cast<unsigned char>(c)) * 1099511628211ULL;
    }
  }
  std::string text() const {
    std::string out;
    for (int shift = 60; shift >= 0; shift -= 4) {
      out += "0123456789abcdef"[value_ >> shift & 15];
    }
    return out;
  }

 private:
  std::uint64_t value_ = 14695981039346656037ULL;
};
std::string HashOf(const std::string& bytes) {
  Hash hash;
  hash.add(bytes);
  return hash.text();
}
std::string HashOfFile(const std::string& path) {
  const auto bytes = os::ReadFile(path);
  return bytes ? HashOf(*bytes) : "";
}

// ---- plugin.json

struct Manifest {
  Spec spec;
  bool binary_only = false;
  std::string module;
};

std::string TextOf(const Manifest& manifest) {
  json::Writer out;
  out.BeginObject();
  write(out, manifest.spec);
  if (manifest.binary_only) {
    out.key(kBinaryOnly).boolean(true).key(kModule).string(manifest.module);
  }
  out.end();
  return json::indented(out.str());
}

// Takes one of the store's own keys out of the object: the rest is the
// definition.
std::optional<json::Value> taken(json::Value& object, const char* key,
                                 json::Value::Type type) {
  for (auto member = object.members.begin(); member != object.members.end();
       ++member) {
    if (member->first != key || member->second.type != type) continue;
    json::Value value = std::move(member->second);
    object.members.erase(member);
    return value;
  }
  return std::nullopt;
}

std::variant<Manifest, std::string> ManifestIn(const std::string& folder) {
  const std::string path = folder + "/" + kManifest;
  const auto text = os::ReadFile(path);
  if (!text) return "cannot read " + path;
  auto object = json::parse(*text);
  if (!object) return path + " is not valid JSON.";
  Manifest manifest;
  const auto binary_only =
      taken(*object, kBinaryOnly, json::Value::Type::kBool);
  const auto module = taken(*object, kModule, json::Value::Type::kString);
  auto spec = SpecOf(*object);
  if (auto* why = std::get_if<std::string>(&spec)) return *why;
  manifest.spec = std::move(std::get<Spec>(spec));
  manifest.binary_only = binary_only && binary_only->boolean;
  manifest.module = module ? module->text : ModuleFile(manifest.spec.id);
  return manifest;
}

// ---- .build-status.json

Build RecordIn(const std::string& folder) {
  const auto text = os::ReadFile(folder + "/" + kRecord);
  const auto object = text ? json::parse(*text) : std::nullopt;
  auto member = [&](const char* key) {
    const json::Value* v = object ? object->find(key) : nullptr;
    return v && v->type == json::Value::Type::kString ? v->text : std::string();
  };
  return {member("fingerprint"), member("module"), member("error"),
          member("output")};
}

}  // namespace

const char* name(State state) {
  switch (state) {
    case State::kNeedsBuild:
      return "needs-build";
    case State::kBuilt:
      return "built";
    case State::kOutdated:
      return "outdated";
    case State::kFailed:
      return "failed";
  }
  return "";
}
const char* name(Installed installed) {
  switch (installed) {
    case Installed::kNo:
      return "no";
    case Installed::kOld:
      return "old";
    case Installed::kCurrent:
      return "current";
  }
  return "";
}

std::string binaries(const std::string& root) { return root + "/.bin"; }

// ---- what is there

std::optional<Entry> Store::EntryIn(const std::string& folder) const {
  auto read = ManifestIn(folder);
  const auto* manifest = std::get_if<Manifest>(&read);
  if (!manifest || manifest->spec.id != NameOf(folder) ||
      !ModuleNameValid(manifest->module)) {
    return std::nullopt;
  }
  const std::string& id = manifest->spec.id;
  const Build build = RecordIn(folder);
  const std::string installed = binaries(root_) + "/" + manifest->module;
  Entry e;
  e.spec = manifest->spec;
  e.folder = folder;
  e.module = manifest->module;
  e.binary_only = manifest->binary_only;
  e.error = build.error;
  if (e.binary_only) {
    if (os::exists(installed)) {
      e.state = State::kBuilt, e.installed = Installed::kCurrent;
    }
    return e;
  }
  e.source = folder + "/" + SourceFile(id);
  if (os::exists(installed)) {
    e.installed = HashOfFile(installed) == build.module ? Installed::kCurrent
                                                        : Installed::kOld;
  }
  if (!build.error.empty()) {
    e.state = State::kFailed;
  } else if (build.fingerprint.empty()) {
    e.state = State::kNeedsBuild;
  } else {
    e.state = build.fingerprint == fingerprint(id) && !build.module.empty() &&
                      build.module == ModuleHash(id)
                  ? State::kBuilt
                  : State::kOutdated;
  }
  return e;
}

std::vector<Entry> Store::list() const {
  std::vector<Entry> out;
  for (const std::string& folder : os::FoldersIn(root_)) {
    if (auto entry = EntryIn(folder)) out.push_back(std::move(*entry));
  }
  return out;
}

std::optional<Entry> Store::find(const std::string& id) const {
  for (const std::string& folder : os::FoldersIn(root_)) {
    if (NameOf(folder) == id) return EntryIn(folder);
  }
  return std::nullopt;
}

std::map<std::string, std::string> Store::InstalledModules() const {
  std::map<std::string, std::string> out;
  for (const Entry& e : list()) {
    if (e.installed != Installed::kNo) {
      out[e.spec.id] = binaries(root_) + "/" + e.module;
    }
  }
  return out;
}

std::optional<std::string> Store::text(const std::string& id,
                                       const std::string& file) const {
  return os::ReadFile(FolderOf(id) + "/" + file);
}

bool Store::ModuleTaken(const std::string& module) const {
  const auto all = list();
  return std::any_of(all.begin(), all.end(),
                     [&](const Entry& e) { return e.module == module; });
}

// ---- making and changing

// Makes an element's folder beside its place, fill(folder) puts its files in,
// then puts it there. module: "" when its source makes it.
template <class Fill>
std::optional<std::string> Store::make(const Spec& spec,
                                       const std::string& module, Fill fill) {
  if (os::exists(FolderOf(spec.id))) {
    return "The factory ID " + spec.id + " is already in use.";
  }
  if (module.empty() && ModuleTaken(ModuleFile(spec.id))) {
    return "The module name " + ModuleFile(spec.id) + " is already in use.";
  }
  os::TempFolder staged(".new", root_);
  if (staged.path().empty()) return "Unable to create a folder in " + root_;
  if (auto why = fill(staged.path())) return why;
  if (auto why = os::WriteFileAtomic(staged.path() + "/" + kManifest,
                                     TextOf({spec, !module.empty(), module}))) {
    return why;
  }
  return staged.KeepAs(FolderOf(spec.id));
}

std::optional<std::string> Store::add(const Spec& spec,
                                      const FileTexts& files) {
  return make(
      spec, "", [&](const std::string& folder) -> std::optional<std::string> {
        for (const auto& [file, text] : files) {
          if (auto why = os::WriteFileAtomic(folder + "/" + file, text)) {
            return why;
          }
        }
        return std::nullopt;
      });
}

std::optional<std::string> Store::SetText(const std::string& id,
                                          const std::string& file,
                                          const std::string& text) {
  return os::WriteFileAtomic(FolderOf(id) + "/" + file, text);
}

std::optional<std::string> Store::replace(const Spec& spec,
                                          const FileTexts& files) {
  FileTexts next = files, old;
  next.emplace_back(kManifest, TextOf({spec, false, ""}));
  auto put = [&](const std::string& file, const std::string& text) {
    return SetText(spec.id, file, text);
  };
  for (const auto& [file, text] : next) {
    const auto was = this->text(spec.id, file);
    auto why =
        was ? put(file, text) : "cannot read " + FolderOf(spec.id) + "/" + file;
    if (!why) {
      old.emplace_back(file, *was);
      continue;
    }
    for (const auto& [before, bytes] : old) {
      if (const auto also = put(before, bytes)) *why += "; " + *also;
    }
    return why;
  }
  return std::nullopt;
}

// ---- building

std::string Store::BuildFolder(const std::string& id) const {
  return FolderOf(id) + "/build";
}
std::string Store::BuiltModule(const std::string& id) const {
  return BuildFolder(id) + "/" + ModuleFile(id);
}
std::string Store::ModuleHash(const std::string& id) const {
  return HashOfFile(BuiltModule(id));
}

// The paths of an element's own files: not what a build made.
static std::vector<std::string> sources(const os::Tree& tree) {
  std::vector<std::string> out;
  for (const std::string& path : tree.files) {
    if (path.rfind("build/", 0) != 0) out.push_back(path);
  }
  return out;
}

std::string Store::fingerprint(const std::string& id) const {
  Hash hash;
  const auto tree = os::TreeOf(FolderOf(id));
  if (!tree) return "";
  const auto files = sources(*tree);
  for (const std::string& path : files) {
    const auto bytes = text(id, path);
    if (!bytes) return "";
    hash.add(path + '\0' + std::to_string(bytes->size()) + '\0' + *bytes);
  }
  return files.empty() ? "" : hash.text();
}

std::optional<std::string> Store::record(const std::string& id,
                                         const Build& build) {
  json::Writer out;
  out.BeginObject();
  out.key("fingerprint")
      .string(build.fingerprint)
      .key("module")
      .string(build.module)
      .key("error")
      .string(build.error);
  out.key("output").string(
      build.output.size() > kOutputKept
          ? build.output.substr(build.output.size() - kOutputKept)
          : build.output);
  out.end();
  return os::WriteFileAtomic(FolderOf(id) + "/" + kRecord,
                             json::indented(out.str()));
}

std::optional<std::string> Store::publish(const std::string& id) {
  const auto entry = find(id);
  const auto bytes = os::ReadFile(BuiltModule(id));
  // The bytes that are written are those that were verified, whatever happens
  // to the file meanwhile.
  if (!entry || entry->state != State::kBuilt || !bytes ||
      HashOf(*bytes) != RecordIn(entry->folder).module) {
    return "Build " + id + " before installing it.";
  }
  return install(entry->module, *bytes);
}

// A program that has the old module open goes on with it. GStreamer's registry
// knows a file by its size and the second it was written in: a new one in the
// same second would be taken for the old one.
std::optional<std::string> Store::install(const std::string& module,
                                          const std::string& bytes) {
  const std::string path = binaries(root_) + "/" + module;
  const std::int64_t before = os::WrittenAt(path);
  if (auto why = os::WriteFileAtomic(path, bytes)) {
    return "Unable to install plugin module: " + *why;
  }
  if (os::WrittenAt(path) <= before) os::SetWrittenAt(path, before + 1);
  return std::nullopt;
}

// ---- from elsewhere

std::variant<Spec, std::string> Store::DefinitionIn(
    const std::string& folder) const {
  const auto read = ManifestIn(folder);
  if (auto* why = std::get_if<std::string>(&read)) return *why;
  const auto& manifest = std::get<Manifest>(read);
  if (manifest.binary_only ||
      !os::exists(folder + "/" + SourceFile(manifest.spec.id)) ||
      !os::exists(folder + "/" + kCMakeFile)) {
    return std::string(
        "Choose a plugin source folder with its manifest, CMakeLists.txt and "
        "C++ file.");
  }
  return manifest.spec;
}

std::optional<std::string> Store::AddFolder(const Spec& spec,
                                            const std::string& folder) {
  const auto tree = os::TreeOf(folder);
  if (!tree) return "cannot read " + folder;
  if (!tree->links.empty()) {
    return "Plugin exports and imports require regular files: " + folder + "/" +
           tree->links.front();
  }
  return make(
      spec, "", [&](const std::string& made) -> std::optional<std::string> {
        for (const std::string& path : sources(*tree)) {
          if (auto why = os::CopyFile(folder + "/" + path, made + "/" + path)) {
            return why;
          }
        }
        return std::nullopt;
      });
}

std::optional<std::string> Store::ModuleProblem(const std::string& file) const {
  const std::string module = NameOf(file);
  if (!ModuleNameValid(module)) {
    return "Choose a GStreamer module named libgst<name>.so.";
  }
  if (os::exists(binaries(root_) + "/" + module) || ModuleTaken(module)) {
    return "A module named " + module + " already exists.";
  }
  return std::nullopt;
}

std::optional<std::string> Store::AddModule(const std::vector<Spec>& specs,
                                            const std::string& file) {
  if (auto why = ModuleProblem(file)) return why;
  const auto bytes = os::ReadFile(file);
  if (!bytes) return "cannot read " + file;
  std::optional<std::string> why;
  std::vector<std::string> made;
  for (const Spec& spec : specs) {
    why = make(spec, NameOf(file),
               [](const std::string&) -> std::optional<std::string> {
                 return std::nullopt;
               });
    if (why) break;
    made.push_back(FolderOf(spec.id));
  }
  if (!why) why = install(NameOf(file), *bytes);
  if (why) {
    for (const std::string& folder : made) os::remove(folder);
  }
  return why;
}

}  // namespace gps::forge
