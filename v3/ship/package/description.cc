// description.cc – see description.h.
// SPDX-License-Identifier: MIT
#include "ship/package/description.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <variant>

#include "engine/api/api.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "ship/manifest/manifest.h"
#include "ship/package/package.h"

namespace gps::ship {
namespace {

using Answer = std::variant<model::FactoryInfo, std::string>;

// A package of this name made before; its element is the one that is about to
// be replaced.
bool IsOwnPackage(const model::FactoryInfo& info, const std::string& name) {
  return info.entry.plugin == name && info.entry.klass == "Generic/Bin" &&
         info.author == "GstPipeStudio";
}

Param::Type TypeOf(const std::string& kind) {
  if (kind == "boolean") return Param::Type::kBool;
  if (kind == "int" || kind == "uint" || kind == "int64") {
    return Param::Type::kInt64;
  }
  if (kind == "float" || kind == "double") return Param::Type::kDouble;
  return Param::Type::kString;  // uint64 too: it does not fit into an int64
}

bool linked(const model::Plan& plan, const std::string& element,
            const std::string& pad, bool is_src) {
  return std::any_of(
      plan.links.begin(), plan.links.end(), [&](const model::Plan::Link& l) {
        return is_src ? l.src == model::SrcPadKey{element, pad}
                      : l.sink == model::SinkPadKey{element, pad};
      });
}

}  // namespace

std::variant<Manifest, std::string> describe(engine::Catalog& catalog,
                                             const Order& order) {
  const model::Plan& plan = order.plan;
  Manifest manifest{order.name,
                    order.version.empty() ? "0.1.0" : order.version,
                    order.description.empty()
                        ? "Compiled GstPipeStudio pipeline: " + order.name
                        : order.description,
                    {},
                    {}};

  // A package holding its own element would hold itself.
  const bool inside =
      std::any_of(plan.elements.begin(), plan.elements.end(),
                  [&](const auto& e) { return e.factory == order.name; });
  const Answer same = catalog.factory(order.name);
  const auto* taken = std::get_if<model::FactoryInfo>(&same);
  if (inside || (taken && !IsOwnPackage(*taken, order.name))) {
    return "The name " + order.name + " is already a GStreamer element.";
  }

  std::map<std::string, Answer> known;
  std::set<std::string> names;
  for (const auto& e : plan.elements) {
    const Answer& answer =
        known.count(e.factory)
            ? known.at(e.factory)
            : known.emplace(e.factory, catalog.factory(e.factory))
                  .first->second;
    if (auto* why = std::get_if<std::string>(&answer)) {
      return e.name + ": " + *why;
    }
    const auto& info = std::get<model::FactoryInfo>(answer);
    if (info.entry.plugin == "gpsconf") {
      return e.name +
             " is another pipeline file used as an element; use it as a "
             "template instead.";
    }
    for (const model::PadTemplateInfo& pad : info.pad_templates) {
      if (pad.presence != model::PadPresence::kAlways ||
          linked(plan, e.name, pad.name, pad.is_src)) {
        continue;
      }
      const std::string name = model::OpenName(e.name, pad.name);
      if (!names.insert(name).second) {
        return "Two open pads would both be called " + name + ".";
      }
      manifest.ports.push_back({name, e.name, pad.name, pad.is_src, pad.caps});
    }
  }

  for (const model::Plan::Param& p : plan.params) {
    const model::Plan::Element& element =
        *plan.find(p.element);  // model::check saw to it
    const auto& properties =
        std::get<model::FactoryInfo>(known.at(element.factory)).properties;
    const auto property =
        std::find_if(properties.begin(), properties.end(),
                     [&](const auto& one) { return one.name == p.property; });
    if (property == properties.end() || !property->writable ||
        property->construct_only) {
      return "Parameter " + p.name + ": " + p.element + "." + p.property +
             " is not a property that can be set.";
    }
    const auto written = element.props.find(p.property);
    manifest.params.push_back({p.name, p.element, p.property,
                               written == element.props.end()
                                   ? property->default_value
                                   : written->second,
                               TypeOf(property->kind)});
  }
  return manifest;
}

}  // namespace gps::ship
