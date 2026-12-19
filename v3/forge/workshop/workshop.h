// workshop.h – custom elements from a definition to an installed module: the
// steps and their order. The modules it wires: forge.spec says what is right,
// forge.codegen writes the code, forge.store keeps it, os.toolchain compiles
// it, the engine knows which names are taken and loads a module where it cannot
// harm.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_FORGE_WORKSHOP_WORKSHOP_H_
#define GPS_V3_FORGE_WORKSHOP_WORKSHOP_H_

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "forge/spec/spec.h"
#include "forge/store/store.h"
#include "os/toolchain/toolchain.h"
#include "wire/wire.h"

namespace gps::forge {

struct WorkshopOptions {  // absolute folders
  std::string root;       // the elements'
  std::string sdk;        // gps_elem's, with cmake/<package>Config.cmake; only
                          // Build() needs it
};

struct BuildReport {
  bool ok = false;
  std::string message;  // "" when ok
  std::string module;   // the file that was made and verified
  std::vector<os::Diagnostic> diagnostics;
};

struct Source {  // the file its author writes in
  std::string path, text;
};

struct Installation {
  std::string module;  // the installed file
  std::vector<std::string> factories;
};

class Workshop {
 public:
  // The catalog must look for plugins in Binaries(root).
  Workshop(engine::Catalog& catalog, WorkshopOptions options)
      : catalog_(catalog),
        options_(std::move(options)),
        store_(options_.root) {}

  std::vector<Entry> List() const { return store_.List(); }
  std::map<std::string, std::string> InstalledModules() const {
    return store_.InstalledModules();
  }  // id -> its module's file

  // A string answer says why not; nothing has then changed, but where said
  // otherwise.
  std::variant<Entry, std::string> Create(const Spec& spec);
  std::variant<Entry, std::string> Update(const std::string& id,
                                          const Spec& spec);
  std::variant<Source, std::string> source(const std::string& id) const;
  std::variant<Entry, std::string> SetSource(const std::string& id,
                                             const std::string& text);

  // Compiles it and loads the module in a process of its own; nothing is
  // installed. Blocks; line and stop as in os::build. A module that was
  // installed goes on working whatever comes of it.
  BuildReport Build(const std::string& id,
                    const std::function<void(const std::string&)>& line,
                    const std::function<bool()>& stop);
  // Installs what was built; the catalog then knows its factory. A factory that
  // is not seen after all stays installed.
  std::variant<Installation, std::string> Install(const std::string& id);

  std::variant<Entry, std::string> ImportFolder(
      const std::string& folder);  // sources, copied; not built yet
  // A module without its source: an element for each of its factories,
  // installed. Factories that are not seen after all stay installed.
  std::variant<Installation, std::string> ImportModule(const std::string& file);
  // Its sources to the trash, its module gone; the catalog then no longer
  // knows its factory. Why not, or nullopt.
  std::optional<std::string> Remove(const std::string& id,
                                    const std::string& trash);

 private:
  std::variant<Entry, std::string> entry(const std::string& id) const;
  std::optional<std::string> Taken(
      const std::vector<std::string>&
          ids);  // which of them GStreamer already has
  std::optional<std::string> Verify(const std::string& id,
                                    const std::string& module);

  engine::Catalog& catalog_;
  WorkshopOptions options_;
  Store store_;
};

// ---- the same as gps-element's answers (wire's): "ok", or "error" and why

wire::ElementReply Failure(const std::string& why);
wire::ElementReply ReplyTo(const std::variant<Entry, std::string>& answer);
wire::ElementReply ReplyTo(
    const std::variant<Installation, std::string>& answer,
    const std::string& id);  // id "": of several
wire::ElementReply ReplyTo(const BuildReport& report, const std::string& id);
wire::ElementList ListOf(const std::vector<Entry>& entries);

}  // namespace gps::forge

#endif  // GPS_V3_FORGE_WORKSHOP_WORKSHOP_H_
