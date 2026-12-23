// roles.cc – what a function of a script is given, told by what its body asks
// of it and by its calls (tree.h's RoleOf and Uses).
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cstddef>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "forge/script/kinds.h"
#include "forge/script/tree.h"
#include "forge/spec/spec.h"

namespace gps::forge::script {
namespace {

// The members of a name a body uses: "r", "width" …
void MembersOf(const Expr& e, const std::string& name,
               std::set<std::string>& out) {
  if (e.kind == Expr::Kind::kMember && e.args[0]->kind == Expr::Kind::kName &&
      e.args[0]->text == name) {
    out.insert(e.text);
  }
  for (const auto& a : e.args) MembersOf(*a, name, out);
}
void MembersOf(const std::vector<Stmt>& body, const std::string& name,
               std::set<std::string>& out) {
  for (const Stmt& s : body) {
    if (s.target) MembersOf(*s.target, name, out);
    if (s.value) MembersOf(*s.value, name, out);
    for (const auto& c : s.conditions) MembersOf(*c, name, out);
    for (const auto& b : s.blocks) MembersOf(b, name, out);
  }
}

bool UsesIn(const Expr& e, const std::string& name) {
  return (e.kind == Expr::Kind::kName && e.text == name) ||
         std::any_of(e.args.begin(), e.args.end(),
                     [&](const auto& a) { return UsesIn(*a, name); });
}

}  // namespace

bool Uses(const std::vector<Stmt>& body, const std::string& name) {
  const auto in = [&](const std::unique_ptr<Expr>& e) {
    return e != nullptr && UsesIn(*e, name);
  };
  return std::any_of(body.begin(), body.end(), [&](const Stmt& s) {
    return in(s.target) || in(s.value) ||
           std::any_of(s.conditions.begin(), s.conditions.end(), in) ||
           std::any_of(s.lines.begin(), s.lines.end(),
                       [&](const std::string& l) {
                         return l.find(name) != std::string::npos;
                       }) ||
           std::any_of(s.blocks.begin(), s.blocks.end(),
                       [&](const auto& b) { return Uses(b, name); });
  });
}

namespace {

// A list by what is asked of this name.
bool ListIn(const Expr& e, const std::string& name) {
  const auto is = [&](const Expr& a) {
    return a.kind == Expr::Kind::kName && a.text == name;
  };
  const bool here = (e.kind == Expr::Kind::kIndex && is(*e.args[0])) ||
                    (e.kind == Expr::Kind::kMember && is(*e.args[0]) &&
                     IsListMethod(e.text)) ||
                    (e.kind == Expr::Kind::kBinary && e.text.ends_with("in") &&
                     is(*e.args[1])) ||
                    (e.kind == Expr::Kind::kCall && e.args.size() == 2 &&
                     (e.args[0]->text == "len" || e.args[0]->text == "sum") &&
                     is(*e.args[1]));
  return here || std::any_of(e.args.begin(), e.args.end(),
                             [&](const auto& a) { return ListIn(*a, name); });
}
bool ListIn(const std::vector<Stmt>& body, const std::string& name) {
  const auto in = [&](const std::unique_ptr<Expr>& e) {
    return e != nullptr && ListIn(*e, name);
  };
  return std::any_of(body.begin(), body.end(), [&](const Stmt& s) {
    return in(s.target) || in(s.value) ||
           (s.kind == Stmt::Kind::kFor && s.value->kind == Expr::Kind::kName &&
            s.value->text == name) ||
           std::any_of(s.conditions.begin(), s.conditions.end(), in) ||
           std::any_of(s.blocks.begin(), s.blocks.end(),
                       [&](const auto& b) { return ListIn(b, name); });
  });
}

// A call of this function that gives it an object in this place.
bool GivesObject(const Expr& e, const std::string& function, size_t place,
                 const std::set<std::string>& objects) {
  if (e.kind == Expr::Kind::kCall && e.args[0]->kind == Expr::Kind::kName &&
      e.args[0]->text == function && e.args.size() > place + 1) {
    const Expr& given = *e.args[place + 1];
    if (given.kind == Expr::Kind::kName && objects.count(given.text)) {
      return true;
    }
  }
  return std::any_of(e.args.begin(), e.args.end(), [&](const auto& a) {
    return GivesObject(*a, function, place, objects);
  });
}
bool GivesObject(const std::vector<Stmt>& body, const std::string& function,
                 size_t place, const std::set<std::string>& objects) {
  const auto in = [&](const std::unique_ptr<Expr>& e) {
    return e != nullptr && GivesObject(*e, function, place, objects);
  };
  return std::any_of(body.begin(), body.end(), [&](const Stmt& s) {
    std::set<std::string> inside = objects;
    if (s.kind == Stmt::Kind::kFor && s.value->kind == Expr::Kind::kCall &&
        s.value->args[0]->text == "objects") {
      inside.insert(s.op);
    }
    return in(s.value) ||
           std::any_of(s.conditions.begin(), s.conditions.end(), in) ||
           std::any_of(s.blocks.begin(), s.blocks.end(), [&](const auto& b) {
             return GivesObject(b, function, place, inside);
           });
  });
}

}  // namespace

Role RoleOf(const Tree& tree, const Top& function, const std::string& param,
            Archetype kind) {
  if (ListIn(function.body, param)) return Role::kList;
  std::set<std::string> members;
  MembersOf(function.body, param, members);
  if (members.empty()) return Role::kValue;
  const HookShape* shape = ShapeOf(kind);
  const Type given = shape == nullptr ? Type::kError : shape->param;
  if (shape != nullptr && FindsObjects(*shape)) {
    for (const char* m :
         {"label", "confidence", "id", "source", "left", "top"}) {
      if (members.count(m)) return Role::kObject;
    }
    // A frame has pixels() and a width too: its calls tell which it is.
    const auto place = static_cast<size_t>(
        std::find(function.params.begin(), function.params.end(), param) -
        function.params.begin());
    if (std::any_of(tree.tops.begin(), tree.tops.end(), [&](const Top& t) {
          return GivesObject(t.body, function.name, place, {});
        })) {
      return Role::kObject;
    }
  }
  const bool item =
      std::any_of(members.begin(), members.end(), [&](const std::string& m) {
        return given == Type::kFrame ? m == "x" || m == "y" || IsChannel(m)
               : given == Type::kAudio
                   ? m == "value" || m == "channel" || m == "index"
                   : false;
      });
  return item ? Role::kItem : Role::kGiven;
}

}  // namespace gps::forge::script
