// dragchain.h – what the other boxes do while one is dragged. With View > Move connected elements together, the
// dragged box's connected component moves with it, rigidly. With auto alignment on, its linked boxes follow in a
// chain: each keeps to the boxes it is linked to, where the last alignment put it beside them, so the first neighbour
// moves first and the next one after it; dropped, they come to rest and only then are the positions saved.
#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QPair>
#include <QPointF>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>

class ElementItem;

// What the chain needs of the canvas it moves boxes on; CanvasScene implements it.
class ChainCanvas {
public:
    virtual ~ChainCanvas() = default;
    virtual ElementItem* element(const QString& name) const = 0;
    virtual QStringList selectedElementNames() const = 0;
    virtual QList<QPair<QString, QString>> linkedElements() const = 0;  // (src, sink) of every link
    virtual QPointF restOf(ElementItem* box) const = 0;                  // where the last alignment put it, else where it is
    virtual QList<QPair<QString, QPointF>> boxPositions() const = 0;     // every box once, where it is now
    virtual void linksMoved() = 0;
    virtual void saveMoves(const QList<QPair<QString, QPointF>>& positions) = 0;
};

class DragChain : public QObject {
public:
    explicit DragChain(ChainCanvas& canvas, QObject* parent = nullptr);

    // name is the box under the pointer; chain: auto alignment is on; together: move the connected ones rigidly.
    void begin(const QString& name, bool chain, bool together);
    void follow(ElementItem* item);  // a box moved
    bool drop();                     // let go: true when the chain settles and saves the positions itself
    void finish();                   // nothing follows any more
    void saveReleased();             // a dropped chain still settling: put at rest and saved now

    bool active() const { return !anchor_.isNull(); }    // a chain is held
    bool running() const { return timer_.isActive(); }   // and still moving
    bool moving() const { return moving_; }              // it moves boxes right now (not the pointer)

private:
    void beginChain(const QString& name);
    void beginTogether(const QString& name);
    void step();

    ChainCanvas& canvas_;
    QTimer timer_;
    bool moving_ = false;
    QPointer<ElementItem> anchor_;
    QHash<ElementItem*, QPointF> offsets_;  // where each following box rests, from the anchor
    QHash<ElementItem*, QList<QPair<ElementItem*, QPointF>>> links_;  // a box's linked boxes, with where it rests from each
    QSet<ElementItem*> held_;   // the boxes under the pointer: the anchor and the selection moving with it
    bool released_ = false;     // dropped: the chain settles, then the positions are saved
    QString together_;          // the box a rigid connected move follows
    QPointF togetherStart_;
    QHash<QString, QPointF> togetherStarts_;
};
