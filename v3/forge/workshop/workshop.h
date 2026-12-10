// workshop.h – making and changing custom elements: the steps and their order.
// The modules it wires: forge.spec says what is right, forge.codegen writes the code, forge.store keeps it, the engine
// knows which names are taken.
#pragma once

#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "forge/spec/spec.h"
#include "forge/store/store.h"

namespace gps::forge {

class Workshop {
public:
    Workshop(engine::Catalog& catalog, const std::string& root) : catalog_(catalog), store_(root) {}

    std::vector<Entry> list() const { return store_.list(); }
    // The string says why not; nothing has then changed.
    std::variant<Entry, std::string> create(const Spec& spec);
    std::variant<Entry, std::string> update(const std::string& id, const Spec& spec);

private:
    std::variant<Entry, std::string> entry(const std::string& id) const;  // one that was just written

    engine::Catalog& catalog_;
    Store store_;
};

}  // namespace gps::forge
