// layoutengine.cc – see layoutengine.h. A layer is the longest path from a
// source; in a layer, a box goes by the mean place of the boxes it comes from
// (one barycenter pass), the others after them in the order they came.
// SPDX-License-Identifier: MIT
#include "layoutengine/layoutengine.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace gps::layoutengine {
namespace {

constexpr double kBetweenLayers = 70;  // v2: studio/layout/elk/elkengine.cpp
constexpr double kBetweenBoxes = 40;

// Kahn's order; a box in a loop gets the layer after its placed predecessors.
std::vector<int> Layers(std::size_t n,
                        const std::vector<std::vector<std::size_t>>& from) {
  std::vector<std::vector<std::size_t>> to(n);
  std::vector<int> waiting(n, 0);
  for (std::size_t v = 0; v < n; ++v) {
    for (std::size_t u : from[v]) to[u].push_back(v);
    waiting[v] = static_cast<int>(from[v].size());
  }
  std::vector<int> layer(n, -1);
  std::vector<std::size_t> ready;
  for (std::size_t v = 0; v < n; ++v) {
    if (waiting[v] == 0) ready.push_back(v);
  }
  for (std::size_t i = 0; i < ready.size(); ++i) {
    const std::size_t u = ready[i];
    layer[u] = 0;
    for (std::size_t p : from[u]) layer[u] = std::max(layer[u], layer[p] + 1);
    for (std::size_t v : to[u]) {
      if (--waiting[v] == 0) ready.push_back(v);
    }
  }
  for (std::size_t v = 0; v < n; ++v) {  // in a loop: never ready
    if (layer[v] >= 0) continue;
    layer[v] = 0;
    for (std::size_t p : from[v]) {
      if (layer[p] >= 0) layer[v] = std::max(layer[v], layer[p] + 1);
    }
  }
  return layer;
}

}  // namespace

std::map<std::string, Placed> LayOut(const std::vector<Box>& boxes,
                                     const std::vector<Edge>& edges) {
  const std::size_t n = boxes.size();
  std::map<std::string, std::size_t> index;
  for (std::size_t i = 0; i < n; ++i) index.emplace(boxes[i].id, i);
  std::vector<std::vector<std::size_t>> from(n);
  for (const Edge& e : edges) {
    const auto f = index.find(e.from);
    const auto t = index.find(e.to);
    if (f == index.end() || t == index.end() || f->second == t->second) {
      continue;
    }
    from[t->second].push_back(f->second);
  }
  const std::vector<int> layer = Layers(n, from);
  const int layers =
      n == 0 ? 0 : *std::max_element(layer.begin(), layer.end()) + 1;

  // Order in each layer, from left to right; place[v]: v's row in its layer.
  std::vector<std::vector<std::size_t>> rows(layers);
  for (std::size_t v = 0; v < n; ++v) rows[layer[v]].push_back(v);
  std::vector<double> place(n, 0);
  for (auto& row : rows) {
    std::vector<std::pair<double, std::size_t>> keyed;
    for (std::size_t v : row) {
      double sum = 0;
      int count = 0;
      for (std::size_t p : from[v]) {
        if (layer[p] < layer[v]) {
          sum += place[p];
          ++count;
        }
      }
      keyed.emplace_back(count ? sum / count : static_cast<double>(n), v);
    }
    std::stable_sort(
        keyed.begin(), keyed.end(),
        [](const auto& a, const auto& b) { return a.first < b.first; });
    for (std::size_t i = 0; i < keyed.size(); ++i) {
      row[i] = keyed[i].second;
      place[row[i]] = static_cast<double>(i);
    }
  }

  // Each layer as wide as its widest box; the layers centred on one another.
  std::vector<double> heights(layers, 0);
  double tallest = 0;
  for (int l = 0; l < layers; ++l) {
    for (std::size_t v : rows[l]) heights[l] += boxes[v].height;
    heights[l] += kBetweenBoxes * static_cast<double>(rows[l].size() - 1);
    tallest = std::max(tallest, heights[l]);
  }
  std::map<std::string, Placed> placed;
  double x = 0;
  for (int l = 0; l < layers; ++l) {
    double y = (tallest - heights[l]) / 2;
    double widest = 0;
    for (std::size_t v : rows[l]) {
      placed[boxes[v].id] = {x, y};
      y += boxes[v].height + kBetweenBoxes;
      widest = std::max(widest, boxes[v].width);
    }
    x += widest + kBetweenLayers;
  }
  return placed;
}

}  // namespace gps::layoutengine
