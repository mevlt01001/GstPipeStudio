// clients.cc – see clients.h. v2 studio/agents/clients.
// SPDX-License-Identifier: MIT
#include "ai/clients/clients.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "json/json.h"
#include "os/files/files.h"
#include "os/process/process.h"

namespace gps::ai {
namespace {

using Why = std::optional<std::string>;
using json::Value;

const char* const kServer = "gstpipestudio";
const char* const kServers = "mcpServers";
const char* const kSkillPrefix = "gstpipestudio-";

// Files are named from the user's home folder; "": it has none.
struct Kind {
  const char *id, *display_name, *config;
  bool toml;
  std::vector<const char*> signs;  // any of these is there: so is the client
  const char *program, *skills;
  const char* before;  // where it was registered once
};
const Kind kKinds[] = {
    {"antigravity",
     "Antigravity",
     ".gemini/config/mcp_config.json",
     false,
     {".gemini"},
     "",
     "",
     ".gemini/config/plugins/gstpipestudio/mcp_config.json"},
    {"claude-desktop",
     "Claude Desktop",
     ".config/Claude/claude_desktop_config.json",
     false,
     {".config/Claude"},
     "",
     "",
     ""},
    {"claude-code",
     "Claude Code",
     ".claude.json",
     false,
     {".claude.json", ".claude"},
     "claude",
     ".claude/skills",
     ""},
    {"codex",
     "Codex",
     ".codex/config.toml",
     true,
     {".codex"},
     "codex",
     ".agents/skills",
     ""},
};

const Kind* KindOf(const std::string& id) {
  const auto k = std::find_if(std::begin(kKinds), std::end(kKinds),
                              [&](const Kind& x) { return id == x.id; });
  return k == std::end(kKinds) ? nullptr : k;
}

std::string Blankless(const std::string& text) {
  const char* const blank = " \t\r\n";
  const size_t from = text.find_first_not_of(blank);
  return from == std::string::npos
             ? ""
             : text.substr(from, text.find_last_not_of(blank) - from + 1);
}

// The file's text, "" when it is not there.
std::variant<std::string, Why> TextOf(const std::string& path) {
  if (!os::Exists(path)) return std::string();
  if (auto text = os::ReadFile(path)) return *text;
  return Why("cannot read " + path);
}

Why Write(const std::string& path, const std::string& was,
          const std::string& text) {
  return text == was ? std::nullopt : os::WriteFileAtomic(path, text);
}

// ---- a JSON file: {"mcpServers": {"gstpipestudio": {"command": ..}}}

Value* MemberOf(Value& object, const std::string& key) {
  return const_cast<Value*>(std::as_const(object).Find(key));
}

Value Empty(Value::Type type) {
  Value v;
  v.type = type;
  return v;
}

// The object's member, made if it is not there; nullptr: it is something else
// than an object.
Value* ObjectIn(Value& object, const std::string& key) {
  if (!MemberOf(object, key)) {
    object.members.emplace_back(key, Empty(Value::Type::kObject));
  }
  Value* member = MemberOf(object, key);
  return member->type == Value::Type::kObject ? member : nullptr;
}

std::variant<Value, Why> ObjectOf(const std::string& path,
                                  const std::string& text) {
  if (Blankless(text).empty()) return Empty(Value::Type::kObject);
  auto read = json::Parse(text);
  if (!read || read->type != Value::Type::kObject) {
    return Why(path + " is not a JSON object; it was left as it is");
  }
  return std::move(*read);
}

std::string Written(const Value& value) {
  json::Writer w;
  w.value(value);
  return json::Indented(w.str());
}

// command "": take it out.
Why SetJson(const std::string& path, const std::string& command) {
  const auto text = TextOf(path);
  if (auto* why = std::get_if<Why>(&text)) return *why;
  const std::string& was = std::get<std::string>(text);
  auto read = ObjectOf(path, was);
  if (auto* why = std::get_if<Why>(&read)) return *why;
  Value& root = std::get<Value>(read);

  if (command.empty()) {
    Value* servers = MemberOf(root, kServers);
    if (!servers || !MemberOf(*servers, kServer)) return std::nullopt;
    auto& all = servers->members;
    all.erase(std::remove_if(all.begin(), all.end(),
                             [](const auto& m) { return m.first == kServer; }),
              all.end());
    return Write(path, was, Written(root));
  }
  Value* servers = ObjectIn(root, kServers);
  Value* server = servers ? ObjectIn(*servers, kServer) : nullptr;
  if (!server) {
    return path + ": \"" + kServers +
           "\" is not what it should be; it was left as it is";
  }
  if (!MemberOf(*server, "command")) {
    server->members.emplace_back("command", Value{});
  }
  Value& to = *MemberOf(*server, "command");
  if (to.type == Value::Type::kString && to.text == command) {
    return std::nullopt;
  }
  to = Empty(Value::Type::kString);
  to.text = command;
  return Write(path, was, Written(root));
}

// The registered command, "" without one.
std::string InJson(const std::string& text) {
  auto root = json::Parse(text);
  Value* at = root ? &*root : nullptr;
  for (const char* key : {kServers, kServer, "command"}) {
    at = at ? MemberOf(*at, key) : nullptr;
  }
  return at ? Blankless(at->text) : "";
}

// ---- a TOML file: [mcp_servers.gstpipestudio] and its line command = "...";
// every other line stays as it is

using Lines = std::vector<std::string>;  // each with its newline

Lines LinesOf(const std::string& text) {
  Lines out;
  for (size_t at = 0; at < text.size();) {
    const size_t end = std::min(text.find('\n', at), text.size() - 1) + 1;
    out.push_back(text.substr(at, end - at));
    at = end;
  }
  return out;
}

std::string Joined(const Lines& lines) {
  std::string out;
  for (const std::string& line : lines) out += line;
  return out;
}

const std::string kSection = std::string("mcp_servers.") + kServer;

// The table a line begins, "" when it begins none.
std::string TableIn(const std::string& line) {
  const std::string text = Blankless(line);
  return text.empty() || text[0] != '['
             ? ""
             : Blankless(text.substr(1, text.find(']') - 1));
}

size_t SectionIn(const Lines& lines) {
  return static_cast<size_t>(
      std::find_if(lines.begin(), lines.end(),
                   [](const auto& l) { return TableIn(l) == kSection; }) -
      lines.begin());
}
size_t EndOf(const Lines& lines, size_t section) {
  const auto from = lines.begin() + static_cast<std::ptrdiff_t>(section) + 1;
  return static_cast<size_t>(
      std::find_if(from, lines.end(),
                   [](const auto& l) { return !TableIn(l).empty(); }) -
      lines.begin());
}
bool IsCommand(const std::string& line) {
  const size_t equals = line.find('=');
  return equals != std::string::npos &&
         Blankless(line.substr(0, equals)) == "command";
}

std::string Quoted(const std::string& text) {
  std::string out = "\"";
  for (const char c : text) {
    out += std::string(c == '"' || c == '\\' ? "\\" : "") + c;
  }
  return out + "\"";
}

// A TOML string's value: "basic", with its escapes, or 'literal'.
std::string Unquoted(const std::string& text) {
  if (text.empty() || (text[0] != '"' && text[0] != '\'')) return "";
  std::string out;
  for (size_t i = 1; i < text.size() && text[i] != text[0]; ++i) {
    if (text[0] == '"' && text[i] == '\\' && i + 1 < text.size()) ++i;
    out += text[i];
  }
  return out;
}

Lines WithCommand(Lines lines, const std::string& command) {
  const std::string line = "command = " + Quoted(command) + "\n";
  if (!lines.empty() && lines.back().back() != '\n') lines.back() += '\n';
  const size_t section = SectionIn(lines);
  if (section == lines.size()) {
    if (!lines.empty() && !Blankless(lines.back()).empty()) {
      lines.push_back("\n");
    }
    lines.push_back("[" + kSection + "]\n");
    lines.push_back(line);
    return lines;
  }
  const auto begin = lines.begin() + static_cast<std::ptrdiff_t>(section) + 1,
             end = lines.begin() +
                   static_cast<std::ptrdiff_t>(EndOf(lines, section));
  const auto at = std::find_if(begin, end, IsCommand);
  if (at != end) {
    *at = line;
  } else {
    lines.insert(begin, line);
  }
  return lines;
}

Lines Without(Lines lines) {  // the section and those in it
  for (size_t i = 0; i < lines.size();) {
    const std::string table = TableIn(lines[i]);
    if (table != kSection && table.rfind(kSection + ".", 0) != 0) {
      ++i;
      continue;
    }
    lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(i),
                lines.begin() + static_cast<std::ptrdiff_t>(EndOf(lines, i)));
    if (i == lines.size()) {
      while (!lines.empty() && Blankless(lines.back()).empty()) {
        lines.pop_back();
      }
    }
  }
  return lines;
}

Why SetToml(const std::string& path, const std::string& command) {
  const auto text = TextOf(path);
  if (auto* why = std::get_if<Why>(&text)) return *why;
  const std::string& was = std::get<std::string>(text);
  const Lines lines = LinesOf(was);
  return Write(
      path, was,
      Joined(command.empty() ? Without(lines) : WithCommand(lines, command)));
}

std::string InToml(const std::string& text) {
  const Lines lines = LinesOf(text);
  const size_t section = SectionIn(lines);
  if (section == lines.size()) return "";
  const auto end =
      lines.begin() + static_cast<std::ptrdiff_t>(EndOf(lines, section));
  const auto at = std::find_if(
      lines.begin() + static_cast<std::ptrdiff_t>(section), end, IsCommand);
  return at == end ? "" : Unquoted(Blankless(at->substr(at->find('=') + 1)));
}

// ---- the skills

std::string NameOf(const std::string& path) {
  return path.substr(path.find_last_of('/') + 1);
}

Why CopySkills(const std::string& agent_plugin, const std::string& to) {
  for (const std::string& skill : os::FoldersIn(agent_plugin + "/skills")) {
    if (!os::Exists(skill + "/SKILL.md")) continue;
    const auto tree = os::TreeOf(skill);
    if (!tree) return "cannot read " + skill;
    for (const std::string& file : tree->files) {
      if (auto why = os::CopyFile(
              skill + "/" + file,
              to + "/" + kSkillPrefix + NameOf(skill) + "/" + file)) {
        return why;
      }
    }
  }
  return std::nullopt;
}

void RemoveSkills(const std::string& from) {
  for (const std::string& folder : os::FoldersIn(from)) {
    if (NameOf(folder).rfind(kSkillPrefix, 0) == 0) os::Remove(folder);
  }
}

Why Set(const std::string& id, const ClientPlaces& places,
        const std::string& command) {
  const Kind* kind = KindOf(id);
  if (!kind) return "there is no client " + id;
  const std::string home = places.home + "/", path = home + kind->config;
  if (auto why = kind->toml ? SetToml(path, command) : SetJson(path, command)) {
    return why;
  }
  if (*kind->before) {
    if (auto why = SetJson(home + kind->before, "")) return why;
  }
  if (!*kind->skills) return std::nullopt;
  if (!command.empty()) {
    return places.agent_plugin.empty()
               ? std::nullopt
               : CopySkills(places.agent_plugin, home + kind->skills);
  }
  RemoveSkills(home + kind->skills);
  return std::nullopt;
}

}  // namespace

std::vector<Client> Clients(const ClientPlaces& places) {
  std::vector<Client> out;
  for (const Kind& kind : kKinds) {
    Client c{kind.id, kind.display_name, places.home + "/" + kind.config, false,
             ""};
    c.detected = std::any_of(kind.signs.begin(), kind.signs.end(),
                             [&](const char* sign) {
                               return os::Exists(places.home + "/" + sign);
                             }) ||
                 (places.search_path && *kind.program &&
                  !os::FindProgram(kind.program).empty());
    const std::string text = os::ReadFile(c.config_path).value_or("");
    c.command = kind.toml ? InToml(text) : InJson(text);
    out.push_back(std::move(c));
  }
  return out;
}

std::optional<std::string> Install(const std::string& id,
                                   const ClientPlaces& places,
                                   const std::string& command) {
  return command.empty() ? Why("the server's program is not named")
                         : Set(id, places, command);
}

std::optional<std::string> Uninstall(const std::string& id,
                                     const ClientPlaces& places) {
  return Set(id, places, "");
}

}  // namespace gps::ai
