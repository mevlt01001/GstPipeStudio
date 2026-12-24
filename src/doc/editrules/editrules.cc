// editrules.cc – see editrules.h.
// SPDX-License-Identifier: MIT
#include "doc/editrules/editrules.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"

namespace gps::doc {
namespace {

using model::Graph;
using model::PadPresence;
using model::SinkPadKey;
using model::SrcPadKey;
using Template = model::PadTemplateInfo;

std::string Joined(const std::vector<std::string>& names) {
  std::string out;
  for (const std::string& n : names) out += (out.empty() ? "" : ", ") + n;
  return out;
}

// Who asks for it may have made a slip: the names there are help on.
std::string NoElement(const Graph& g, const std::string& name) {
  std::string names;
  for (const auto& e : g.elements()) names += ", " + e.name;
  for (const auto& t : g.templates()) names += ", " + t.id;
  return "there is no element named " + name +
         (names.empty() ? ". There is none yet"
                        : ". These are there: " + names.substr(2));
}

const Graph::Template* ReferenceNamed(const Graph& g, const std::string& id) {
  for (const Graph::Template& t : g.templates()) {
    if (t.id == id && g.IsReference(t)) return &t;
  }
  return nullptr;
}

// The document as it is read back: a name with a line break or "=" would not be
// the same one.
bool IsPlain(const std::string& name) {
  return !name.empty() &&
         std::none_of(name.begin(), name.end(),
                      [](unsigned char c) { return c < ' ' || c == '='; });
}

// ---- links

auto LinkFrom(const Graph& g, const SrcPadKey& key) {
  return std::find_if(g.links().begin(), g.links().end(),
                      [&](const auto& l) { return l.src == key; });
}
bool Linked(const Graph& g, const SrcPadKey& key) {
  return LinkFrom(g, key) != g.links().end();
}
bool Linked(const Graph& g, const SinkPadKey& key) {
  return !key.IsRequestTemplate() &&
         std::any_of(g.links().begin(), g.links().end(),
                     [&](const auto& l) { return l.sink == key; });
}

int FirstFree(const Graph& g, const SrcPadKey& of) {
  int k = 0;
  while (Linked(g, {of.element, of.template_name, k})) ++k;
  return k;
}

// True when following links from one element comes to another. What is inside a
// reference is not known: it ends there.
bool LeadsTo(const Graph& g, const std::string& from, const std::string& to) {
  std::set<std::string> seen;
  std::vector<std::string> todo{from};
  while (!todo.empty()) {
    const std::string at = todo.back();
    todo.pop_back();
    if (!g.Find(at) || !seen.insert(at).second) continue;
    if (at == to) return true;
    for (const auto& l : g.links()) {
      if (l.src.element == at) todo.push_back(l.sink.element);
    }
  }
  return false;
}

std::string Ouroboros(const std::string& src, const std::string& sink) {
  if (src == sink) {
    return "Ouroboros!: You cannot link '" + src +
           "' back into itself — an element cannot eat its own tail!";
  }
  return "Ouroboros!: Linking '" + src + "' into '" + sink +
         "' creates a closed loop — pipelines cannot eat their own tail!";
}

void Unlink(Graph& g, const SrcPadKey key) {
  g.links().erase(LinkFrom(g, key));
  Graph::Element* e = g.Find(key.element);
  if (!e || key.ordinal < 0) return;
  const auto asked = e->request_src.find(key.template_name);
  if (asked == e->request_src.end()) return;  // a Sometimes pad
  if (--asked->second <= 0) e->request_src.erase(asked);
  for (Graph::Link& l : g.links()) {
    if (l.src.element == key.element &&
        l.src.template_name == key.template_name &&
        l.src.ordinal > key.ordinal) {
      --l.src.ordinal;
    }
  }
}

// The one link a src pad names: the pad itself, its template, or "" for any.
std::variant<SrcPadKey, std::string> LinkedSrc(const Graph& g,
                                               const std::string& element,
                                               const std::string& pad) {
  if (!g.Find(element) && !ReferenceNamed(g, element)) {
    return NoElement(g, element);
  }
  const auto asked = model::SrcFromText(element, pad);
  if (asked && Linked(g, *asked)) return *asked;
  std::vector<SrcPadKey> found;
  std::vector<std::string> names;
  for (const auto& l : g.links()) {
    if (l.src.element != element ||
        (asked && (asked->ordinal >= 0 ||
                   l.src.template_name != asked->template_name))) {
      continue;
    }
    found.push_back(l.src);
    names.push_back(model::PadText(l.src));
  }
  if (found.size() == 1) return found[0];
  if (found.empty()) {
    return element + " has no linked src pad" + (pad.empty() ? "" : " " + pad);
  }
  return element + " has several linked src pads, name one: " + Joined(names);
}

// ---- which pad a new link goes to

// The template a pad's name means; "" lets it choose among those that are free
// and fit one of the others.
std::variant<Template, std::string> Choose(
    const std::string& element, const std::vector<Template>& pads, bool src,
    const std::string& pad, const std::function<bool(const Template&)>& is_free,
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
      if (model::FitsTemplate(pad, t.name)) {
        return element + " has no pad " + pad + "; its pads are made from " +
               t.name;
      }
    }
    return element + " has no" + side + " " + pad + "; it has " + Joined(names);
  }
  std::vector<Template> can;
  for (const Template& t : pads) {
    if (t.presence == PadPresence::kAlways) can.push_back(t);
  }
  if (can.empty()) can = pads;
  if (can.size() == 1) return can[0];
  can.erase(std::remove_if(can.begin(), can.end(),
                           [&](const Template& t) { return !is_free(t); }),
            can.end());
  if (can.size() == 1) return can[0];
  if (can.empty()) return element + " has no free" + side;
  std::vector<Template> fit;
  for (const Template& t : can) {
    if (std::any_of(others.begin(), others.end(), [&](const Template& o) {
          return model::MayMeet(t.structures, o.structures);
        })) {
      fit.push_back(t);
    }
  }
  if (fit.size() == 1) return fit[0];
  std::vector<std::string> names;
  for (const Template& t : fit.empty() ? can : fit) names.push_back(t.name);
  return element + " has several" + side + "s, name one: " + Joined(names);
}

// ---- template copies

// Takes the traces of something that is gone out of the template copies'
// records.
void Forget(Graph& g, const std::string& name) {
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
void DropEmptyCopies(Graph& g, std::string id) {
  while (!id.empty() && !g.Holds(id)) {
    auto t = std::find_if(g.templates().begin(), g.templates().end(),
                          [&](const auto& x) { return x.id == id; });
    if (t == g.templates().end()) return;
    const std::string* parent = t->Get("parent");
    const std::string outer = parent ? *parent : "";
    g.templates().erase(t);
    Forget(g, id);
    id = outer;
  }
}

// A box, its links, its parameters and what named it.
void TakeOut(Graph& g, const std::string& name) {
  const Graph::Element* element = g.Find(name);
  const std::string group = element ? element->group : "";
  const auto into = [&](const Graph::Link& l) {
    return l.sink.element == name;
  };
  for (;;) {
    const auto l = std::find_if(g.links().begin(), g.links().end(), into);
    if (l == g.links().end()) break;
    Unlink(g, l->src);
  }
  const auto drop = [](auto& list, auto gone) {
    list.erase(std::remove_if(list.begin(), list.end(), gone), list.end());
  };
  drop(g.links(), [&](const auto& l) { return l.src.element == name; });
  drop(g.exposed(), [&](const auto& x) { return x.element == name; });
  if (element) {
    drop(g.elements(), [&](const auto& e) { return e.name == name; });
  } else {
    drop(g.templates(), [&](const auto& t) { return t.id == name; });
  }
  Forget(g, name);
  DropEmptyCopies(g, group);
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

  bool PadsKnown() const { return !all.empty(); }
  Pads pads(bool src) const {
    Pads out;
    for (const Template& t : all) {
      if (t.is_src == src) out.push_back(t);
    }
    return out;
  }
  const Graph::Expose* Parameter(
      const std::string& name) const {  // of a reference's template
    if (!content) return nullptr;
    for (const Graph::Expose& x : content->exposed()) {
      if (x.name == name) return &x;
    }
    return nullptr;
  }

  // A pad or a property whose owner's are not known.
  Why AsWritten(const std::string& name, const std::string& text,
                const char* what) const {
    if (!element && !model::SplitMember(text)) {
      return name + " is a template reference: name its " + what +
             " as <element inside>.<" + what + ">";
    }
    if (text.empty()) {
      return "name the " + std::string(what) + " of " + name +
             ": the registry does not know its " + what + "s";
    }
    return std::nullopt;
  }
  Why PropertyProblem(const std::string& name,
                      const std::string& property) const {
    if (!info) return AsWritten(name, property, "property");
    for (const model::PropertyInfo& p : info->properties) {
      if (p.name != property) continue;
      return p.writable ? Why{} : name + "." + property + " cannot be written";
    }
    return name + " (" + element->factory + ") has no property " + property;
  }
  Why ParameterProblem(const std::string& property,
                       const std::string& tmpl) const {
    if (!content || Parameter(property)) return std::nullopt;
    std::vector<std::string> names;
    for (const auto& x : content->exposed()) names.push_back(x.name);
    return "template " + tmpl + " has no parameter " + property + "; it has " +
           (names.empty() ? "none" : Joined(names));
  }
};

std::vector<Template> OpenPads(const Graph& content, engine::Catalog& catalog) {
  std::vector<Template> out;
  for (const Graph::Element& e : content.elements()) {
    const auto answer = catalog.Factory(e.factory);
    const auto* info = std::get_if<model::FactoryInfo>(&answer);
    if (!info) continue;
    for (Template t : info->pad_templates) {
      const bool taken =
          t.is_src
              ? t.presence == PadPresence::kRequest ||
                    std::any_of(content.links().begin(), content.links().end(),
                                [&](const auto& l) {
                                  return l.src.element == e.name &&
                                         l.src.template_name == t.name;
                                })
              : Linked(content, SinkPadKey{e.name, t.name});
      if (taken) continue;
      t.name = e.name + "." + t.name;
      out.push_back(std::move(t));
    }
  }
  return out;
}

std::optional<Editor::Node> Editor::NodeOf(const std::string& name) const {
  Node node;
  if ((node.element = graph_.Find(name))) {
    auto answer = catalog_.Factory(node.element->factory);
    if (auto* info = std::get_if<model::FactoryInfo>(&answer)) {
      node.all = info->pad_templates;
      node.info = std::move(*info);
    }
    return node;
  }
  const Graph::Template* reference = ReferenceNamed(graph_, name);
  if (!reference) return std::nullopt;
  if (!templates_) return node;
  auto content = templates_(*reference->Get("template"));
  if (auto* g = std::get_if<Graph>(&content)) {
    node.all = OpenPads(*g, catalog_);
    node.content = std::move(*g);
  }
  return node;
}

// ---- elements

Graph PartOf(const Graph& graph, const std::set<std::string>& boxes) {
  Graph part = graph;
  std::vector<std::string> others;
  for (const auto& e : graph.elements()) {
    if (!boxes.contains(e.name)) others.push_back(e.name);
  }
  for (const auto& t : graph.templates()) {
    if (graph.IsReference(t) && !boxes.contains(t.id)) others.push_back(t.id);
  }
  for (const std::string& box : others) TakeOut(part, box);
  Graph::Header header = part.header();
  header.complete = false;
  part.SetHeader(header);
  return part;
}

std::variant<Editor::Added, std::string> Editor::Add(const std::string& factory,
                                                     const Values& properties) {
  auto answer = catalog_.Factory(factory);
  if (auto* why = std::get_if<std::string>(&answer)) return *why;
  model::ElementNames names(graph_);
  Graph::Element e;
  e.name = names.Fresh(factory);
  e.factory = factory;
  e.props = properties;
  Node node;
  node.element = &e;
  node.info = std::get<model::FactoryInfo>(std::move(answer));
  for (const auto& p : properties) {
    if (auto why = node.PropertyProblem(e.name, p.first)) return *why;
  }
  graph_.Add(e);
  Graph::Header header = graph_.header();
  header.next = names.next();
  graph_.SetHeader(header);
  return Added{{e.name}};
}

std::variant<Editor::Added, std::string> Editor::AddAfter(
    const std::string& factory, const Values& properties,
    const std::string& element, const std::string& pad, bool before_caps) {
  if (!NodeOf(element)) return NoElement(graph_, element);
  auto added = Add(factory, properties);
  if (!std::holds_alternative<Added>(added)) return added;
  const std::string name = std::get<Added>(added).names[0];
  const auto named = model::SrcFromText(element, pad);
  if (named && Linked(graph_, *named)) {
    if (auto why = PutBetween(name, *named, before_caps)) return *why;
    return added;
  }
  const Why why = Connect({element, pad, name, ""}, "");
  if (!why) return added;
  const auto only = LinkedSrc(graph_, element, "");
  if (!pad.empty() || !std::holds_alternative<SrcPadKey>(only)) return *why;
  if (auto between = PutBetween(name, std::get<SrcPadKey>(only), before_caps)) {
    return *between;
  }
  return added;
}

// The link out keeps the old one's place in the document: Request sink pads are
// made in that order, and a muxer's pictures stay in theirs.
Why Editor::PutBetween(const std::string& name, const SrcPadKey& behind,
                       bool before_caps) {
  const Graph::Link was = *LinkFrom(graph_, behind);
  const auto sink =
      FreeSink(name, "", PadsOf(behind.element, true, behind.template_name));
  if (auto* why = std::get_if<std::string>(&sink)) return *why;
  const auto src =
      FreeSrc(name, "", PadsOf(was.sink.element, false, was.sink.name));
  if (auto* why = std::get_if<std::string>(&src)) return *why;
  const auto& [key, request] = std::get<SrcEnd>(src);
  if (request) graph_.Find(name)->request_src[key.template_name] = 1;
  for (Graph::Link& l : graph_.links()) {
    if (l.src != behind) continue;
    l.src = key;
    l.caps = before_caps ? was.caps : "";
    break;
  }
  graph_.Add(Graph::Link{
      behind, std::get<SinkPadKey>(sink), before_caps ? "" : was.caps, {}});
  return std::nullopt;
}

std::variant<Editor::Added, std::string> Editor::AddTemplate(
    const std::string& name, const Values& parameters) {
  if (!IsPlain(name)) return "'" + name + "' cannot be a template's name";
  Node node;
  if (templates_) {
    auto content = templates_(name);
    if (auto* why = std::get_if<std::string>(&content)) {
      return "template " + name + ": " + *why;
    }
    node.content = std::get<Graph>(std::move(content));
  }
  model::ElementNames names(graph_);
  Graph::Template t{names.Fresh(name), {{"template", name}}};
  for (const auto& [parameter, value] : parameters) {
    if (auto why = node.ParameterProblem(parameter, name)) return *why;
    t.keys.emplace_back("prop." + parameter, value);
  }
  graph_.Add(t);
  Graph::Header header = graph_.header();
  header.next = names.next();
  graph_.SetHeader(header);
  return Added{{t.id}};
}

std::variant<Editor::Added, std::string> Editor::Duplicate(
    const std::set<std::string>& boxes) {
  for (const std::string& box : boxes) {
    if (!graph_.Find(box) && !ReferenceNamed(graph_, box)) {
      return NoElement(graph_, box);
    }
  }
  return Append(PartOf(graph_, boxes));
}

std::variant<Editor::Added, std::string> Editor::Append(const Graph& other) {
  const Graph before = graph_;
  std::map<std::string, std::string> named;
  Added added;
  model::ElementNames names(graph_);
  for (Graph::Element e : other.elements()) {
    e.name = named[e.name] = names.Fresh(e.factory);
    e.group.clear();
    added.names.push_back(e.name);
    graph_.Add(e);
  }
  Graph::Header header = graph_.header();
  header.next = names.next();
  graph_.SetHeader(header);
  for (const Graph::Template& t : other.templates()) {
    if (!other.IsReference(t)) continue;  // its elements came without it
    const std::string* name = t.Get("template");
    Values parameters;
    for (const auto& [key, value] : t.keys) {
      if (key.starts_with("prop.")) parameters[key.substr(5)] = value;
    }
    const auto reference = AddTemplate(name ? *name : "", parameters);
    if (const auto* why = std::get_if<std::string>(&reference)) {
      graph_ = before;
      return *why;
    }
    named[t.id] = std::get<Added>(reference).names[0];
    added.names.push_back(named[t.id]);
  }
  for (Graph::Link l : other.links()) {
    l.src.element = named[l.src.element];
    l.sink.element = named[l.sink.element];
    graph_.Add(l);
  }
  return added;
}

Why Editor::Remove(const std::string& name, bool heal) {
  const Graph::Element* element = graph_.Find(name);
  if (!element && !ReferenceNamed(graph_, name)) return NoElement(graph_, name);

  std::vector<Graph::Link*> in, out;
  for (Graph::Link& l : graph_.links()) {
    if (l.sink.element == name) {
      in.push_back(&l);
    } else if (l.src.element == name) {
      out.push_back(&l);
    }
  }
  if (heal && in.size() == 1 &&
      out.size() == 1) {  // the link into it goes on to what it was linked to
    if (in[0]->caps.empty()) in[0]->caps = out[0]->caps;
    in[0]->sink = out[0]->sink;
    in[0]->sink_pad_props = out[0]->sink_pad_props;
  }
  TakeOut(graph_, name);
  return std::nullopt;
}

Why Editor::SetProperties(
    const std::string& element,
    const std::map<std::string, std::optional<std::string>>& values) {
  const auto node = NodeOf(element);
  if (!node) return NoElement(graph_, element);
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
              node->ParameterProblem(parameter, *reference.Get("template"))) {
        return why;
      }
      if (value) keys.emplace_back(key, *value);
    }
    reference.keys = keys;
    return std::nullopt;
  }
  Values after = node->element->props;
  for (const auto& [property, value] : values) {
    if (!value && after.erase(property)) {
      continue;  // what the document holds can always go
    }
    if (auto why = node->PropertyProblem(element, property)) return why;
    if (value) after[property] = *value;
  }
  graph_.Find(element)->props = after;
  return std::nullopt;
}

Why Editor::Expose(const std::string& name, const std::string& element,
                   const std::string& asked) {
  if (!IsPlain(name)) {
    return "'" + name +
           "' cannot be a parameter's name";  // a .conf section, "name=value"
  }
  const auto node = NodeOf(element);
  if (!node) return NoElement(graph_, element);
  const Graph::Expose* parameter = node->Parameter(asked);
  const std::string property =
      parameter ? parameter->element + "." + parameter->property : asked;
  if (auto why = node->PropertyProblem(element, property)) return why;
  for (Graph::Expose& x : graph_.exposed()) {
    if (x.name != name) continue;
    x = {name, element, property};
    return std::nullopt;
  }
  graph_.Add(Graph::Expose{name, element, property});
  return std::nullopt;
}

Why Editor::Unexpose(const std::string& name) {
  const auto gone = std::erase_if(
      graph_.exposed(), [&](const Graph::Expose& x) { return x.name == name; });
  if (gone == 0) return "there is no parameter named " + name;
  return std::nullopt;
}

// ---- links

Editor::Pads Editor::PadsOf(const std::string& element, bool src,
                            const std::string& pad) const {
  const auto node = NodeOf(element);
  if (!node || !node->PadsKnown()) return {};
  Pads all = node->pads(src);
  if (!pad.empty()) {
    all.erase(std::remove_if(all.begin(), all.end(),
                             [&](const Template& t) { return t.name != pad; }),
              all.end());
  }
  return all;
}

std::variant<Editor::SrcEnd, std::string> Editor::FreeSrc(
    const std::string& element, const std::string& pad, const Pads& others) {
  const auto node = NodeOf(element);
  if (!node) return NoElement(graph_, element);
  SrcPadKey key{element, "", -1};
  if (const auto asked = model::SrcFromText(element, pad)) key = *asked;
  bool request = false;
  if (!node->PadsKnown()) {
    if (auto why = node->AsWritten(element, pad, "pad")) return *why;
  } else {
    auto chosen = Choose(
        element, node->pads(true), true, key.template_name,
        [&](const Template& t) {
          return t.presence != PadPresence::kAlways ||
                 !Linked(graph_, SrcPadKey{element, t.name, -1});
        },
        others);
    if (auto* why = std::get_if<std::string>(&chosen)) return *why;
    const Template& t = std::get<Template>(chosen);
    key.template_name = t.name;
    request = t.presence == PadPresence::kRequest;
    if (t.presence == PadPresence::kAlways) {
      if (key.ordinal >= 0) {
        return element + " has no src pad " + pad + "; " + t.name +
               " is one pad";
      }
    } else if (key.ordinal < 0) {
      key.ordinal = FirstFree(graph_, key);
    } else if (request) {
      const auto asked = node->element->request_src.find(t.name);
      const int count =
          asked == node->element->request_src.end() ? 0 : asked->second;
      if (key.ordinal >
          count) {  // the ones between would be pads without a link
        return "the next pad " + element + " makes from " + t.name + " is " +
               model::PadText({element, t.name, count});
      }
    }
  }
  if (const auto l = LinkFrom(graph_, key); l != graph_.links().cend()) {
    return model::DisplayName(key) + " is linked already, to " +
           model::DisplayName(l->sink);
  }
  return SrcEnd{key, request};
}

std::variant<SinkPadKey, std::string> Editor::FreeSink(
    const std::string& element, const std::string& pad, const Pads& others) {
  const auto node = NodeOf(element);
  if (!node) return NoElement(graph_, element);
  SinkPadKey key{element, pad};
  if (!node->PadsKnown()) {
    if (auto why = node->AsWritten(element, pad, "pad")) return *why;
  } else {
    auto chosen = Choose(
        element, node->pads(false), false, pad,
        [&](const Template& t) {
          return !Linked(graph_, SinkPadKey{element, t.name});
        },
        others);
    if (auto* why = std::get_if<std::string>(&chosen)) return *why;
    key.name = std::get<Template>(chosen).name;
  }
  if (Linked(graph_, key)) {
    return model::DisplayName(key) + " is linked already";
  }
  return key;
}

Why Editor::Connect(const Ends& ends, const std::string& caps,
                    const Values& sink_pad_props) {
  const auto src =
      FreeSrc(ends.src, ends.src_pad, PadsOf(ends.sink, false, ends.sink_pad));
  if (auto* why = std::get_if<std::string>(&src)) return *why;
  const auto sink =
      FreeSink(ends.sink, ends.sink_pad,
               PadsOf(ends.src, true, std::get<SrcEnd>(src).key.template_name));
  if (auto* why = std::get_if<std::string>(&sink)) return *why;
  if (LeadsTo(graph_, ends.sink, ends.src)) {
    return Ouroboros(ends.src, ends.sink);
  }

  for (const auto& p : sink_pad_props) {
    if (auto why = SinkPadProblem(std::get<SinkPadKey>(sink), p.first)) {
      return why;
    }
  }

  const auto& [key, request] = std::get<SrcEnd>(src);
  if (request) {
    int& count = graph_.Find(key.element)->request_src[key.template_name];
    count = std::max(count, key.ordinal + 1);
  }
  graph_.Add(
      Graph::Link{key, std::get<SinkPadKey>(sink), caps, sink_pad_props});
  return std::nullopt;
}

Why Editor::Disconnect(const std::string& element, const std::string& pad) {
  const auto key = LinkedSrc(graph_, element, pad);
  if (auto* why = std::get_if<std::string>(&key)) return *why;
  Unlink(graph_, std::get<SrcPadKey>(key));
  return std::nullopt;
}

Why Editor::SetCaps(const std::string& element, const std::string& pad,
                    const std::string& caps) {
  const auto key = LinkedSrc(graph_, element, pad);
  if (auto* why = std::get_if<std::string>(&key)) return *why;
  for (Graph::Link& l : graph_.links()) {
    if (l.src == std::get<SrcPadKey>(key)) l.caps = caps;
  }
  return std::nullopt;
}

Why Editor::SinkPadProblem(const SinkPadKey& pad,
                           const std::string& property) const {
  const Pads known = PadsOf(pad.element, false, pad.name);
  if (known.empty()) return std::nullopt;
  const auto& all = known[0].pad_properties;
  const bool has = std::any_of(all.begin(), all.end(), [&](const auto& p) {
    return p.name == property && p.writable;
  });
  return has ? Why{}
             : "the pad " + model::DisplayName(pad) + " has no property " +
                   property;
}

Why Editor::SetSinkPadProperties(
    const std::string& element, const std::string& pad,
    const std::map<std::string, std::optional<std::string>>& values) {
  const auto key = LinkedSrc(graph_, element, pad);
  if (auto* why = std::get_if<std::string>(&key)) return *why;
  Graph::Link& link = *std::find_if(
      graph_.links().begin(), graph_.links().end(),
      [&](const auto& l) { return l.src == std::get<SrcPadKey>(key); });
  auto after = link.sink_pad_props;
  for (const auto& [property, value] : values) {
    if (!value && after.erase(property)) continue;
    if (auto why = SinkPadProblem(link.sink, property)) return why;
    if (value) after[property] = *value;
  }
  link.sink_pad_props = after;
  return std::nullopt;
}

}  // namespace gps::doc
