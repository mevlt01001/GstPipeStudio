// store.h – the custom elements on the disk: one folder each.
// Secret (C31): the folders' layout, plugin.json's place and the keys it has
// besides the definition's, what makes a folder an element, how a half-written
// one is never seen; how a build is remembered, so that only a module that was
// verified, from the sources as they are, is installed; what makes GStreamer
// notice a new module. Nothing is kept in memory: every answer is read from the
// disk.
//   <root>/<id>/plugin.json, <id>.cpp, CMakeLists.txt, build/,
//   .build-status.json    <root>/.bin/libgst<id>.so
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_FORGE_STORE_STORE_H_
#define GPS_V3_FORGE_STORE_STORE_H_

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "forge/spec/spec.h"

namespace gps::forge {

enum class State {
  kNeedsBuild,
  kBuilt,
  kOutdated,
  kFailed
};  // Outdated: what was built is not what the files say now
enum class Installed {
  kNo,
  kOld,
  kCurrent
};  // Old: not the module that was verified last
const char* Name(State state);  // "needs-build", "built", "outdated", "failed"
const char* Name(Installed installed);  // "no", "old", "current"

struct Entry {
  Spec spec;
  std::string folder;
  std::string source;  // the file its author writes in; "" when binary_only
  std::string module;  // its module's file name in Binaries()
  bool binary_only = false;  // a module that came without its source
  State state = State::kNeedsBuild;
  Installed installed = Installed::kNo;
  std::string error;  // of the last build
};

std::string Binaries(
    const std::string& root);  // the folder of the installed modules, for
                               // GStreamer's plugin path

struct Build {  // what is remembered of a build; empty: there was none
  std::string fingerprint;  // of the sources that were verified
  std::string module;       // the hash of the module that was verified
  std::string error, output;
};

using FileTexts =
    std::vector<std::pair<std::string, std::string>>;  // name, text

class Store {
 public:
  explicit Store(std::string root) : root_(std::move(root)) {}

  std::vector<Entry> List() const;  // by id; a folder that is no element, or
                                    // whose plugin.json is wrong, is left out
  std::optional<Entry> Find(const std::string& id) const;
  std::map<std::string, std::string> InstalledModules()
      const;  // of those that can be used now: id -> its module's file
  std::optional<std::string> Text(
      const std::string& id,
      const std::string& file) const;  // of one of its files

  // The string says why not; the folder then is as it was.
  std::optional<std::string> Add(const Spec& spec, const FileTexts& files);
  std::optional<std::string> Replace(
      const Spec& spec, const FileTexts& files);  // of an element that is there
  std::optional<std::string> SetText(
      const std::string& id, const std::string& file,
      const std::string& text);  // the same, of one file

  // Building: what it starts from, where it is made, what came of it.
  std::string Fingerprint(const std::string& id)
      const;  // of its sources; "" when they cannot be read
  std::string BuildFolder(const std::string& id) const;
  std::string BuiltModule(
      const std::string& id) const;  // the file a build makes
  std::string ModuleHash(
      const std::string& id) const;  // of that file; "" when it is not there
  std::optional<std::string> Record(const std::string& id, const Build& build);
  std::optional<std::string> Publish(
      const std::string& id);  // puts the built module into Binaries()
  // Its folder (the sources) to the trash, its installed module gone: GStreamer
  // no longer finds it. A module another element also comes from stays.
  std::optional<std::string> Remove(const std::string& id,
                                    const std::string& trash);

  // Bringing elements in from elsewhere. The string says why not; nothing is
  // then left of it.
  std::variant<Spec, std::string> DefinitionIn(
      const std::string& folder) const;  // of a folder of sources
  std::optional<std::string> AddFolder(const Spec& spec,
                                       const std::string& folder);
  std::optional<std::string> ModuleProblem(
      const std::string& file) const;  // why it can be no module here
  std::optional<std::string> AddModule(
      const std::vector<Spec>& specs,
      const std::string& file);  // without a source

 private:
  std::string FolderOf(const std::string& id) const { return root_ + "/" + id; }
  std::optional<Entry> EntryIn(const std::string& folder) const;
  bool ModuleTaken(const std::string& module) const;
  template <class Fill>
  std::optional<std::string> Make(const Spec& spec, const std::string& module,
                                  Fill fill);
  std::optional<std::string> Install(const std::string& module,
                                     const std::string& bytes);

  std::string root_;
};

}  // namespace gps::forge

#endif  // GPS_V3_FORGE_STORE_STORE_H_
