// gst_element_creator.h – one GStreamer element as the builder needs it: made from its Element, a property written from
// text after checking it against the property's spec, a Request pad asked by template name, its factory's traits.
#pragma once

#include <functional>
#include <map>
#include <string>

#include <gst/gst.h>

#include "graph.h"

namespace gps {

using LogFn = std::function<void(const std::string& line)>;

class GstElementCreator {
public:
    // Writes one property after checking the text against the property's own spec. Returns false with a reason
    // (English, short; it reads after "is not valid, ") and writes nothing when the property is missing, not writable,
    // or the text is bad. Used for elements and for pads.
    static bool setProperty(GObject* object, const std::string& property, const std::string& text, std::string* reason);

    // Format helper: "<label>: '<text>' is not valid, <reason>"
    static std::string formatPropertyError(const std::string& label, const std::string& text, const std::string& reason);

    // Instantiates a GstElement from Element (factory + name + properties).
    // Returns nullptr and sets *error on failure.
    static GstElement* createElement(const Element& spec, std::string* error, const LogFn& log = {});

    // Requests a pad from an element by template name ("src_%u", "sink_%u"), trying numbered slots 0..63 if needed.
    static GstPad* requestPad(GstElement* element, const std::string& templateName, const LogFn& log = {});

    // Queries the GStreamer registry to determine FactoryTraits (e.g. whether factory is a Source).
    static FactoryTraits queryFactoryTraits(const std::string& factory);
};

}  // namespace gps

