// plan.h – what the engine runs: elements, links and run-time parameters, as
// plain values.
// Secret: the representation of the engine's input and its structural rules. A
// Plan holds no pointer and no GStreamer type; it is copied and compared like a
// value.
// SPDX-License-Identifier: MIT
#ifndef GPS_MODEL_PLAN_PLAN_H_
#define GPS_MODEL_PLAN_PLAN_H_

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "model/padkey/padkey.h"

namespace gps::model {

struct Plan {
  struct Element {
    std::string name, factory;
    std::map<std::string, std::string> props;  // property -> text
    std::map<std::string, int> request_src;  // Request src template -> how many
                                             // pads to ask for before linking
    bool operator==(const Element& o) const {
      return name == o.name && factory == o.factory && props == o.props &&
             request_src == o.request_src;
    }
  };
  struct Link {
    SrcPadKey src;
    SinkPadKey sink;
    std::string caps;  // "" = no filter
    std::map<std::string, std::string>
        sink_pad_props;  // written on the sink pad before linking
    bool operator==(const Link& o) const {
      return src == o.src && sink == o.sink && caps == o.caps &&
             sink_pad_props == o.sink_pad_props;
    }
  };
  struct Param {  // a run-time parameter: a name for one element property
    std::string name, element, property;
    bool operator==(const Param& o) const {
      return name == o.name && element == o.element && property == o.property;
    }
  };

  std::vector<Element> elements;
  std::vector<Link> links;
  std::vector<Param> params;

  const Element* Find(const std::string& name) const;
  const Param* param(const std::string& name) const;
  bool operator==(const Plan& o) const {
    return elements == o.elements && links == o.links && params == o.params;
  }
};

using ParamValues =
    std::map<std::string, std::string>;  // parameter name -> text

// A pipeline description read back from GStreamer: a plan named like a
// document, and what a document keeps besides.
struct Imported {
  std::string native_name;  // what GStreamer called the pipeline
  Plan plan;                // elements in flow order
  std::map<std::string, std::map<std::string, int>>
      request_sink;  // element -> Request sink template -> its pads
  int next = 0;      // the number new element names continue from
  std::vector<std::string> warnings;
  // The plan is what the text says and GStreamer made nothing of it: an element
  // is not installed, or two cannot be linked. A warning says which.
  bool as_written = false;
  std::vector<std::string> not_installed;  // factories this computer lacks
};

struct PlanError {
  std::string message;
};

// The structure rules, without GStreamer: unique valid names, non-empty
// factories and pads, links between existing elements, one link per src pad and
// per Always sink pad, no cycle, unique parameter names on existing elements.
std::optional<PlanError> Check(const Plan& plan);
// Whether all of it can be made here.
std::optional<PlanError> CheckInstalled(const Imported& imported);
// Names a value for a parameter the plan does not have. Whether the value fits
// is gst.value's to say.
std::optional<PlanError> CheckValues(const Plan& plan,
                                     const ParamValues& values);

}  // namespace gps::model

#endif  // GPS_MODEL_PLAN_PLAN_H_
