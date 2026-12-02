// canvasscene.h – the scene drawn from the Controller's views. It is rebuilt from scratch on every change
// (a pipeline has a handful of elements), and reports what the user clicked as signals.
#pragma once

#include <QGraphicsScene>
#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <QVariantAnimation>
#include <QHash>
#include <QPair>
#include <QPointF>
#include <QSet>
#include <QStringList>

#include "canvashost.h"
#include "graph.h"
#include "runtime.h"

namespace gps { class Pipeline; }
class Controller;
class ElementItem;
class LinkItem;
class PadItem;
class FrameGhost;
class TemplateFrameItem;
struct PadView;
struct ElementView;

class CanvasScene : public QGraphicsScene, public PadHost, public LinkHost, public DragHost, public BoxHost, public FrameHost {
    Q_OBJECT
public:
    explicit CanvasScene(Controller* controller, QObject* parent = nullptr);

    const gps::Pipeline& pipeline() const;
    Controller* controller() const { return controller_; }
    ElementItem* element(const QString& name) const override { return elements_.value(name); }
    TemplateFrameItem* frame(const QString& instanceId) const { return frames_.value(instanceId); }
    QList<TemplateFrameItem*> frames() const override { return frames_.values(); }
    std::optional<CanvasLayout::Frame> frameLayout(const QString& instanceId) const override;
    QList<FrameGhost*> ghosts() const;  // frames on their way out
    PadItem* pad(const gps::PadRef& ref) const;
    PadItem* pad(const QString& element, const QString& identity, bool isSrc) const;
    const QList<LinkItem*>& links() const { return links_; }
    QStringList selectedElementNames() const override;
    void setSelectedElements(const QStringList& names);

    // Locked during playback, opening and cancellation. Preview permits editing; pan and zoom remain available.
    void setLocked(bool locked);
    bool locked() const override { return locked_; }
    // Dimmed after a cancelled validation: the pad information on screen is from before the last edit.
    void setStale(bool stale);

    // The hosts the items talk to (canvashost.h).
    void padClicked(const PadView& pad, Qt::MouseButton button, const QPoint& screenPos) override;
    void padDragMoved(const PadView& from, const QPointF& scenePos) override;
    void padDragEnded() override;
    void padDropped(const PadView& from, const QPointF& scenePos) override;  // on a pad, else on a box, else nothing
    void padDroppedOnPad(const PadView& from, const PadView& to);
    void padDroppedOnBox(const PadView& from, const ElementView& box);  // the box's first free pad of the other side
    void elementContext(const QString& element, const QPoint& screenPos) override;
    void elementDoubleClicked(const QString& element) override;
    void elementDragged(const QString& element, const QPointF& pos) override;
    void linkClicked(const QString& srcElement, const QString& srcIdentity) override;
    void linkContext(const QString& srcElement, const QString& srcIdentity, const QPoint& screenPos) override;
    void frameContext(const QString& instanceId, const QPoint& screenPos) override;
    void frameActivated(const QString& instanceId) override;
    void frameMinimized(const QString& instanceId) override;
    void frameExpanded(const QString& instanceId) override;
    void peekTemplate(const QString& instanceId) override;  // a quick look inside a collapsed template, near the pointer
    void updateLinks() override;
    // With View > Move connected elements together, a drag moves the element's connected component. With Auto alignment
    // on, its neighbours follow in a chain: each box keeps to the boxes it is linked to, where the last alignment put it
    // beside them, so the first neighbour moves first and the next one after it. Released, the boxes find their place
    // themselves and only then are the positions saved: nothing is predicted, nothing jumps.
    void beginItemDrag(const QString& name) override;
    void followItemDrag(ElementItem* item) override;
    void finishItemDrag() override;
    bool liveSpringMoving() const override { return liveSpringMoving_; }
    bool liveAlignActive() const { return !liveAnchor_.isNull(); }
    bool liveAlignRunning() const { return liveAlignTimer_.isActive(); }
    void beginConnectedMove(const QString& name);
    void followConnectedMove(const QString& name, const QPointF& position);
    void finishConnectedMove();

public slots:
    void scheduleRebuild();  // coalesces many changes into one rebuild
    void rebuild();
    void applyTelemetry(const gps::TelemetrySample& sample);

signals:
    void freeSrcPadClicked(const QString& element, const QString& identity, const QPoint& screenPos);
    void linkClickedSignal(const QString& srcElement, const QString& srcIdentity);
    void linkMenuRequested(const QString& srcElement, const QString& srcIdentity, const QPoint& screenPos);
    void elementMenuRequested(const QString& element, const QPoint& screenPos);
    void canvasContextMenuRequested(const QPoint& screenPos, const QPointF& scenePos);
    void elementActivated(const QString& element);
    void elementsMoved(const QList<QPair<QString, QPointF>>& positions);
    void elementSpliced(const QString& element, const QString& linkSrcElement, const QString& linkSrcPad);
    void templateMenuRequested(const QString& instanceId, const QPoint& screenPos);
    void templateActivated(const QString& instanceId);
    void rebuilt();

protected:
    void contextMenuEvent(QGraphicsSceneContextMenuEvent* event) override;
    void mouseMoveEvent(QGraphicsSceneMouseEvent* event) override;

private:
    bool movingConnected_ = false;
    QString movingAnchor_;
    QPointF anchorStart_;
    QHash<QString, QPointF> connectedStart_;
    QTimer liveAlignTimer_;
    bool liveSpringMoving_ = false;
    QPointer<ElementItem> liveAnchor_;
    QHash<ElementItem*, QPointF> liveOffsets_;  // where each following box rests, from the anchor
    QHash<ElementItem*, QList<QPair<ElementItem*, QPointF>>> liveChain_;  // a box's linked boxes, with where it rests from each
    QSet<ElementItem*> liveHeld_;  // the boxes under the pointer: the anchor and the selection moving with it
    bool liveReleased_ = false;    // dropped: the chain settles, then the positions are saved
    void stepLiveAlign();
    void saveReleasedDrag();       // a dropped chain still settling: put at rest and saved now
    // Positions sent to be saved and not in the plan yet (the save is queued): a rebuild in between draws them, not the
    // plan's old ones, so the boxes never flash back to where they were.
    QHash<QString, QPointF> unsavedMoves_;
    std::uint64_t unsavedAt_ = 0;  // the plan's revision when they were sent: once it changed, the plan is the truth
    void saveMoves(const QList<QPair<QString, QPointF>>& positions);

    Controller* controller_;
    QHash<QString, ElementItem*> elements_;
    QHash<QString, PadItem*> pads_;
    QHash<QString, TemplateFrameItem*> frames_;
    QSet<QString> shownFrames_;  // frames of the last rebuild
    QSet<QString> knownInstances_;  // templates of the last rebuild: a frame of one not among them is traced
    QHash<QString, QElapsedTimer> traceStarted_;  // template -> since when its border is being traced
    QList<QPointer<FrameGhost>> ghosts_;  // frames that just closed, shrinking: they outlive a rebuild
    QList<LinkItem*> links_;
    QSet<QString> selectedElements_;
    bool hasExplicitSelection_ = false;
    class ConnectionPreview* dragWire_ = nullptr;
    bool pending_ = false;
    bool locked_ = false;
    bool stale_ = false;
    gps::TelemetrySample telemetry_;
    QHash<QString, QPointF> animateFrom_;  // after a nice alignment: where the boxes were, to slide them from there
    QPointer<QVariantAnimation> slide_;
    void slide();
    void link(const gps::PadRef& a, const gps::PadRef& b);  // whichever is the src pad feeds the other
};
