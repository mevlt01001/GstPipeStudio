// linkitem.cpp
#include "linkitem.h"

#include <algorithm>

#include <QFontMetrics>
#include <QLineF>
#include <QGraphicsSceneMouseEvent>
#include <QPainter>
#include <QPainterPathStroker>
#include <QStyleOptionGraphicsItem>

#include "canvasmetrics.h"
#include "capslabel.h"
#include "contract.h"
#include "canvasscene.h"
#include "paditem.h"
#include "theme.h"

LinkItem::LabelLayout LinkItem::decideLayout(double pipeLength, double singleLineWidth, double zoomLevel) {
    if (singleLineWidth <= 0.0) return Hidden;
    if (zoomLevel >= 1.4 || pipeLength >= 3.0 * singleLineWidth) return AtPads;
    if (pipeLength >= singleLineWidth) return SingleLine;
    return MultiLine;
}

LinkItem::LinkItem(const LinkView& view, PadItem* from, PadItem* to) : view_(view), from_(from), to_(to) {
    setFlags(ItemIsSelectable);
    setAcceptHoverEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setToolTip(view.tip);
    setZValue(1.5);  // above the boxes: the badge must never be hidden behind a neighbour
    updatePath();
}

namespace {

// The route of the last nice alignment for this link: the piece that runs between its two pads, also while both have
// moved by the same step since (the canvas followed a drag); empty when the canvas changed under it.
QList<QPointF> routeBetween(const QList<QList<QPointF>>& route, QPointF from, QPointF to) {
    auto near = [](QPointF p, QPointF q) { return QLineF(p, q).length() < 1.5; };
    for (const QList<QPointF>& piece : route) {
        if (piece.size() >= 2 && near(piece.front(), from) && near(piece.back(), to)) return piece;
    }
    for (QList<QPointF> piece : route) {
        if (piece.size() < 2) continue;
        const QPointF step = from - piece.front();
        if (!near(piece.back() + step, to)) continue;
        for (QPointF& p : piece) p += step;
        return piece;
    }
    return {};
}

// The corners of a right-angle route rounded: a curve that still keeps out of the boxes the route goes around.
void addRounded(QPainterPath& path, const QList<QPointF>& points, double radius) {
    QList<QPointF> p;
    for (const QPointF& q : points) {
        if (p.isEmpty() || QLineF(p.back(), q).length() > 0.01) p << q;
    }
    for (int i = 1; i + 1 < p.size(); ++i) {
        const QLineF in(p[i - 1], p[i]), out(p[i], p[i + 1]);
        const double r = std::min({radius, in.length() / 2, out.length() / 2});
        path.lineTo(p[i] - (p[i] - p[i - 1]) / in.length() * r);
        path.quadTo(p[i], p[i] + (p[i + 1] - p[i]) / out.length() * r);
    }
    path.lineTo(p.back());
}

}  // namespace

// Both styles follow the aligner's route, which goes around the boxes: right angles as it is, curves with its corners
// rounded. Without one (the canvas changed since) a link is drawn on its own: one curve, leaving and entering level, or
// straight pieces at right angles.
void LinkItem::updatePath() {
    prepareGeometryChange();
    // The line starts and ends at the pad's edge, so the pad circles stay visible.
    const double edge = metrics::kPadRadius + 2;
    const QPointF from = from_->center(), to = to_->center();
    const QPointF a = from + QPointF(edge, 0), b = to - QPointF(edge, 0);
    path_ = QPainterPath();
    path_.moveTo(a);
    QList<QPointF> piece = routeBetween(view_.route, from, to);
    if (!piece.isEmpty()) {
        piece.front() = a;
        piece.back() = b;
        if (view_.rightAngles) {
            for (int i = 1; i < piece.size(); ++i) path_.lineTo(piece[i]);
        } else {
            addRounded(path_, piece, metrics::kLinkCorner);
        }
    } else if (!view_.rightAngles) {
        const double reach = qBound(30.0, qAbs(b.x() - a.x()) / 2, 150.0);
        path_.cubicTo(a + QPointF(reach, 0), b - QPointF(reach, 0), b);
    } else if (b.x() - a.x() >= 2 * metrics::kLinkStub) {  // forwards: across, down or up halfway, across
        const double middle = (a.x() + b.x()) / 2;
        path_.lineTo(middle, a.y());
        path_.lineTo(middle, b.y());
        path_.lineTo(b);
    } else {  // backwards: out, round between the two rows, in
        const double out = a.x() + metrics::kLinkStub, in = b.x() - metrics::kLinkStub, between = (a.y() + b.y()) / 2;
        path_.lineTo(out, a.y());
        path_.lineTo(out, between);
        path_.lineTo(in, between);
        path_.lineTo(in, b.y());
        path_.lineTo(b);
    }
    update();
}

QRectF LinkItem::badgeRect() const {
    if (view_.badge.isEmpty()) return QRectF();
    QFont font;
    font.setPointSizeF(8);
    QFontMetrics fm(font);
    QPointF mid = midPoint();
    // Below the line, not on it: the gap between two boxes is only 40 px, a chip on the line would cover both pad circles.
    return QRectF(mid.x() - fm.horizontalAdvance(view_.badge) / 2.0 - 6, mid.y() + metrics::kPadRadius + 2, fm.horizontalAdvance(view_.badge) + 12, 16);
}

QRectF LinkItem::boundingRect() const {
    return path_.controlPointRect().adjusted(-120, -60, 120, 60).united(badgeRect().adjusted(-2, -2, 2, 2));
}

QPainterPath LinkItem::shape() const {
    QPainterPathStroker stroker;
    stroker.setWidth(12);
    QPainterPath s = stroker.createStroke(path_);
    if (!view_.badge.isEmpty()) s.addRect(badgeRect());
    return s;
}

void LinkItem::paint(QPainter* p, const QStyleOptionGraphicsItem* option, QWidget* widget) {
    p->setRenderHint(QPainter::Antialiasing);
    bool selected = isSelected();
    p->setPen(QPen(hover_ || selected ? Theme::accentHover() : Theme::link(), hover_ || selected ? 3 : 2));
    p->setBrush(Qt::NoBrush);
    p->drawPath(path_);

    if (!view_.badge.isEmpty()) {
        QFont font = p->font();
        font.setPointSizeF(8);
        p->setFont(font);
        p->setPen(QPen(Theme::accent(), 1));
        p->setBrush(Theme::background());
        QRectF rect = badgeRect();
        p->drawRoundedRect(rect, 8, 8);
        p->setPen(Theme::text());
        p->drawText(rect, Qt::AlignCenter, view_.badge);
    }

    QString caps = view_.negotiatedCaps;
    if (!caps.isEmpty()) {
        double lod = option ? QStyleOptionGraphicsItem::levelOfDetailFromTransform(p->worldTransform()) : 1.0;
        if (lod <= 0.0) lod = 1.0;
        QString single = capslabel::singleLine(caps);
        QString multi = capslabel::multiLine(caps);
        QFont baseFont = capslabel::font(p->font());
        QFontMetricsF fm(baseFont);
        double lPipe = pipeLength();

        if (hover_) {
            QPointF mid = midPoint();
            QRectF textRect = fm.boundingRect(QRectF(0, 0, 320, 200), Qt::AlignLeft | Qt::TextWordWrap, multi).adjusted(-8, -6, 8, 6);
            textRect.moveCenter(mid - QPointF(0, textRect.height() / 2 + 12));
            p->setFont(baseFont);
            p->setPen(QPen(Theme::accent(), 1));
            p->setBrush(Theme::raised());
            p->drawRoundedRect(textRect, 6, 6);
            p->setPen(Theme::text());
            p->drawText(textRect.adjusted(8, 6, -8, -6), Qt::AlignLeft | Qt::TextWordWrap, multi);
        } else if (widget != nullptr && lod >= 0.7) {
            const double pw = fm.horizontalAdvance(single);
            // Only in the gap between the two boxes: a chip wider than the gap would sit on top of them.
            const double gap = qAbs(path_.pointAtPercent(1).x() - path_.pointAtPercent(0).x());
            if (lPipe >= pw + 28.0 && gap >= pw + 28.0) {
                const QPointF mid = midPoint();
                QRectF r(mid.x() - pw / 2 - 6, mid.y() - 10, pw + 12, 18);
                p->setFont(baseFont);
                p->setPen(QPen(Theme::line(), 1));
                p->setBrush(Theme::raised());
                p->drawRoundedRect(r, 5, 5);
                p->setPen(Theme::muted());
                p->drawText(r, Qt::AlignCenter, single);
            }
        }
    }
}

void LinkItem::hoverEnterEvent(QGraphicsSceneHoverEvent*) {
    hover_ = true;
    update();
}

void LinkItem::hoverLeaveEvent(QGraphicsSceneHoverEvent*) {
    hover_ = false;
    update();
}

void LinkItem::mousePressEvent(QGraphicsSceneMouseEvent* event) {
    QGraphicsItem::mousePressEvent(event);
    event->accept();
}

void LinkItem::mouseReleaseEvent(QGraphicsSceneMouseEvent* event) {
    QGraphicsItem::mouseReleaseEvent(event);
    auto* canvas = qobject_cast<CanvasScene*>(scene());
    if (!canvas) return;
    if (event->button() == Qt::LeftButton) {
        canvas->linkClicked(fromStd(view_.src.element), fromStd(view_.src.identity));
    } else if (event->button() == Qt::RightButton) {
        canvas->linkContext(fromStd(view_.src.element), fromStd(view_.src.identity), event->screenPos());
    }
}
