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
#include "dragchain.h"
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

class CanvasScene : public QGraphicsScene, public PadHost, public LinkHost, public DragHost, public BoxHost, public FrameHost,
                    private ChainCanvas {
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
    // What the other boxes do while one is dragged belongs to the drag chain (dragchain.h).
    void beginItemDrag(const QString& name) override;
    void followItemDrag(ElementItem* item) override;
    void finishItemDrag() override;
    bool liveSpringMoving() const override { return chain_.moving(); }
    bool liveAlignActive() const { return chain_.active(); }
    bool liveAlignRunning() const { return chain_.running(); }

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
    // ChainCanvas
    QList<QPair<QString, QString>> linkedElements() const override;
    QPointF restOf(ElementItem* box) const override;
    QList<QPair<QString, QPointF>> boxPositions() const override;
    void linksMoved() override { updateLinks(); }
    DragChain chain_{*this};
    // Positions sent to be saved and not in the plan yet (the save is queued): a rebuild in between draws them, not the
    // plan's old ones, so the boxes never flash back to where they were.
    QHash<QString, QPointF> unsavedMoves_;
    std::uint64_t unsavedAt_ = 0;  // the plan's revision when they were sent: once it changed, the plan is the truth
    void saveMoves(const QList<QPair<QString, QPointF>>& positions) override;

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
