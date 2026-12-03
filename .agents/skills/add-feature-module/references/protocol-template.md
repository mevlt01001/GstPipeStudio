# Protocol Class & Module Reference

```cpp
// imycapability.h – narrow capability interface for <domain>.
#pragma once

#include <string_view>

namespace gps::<domain> {

class IMyCapability {
public:
    virtual ~IMyCapability() = default;
    virtual std::string_view capabilityId() const = 0;
    virtual bool execute(/* typed input */) = 0;
};

}  // namespace gps::<domain>
```

Checklist:
- Polymorphic base lives in its own types module; concrete variants derive from it in their own modules.
- Zero non-static data members.
- Zero `<gst/...>` or `QtWidgets` includes in headless interfaces.
- At most 8 pure virtual (`= 0`) methods.
