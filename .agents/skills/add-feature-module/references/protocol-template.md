# Lakos Protocol Class & Submodule Reference

```cpp
// src/<layer>/contracts/imy_capability.h
#pragma once

#include <string_view>

namespace gps::<layer> {

class IMyCapability {
public:
    virtual ~IMyCapability() = default;
    virtual std::string_view capabilityId() const = 0;
    virtual bool execute(/* typed input */) = 0;
};

}  // namespace gps::<layer>
```

Checklist:
- Header lives in `src/<layer>/contracts/` and belongs to an `INTERFACE` CMake target.
- Zero non-static data members.
- Zero `<gst/...>` or `QtWidgets` includes.
- At most 8 pure virtual (`= 0`) methods.
