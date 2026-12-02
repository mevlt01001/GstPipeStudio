// canvasscene.cpp
#include "canvasscene.h"
#include "connectionpreview.h"

#include <QCursor>
#include <QGraphicsPathItem>
#include <QGraphicsView>
#include <QGraphicsSceneContextMenuEvent>
#include <QGraphicsSceneMouseEvent>
#include <QPainterPath>
#include <QPen>
#include <QSignalBlocker>
#include <QTimer>
#include <QVariantAnimation>
#include <algorithm>
#include <cmath>
#include <tuple>

#include "controller.h"
#include "elementitem.h"
#include "linkitem.h"
#include "paditem.h"
#include "templateframeitem.h"
#include "templatepeek.h"
#include "templates.h"
#include "theme.h"

CanvasScene::CanvasScene(Controller* controller, QObject* parent) : QGraphicsScene(parent), controller_(controller) {
    setSceneRect(-2000, -2000, 4000, 4000);
    liveAlignTimer_.setInterval(16);
    connect(&liveAlignTimer_, &QTimer::timeout, this, &CanvasScene::stepLiveAlign);
    connect(controller_, &Controller::telemetryReceived, this, &CanvasScene::applyTelemetry);
    connect(&controller_->canvasLayout(), &CanvasLayout::applied, this, [this](const QHash<QString, QPointF>& from) {
        animateFrom_ = from;
        scheduleRebuild();
    });
}

// The boxes a nice alignment moved slide from where they were to where it put them; the links follow.
void CanvasScene::slide() {
    QList<std::tuple<ElementItem*, QPointF, QPointF>> moves;
    QSet<ElementItem*> seen;
    for (ElementItem* item : std::as_const(elements_)) {
        if (!item || seen.contains(item) || !animateFrom_.contains(item->view().name)) continue;
        seen.insert(item);
        const QPointF start = animateFrom_.value(item->view().name), end = item->pos();
        if (start != end) moves.append({item, start, end});
    }
    animateFrom_.clear();
    if (moves.isEmpty()) return;
    slide_ = new QVariantAnimation(this);
    slide_->setDuration(260);
    slide_->setEasingCurve(QEasingCurve::OutCubic);
    slide_->setStartValue(0.0);
    slide_->setEndValue(1.0);
    connect(slide_, &QVariantAnimation::valueChanged, this, [this, moves](const QVariant& value) {
        const double t = value.toDouble();
        for (const auto& [item, start, end] : moves) item->setPos(start + (end - start) * t);
        updateLinks();
    });
    slide_->start(QAbstractAnimation::DeleteWhenStopped);
}

void CanvasScene::applyTelemetry(const gps::TelemetrySample& sample) {
    telemetry_ = sample;
    QSet<ElementItem*> reset;
    for (ElementItem* item : std::as_const(elements_)) {
        if (!reset.contains(item)) { reset.insert(item); item->clearTelemetry(); }
    }
    if (!controller_->monitoring()) return;
    for (const gps::ElementTelemetry& t : sample.elements) {
        if (ElementItem* item = elements_.value(QString::fromStdString(t.element)))
            item->mergeTelemetry(t.processingMs, t.dropRatePercent, t.ageMs);
    }
}

const gps::Pipeline& CanvasScene::pipeline() const { return controller_->pipeline(); }

PadItem* CanvasScene::pad(const gps::PadRef& ref) const { return pads_.value(fromStd(ref.key())); }

PadItem* CanvasScene::pad(const QString& element, const QString& identity, bool isSrc) const {
    return pad(gps::PadRef{toStd(element), toStd(identity), isSrc ? gps::Pad::Direction::Source : gps::Pad::Direction::Sink});
}

// A selected box stands for every element it holds, a selected frame for every member of its template.
QStringList CanvasScene::selectedElementNames() const {
    const Outline outline = controller_->outline();
    QStringList names;
    for (QGraphicsItem* item : selectedItems()) {
        if (auto* frame = dynamic_cast<TemplateFrameItem*>(item)) names << outline.membersOf(frame->view().id);
        else if (auto* box = dynamic_cast<ElementItem*>(item)) names << box->view().name;
    }
    return outline.expand(names);
}

void CanvasScene::setSelectedElements(const QStringList& names) {
    selectedElements_ = QSet<QString>(names.begin(), names.end());
    hasExplicitSelection_ = true;
    for (auto it = elements_.constBegin(); it != elements_.constEnd(); ++it) {
        if (it.value()) it.value()->setSelected(selectedElements_.contains(it.key()));
    }
}

QList<FrameGhost*> CanvasScene::ghosts() const {
    QList<FrameGhost*> out;
    for (const QPointer<FrameGhost>& g : ghosts_) {
        if (g && !g->done()) out << g;
    }
    return out;
}

void CanvasScene::scheduleRebuild() {
    if (pending_) return;
    pending_ = true;
    QTimer::singleShot(0, this, &CanvasScene::rebuild);
}

void CanvasScene::rebuild() {
    pending_ = false;
    if (slide_) slide_->stop();  // its items go away with the rebuild
    saveReleasedDrag();
    finishItemDrag();
    dragWire_ = nullptr;
    if (!hasExplicitSelection_ && !elements_.isEmpty()) {
        const QStringList current = selectedElementNames();
        selectedElements_ = QSet<QString>(current.begin(), current.end());
    }
    hasExplicitSelection_ = false;

    QHash<QString, QRectF> closing;  // frames drawn now, in case they close
    for (auto it = frames_.cbegin(); it != frames_.cend(); ++it) closing[it.key()] = it.value()->frameRect();
    ghosts_.removeIf([this](const QPointer<FrameGhost>& g) {
        if (g && !g->done()) removeItem(g);  // kept for after the rebuild
        else if (g) delete g.data();
        return !g;
    });
    {
        // Deleting the items takes them out of the selection; nobody should hear about it half way through.
        const QSignalBlocker quiet(this);
        clear();
        elements_.clear();
        pads_.clear();
        links_.clear();
        frames_.clear();
    }

    if (pipeline().lastChange().revision != unsavedAt_) unsavedMoves_.clear();  // saved, or replaced by another change
    // One item per box: an element, or a collapsed template drawn at its first member. Every member finds the item.
    const Outline outline = controller_->outline();
    QSet<QString> built;
    for (const gps::Element& e : pipeline().graph().elements) {
        const QString box = outline.boxOf(QString::fromStdString(e.name));
        if (built.contains(box)) continue;
        built.insert(box);
        auto* item = new ElementItem(controller_->boxView(box));
        item->setPos(e.x, e.y);
        if (const auto moved = unsavedMoves_.constFind(fromStd(e.name)); moved != unsavedMoves_.constEnd()) {
            if (QLineF(*moved, QPointF(e.x, e.y)).length() < 0.5) unsavedMoves_.erase(moved);  // the plan has it now
            else item->setPos(*moved);
        }
        item->setFlag(QGraphicsItem::ItemIsMovable, !locked_);
        item->setOpacity(stale_ ? 0.5 : 1.0);
        addItem(item);
        const QStringList members = outline.membersOf(box);
        for (const QString& m : members) elements_.insert(m, item);
        if (std::any_of(members.begin(), members.end(), [&](const QString& m) { return selectedElements_.contains(m); })) item->setSelected(true);
        for (PadItem* p : item->pads()) pads_.insert(fromStd(p->view().ref.key()), p);
    }
    // A template opening or closing is drawn gathered at its centre until the layout's answer slides it out of there.
    const auto& pin = controller_->canvasLayout().pending();
    if (pin && pin->gather) {
        for (const QString& box : outline.boxesOf(pin->elements)) {
            ElementItem* item = elements_.value(outline.anchorOf(box));
            if (item) item->setPos(pin->centre - QPointF(metrics::kBoxWidth, item->view().height()) / 2);
        }
    }
    // Expanded templates: a frame around their members, with the template's pads on its border. Inner frames first, so
    // a pad shown on several borders belongs to the outermost one, where its outside link attaches.
    QList<FrameView> shown;
    for (const QString& id : outline.visibleFrames()) shown << controller_->frameView(id);
    std::sort(shown.begin(), shown.end(), [](const FrameView& a, const FrameView& b) { return a.depth > b.depth; });
    QSet<QString> nowShown;
    for (const FrameView& fv : shown) {
        auto* frame = new TemplateFrameItem(fv, this);
        addItem(frame);
        frames_.insert(fv.id, frame);
        nowShown.insert(fv.id);
        for (PadItem* p : frame->pads()) {
            const QString k = fromStd(p->view().ref.key());
            frame->setInner(p, pads_.value(k));
            pads_.insert(k, p);
        }
        frame->updateGeometry();
        if (!knownInstances_.contains(fv.id)) traceStarted_[fv.id].start();  // a template just made, not one just opened
        if (traceStarted_.contains(fv.id)) frame->trace(traceStarted_[fv.id].elapsed());
        if (selectedElements_.contains(fv.members.value(0)) && fv.members.size() > 1 &&
            std::all_of(fv.members.begin(), fv.members.end(), [&](const QString& m) { return selectedElements_.contains(m); }))
            frame->setSelected(true);
    }
    shownFrames_ = nowShown;
    traceStarted_.removeIf([](const auto& it) { return it.value().elapsed() > TemplateFrameItem::kTraceMs; });
    knownInstances_.clear();
    for (const gps::TemplateInstance& t : pipeline().graph().instances) knownInstances_.insert(QString::fromStdString(t.id));
    for (const QPointer<FrameGhost>& g : std::as_const(ghosts_)) addItem(g);
    for (auto it = closing.cbegin(); it != closing.cend(); ++it) {
        if (nowShown.contains(it.key())) continue;
        ElementItem* box = elements_.value(outline.anchorOf(it.key()));
        const bool closed = box && box->view().isTemplate && box->view().groupId == it.key();  // else deleted, detached
        auto* ghost = new FrameGhost(it.value(), closed ? box->sceneBoundingRect() : it.value(), closed ? FrameGhost::Shrink : FrameGhost::Untrace);
        addItem(ghost);
        ghosts_ << ghost;
    }
    for (const LinkView& l : controller_->linkViews()) {
        ElementItem* srcBox = elements_.value(fromStd(l.src.element));
        if (srcBox && srcBox == elements_.value(fromStd(l.sink.element))) continue;  // internal link inside a collapsed template
        PadItem* from = pad(l.src);
        PadItem* to = pad(l.sink);
        if (!from || !to) continue;  // the element's info is not cached yet; the next rebuild draws it
        auto* link = new LinkItem(l, from, to);
        link->setOpacity(stale_ ? 0.5 : 1.0);
        addItem(link);
        links_ << link;
    }
    if (controller_->monitoring()) applyTelemetry(telemetry_);
    else telemetry_ = {};
    setSceneRect(sceneRect().united(itemsBoundingRect().adjusted(-1000, -1000, 1000, 1000)));
    if (!animateFrom_.isEmpty()) slide();
    emit rebuilt();
}

void CanvasScene::updateLinks() {
    QList<TemplateFrameItem*> inner = frames_.values();
    std::sort(inner.begin(), inner.end(), [](TemplateFrameItem* a, TemplateFrameItem* b) { return a->view().depth > b->view().depth; });
    for (TemplateFrameItem* f : inner) f->updateGeometry();
    for (LinkItem* l : links_) l->updatePath();
    setSceneRect(sceneRect().united(itemsBoundingRect().adjusted(-1000, -1000, 1000, 1000)));
}

void CanvasScene::setLocked(bool locked) {
    locked_ = locked;
    for (ElementItem* e : std::as_const(elements_)) e->setFlag(QGraphicsItem::ItemIsMovable, !locked);
}

void CanvasScene::setStale(bool stale) {
    if (stale_ == stale) return;
    stale_ = stale;
    scheduleRebuild();
}

void CanvasScene::padClicked(const PadView& pad, Qt::MouseButton button, const QPoint& screenPos) {
    if (locked_) return;
    if (button == Qt::LeftButton && pad.ref.isSrc() && pad.state != PadView::Linked) {
        emit freeSrcPadClicked(fromStd(pad.ref.element), fromStd(pad.ref.identity), screenPos);
    } else if (button == Qt::RightButton && pad.link >= 0) {
        // A linked pad of either side belongs to a link; its menu is the link's menu.
        const gps::Connection& l = controller_->plan().links[pad.link];
        emit linkMenuRequested(QString::fromStdString(l.srcElement), QString::fromStdString(l.srcPad), screenPos);
    }
}

void CanvasScene::padDragMoved(const PadView& from, const QPointF& scenePos) {
    if (locked_) return;
    PadItem* startPad = pad(from.ref);
    if (!startPad) return;
    if (!dragWire_) {
        dragWire_ = new ConnectionPreview;
        addItem(dragWire_);
    }
    dragWire_->setEndpoints(startPad->center(), scenePos, from.ref.isSrc());
}

void CanvasScene::padDragEnded() {
    if (dragWire_) {
        dragWire_->retract();
        dragWire_ = nullptr;
    }
}

void CanvasScene::padDropped(const PadView& from, const QPointF& scenePos) {
    const QList<QGraphicsItem*> under = items(scenePos);
    for (QGraphicsItem* item : under) {
        auto* target = dynamic_cast<PadItem*>(item);
        if (target && !(target->view().ref == from.ref)) return padDroppedOnPad(from, target->view());
    }
    for (QGraphicsItem* item : under) {
        if (auto* box = dynamic_cast<ElementItem*>(item)) return padDroppedOnBox(from, box->view());
    }
}

void CanvasScene::padDroppedOnPad(const PadView& from, const PadView& to) {
    padDragEnded();
    if (!locked_) link(from.ref, to.ref);
}

void CanvasScene::padDroppedOnBox(const PadView& from, const ElementView& box) {
    padDragEnded();
    if (locked_) return;
    const gps::NodeRef node = box.isTemplate ? gps::NodeRef::instance(toStd(box.groupId)) : gps::NodeRef::element(toStd(box.name));
    const auto other = controller_->shape().firstFree(node, from.ref.isSrc() ? gps::Pad::Direction::Sink : gps::Pad::Direction::Source);
    if (other) link(from.ref, *other);
}

void CanvasScene::link(const gps::PadRef& a, const gps::PadRef& b) {
    const gps::PadRef& src = a.isSrc() ? a : b;
    const gps::PadRef& sink = a.isSrc() ? b : a;
    if (!src.isSrc() || sink.isSrc()) return;
    controller_->linkExisting(fromStd(src.element), fromStd(src.identity), fromStd(sink.element), fromStd(sink.linkName()));
}

void CanvasScene::contextMenuEvent(QGraphicsSceneContextMenuEvent* event) {
    if (locked_) return;
    // Only open the canvas background menu when no item at that position handled it.
    if (items(event->scenePos()).isEmpty()) {
        emit canvasContextMenuRequested(event->screenPos(), event->scenePos());
        event->accept();
        return;
    }
    QGraphicsScene::contextMenuEvent(event);
}

void CanvasScene::elementContext(const QString& element, const QPoint& screenPos) {
    if (!locked_) emit elementMenuRequested(element, screenPos);
}
void CanvasScene::elementDoubleClicked(const QString& element) {
    if (!locked_) emit elementActivated(element);
}
void CanvasScene::elementDragged(const QString& element, const QPointF&) {
    if (locked_) {
        finishItemDrag();
        return;
    }
    bool foundSplice = false;
    if (this->element(element)) {
        QStringList selNames = selectedElementNames();
        if (!selNames.contains(element)) selNames = controller_->outline().expand({element});
        QSet<QString> draggedSet(selNames.begin(), selNames.end());
        QList<ElementItem*> draggedItems;
        for (const QString& n : selNames) {
            if (ElementItem* ei = this->element(n)) {
                if (!draggedItems.contains(ei)) draggedItems << ei;
            }
        }
        for (LinkItem* link : links_) {
            const LinkView& lv = link->view();
            if (draggedSet.contains(fromStd(lv.src.element)) || draggedSet.contains(fromStd(lv.sink.element))) continue;
            for (ElementItem* di : draggedItems) {
                if (di->collidesWithItem(link)) {
                    finishItemDrag();
                    emit elementSpliced(element, fromStd(lv.src.element), fromStd(lv.src.identity));
                    foundSplice = true;
                    break;
                }
            }
            if (foundSplice) break;
        }
    }
    if (foundSplice) return;

    // Auto alignment: the chain finds its place itself, then the positions are saved.
    if (liveAnchor_) {
        liveReleased_ = true;
        if (!liveAlignTimer_.isActive()) liveAlignTimer_.start();
        return;
    }
    QList<QPair<QString, QPointF>> positions;
    QSet<ElementItem*> seenItems;
    for (ElementItem* item : std::as_const(elements_)) {
        if (!item || seenItems.contains(item)) continue;
        seenItems.insert(item);
        positions.append({item->view().name, item->pos()});
    }
    finishItemDrag();
    saveMoves(positions);
}
void CanvasScene::linkClicked(const QString& srcElement, const QString& srcIdentity) {
    if (!locked_) emit linkClickedSignal(srcElement, srcIdentity);
}
void CanvasScene::linkContext(const QString& srcElement, const QString& srcIdentity, const QPoint& screenPos) {
    if (!locked_) emit linkMenuRequested(srcElement, srcIdentity, screenPos);
}
void CanvasScene::frameContext(const QString& instanceId, const QPoint& screenPos) {
    if (!locked_) emit templateMenuRequested(instanceId, screenPos);
}
std::optional<CanvasLayout::Frame> CanvasScene::frameLayout(const QString& instanceId) const {
    return controller_->canvasLayout().frame(instanceId);
}
void CanvasScene::frameActivated(const QString& instanceId) {
    if (!locked_) emit templateActivated(instanceId);
}
void CanvasScene::frameMinimized(const QString& instanceId) {
    if (!locked_) controller_->setTemplateExpanded(instanceId, false);
}
void CanvasScene::frameExpanded(const QString& instanceId) {
    if (!locked_) controller_->setTemplateExpanded(instanceId, true);
}


void CanvasScene::peekTemplate(const QString& instanceId) {
    if (locked_ || views().isEmpty() || !pipeline().graph().instance(instanceId.toStdString())) return;
    TemplatePeek::show(gps::templates::extract(pipeline().graph(), instanceId.toStdString()), QCursor::pos(), views().front());
}

void CanvasScene::mouseMoveEvent(QGraphicsSceneMouseEvent* event) {
    for (TemplateFrameItem* f : std::as_const(frames_)) f->pointer(event->scenePos());
    QGraphicsScene::mouseMoveEvent(event);
}

void CanvasScene::beginConnectedMove(const QString& name) {
    finishConnectedMove();
    if (!controller_->services().view().connectedMove() || locked_) return;
    ElementItem* anchor = element(name);
    if (!anchor) return;
    movingAnchor_ = name; anchorStart_ = anchor->pos();
    QSet<QString> component{name};
    QStringList pending{name};
    while (!pending.isEmpty()) {
        const QString current = pending.takeLast();
        for (const auto& link : pipeline().graph().links) {
            const QString src = QString::fromStdString(link.srcElement), sink = QString::fromStdString(link.sinkElement);
            const QString next = src == current ? sink : sink == current ? src : QString();
            if (!next.isEmpty() && !component.contains(next)) { component.insert(next); pending.append(next); }
        }
    }
    for (const QString& member : component) {
        auto* item = element(member);
        if (item && item != anchor && !item->isSelected()) connectedStart_.insert(member, item->pos());
    }
}
void CanvasScene::followConnectedMove(const QString& name, const QPointF& position) {
    if (movingConnected_ || name != movingAnchor_) return;
    movingConnected_ = true;
    const QPointF delta = position-anchorStart_;
    for (auto it = connectedStart_.cbegin(); it != connectedStart_.cend(); ++it)
        if (auto* item = element(it.key())) item->setPos(it.value()+delta);
    movingConnected_ = false;
}
void CanvasScene::beginItemDrag(const QString& name) {
    saveReleasedDrag();
    finishItemDrag();
    if (slide_) slide_->stop();
    if (locked_) return;
    if (!controller_->services().view().autoAlign()) {
        beginConnectedMove(name);
        return;
    }
    ElementItem* anchor = element(name);
    if (!anchor) return;
    liveHeld_ = {anchor};
    for (const QString& selected : selectedElementNames()) {
        if (ElementItem* item = element(selected)) liveHeld_.insert(item);
    }
    // Where the last alignment put each box; a box it did not place rests where it is now.
    const Outline outline = controller_->outline();
    const CanvasLayout& layout = controller_->canvasLayout();
    auto rest = [&](ElementItem* item) { return layout.targetPos(outline.boxOf(item->view().name)).value_or(item->pos()); };
    for (const auto& link : pipeline().graph().links) {
        ElementItem* src = element(fromStd(link.srcElement));
        ElementItem* sink = element(fromStd(link.sinkElement));
        if (!src || !sink || src == sink) continue;
        const QPointF step = rest(sink) - rest(src);
        liveChain_[sink].append({src, step});
        liveChain_[src].append({sink, -step});
    }
    // The boxes linked to the held ones, near or far, follow; the rest of the canvas stays.
    QList<ElementItem*> pending(liveHeld_.begin(), liveHeld_.end());
    QSet<ElementItem*> reached(liveHeld_.begin(), liveHeld_.end());
    while (!pending.isEmpty()) {
        ElementItem* current = pending.takeLast();
        for (const auto& [next, step] : liveChain_.value(current)) {
            if (reached.contains(next)) continue;
            reached.insert(next);
            pending.append(next);
            liveOffsets_.insert(next, rest(next) - rest(anchor));
        }
    }
    liveAnchor_ = anchor;
}

void CanvasScene::followItemDrag(ElementItem* item) {
    if (liveSpringMoving_ || !item) return;
    if (liveAnchor_) {
        if (liveHeld_.contains(item) && !liveOffsets_.isEmpty() && !liveAlignTimer_.isActive()) liveAlignTimer_.start();
        return;
    }
    followConnectedMove(item->view().name, item->pos());
}

void CanvasScene::finishItemDrag() {
    liveAlignTimer_.stop();
    liveAnchor_.clear();
    liveOffsets_.clear();
    liveChain_.clear();
    liveHeld_.clear();
    liveReleased_ = false;
    finishConnectedMove();
}

// One step of the chain: every following box moves part of the way to where its linked boxes, as they were a step ago,
// want it. So a pull reaches the first neighbour at once and each next box one step later.
void CanvasScene::stepLiveAlign() {
    if (!liveAnchor_ || liveOffsets_.isEmpty()) {
        liveAlignTimer_.stop();
        return;
    }
    constexpr double kFollow = 0.3;
    constexpr double kAtRest = 0.5;
    QHash<ElementItem*, QPointF> before;
    for (auto it = liveChain_.cbegin(); it != liveChain_.cend(); ++it) before.insert(it.key(), it.key()->pos());
    liveSpringMoving_ = true;
    bool settled = true;
    for (auto it = liveOffsets_.cbegin(); it != liveOffsets_.cend(); ++it) {
        ElementItem* item = it.key();
        QPointF wanted;
        int count = 0;
        for (const auto& [neighbour, step] : liveChain_.value(item)) {
            wanted += before.value(neighbour, neighbour->pos()) + step;
            ++count;
        }
        if (!count) continue;
        wanted /= count;
        const QPointF diff = wanted - item->pos();
        const QPointF exact = liveAnchor_->pos() + it.value();
        if (std::hypot(diff.x(), diff.y()) > kAtRest || QLineF(item->pos(), exact).length() > kAtRest) settled = false;
        item->setPos(item->pos() + diff * kFollow);
    }
    if (settled) {
        for (auto it = liveOffsets_.cbegin(); it != liveOffsets_.cend(); ++it) it.key()->setPos(liveAnchor_->pos() + it.value());
    }
    liveSpringMoving_ = false;
    updateLinks();
    if (!settled) return;
    liveAlignTimer_.stop();
    if (liveReleased_) saveReleasedDrag();
}

void CanvasScene::saveReleasedDrag() {
    if (!liveAnchor_ || !liveReleased_) return;
    for (auto it = liveOffsets_.cbegin(); it != liveOffsets_.cend(); ++it) it.key()->setPos(liveAnchor_->pos() + it.value());
    QList<QPair<QString, QPointF>> positions;
    QSet<ElementItem*> seen;
    for (ElementItem* item : std::as_const(elements_)) {
        if (!item || seen.contains(item)) continue;
        seen.insert(item);
        positions.append({item->view().name, item->pos()});
    }
    finishItemDrag();
    updateLinks();
    saveMoves(positions);
}

void CanvasScene::saveMoves(const QList<QPair<QString, QPointF>>& positions) {
    unsavedAt_ = pipeline().lastChange().revision;
    for (const auto& [name, at] : positions) unsavedMoves_.insert(name, at);
    emit elementsMoved(positions);
}

void CanvasScene::finishConnectedMove() { movingAnchor_.clear(); connectedStart_.clear(); }
