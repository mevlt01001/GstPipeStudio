// canvashost.h – what a canvas item may ask the canvas it is on (docs/architecture/components.md, 6.3.1). Each item
// knows only the part it uses, so no item depends on the scene; CanvasScene implements them all. An item that is on
// no canvas, or on a plain scene (a template peek, a test), finds no host and asks nothing.
#pragma once

#include <QGraphicsItem>
#include <QGraphicsScene>
#include <QList>
#include <QPoint>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <optional>

#include "canvaslayout.h"

class ElementItem;
class TemplateFrameItem;
struct PadView;

// A pad: clicked, or dragged to start a link and dropped somewhere; the canvas finds what is there.
class PadHost {
public:
    virtual ~PadHost() = default;
    virtual void padClicked(const PadView& pad, Qt::MouseButton button, const QPoint& screenPos) = 0;
    virtual void padDragMoved(const PadView& from, const QPointF& scenePos) = 0;
    virtual void padDragEnded() = 0;
    virtual void padDropped(const PadView& from, const QPointF& scenePos) = 0;
};

// A link: clicked or right-clicked.
class LinkHost {
public:
    virtual ~LinkHost() = default;
    virtual void linkClicked(const QString& srcElement, const QString& srcIdentity) = 0;
    virtual void linkContext(const QString& srcElement, const QString& srcIdentity, const QPoint& screenPos) = 0;
};

// A box moved by the pointer, and the boxes and links that follow it.
class DragHost {
public:
    virtual ~DragHost() = default;
    virtual void beginItemDrag(const QString& name) = 0;
    virtual void followItemDrag(ElementItem* item) = 0;
    virtual void finishItemDrag() = 0;
    virtual void elementDragged(const QString& element, const QPointF& pos) = 0;  // dropped
    virtual bool liveSpringMoving() const = 0;  // the canvas moves boxes itself right now
    virtual void updateLinks() = 0;
};

// What a box asks for: its menu, its properties, a template's peek, frame or parameters.
class BoxHost {
public:
    virtual ~BoxHost() = default;
    virtual void elementContext(const QString& element, const QPoint& screenPos) = 0;
    virtual void elementDoubleClicked(const QString& element) = 0;
    virtual QStringList selectedElementNames() const = 0;
    virtual void peekTemplate(const QString& instanceId) = 0;
    virtual void frameActivated(const QString& instanceId) = 0;
    virtual void frameExpanded(const QString& instanceId) = 0;
};

// What a template's frame needs of the canvas around it: its members' boxes, the frames inside it, where the last
// alignment put it, and whether the canvas takes edits now.
class FrameHost {
public:
    virtual ~FrameHost() = default;
    virtual ElementItem* element(const QString& name) const = 0;
    virtual QList<TemplateFrameItem*> frames() const = 0;
    virtual std::optional<CanvasLayout::Frame> frameLayout(const QString& instanceId) const = 0;
    virtual bool locked() const = 0;
    virtual void frameContext(const QString& instanceId, const QPoint& screenPos) = 0;
    virtual void frameMinimized(const QString& instanceId) = 0;
};

// The host of one kind an item is on, if its scene is a canvas.
template <class Host>
Host* hostOf(const QGraphicsItem* item) {
    return item ? dynamic_cast<Host*>(item->scene()) : nullptr;
}
