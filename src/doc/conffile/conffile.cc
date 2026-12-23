// conffile.cc – see conffile.h.
// SPDX-License-Identifier: MIT
#include "doc/conffile/conffile.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "model/graph/graph.h"
#include "model/padkey/padkey.h"

namespace gps::doc {
namespace {

using model::Graph;

std::string Unescape(const std::string& value) {
  std::string out;
  for (size_t i = 0; i < value.size(); ++i) {
    if (value[i] != '\\' || i + 1 >= value.size()) {
      out += value[i];
      continue;
    }
    const char next = value[++i];
    out += next == 'n' ? '\n' : next == 'r' ? '\r' : next;
  }
  return out;
}

std::string Escape(const std::string& value) {
  std::string out;
  for (char c : value) {
    if (c == '\\') {
      out += "\\\\";
    } else if (c == '\n') {
      out += "\\n";
    } else if (c == '\r') {
      out += "\\r";
    } else {
      out += c;
    }
  }
  return out;
}

bool ValidName(const std::string& name) {
  return !name.empty() && std::all_of(name.begin(), name.end(), [](char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
  });
}

int Count(const std::string& text) {
  return std::max(0, std::atoi(text.c_str()));
}

bool StartsWith(const std::string& text, const char* prefix) {
  return text.rfind(prefix, 0) == 0;
}

struct Section {
  std::string kind, name;
  int line = 0;
  std::vector<std::pair<std::string, std::string>> keys;

  const std::string* Get(const std::string& key) const {
    for (const auto& kv : keys) {
      if (kv.first == key) return &kv.second;
    }
    return nullptr;
  }
};

void Put(std::ostringstream& out, const std::string& key,
         const std::string& value) {
  out << key << "=" << Escape(value) << "\n";
}

}  // namespace

std::variant<Graph, ConfError> ReadConf(std::string_view text) {
  // 1. Cut the text into sections.
  std::vector<Section> sections;
  std::istringstream in{std::string(text)};
  std::string raw;
  int line_no = 0;
  while (std::getline(in, raw)) {
    ++line_no;
    if (!raw.empty() && raw.back() == '\r') raw.pop_back();
    if (raw.empty() || raw[0] == '#') continue;
    if (raw[0] == '[') {
      if (raw.back() != ']') {
        return ConfError{line_no, "unclosed section header"};
      }
      const std::string head = raw.substr(1, raw.size() - 2);
      const size_t colon = head.find(':');
      Section s;
      s.kind = head.substr(0, colon);
      if (colon != std::string::npos) s.name = head.substr(colon + 1);
      s.line = line_no;
      sections.push_back(s);
      continue;
    }
    const size_t eq = raw.find('=');
    if (eq == std::string::npos) {
      return ConfError{line_no, "expected key=value"};
    }
    if (sections.empty()) {
      return ConfError{line_no, "key before the first section"};
    }
    sections.back().keys.emplace_back(raw.substr(0, eq),
                                      Unescape(raw.substr(eq + 1)));
  }

  // 2. Read them in order.
  Graph graph;
  Graph::Header header;
  bool has_header = false;
  std::set<std::string> element_names, expose_names, template_ids;
  for (const Section& s : sections) {
    if (s.kind == "gstpipestudio") {
      has_header = true;
      const std::string* version = s.Get("version");
      if (!version || *version != "1") {
        return ConfError{s.line, "unsupported version"};
      }
      if (const std::string* v = s.Get("name")) header.name = *v;
      if (const std::string* v = s.Get("complete")) header.complete = *v == "1";
      if (const std::string* v = s.Get("next")) {
        header.next = std::max(header.next, Count(*v));
      }
      if (const std::string* v = s.Get("revision")) header.revision = Count(*v);
    } else if (s.kind == "element") {
      if (!ValidName(s.name)) {
        return ConfError{s.line, "bad element name '" + s.name + "'"};
      }
      if (!element_names.insert(s.name).second) {
        return ConfError{s.line, "a second element named " + s.name};
      }
      const std::string* factory = s.Get("factory");
      if (!factory || factory->empty()) {
        return ConfError{s.line, "element without factory"};
      }
      Graph::Element e;
      e.name = s.name;
      e.factory = *factory;
      for (const auto& kv : s.keys) {
        if (kv.first == "group") {
          e.group = kv.second;
        } else if (StartsWith(kv.first, "prop.")) {
          e.props[kv.first.substr(5)] = kv.second;
        } else if (StartsWith(kv.first, "request.")) {
          e.request_src[kv.first.substr(8)] = Count(kv.second);
        } else if (StartsWith(kv.first, "requestsink.")) {
          e.request_sink[kv.first.substr(12)] = Count(kv.second);
        }
      }
      graph.Add(e);
      header.next = std::max(header.next, model::SuffixOf(e.name) + 1);
    } else if (s.kind == "link") {
      const std::string *src = s.Get("src"), *src_pad = s.Get("srcpad"),
                        *sink = s.Get("sink"), *sink_pad = s.Get("sinkpad");
      if (!src || !src_pad || !sink || !sink_pad) {
        return ConfError{s.line, "link needs src, srcpad, sink and sinkpad"};
      }
      const auto key = model::SrcFromText(*src, *src_pad);
      if (!key || sink_pad->empty()) {
        return ConfError{s.line, "link has an empty pad"};
      }
      Graph::Link l;
      l.src = *key;
      l.sink = {*sink, *sink_pad};
      if (const std::string* caps = s.Get("caps")) l.caps = *caps;
      for (const auto& kv : s.keys) {
        if (StartsWith(kv.first, "padprop.")) {
          l.sink_pad_props[kv.first.substr(8)] = kv.second;
        }
      }
      graph.Add(l);
    } else if (s.kind == "expose") {
      const std::string* target = s.Get("target");
      const size_t dot = target ? target->find('.') : std::string::npos;
      if (dot == std::string::npos || s.name.empty()) {
        return ConfError{s.line, "expose needs target=element.property"};
      }
      if (!expose_names.insert(s.name).second) {
        return ConfError{s.line, "a second parameter named " + s.name};
      }
      graph.Add(Graph::Expose{s.name, target->substr(0, dot),
                              target->substr(dot + 1)});
    } else if (s.kind == "template") {
      if (s.name.empty() || !template_ids.insert(s.name).second) {
        return ConfError{s.line, "template section needs a unique id"};
      }
      const std::string* name = s.Get("template");
      if (!name || name->empty()) {
        return ConfError{s.line, "template section needs a name"};
      }
      graph.Add(Graph::Template{s.name, s.keys});
    }
  }
  if (!has_header) return ConfError{1, "missing [gstpipestudio] section"};
  graph.SetHeader(header);
  return graph;
}

std::string WriteConf(const Graph& graph) {
  std::ostringstream out;
  const Graph::Header& h = graph.header();
  out << "[gstpipestudio]\nversion=1\n";
  Put(out, "name", h.name);
  out << "complete=" << (h.complete ? 1 : 0) << "\n";
  out << "next=" << h.next << "\n";
  if (h.revision) out << "revision=" << h.revision << "\n";
  for (const Graph::Element& e : graph.elements()) {
    out << "\n[element:" << e.name << "]\n";
    Put(out, "factory", e.factory);
    if (!e.group.empty()) Put(out, "group", e.group);
    for (const auto& r : e.request_src) {
      out << "request." << r.first << "=" << r.second << "\n";
    }
    for (const auto& r : e.request_sink) {
      out << "requestsink." << r.first << "=" << r.second << "\n";
    }
    for (const auto& p : e.props) Put(out, "prop." + p.first, p.second);
  }
  int n = 0;
  for (const Graph::Link& l : graph.links()) {
    out << "\n[link:" << n++ << "]\n";
    Put(out, "src", l.src.element);
    Put(out, "srcpad", model::PadText(l.src));
    Put(out, "sink", l.sink.element);
    Put(out, "sinkpad", l.sink.name);
    if (!l.caps.empty()) Put(out, "caps", l.caps);
    for (const auto& p : l.sink_pad_props) {
      Put(out, "padprop." + p.first, p.second);
    }
  }
  for (const Graph::Expose& x : graph.exposed()) {
    out << "\n[expose:" << x.name << "]\n";
    Put(out, "target", x.element + "." + x.property);
  }
  for (const Graph::Template& t : graph.templates()) {
    out << "\n[template:" << t.id << "]\n";
    for (const auto& kv : t.keys) Put(out, kv.first, kv.second);
  }
  return out.str();
}

}  // namespace gps::doc
