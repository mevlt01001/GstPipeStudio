#pragma once

#include <string_view>

namespace gps::core {

// Pure Lakos Protocol Class identifying a registered capability or plugin module.
class IModule {
public:
    virtual ~IModule() = default;
    virtual std::string_view moduleId() const = 0;
    virtual std::string_view moduleName() const = 0;
};

}  // namespace gps::core
