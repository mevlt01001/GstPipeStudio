// editrules.cc – see editrules.h.
// SPDX-License-Identifier: MIT
#include "doc/editrules/editrules.h"

#include <algorithm>
#include <functional>
#include <set>

#include "model/caps/caps.h"
#include "model/catalog/catalog.h"

namespace gps::doc {
namespace {

using model::Graph;
using model::PadPresence;
using model::SinkPadKey;
using model::SrcPadKey;
using Template = model::PadTemplateInfo;

std::string joined(const std::vector<std::string>& names) {
  std::string out;
  for (const std::string& n : names) out += (out.empty() ? "" : ", ") + n;
  return out;
}

std::string noElement(const std::string& name) {
  return "there is no element named " + name;
}

const Graph::Template* referenceNamed(const Graph& g, const std::string& id) {
  for (const Graph::Template& t : g.templates()) {
    if (t.id == id && g.isReference(t)) return &t;
  }
  return nullptr;
}

// The document as it is read back: a name with a line break or "=" would not be
// the same one.
bool isPlain(const std::string& name) {
  return !name.empty() &&
         std::none_of(name.begin(), name.end(),
                      [](unsigned char c) { return c < ' ' || c == '='; });
}

// ---- links

auto linkFrom(const Graph& g, const SrcPadKey& key) {
  return std::find_if(g.links().begin(), g.links().end(),
                      [&](const auto& l) { return l.src == key; });
}
bool linked(const Graph& g, const SrcPadKey& key) {
  return linkFrom(g, key) != g.links().end();
}
bool linked(const Graph& g, const SinkPadKey& key) {
  return !key.isRequestTemplate() &&
         std::any_of(g.links().begin(), g.links().end(),
                     [&](const auto& l) { return l.sink == key; });
}

int firstFree(const Graph& g, const SrcPadKey& of) {
  int k = 0;
  while (linked(g, {of.element, of.templateName, k})) ++k;
  return k;
}

// True when following links from one element comes to another. What is inside a
// reference is not known: it ends there.
bool leadsTo(const Graph& g, const std::string& from, const std::string& to) {
  std::set<std::string> seen;
  std::vector<std::string> todo{from};
  while (!todo.empty()) {
    const std::string at = todo.back();
    todo.pop_back();
    if (!g.find(at) || !seen.insert(at).second) continue;
    if (at == to) return true;
    for (const auto& l : g.links()) {
      if (l.src.element == at) todo.push_back(l.sink.element);
    }
  }
  return false;
}

std::string ouroboros(const std::string& src, const std::string& sink) {
  if (src == sink)
    return "Ouroboros!: You cannot link '" + src +
           "' back into itself — an element cannot eat its own tail!";
  return "Ouroboros!: Linking '" + src + "' into '" + sink +
         "' creates a closed loop — pipelines cannot eat their own tail!";
}

void unlink(Graph& g, const SrcPadKey key) {
  g.links().erase(linkFrom(g, key));
  Graph::Element* e = g.find(key.element);
  if (!e || key.ordinal < 0) return;
  const auto asked = e->requestSrc.find(key.templateName);
  if (asked == e->requestSrc.end()) return;  // a Sometimes pad
  if (--asked->second <= 0) e->requestSrc.erase(asked);
  for (Graph::Link& l : g.links()) {
    if (l.src.element == key.element &&
        l.src.templateName == key.templateName && l.src.ordinal > key.ordinal)
      --l.src.ordinal;
  }
}

// The one link a src pad names: the pad itself, its template, or "" for any.
std::variant<SrcPadKey, std::string> linkedSrc(const Graph& g,
                                               const std::string& element,
                                               const std::string& pad) {
  if (!g.find(element) && !referenceNamed(g, element))
    return noElement(element);
  const auto asked = model::srcFromText(element, pad);
  if (asked && linked(g, *asked)) return *asked;
  std::vector<SrcPadKey> found;
  std::vector<std::string> names;
  for (const auto& l : g.links()) {
    if (l.src.element != element ||
        (asked &&
         (asked->ordinal >= 0 || l.src.templateName != asked->templateName)))
      continue;
    found.push_back(l.src);
    names.push_back(model::padText(l.src));
  }
  if (found.size() == 1) return found[0];
  if (found.empty())
    return element + " has no linked src pad" + (pad.empty() ? "" : " " + pad);
  return element + " has several linked src pads, name one: " + joined(names);
}

// ---- which pad a new link goes to

// The template a pad's name means; "" lets it choose among those that are free
// and fit one of the others.
std::variant<Template, std::string> choose(
    const std::string& element, const std::vector<Template>& pads, bool src,
    const std::string& pad, const std::function<bool(const Template&)>& isFree,
    const std::vector<Template>& others) {
  const std::string side = src ? " src pad" : " sink pad";
  if (pads.empty()) return element + " has no" + side;
  if (!pad.empty()) {
    std::vector<std::string> names;
    for (const Template& t : pads) {
      if (t.name == pad) return t;
      names.push_back(t.name);
    }
    for (const Template& t : pads) {
      if (model::fitsTemplate(pad, t.name))
        return element + " has no pad " + pad + "; its pads are made from " +
               t.name;
    }
    return element + " has no" + side + " " + pad + "; it has " + joined(names);
  }
  std::vector<Template> can;
  for (const Template& t : pads)
    if (t.presence == PadPresence::Always) can.push_back(t);
  if (can.empty()) can = pads;
  if (can.size() == 1) return can[0];
  can.erase(std::remove_if(can.begin(), can.end(),
                           [&](const Template& t) { return !isFree(t); }),
            can.end());
  if (can.size() == 1) return can[0];
  if (can.empty()) return element + " has no free" + side;
  std::vector<Template> fit;
  for (const Template& t : can) {
    if (std::any_of(others.begin(), others.end(), [&](const Template& o) {
          return model::mayMeet(t.structures, o.structures);
        }))
      fit.push_back(t);
  }
  if (fit.size() == 1) return fit[0];
  std::vector<std::string> names;
  for (const Template& t : fit.empty() ? can : fit) names.push_back(t.name);
  return element + " has several" + side + "s, name one: " + joined(names);
}

// ---- template copies

// Takes the traces of something that is gone out of the template copies'
// records.
void forget(Graph& g, const std::string& name) {
  for (Graph::Template& t : g.templates()) {
    auto& keys = t.keys;
    keys.erase(std::remove_if(keys.begin(), keys.end(),
                              [&](const auto& kv) {
                                return kv.first == "local." + name ||
                                       (kv.first.rfind("param.", 0) == 0 &&
                                        kv.second.rfind(name + ".", 0) == 0);
                              }),
               keys.end());
  }
}

// A copy whose last member went is gone, and so is the one around it that held
// only that: a record that holds nothing would be a reference, and planning
// would put the whole template back.
void dropEmptyCopies(Graph& g, std::string id) {
  while (!id.empty() && !g.holds(id)) {
    auto t = std::find_if(g.templates().begin(), g.templates().end(),
                          [&](const auto& x) { return x.id == id; });
    if (t == g.templates().end()) return;
    const std::string* parent = t->get("parent");
    const std::string outer = parent ? *parent : "";
    g.templates().erase(t);
    forget(g, id);
    id = outer;
  }
}

}  // namespace

// ---- the document's nodes: elements, and references that were not opened

struct Editor::Node {
  const Graph::Element* element = nullptr;  // nullptr: a reference
  std::optional<model::FactoryInfo>
      info;  // nullopt: a reference, or a factory that is not installed
  std::optional<Graph> content;  // of a reference, when its template was found
  Pads all;  // none: they are not known until it is made, so they are taken as
             // written. A gstgpsconf element (a pipeline made an element)
             // declares none.

  bool padsKnown() const { return !all.empty(); }
  Pads pads(bool src) const {
    Pads out;
    for (const Template& t : all) {
      if (t.isSrc == src) out.push_back(t);
    }
    return out;
  }
  const Graph::Expose* parameter(
      const std::string& name) const {  // of a reference's template
    if (!content) return nullptr;
    for (const Graph::Expose& x : content->exposed()) {
      if (x.name == name) return &x;
    }
    return nullptr;
  }

  // A pad or a property whose owner's are not known.
  Why asWritten(const std::string& name, const std::string& text,
                const char* what) const {
    if (!element && !model::splitMember(text))
      return name + " is a template reference: name its " + what +
             " as <element inside>.<" + what + ">";
    if (text.empty())
      return "name the " + std::string(what) + " of " + name +
             ": the registry does not know its " + what + "s";
    return std::nullopt;
  }
  Why propertyProblem(const std::string& name,
                      const std::string& property) const {
    if (!info) return asWritten(name, property, "property");
    for (const model::PropertyInfo& p : info->properties) {
      if (p.name != property) continue;
      return p.writable ? Why{} : name + "." + property + " cannot be written";
    }
    return name + " (" + element->factory + ") has no property " + property;
  }
  Why parameterProblem(const std::string& property,
                       const std::string& tmpl) const {
    if (!content || parameter(property)) return std::nullopt;
    std::vector<std::string> names;
    for (const auto& x : content->exposed()) names.push_back(x.name);
    return "template " + tmpl + " has no parameter " + property + "; it has " +
           (names.empty() ? "none" : joined(names));
  }
};

std::vector<Template> openPads(const Graph& content, engine::Catalog& catalog) {
  std::vector<Template> out;
  for (const Graph::Element& e : content.elements()) {
    const auto answer = catalog.factory(e.factory);
    const auto* info = std::get_if<model::FactoryInfo>(&answer);
    if (!info) continue;
    for (Template t : info->padTemplates) {
      const bool taken =
          t.isSrc
              ? t.presence == PadPresence::Request ||
                    std::any_of(content.links().begin(), content.links().end(),
                                [&](const auto& l) {
                                  return l.src.element == e.name &&
                                         l.src.templateName == t.name;
                                })
              : linked(content, SinkPadKey{e.name, t.name});
      if (taken) continue;
      t.name = e.name + "." + t.name;
      out.push_back(std::move(t));
    }
  }
  return out;
}

std::optional<Editor::Node> Editor::nodeOf(const std::string& name) const {
  Node node;
  if ((node.element = graph_.find(name))) {
    auto answer = catalog_.factory(node.element->factory);
    if (auto* info = std::get_if<model::FactoryInfo>(&answer)) {
      node.all = info->padTemplates;
      node.info = std::move(*info);
    }
    return node;
  }
  const Graph::Template* reference = referenceNamed(graph_, name);
  if (!reference) return std::nullopt;
  if (!templates_) return node;
  auto content = templates_(*reference->get("template"));
  if (auto* g = std::get_if<Graph>(&content)) {
    node.all = openPads(*g, catalog_);
    node.content = std::move(*g);
  }
  return node;
}

// ---- elements

std::variant<Editor::Added, std::string> Editor::add(const std::string& factory,
                                                     const Values& properties) {
  auto answer = catalog_.factory(factory);
  if (auto* why = std::get_if<std::string>(&answer)) return *why;
  model::ElementNames names(graph_);
  Graph::Element e;
  e.name = names.fresh(factory);
  e.factory = factory;
  e.props = properties;
  Node node;
  node.element = &e;
  node.info = std::get<model::FactoryInfo>(std::move(answer));
  for (const auto& p : properties) {
    if (auto why = node.propertyProblem(e.name, p.first)) return *why;
  }
  graph_.add(e);
  Graph::Header header = graph_.header();
  header.next = names.next();
  graph_.setHeader(header);
  return Added{{e.name}};
}

std::variant<Editor::Added, std::string> Editor::addTemplate(
    const std::string& name, const Values& parameters) {
  if (!isPlain(name)) return "'" + name + "' cannot be a template's name";
  Node node;
  if (templates_) {
    auto content = templates_(name);
    if (auto* why = std::get_if<std::string>(&content))
      return "template " + name + ": " + *why;
    node.content = std::get<Graph>(std::move(content));
  }
  model::ElementNames names(graph_);
  Graph::Template t{names.fresh(name), {{"template", name}}};
  for (const auto& [parameter, value] : parameters) {
    if (auto why = node.parameterProblem(parameter, name)) return *why;
    t.keys.emplace_back("prop." + parameter, value);
  }
  graph_.add(t);
  Graph::Header header = graph_.header();
  header.next = names.next();
  graph_.setHeader(header);
  return Added{{t.id}};
}

Editor::Added Editor::append(const Graph& other) {
  model::ElementNames names(graph_);
  std::map<std::string, std::string> named;
  Added added;
  for (Graph::Element e : other.elements()) {
    e.name = named[e.name] = names.fresh(e.factory);
    e.group.clear();
    added.names.push_back(e.name);
    graph_.add(e);
  }
  for (Graph::Link l : other.links()) {
    l.src.element = named[l.src.element];
    l.sink.element = named[l.sink.element];
    graph_.add(l);
  }
  Graph::Header header = graph_.header();
  header.next = names.next();
  graph_.setHeader(header);
  return added;
}

Why Editor::remove(const std::string& name, bool heal) {
  const Graph::Element* element = graph_.find(name);
  if (!element && !referenceNamed(graph_, name)) return noElement(name);
  const std::string group = element ? element->group : "";

  std::vector<Graph::Link*> in, out;
  for (Graph::Link& l : graph_.links()) {
    if (l.sink.element == name)
      in.push_back(&l);
    else if (l.src.element == name)
      out.push_back(&l);
  }
  if (heal && in.size() == 1 &&
      out.size() == 1) {  // the link into it goes on to what it was linked to
    if (in[0]->caps.empty()) in[0]->caps = out[0]->caps;
    in[0]->sink = out[0]->sink;
    in[0]->sinkPadProps = out[0]->sinkPadProps;
  }
  const auto into = [&](const Graph::Link& l) {
    return l.sink.element == name;
  };
  for (;;) {
    const auto l =
        std::find_if(graph_.links().begin(), graph_.links().end(), into);
    if (l == graph_.links().end()) break;
    unlink(graph_, l->src);
  }
  auto drop = [](auto& list, auto gone) {
    list.erase(std::remove_if(list.begin(), list.end(), gone), list.end());
  };
  drop(graph_.links(), [&](const auto& l) { return l.src.element == name; });
  drop(graph_.exposed(), [&](const auto& x) { return x.element == name; });
  if (element)
    drop(graph_.elements(), [&](const auto& e) { return e.name == name; });
  else
    drop(graph_.templates(), [&](const auto& t) { return t.id == name; });
  forget(graph_, name);
  dropEmptyCopies(graph_, group);
  return std::nullopt;
}

Why Editor::setProperties(
    const std::string& element,
    const std::map<std::string, std::optional<std::string>>& values) {
  const auto node = nodeOf(element);
  if (!node) return noElement(element);
  if (!node->element) {
    Graph::Template& reference =
        *std::find_if(graph_.templates().begin(), graph_.templates().end(),
                      [&](const auto& t) { return t.id == element; });
    auto keys = reference.keys;
    for (const auto& [parameter, value] : values) {
      const std::string key = "prop." + parameter;
      const size_t before = keys.size();
      keys.erase(
          std::remove_if(keys.begin(), keys.end(),
                         [&](const auto& kv) { return kv.first == key; }),
          keys.end());
      if (!value && keys.size() < before) continue;
      if (auto why =
              node->parameterProblem(parameter, *reference.get("template")))
        return why;
      if (value) keys.emplace_back(key, *value);
    }
    reference.keys = keys;
    return std::nullopt;
  }
  Values after = node->element->props;
  for (const auto& [property, value] : values) {
    if (!value && after.erase(property))
      continue;  // what the document holds can always go
    if (auto why = node->propertyProblem(element, property)) return why;
    if (value) after[property] = *value;
  }
  graph_.find(element)->props = after;
  return std::nullopt;
}

Why Editor::expose(const std::string& name, const std::string& element,
                   const std::string& asked) {
  if (!isPlain(name))
    return "'" + name +
           "' cannot be a parameter's name";  // a .conf section, "name=value"
  const auto node = nodeOf(element);
  if (!node) return noElement(element);
  const Graph::Expose* parameter = node->parameter(asked);
  const std::string property =
      parameter ? parameter->element + "." + parameter->property : asked;
  if (auto why = node->propertyProblem(element, property)) return why;
  for (Graph::Expose& x : graph_.exposed()) {
    if (x.name != name) continue;
    x = {name, element, property};
    return std::nullopt;
  }
  graph_.add(Graph::Expose{name, element, property});
  return std::nullopt;
}

// ---- links

Editor::Pads Editor::padsOf(const std::string& element, bool src,
                            const std::string& pad) const {
  const auto node = nodeOf(element);
  if (!node || !node->padsKnown()) return {};
  Pads all = node->pads(src);
  if (!pad.empty())
    all.erase(std::remove_if(all.begin(), all.end(),
                             [&](const Template& t) { return t.name != pad; }),
              all.end());
  return all;
}

std::variant<Editor::SrcEnd, std::string> Editor::freeSrc(
    const std::string& element, const std::string& pad, const Pads& others) {
  const auto node = nodeOf(element);
  if (!node) return noElement(element);
  SrcPadKey key{element, "", -1};
  if (const auto asked = model::srcFromText(element, pad)) key = *asked;
  bool request = false;
  if (!node->padsKnown()) {
    if (auto why = node->asWritten(element, pad, "pad")) return *why;
  } else {
    auto chosen = choose(
        element, node->pads(true), true, key.templateName,
        [&](const Template& t) {
          return t.presence != PadPresence::Always ||
                 !linked(graph_, SrcPadKey{element, t.name, -1});
        },
        others);
    if (auto* why = std::get_if<std::string>(&chosen)) return *why;
    const Template& t = std::get<Template>(chosen);
    key.templateName = t.name;
    request = t.presence == PadPresence::Request;
    if (t.presence == PadPresence::Always) {
      if (key.ordinal >= 0)
        return element + " has no src pad " + pad + "; " + t.name +
               " is one pad";
    } else if (key.ordinal < 0) {
      key.ordinal = firstFree(graph_, key);
    } else if (request) {
      const auto asked = node->element->requestSrc.find(t.name);
      const int count =
          asked == node->element->requestSrc.end() ? 0 : asked->second;
      if (key.ordinal > count)  // the ones between would be pads without a link
        return "the next pad " + element + " makes from " + t.name + " is " +
               model::padText({element, t.name, count});
    }
  }
  if (const auto l = linkFrom(graph_, key); l != graph_.links().cend())
    return model::displayName(key) + " is linked already, to " +
           model::displayName(l->sink);
  return SrcEnd{key, request};
}

std::variant<SinkPadKey, std::string> Editor::freeSink(
    const std::string& element, const std::string& pad, const Pads& others) {
  const auto node = nodeOf(element);
  if (!node) return noElement(element);
  SinkPadKey key{element, pad};
  if (!node->padsKnown()) {
    if (auto why = node->asWritten(element, pad, "pad")) return *why;
  } else {
    auto chosen = choose(
        element, node->pads(false), false, pad,
        [&](const Template& t) {
          return !linked(graph_, SinkPadKey{element, t.name});
        },
        others);
    if (auto* why = std::get_if<std::string>(&chosen)) return *why;
    key.name = std::get<Template>(chosen).name;
  }
  if (linked(graph_, key))
    return model::displayName(key) + " is linked already";
  return key;
}

Why Editor::connect(const Ends& ends, const std::string& caps,
                    const Values& sinkPadProps) {
  const auto src =
      freeSrc(ends.src, ends.srcPad, padsOf(ends.sink, false, ends.sinkPad));
  if (auto* why = std::get_if<std::string>(&src)) return *why;
  const auto sink =
      freeSink(ends.sink, ends.sinkPad,
               padsOf(ends.src, true, std::get<SrcEnd>(src).key.templateName));
  if (auto* why = std::get_if<std::string>(&sink)) return *why;
  if (leadsTo(graph_, ends.sink, ends.src))
    return ouroboros(ends.src, ends.sink);

  for (const auto& p : sinkPadProps) {
    if (auto why = sinkPadProblem(std::get<SinkPadKey>(sink), p.first))
      return why;
  }

  const auto& [key, request] = std::get<SrcEnd>(src);
  if (request) {
    int& count = graph_.find(key.element)->requestSrc[key.templateName];
    count = std::max(count, key.ordinal + 1);
  }
  graph_.add(Graph::Link{key, std::get<SinkPadKey>(sink), caps, sinkPadProps});
  return std::nullopt;
}

Why Editor::disconnect(const std::string& element, const std::string& pad) {
  const auto key = linkedSrc(graph_, element, pad);
  if (auto* why = std::get_if<std::string>(&key)) return *why;
  unlink(graph_, std::get<SrcPadKey>(key));
  return std::nullopt;
}

Why Editor::setCaps(const std::string& element, const std::string& pad,
                    const std::string& caps) {
  const auto key = linkedSrc(graph_, element, pad);
  if (auto* why = std::get_if<std::string>(&key)) return *why;
  for (Graph::Link& l : graph_.links()) {
    if (l.src == std::get<SrcPadKey>(key)) l.caps = caps;
  }
  return std::nullopt;
}

Why Editor::sinkPadProblem(const SinkPadKey& pad,
                           const std::string& property) const {
  const Pads known = padsOf(pad.element, false, pad.name);
  if (known.empty()) return std::nullopt;
  const auto& all = known[0].padProperties;
  const bool has = std::any_of(all.begin(), all.end(), [&](const auto& p) {
    return p.name == property && p.writable;
  });
  return has ? Why{}
             : "the pad " + model::displayName(pad) + " has no property " +
                   property;
}

Why Editor::setSinkPadProperties(
    const std::string& element, const std::string& pad,
    const std::map<std::string, std::optional<std::string>>& values) {
  const auto key = linkedSrc(graph_, element, pad);
  if (auto* why = std::get_if<std::string>(&key)) return *why;
  Graph::Link& link = *std::find_if(
      graph_.links().begin(), graph_.links().end(),
      [&](const auto& l) { return l.src == std::get<SrcPadKey>(key); });
  auto after = link.sinkPadProps;
  for (const auto& [property, value] : values) {
    if (!value && after.erase(property)) continue;
    if (auto why = sinkPadProblem(link.sink, property)) return why;
    if (value) after[property] = *value;
  }
  link.sinkPadProps = after;
  return std::nullopt;
}

}  // namespace gps::doc
