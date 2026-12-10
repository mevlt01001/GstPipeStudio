// store.h – the custom elements on the disk: one folder each.
// Secret (C31): the folders' layout, plugin.json's place and the keys it has besides the definition's, what makes a
// folder an element, how a half-written one is never seen. Nothing is remembered: every answer is read from the disk.
//   <root>/<id>/plugin.json, <id>.cpp, CMakeLists.txt    <root>/.bin/libgst<id>.so
#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "forge/spec/spec.h"

namespace gps::forge {

struct Entry {
    Spec spec;
    std::string folder;
    std::string source;       // the file its author writes in; "" when binaryOnly
    std::string module;       // its module's file name in binaries()
    bool binaryOnly = false;  // a module that came without its source
};

std::string binaries(const std::string& root);  // the folder of the installed modules, for GStreamer's plugin path

using FileTexts = std::vector<std::pair<std::string, std::string>>;  // name, text

class Store {
public:
    explicit Store(std::string root) : root_(std::move(root)) {}

    std::vector<Entry> list() const;  // by id; a folder that is no element, or whose plugin.json is wrong, is left out
    std::optional<Entry> find(const std::string& id) const;
    std::optional<std::string> text(const std::string& id, const std::string& file) const;  // of one of its files

    // The string says why not; the folder then is as it was.
    std::optional<std::string> add(const Spec& spec, const FileTexts& files);
    std::optional<std::string> replace(const Spec& spec, const FileTexts& files);  // of an element that is there

private:
    std::string folderOf(const std::string& id) const { return root_ + "/" + id; }

    std::string root_;
};

}  // namespace gps::forge
