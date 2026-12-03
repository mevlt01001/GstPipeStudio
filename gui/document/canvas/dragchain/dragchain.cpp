// dragchain.cpp – see dragchain.h.
#include "dragchain.h"

#include <QLineF>
#include <cmath>

#include "elementitem.h"

DragChain::DragChain(ChainCanvas& canvas, QObject* parent) : QObject(parent), canvas_(canvas) {
    timer_.setInterval(16);
    connect(&timer_, &QTimer::timeout, this, [this] { step(); });
}

void DragChain::begin(const QString& name, bool chain, bool together) {
    finish();
    if (chain) beginChain(name);
    else if (together) beginTogether(name);
}

void DragChain::beginTogether(const QString& name) {
    ElementItem* anchor = canvas_.element(name);
    if (!anchor) return;
    together_ = name;
    togetherStart_ = anchor->pos();
    QSet<QString> component{name};
    QStringList pending{name};
    const auto links = canvas_.linkedElements();
    while (!pending.isEmpty()) {
        const QString current = pending.takeLast();
        for (const auto& [src, sink] : links) {
            const QString next = src == current ? sink : sink == current ? src : QString();
            if (!next.isEmpty() && !component.contains(next)) {
                component.insert(next);
                pending.append(next);
            }
        }
    }
    for (const QString& member : component) {
        auto* item = canvas_.element(member);
        if (item && item != anchor && !item->isSelected()) togetherStarts_.insert(member, item->pos());
    }
}

void DragChain::beginChain(const QString& name) {
    ElementItem* anchor = canvas_.element(name);
    if (!anchor) return;
    held_ = {anchor};
    for (const QString& selected : canvas_.selectedElementNames()) {
        if (ElementItem* item = canvas_.element(selected)) held_.insert(item);
    }
    for (const auto& [srcName, sinkName] : canvas_.linkedElements()) {
        ElementItem* src = canvas_.element(srcName);
        ElementItem* sink = canvas_.element(sinkName);
        if (!src || !sink || src == sink) continue;
        const QPointF step = canvas_.restOf(sink) - canvas_.restOf(src);
        links_[sink].append({src, step});
        links_[src].append({sink, -step});
    }
    // The boxes linked to the held ones, near or far, follow; the rest of the canvas stays.
    QList<ElementItem*> pending(held_.begin(), held_.end());
    QSet<ElementItem*> reached(held_.begin(), held_.end());
    while (!pending.isEmpty()) {
        ElementItem* current = pending.takeLast();
        for (const auto& [next, step] : links_.value(current)) {
            if (reached.contains(next)) continue;
            reached.insert(next);
            pending.append(next);
            offsets_.insert(next, canvas_.restOf(next) - canvas_.restOf(anchor));
        }
    }
    anchor_ = anchor;
}

void DragChain::follow(ElementItem* item) {
    if (moving_ || !item) return;
    if (anchor_) {
        if (held_.contains(item) && !offsets_.isEmpty() && !timer_.isActive()) timer_.start();
        return;
    }
    if (item->view().name != together_) return;
    moving_ = true;
    const QPointF delta = item->pos() - togetherStart_;
    for (auto it = togetherStarts_.cbegin(); it != togetherStarts_.cend(); ++it) {
        if (auto* box = canvas_.element(it.key())) box->setPos(it.value() + delta);
    }
    moving_ = false;
}

bool DragChain::drop() {
    if (!anchor_) return false;
    released_ = true;
    if (!timer_.isActive()) timer_.start();
    return true;
}

void DragChain::finish() {
    timer_.stop();
    anchor_.clear();
    offsets_.clear();
    links_.clear();
    held_.clear();
    released_ = false;
    together_.clear();
    togetherStarts_.clear();
}

// One step of the chain: every following box moves part of the way to where its linked boxes, as they were a step ago,
// want it. So a pull reaches the first neighbour at once and each next box one step later.
void DragChain::step() {
    if (!anchor_ || offsets_.isEmpty()) {
        timer_.stop();
        return;
    }
    constexpr double kFollow = 0.3;
    constexpr double kAtRest = 0.5;
    QHash<ElementItem*, QPointF> before;
    for (auto it = links_.cbegin(); it != links_.cend(); ++it) before.insert(it.key(), it.key()->pos());
    moving_ = true;
    bool settled = true;
    for (auto it = offsets_.cbegin(); it != offsets_.cend(); ++it) {
        ElementItem* item = it.key();
        QPointF wanted;
        int count = 0;
        for (const auto& [neighbour, step] : links_.value(item)) {
            wanted += before.value(neighbour, neighbour->pos()) + step;
            ++count;
        }
        if (!count) continue;
        wanted /= count;
        const QPointF diff = wanted - item->pos();
        const QPointF exact = anchor_->pos() + it.value();
        if (std::hypot(diff.x(), diff.y()) > kAtRest || QLineF(item->pos(), exact).length() > kAtRest) settled = false;
        item->setPos(item->pos() + diff * kFollow);
    }
    if (settled) {
        for (auto it = offsets_.cbegin(); it != offsets_.cend(); ++it) it.key()->setPos(anchor_->pos() + it.value());
    }
    moving_ = false;
    canvas_.linksMoved();
    if (!settled) return;
    timer_.stop();
    if (released_) saveReleased();
}

void DragChain::saveReleased() {
    if (!anchor_ || !released_) return;
    for (auto it = offsets_.cbegin(); it != offsets_.cend(); ++it) it.key()->setPos(anchor_->pos() + it.value());
    const auto positions = canvas_.boxPositions();
    finish();
    canvas_.linksMoved();
    canvas_.saveMoves(positions);
}
