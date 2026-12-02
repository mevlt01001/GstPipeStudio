// canvasview.cpp
#include "canvasview.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QScrollBar>
#include <QToolButton>
#include <QWheelEvent>
#include <cmath>

#include "icons.h"
#include "theme.h"

namespace {
constexpr double kMinZoom = 0.2;
constexpr double kMaxZoom = 3.0;
constexpr int kGrid = 16;
}  // namespace

CanvasView::CanvasView(QGraphicsScene* scene, QWidget* parent) : QGraphicsView(scene, parent) {
    setRenderHint(QPainter::Antialiasing);
    setDragMode(QGraphicsView::RubberBandDrag);
    setRubberBandSelectionMode(Qt::IntersectsItemShape);
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    setViewportUpdateMode(QGraphicsView::FullViewportUpdate);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);  // middle-drag or Space+drag pans; left-drag rubber-band selects
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setObjectName("canvas");

    zoomHud_ = new QWidget(viewport());
    zoomHud_->setObjectName("canvasZoomHud");
    zoomHud_->setAttribute(Qt::WA_StyledBackground);
    auto* hudRow = new QHBoxLayout(zoomHud_);
    hudRow->setContentsMargins(4, 3, 4, 3);
    hudRow->setSpacing(2);

    auto makeBtn = [&](const QString& name, const QString& tip) {
        auto* b = new QToolButton(zoomHud_);
        b->setObjectName(name);
        b->setToolTip(tip);
        b->setFixedSize(26, 24);
        return b;
    };
    zoomOutBtn_ = makeBtn("hudZoomOut", "Zoom out");
    zoomLabel_ = new QLabel("100%", zoomHud_);
    zoomLabel_->setObjectName("hudZoomLabel");
    zoomLabel_->setAlignment(Qt::AlignCenter);
    zoomLabel_->setMinimumWidth(42);
    zoomInBtn_ = makeBtn("hudZoomIn", "Zoom in");
    fitBtn_ = makeBtn("hudZoomFit", "Fit to view (Ctrl+0)");
    hudRow->addWidget(zoomOutBtn_);
    hudRow->addWidget(zoomLabel_);
    hudRow->addWidget(zoomInBtn_);
    hudRow->addWidget(fitBtn_);

    Theme::setStyle(zoomHud_,
        "QWidget#canvasZoomHud { background: @box@; border: 1px solid @line@; border-radius: 8px; }"
        "QWidget#canvasZoomHud QToolButton { border: none; border-radius: 5px; padding: 0; background: transparent; }"
        "QWidget#canvasZoomHud QToolButton:hover { background: @itemHover@; }"
        "QLabel#hudZoomLabel { color: @muted@; font-size: 9pt; background: transparent; }");

    connect(zoomOutBtn_, &QToolButton::clicked, this, [this] { zoomBy(1.0 / 1.2); });
    connect(zoomInBtn_, &QToolButton::clicked, this, [this] { zoomBy(1.2); });
    connect(fitBtn_, &QToolButton::clicked, this, &CanvasView::fitAll);

    updateZoomHud();
    positionHud();
    Theme::onChanged(this, [this] {
        updateZoomHud();
        viewport()->update();
    });
}

void CanvasView::updateZoomHud() {
    if (!zoomHud_) return;
    zoomLabel_->setText(QString("%1%").arg(qRound(zoom() * 100.0)));
    zoomOutBtn_->setIcon(Icons::icon(Icons::Name::ZoomOut, Theme::muted(), 14));
    zoomInBtn_->setIcon(Icons::icon(Icons::Name::ZoomIn, Theme::muted(), 14));
    fitBtn_->setIcon(Icons::icon(Icons::Name::Fit, Theme::muted(), 14));
}

void CanvasView::positionHud() {
    if (!zoomHud_) return;
    zoomHud_->adjustSize();
    zoomHud_->move(14, qMax(14, viewport()->height() - zoomHud_->height() - 14));
}

void CanvasView::zoomBy(double factor) {
    double target = qBound(kMinZoom, zoom() * factor, kMaxZoom);
    double step = target / zoom();
    scale(step, step);
    ensureSpace(mapToScene(viewport()->rect()).boundingRect());
    updateZoomHud();
}

void CanvasView::fitAll() {
    QRectF items = scene()->itemsBoundingRect();
    if (items.isEmpty()) {
        resetTransform();
        updateZoomHud();
        return;
    }
    fitInView(items.adjusted(-40, -40, 40, 40), Qt::KeepAspectRatio);
    if (zoom() > 1.0) resetTransform();
    centerOn(items.center());
    updateZoomHud();
}

void CanvasView::setDimmed(bool dimmed) {
    if (dimmed_ == dimmed) return;
    dimmed_ = dimmed;
    viewport()->update();
}

void CanvasView::drawForeground(QPainter* p, const QRectF& rect) {
    if (dimmed_) {
        const QColor scrim = Theme::mode() == Theme::Mode::Light ? QColor(244, 246, 245, 110) : QColor(17, 20, 19, 95);
        p->fillRect(rect, scrim);
    }
}

void CanvasView::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) {
        emit deletePressed();
    } else if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
        spacePressed_ = true;
        viewport()->setCursor(Qt::OpenHandCursor);
    } else {
        QGraphicsView::keyPressEvent(event);
    }
}

void CanvasView::keyReleaseEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
        spacePressed_ = false;
        if (!panning_) viewport()->unsetCursor();
    } else {
        QGraphicsView::keyReleaseEvent(event);
    }
}

void CanvasView::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::MiddleButton || (event->button() == Qt::LeftButton && spacePressed_)) {
        panning_ = true;
        lastPanPos_ = event->pos();
        viewport()->setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QGraphicsView::mousePressEvent(event);
}

void CanvasView::mouseMoveEvent(QMouseEvent* event) {
    if (panning_) {
        QPoint delta = event->pos() - lastPanPos_;
        lastPanPos_ = event->pos();
        QPointF centre = mapToScene(viewport()->rect().center()) - QPointF(delta) / zoom();
        QSizeF extent(viewport()->width() / zoom(), viewport()->height() / zoom());
        ensureSpace(QRectF(centre - QPointF(extent.width()/2, extent.height()/2), extent));
        centerOn(centre);
        event->accept();
        return;
    }
    QGraphicsView::mouseMoveEvent(event);
}

void CanvasView::mouseReleaseEvent(QMouseEvent* event) {
    if (panning_ && (event->button() == Qt::MiddleButton || event->button() == Qt::LeftButton)) {
        panning_ = false;
        if (spacePressed_) viewport()->setCursor(Qt::OpenHandCursor);
        else viewport()->unsetCursor();
        event->accept();
        return;
    }
    QGraphicsView::mouseReleaseEvent(event);
}

void CanvasView::wheelEvent(QWheelEvent* event) {
    zoomBy(std::pow(1.0015, event->angleDelta().y()));
    event->accept();
}

void CanvasView::drawBackground(QPainter* p, const QRectF& rect) {
    p->fillRect(rect, Theme::background());
    const double left = std::floor(rect.left() / kGrid) * kGrid;
    const double top = std::floor(rect.top() / kGrid) * kGrid;
    if (zoom() >= 0.45) {
        p->setPen(QPen(Theme::grid(), 1.4, Qt::SolidLine, Qt::RoundCap));
        for (double x = left; x < rect.right(); x += kGrid) {
            for (double y = top; y < rect.bottom(); y += kGrid) {
                p->drawPoint(QPointF(x, y));
            }
        }
    }

    if (scene() && scene()->items().isEmpty() && !dimmed_) {
        p->save();
        p->resetTransform();
        const QRect vp = viewport()->rect();
        QColor hintColor = Theme::muted();
        hintColor.setAlpha(155);
        p->setPen(hintColor);
        QFont titleFont = p->font();
        titleFont.setPointSizeF(13.0);
        titleFont.setWeight(QFont::DemiBold);
        p->setFont(titleFont);
        p->drawText(vp.adjusted(24, -22, -24, -22), Qt::AlignCenter, "Empty Pipeline Canvas");

        hintColor.setAlpha(125);
        p->setPen(hintColor);
        QFont subFont = p->font();
        subFont.setPointSizeF(9.5);
        subFont.setWeight(QFont::Normal);
        p->setFont(subFont);
        p->drawText(vp.adjusted(24, 16, -24, 16), Qt::AlignCenter,
                    "Ctrl+E to add an element  ·  Ctrl+Shift+I to import gst-launch  ·  Right-click for actions");
        p->restore();
    }
}

void CanvasView::ensureSpace(const QRectF& visibleArea) {
    if (!scene()) return;
    const QRectF wanted = visibleArea.adjusted(-1000, -1000, 1000, 1000);
    if (!scene()->sceneRect().contains(wanted)) scene()->setSceneRect(scene()->sceneRect().united(wanted));
}
void CanvasView::resizeEvent(QResizeEvent* event) {
    QGraphicsView::resizeEvent(event);
    ensureSpace(mapToScene(viewport()->rect()).boundingRect());
    positionHud();
}
