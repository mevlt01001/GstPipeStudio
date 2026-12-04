// extension_registry.h – insertion-ordered collection of polymorphic extensions indexed by identifier.
#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gps::core {

// Owns a deterministic, insertion-ordered collection of polymorphic extensions indexed by ID.
template <typename TInterface>
class ExtensionRegistry {
public:
    bool registerItem(std::string id, std::unique_ptr<TInterface> item) {
        if (id.empty() || !item || index_.find(id) != index_.end()) {
            return false;
        }
        const size_t pos = items_.size();
        index_.emplace(std::move(id), pos);
        items_.push_back(std::move(item));
        return true;
    }

    TInterface* find(std::string_view id) const {
        const auto it = index_.find(std::string(id));
        if (it == index_.end()) {
            return nullptr;
        }
        return items_[it->second].get();
    }

    bool contains(std::string_view id) const {
        return index_.find(std::string(id)) != index_.end();
    }

    size_t size() const {
        return items_.size();
    }

    const std::vector<std::unique_ptr<TInterface>>& items() const {
        return items_;
    }

private:
    std::vector<std::unique_ptr<TInterface>> items_;
    std::unordered_map<std::string, size_t> index_;
};

}  // namespace gps::core
