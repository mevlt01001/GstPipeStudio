// layoutengine.cc – see layoutengine.h. Boxes that hang together are laid out
// on their own, one group below the other. In a group, a box's layer is the
// longest path to it from a source; the layers are broken into rows; a link
// over several layers of a row keeps a place free in each.
// SPDX-License-Identifier: MIT
#include "layoutengine/layoutengine.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <numeric>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gps::layoutengine {
namespace {

using Index = std::size_t;

constexpr double kBetweenLinks = 20;  // round one that passes a layer
constexpr double kLane = 8;           // more for each more link between rows
constexpr int kSortTurns = 8;
constexpr int kMoveTurns = 40;

struct Link {
  Index from;
  Index to;
  double from_y;
  double to_y;
};

// The boxes that hang together, in numbers of their own from 0.
struct Group {
  std::vector<Index> boxes;  // the caller's numbers
  std::vector<Link> links;
};

std::vector<Group> Groups(Index n, const std::vector<Link>& links) {
  std::vector<Index> root(n);  // the first box of its group
  std::iota(root.begin(), root.end(), Index{0});
  const auto find = [&root](Index v) {
    while (root[v] != v) v = root[v];
    return v;
  };
  for (const Link& l : links) {
    const Index a = find(l.from);
    const Index b = find(l.to);
    root[std::max(a, b)] = std::min(a, b);
  }
  std::vector<Group> groups;
  std::map<Index, Index> group_of;  // of a root
  std::vector<Index> inside(n);
  for (Index v = 0; v < n; ++v) {
    const auto [it, first] = group_of.try_emplace(find(v), groups.size());
    if (first) groups.emplace_back();
    std::vector<Index>& boxes = groups[it->second].boxes;
    inside[v] = boxes.size();
    boxes.push_back(v);
  }
  for (const Link& l : links) {
    groups[group_of.at(find(l.from))].links.push_back(
        {inside[l.from], inside[l.to], l.from_y, l.to_y});
  }
  return groups;
}

// Kahn's order; a box in a loop gets the layer after its placed predecessors.
std::vector<int> LongestPaths(Index n, const std::vector<Link>& links) {
  std::vector<std::vector<Index>> from(n);
  std::vector<std::vector<Index>> to(n);
  for (const Link& l : links) {
    from[l.to].push_back(l.from);
    to[l.from].push_back(l.to);
  }
  std::vector<int> layer(n, -1);
  std::vector<std::size_t> waiting(n);
  std::vector<Index> ready;
  for (Index v = 0; v < n; ++v) {
    waiting[v] = from[v].size();
    if (waiting[v] == 0) ready.push_back(v);
  }
  for (std::size_t i = 0; i < ready.size(); ++i) {
    const Index u = ready[i];
    layer[u] = 0;
    for (Index p : from[u]) layer[u] = std::max(layer[u], layer[p] + 1);
    for (Index v : to[u]) {
      if (--waiting[v] == 0) ready.push_back(v);
    }
  }
  for (Index v = 0; v < n; ++v) {  // in a loop: never ready
    if (layer[v] >= 0) continue;
    layer[v] = 0;
    for (Index p : from[v]) {
      if (layer[p] >= 0) layer[v] = std::max(layer[v], layer[p] + 1);
    }
  }
  return layer;
}

// The layers, and only the links that go on to a later one.
std::vector<int> Layers(Index n, std::vector<Link>& links) {
  std::vector<int> layer = LongestPaths(n, links);
  std::erase_if(links,
                [&](const Link& l) { return layer[l.from] >= layer[l.to]; });
  std::vector<int> outs(n, 0);
  for (const Link& l : links) ++outs[l.from];
  // A source of its own, with all that leads from it to one box, stands right
  // before that box: not at the far left, with a link over everything.
  std::vector<Index> by_layer(n);
  std::iota(by_layer.begin(), by_layer.end(), Index{0});
  std::ranges::stable_sort(by_layer, {}, [&](Index v) { return layer[v]; });
  std::vector<bool> own(n, true);
  for (Index v : by_layer) {
    for (const Link& l : links) {
      if (l.to == v && !(own[l.from] && outs[l.from] == 1)) own[v] = false;
    }
  }
  for (auto it = by_layer.rbegin(); it != by_layer.rend(); ++it) {
    if (!own[*it] || outs[*it] == 0) continue;
    int next = std::numeric_limits<int>::max();
    for (const Link& l : links) {
      if (l.from == *it) next = std::min(next, layer[l.to]);
    }
    layer[*it] = next - 1;
  }
  return layer;
}

// The first layer of each row. As few rows as can be, broken where few links
// go on: two that do are worse than one more row. Of equals the one whose first
// rows are full: a box more at the end moves none before it.
std::vector<int> RowStarts(const std::vector<double>& widths,
                           const std::vector<int>& going_on, double width) {
  const int n = static_cast<int>(widths.size());
  std::vector<int> cost(n + 1, 0);
  std::vector<int> next(n + 1, n);
  for (int first = n - 1; first >= 0; --first) {
    cost[first] = std::numeric_limits<int>::max();
    double wide = 0;
    for (int end = first + 1; end <= n; ++end) {
      wide += widths[end - 1] + (end - 1 > first ? kBetweenLayers : 0);
      if (width > 0 && wide > width && end > first + 1) break;
      const int here = 2 + cost[end] + (end < n ? 3 * (going_on[end] - 1) : 0);
      if (here <= cost[first]) {
        cost[first] = here;
        next[first] = end;
      }
    }
  }
  std::vector<int> starts;
  for (int first = 0; first < n; first = next[first]) starts.push_back(first);
  return starts;
}

// A box, or the place of a link that passes a layer.
struct Item {
  std::optional<Index> box;
  double height = 0;
  double y = 0;
};
// A link, or its part between two layers that are neighbours.
struct Piece {
  Index from;  // items
  Index to;
  double from_y;
  double to_y;
};
struct Row {
  std::vector<Item> items;
  std::vector<std::vector<Index>> layers;  // items, from top to bottom
  std::vector<std::vector<Piece>> pieces;  // [i]: from layer i to i + 1
  // Links from a row above come in from the top, those to one below go out at
  // the bottom.
  std::vector<bool> from_above;  // of an item
  std::vector<bool> to_below;
};

// How far down its layer a piece begins or ends: the item's place, and where
// on it.
double Spot(const Item& item, std::size_t place, double y) {
  return static_cast<double>(place) + (y + 1) / (item.height + 2);
}

std::vector<double> Places(const Row& row) {
  std::vector<double> places(row.items.size());
  for (const auto& layer : row.layers) {
    for (std::size_t i = 0; i < layer.size(); ++i) {
      places[layer[i]] = static_cast<double>(i);
    }
  }
  return places;
}

int Crossings(const Row& row) {
  const std::vector<double> place = Places(row);
  int count = 0;
  for (const auto& pieces : row.pieces) {
    std::vector<std::pair<double, double>> spots;
    for (const Piece& p : pieces) {
      spots.emplace_back(
          Spot(row.items[p.from], static_cast<std::size_t>(place[p.from]),
               p.from_y),
          Spot(row.items[p.to], static_cast<std::size_t>(place[p.to]), p.to_y));
    }
    for (std::size_t i = 0; i < spots.size(); ++i) {
      for (std::size_t j = i + 1; j < spots.size(); ++j) {
        if ((spots[i].first - spots[j].first) *
                (spots[i].second - spots[j].second) <
            0) {
          ++count;
        }
      }
    }
  }
  return count;
}

// Sorts a layer by the mean spot of what its items are linked to in the layer
// before it (or after it); one that is linked to nothing there keeps its place.
void SortLayer(Row& row, std::size_t layer, bool by_before) {
  const std::vector<double> place = Places(row);
  std::vector<double> sum(row.items.size(), 0);
  std::vector<int> count(row.items.size(), 0);
  const auto add = [&](Index item, double spot) {
    sum[item] += spot;
    ++count[item];
  };
  if (by_before && layer > 0) {
    for (const Piece& p : row.pieces[layer - 1]) {
      add(p.to, Spot(row.items[p.from], static_cast<std::size_t>(place[p.from]),
                     p.from_y));
    }
  } else if (!by_before && layer + 1 < row.layers.size()) {
    for (const Piece& p : row.pieces[layer]) {
      add(p.from,
          Spot(row.items[p.to], static_cast<std::size_t>(place[p.to]), p.to_y));
    }
  }
  std::vector<std::pair<double, Index>> keyed;
  for (Index item : row.layers[layer]) {
    if (by_before && layer > 0 && row.from_above[item]) add(item, -1);
    if (!by_before && row.to_below[item]) {
      add(item, static_cast<double>(row.items.size()));
    }
    keyed.emplace_back(count[item] ? sum[item] / count[item] : place[item],
                       item);
  }
  std::ranges::stable_sort(keyed, {}, &std::pair<double, Index>::first);
  for (std::size_t i = 0; i < keyed.size(); ++i) {
    row.layers[layer][i] = keyed[i].second;
  }
}

// Until no two neighbours of a layer do better the other way round.
void SwapNeighbours(Row& row) {
  int now = Crossings(row);
  for (bool better = true; better && now > 0;) {
    better = false;
    for (auto& layer : row.layers) {
      for (std::size_t i = 0; i + 1 < layer.size(); ++i) {
        std::swap(layer[i], layer[i + 1]);
        const int then = Crossings(row);
        if (then < now) {
          now = then;
          better = true;
        } else {
          std::swap(layer[i], layer[i + 1]);
        }
      }
    }
  }
}

void Sort(Row& row) {
  const std::size_t n = row.layers.size();
  for (std::size_t l = 1; l < n; ++l) SortLayer(row, l, true);
  auto best = row.layers;
  int fewest = Crossings(row);
  for (int turn = 0; turn < kSortTurns && fewest > 0; ++turn) {
    for (std::size_t l = n - 1; l-- > 0;) SortLayer(row, l, false);
    for (std::size_t l = 1; l < n; ++l) SortLayer(row, l, true);
    if (const int now = Crossings(row); now < fewest) {
      fewest = now;
      best = row.layers;
    }
  }
  row.layers = std::move(best);
  SwapNeighbours(row);
}

// Items in a line, each leading to the next one alone: they move together, so
// the links between them are straight.
struct Runs {
  std::vector<Index> of;     // the run of an item
  std::vector<double> down;  // an item's top, from its run's height
  Index count = 0;
};

Runs FindRuns(const Row& row) {
  const Index n = row.items.size();
  std::vector<int> ins(n, 0);
  std::vector<int> outs(n, 0);
  for (const auto& pieces : row.pieces) {
    for (const Piece& p : pieces) {
      ++outs[p.from];
      ++ins[p.to];
    }
  }
  const std::vector<double> place = Places(row);
  Runs runs{std::vector<Index>(n, n), std::vector<double>(n, 0), 0};
  for (std::size_t l = 0; l < row.layers.size(); ++l) {
    for (Index item : row.layers[l]) {
      if (runs.of[item] == n) runs.of[item] = runs.count++;
    }
    std::vector<const Piece*> level;
    for (const Piece& p : row.pieces[l]) {
      if (outs[p.from] != 1 || ins[p.to] != 1) continue;
      // Two that cross cannot both be: one would be over and under the other.
      if (std::ranges::any_of(level, [&](const Piece* other) {
            return (place[p.from] - place[other->from]) *
                       (place[p.to] - place[other->to]) <
                   0;
          })) {
        continue;
      }
      level.push_back(&p);
      runs.of[p.to] = runs.of[p.from];
      runs.down[p.to] = runs.down[p.from] + p.from_y - p.to_y;
    }
  }
  return runs;
}

// What keeps the runs apart: one lies at least so much below another.
struct Apart {
  Index above;
  Index below;
  double by;
};

std::vector<Apart> Gaps(const Row& row, const Runs& runs) {
  std::vector<Apart> gaps;
  for (const auto& layer : row.layers) {
    for (std::size_t i = 1; i < layer.size(); ++i) {
      const Index above = layer[i - 1];
      const Index below = layer[i];
      const bool boxes = row.items[above].box && row.items[below].box;
      gaps.push_back({runs.of[above], runs.of[below],
                      runs.down[above] + row.items[above].height +
                          (boxes ? kBetweenBoxes : kBetweenLinks) -
                          runs.down[below]});
    }
  }
  // From top to bottom: a run's gaps to those above it before those below.
  std::vector<int> waiting(runs.count, 0);
  for (const Apart& g : gaps) ++waiting[g.below];
  std::vector<Index> ready;
  for (Index r = 0; r < runs.count; ++r) {
    if (waiting[r] == 0) ready.push_back(r);
  }
  std::vector<Apart> sorted;
  for (std::size_t i = 0; i < ready.size(); ++i) {
    for (const Apart& g : gaps) {
      if (g.above != ready[i]) continue;
      sorted.push_back(g);
      if (--waiting[g.below] == 0) ready.push_back(g.below);
    }
  }
  return sorted;
}

// The heights nearest to the wanted ones that keep the runs apart: half way
// between pushing down what is in the way and pushing it up.
std::vector<double> Settle(const std::vector<double>& wanted,
                           const std::vector<Apart>& gaps) {
  std::vector<double> low = wanted;
  for (const Apart& g : gaps) {
    low[g.below] = std::max(low[g.below], low[g.above] + g.by);
  }
  std::vector<double> high = wanted;
  for (auto g = gaps.rbegin(); g != gaps.rend(); ++g) {
    high[g->above] = std::min(high[g->above], high[g->below] - g->by);
  }
  for (Index r = 0; r < low.size(); ++r) low[r] = (low[r] + high[r]) / 2;
  return low;
}

// Gives every item its height so that the links between the runs bend little;
// the row's top is 0. Returns the row's height.
double Move(Row& row) {
  const Runs runs = FindRuns(row);
  const std::vector<Apart> gaps = Gaps(row, runs);
  std::vector<double> at = Settle(std::vector<double>(runs.count, 0), gaps);
  for (int turn = 0; turn < kMoveTurns; ++turn) {
    std::vector<double> bend(runs.count, 0);
    std::vector<int> links(runs.count, 0);
    for (const auto& pieces : row.pieces) {
      for (const Piece& p : pieces) {
        const Index from = runs.of[p.from];
        const Index to = runs.of[p.to];
        if (from == to) continue;
        const double down = at[to] + runs.down[p.to] + p.to_y -
                            (at[from] + runs.down[p.from] + p.from_y);
        bend[from] += down;
        bend[to] -= down;
        ++links[from];
        ++links[to];
      }
    }
    for (Index r = 0; r < runs.count; ++r) {
      if (links[r] > 0) at[r] += bend[r] / links[r] / 2;
    }
    at = Settle(at, gaps);
  }
  double top = std::numeric_limits<double>::max();
  for (Index i = 0; i < row.items.size(); ++i) {
    row.items[i].y = at[runs.of[i]] + runs.down[i];
    top = std::min(top, row.items[i].y);
  }
  double bottom = 0;
  for (Item& i : row.items) {
    i.y = std::floor(i.y - top + 0.5 + 1e-6);  // two that are level stay so
    bottom = std::max(bottom, i.y + i.height);
  }
  return bottom;
}

// The boxes of layers [first, end) and the links between them.
Row MakeRow(const std::vector<int>& layer, const std::vector<double>& heights,
            const std::vector<Link>& links, int first, int end,
            const std::vector<double>& order) {
  Row row;
  row.layers.resize(end - first);
  row.pieces.resize(end - first);
  std::vector<Index> item_of(layer.size(), 0);
  std::vector<Index> boxes;
  for (Index v = 0; v < layer.size(); ++v) {
    if (layer[v] >= first && layer[v] < end) boxes.push_back(v);
  }
  // Those a row above leads to in its order, the others as they came.
  std::ranges::stable_sort(boxes, {}, [&](Index v) { return order[v]; });
  const auto add = [&row](std::optional<Index> box, double height, int at) {
    row.items.push_back({box, height, 0});
    row.from_above.push_back(false);
    row.to_below.push_back(false);
    row.layers[at].push_back(row.items.size() - 1);
    return row.items.size() - 1;
  };
  for (Index v : boxes) item_of[v] = add(v, heights[v], layer[v] - first);
  for (const Link& l : links) {
    const bool from_here = layer[l.from] >= first && layer[l.from] < end;
    const bool to_here = layer[l.to] >= first && layer[l.to] < end;
    if (from_here && !to_here) row.to_below[item_of[l.from]] = true;
    if (!from_here && to_here) row.from_above[item_of[l.to]] = true;
    if (!from_here || !to_here) continue;
    Index from = item_of[l.from];
    double from_y = l.from_y;
    for (int at = layer[l.from] + 1; at < layer[l.to]; ++at) {
      const Index passing = add(std::nullopt, 0, at - first);
      row.pieces[at - 1 - first].push_back({from, passing, from_y, 0});
      from = passing;
      from_y = 0;
    }
    row.pieces[layer[l.to] - 1 - first].push_back(
        {from, item_of[l.to], from_y, l.to_y});
  }
  return row;
}

// Puts a group's boxes from (0, top) on; returns where it ends below.
double Place(const Group& group, const std::vector<Box>& boxes, double width,
             double top, std::map<std::string, Placed>& placed) {
  const Index n = group.boxes.size();
  std::vector<Link> links = group.links;
  const std::vector<int> layer = Layers(n, links);
  const int layers = *std::ranges::max_element(layer) + 1;
  std::vector<double> heights(n);
  std::vector<double> widths(layers, 0);
  for (Index v = 0; v < n; ++v) {
    const Box& box = boxes[group.boxes[v]];
    heights[v] = box.height;
    widths[layer[v]] = std::max(widths[layer[v]], box.width);
  }
  std::vector<int> going_on(layers, 0);  // links from before a layer to it, on
  for (const Link& l : links) {
    for (int at = layer[l.from] + 1; at <= layer[l.to]; ++at) ++going_on[at];
  }
  const std::vector<int> starts = RowStarts(widths, going_on, width);
  std::vector<double> order(n, static_cast<double>(n));
  double y = top;
  for (std::size_t r = 0; r < starts.size(); ++r) {
    const int first = starts[r];
    const int end = r + 1 < starts.size() ? starts[r + 1] : layers;
    if (r > 0) y += kBetweenRows + kLane * (going_on[first] - 1);
    Row row = MakeRow(layer, heights, links, first, end, order);
    Sort(row);
    const double height = Move(row);
    double x = 0;
    for (int l = first; l < end; ++l) {
      const std::vector<Index>& items = row.layers[l - first];
      for (std::size_t i = 0; i < items.size(); ++i) {
        const Item& item = row.items[items[i]];
        if (!item.box) continue;
        placed[boxes[group.boxes[*item.box]].id] = {x, y + item.y};
        for (const Link& out : links) {  // to a row below, in this order
          if (out.from != *item.box || layer[out.to] < end) continue;
          order[out.to] = std::min(order[out.to], Spot(item, i, out.from_y));
        }
      }
      x += widths[l] + kBetweenLayers;
    }
    y += height;
  }
  return y;
}

}  // namespace

std::map<std::string, Placed> LayOut(const std::vector<Box>& boxes,
                                     const std::vector<Edge>& edges,
                                     double width) {
  std::map<std::string, Index> index;
  for (Index i = 0; i < boxes.size(); ++i) index.emplace(boxes[i].id, i);
  std::vector<Link> links;
  for (const Edge& e : edges) {
    const auto from = index.find(e.from);
    const auto to = index.find(e.to);
    if (from == index.end() || to == index.end() || from == to) continue;
    links.push_back({from->second, to->second, e.from_y, e.to_y});
  }
  std::map<std::string, Placed> placed;
  double top = 0;
  for (const Group& group : Groups(boxes.size(), links)) {
    top = Place(group, boxes, width, top, placed) + kBetweenBoxes;
  }
  return placed;
}

}  // namespace gps::layoutengine
