// icons.cpp – 24x24 grid vector stroke icons rendered at 2x DPR for crisp HiDPI display.
#include "icons.h"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

#include "theme.h"

namespace Icons {

namespace {

void drawStroke(QPainter& p, Name name, const QColor& c) {
    QPen pen(c, 1.75, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    switch (name) {
    case Name::Menu:
        p.drawLine(QPointF(4, 7), QPointF(20, 7));
        p.drawLine(QPointF(4, 12), QPointF(20, 12));
        p.drawLine(QPointF(4, 17), QPointF(20, 17));
        break;

    case Name::Folder: {
        QPainterPath path;
        path.moveTo(3, 6.5);
        path.lineTo(3, 18.5);
        path.quadTo(3, 19.5, 4, 19.5);
        path.lineTo(20, 19.5);
        path.quadTo(21, 19.5, 21, 18.5);
        path.lineTo(21, 8.5);
        path.quadTo(21, 7.5, 20, 7.5);
        path.lineTo(11.5, 7.5);
        path.lineTo(9.5, 5.5);
        path.lineTo(4, 5.5);
        path.quadTo(3, 5.5, 3, 6.5);
        p.drawPath(path);
        break;
    }

    case Name::FilePipeline:
        p.drawRoundedRect(QRectF(2.5, 8, 6.5, 8), 1.5, 1.5);
        p.drawRoundedRect(QRectF(15, 8, 6.5, 8), 1.5, 1.5);
        p.drawLine(QPointF(9, 12), QPointF(15, 12));
        break;

    case Name::Template:
        p.drawRoundedRect(QRectF(3.5, 3.5, 17, 17), 2.5, 2.5);
        p.drawLine(QPointF(3.5, 9), QPointF(20.5, 9));
        p.drawLine(QPointF(10, 9), QPointF(10, 20.5));
        break;

    case Name::Plugin:
        p.drawRoundedRect(QRectF(5, 8, 14, 10), 2, 2);
        p.drawLine(QPointF(9, 4), QPointF(9, 8));
        p.drawLine(QPointF(15, 4), QPointF(15, 8));
        p.drawLine(QPointF(12, 18), QPointF(12, 21));
        break;

    case Name::Mcp:
        p.drawEllipse(QPointF(6.5, 12), 2.5, 2.5);
        p.drawEllipse(QPointF(17.5, 7), 2.5, 2.5);
        p.drawEllipse(QPointF(17.5, 17), 2.5, 2.5);
        p.drawLine(QPointF(8.8, 11), QPointF(15.2, 8));
        p.drawLine(QPointF(8.8, 13), QPointF(15.2, 16));
        break;

    case Name::Settings:
        p.drawEllipse(QPointF(12, 12), 3.2, 3.2);
        for (int i = 0; i < 8; ++i) {
            p.save();
            p.translate(12, 12);
            p.rotate(i * 45.0);
            p.drawLine(QPointF(0, -6.5), QPointF(0, -8.5));
            p.restore();
        }
        p.drawEllipse(QPointF(12, 12), 6.5, 6.5);
        break;

    case Name::Elements:
        p.drawRoundedRect(QRectF(3.5, 3.5, 7, 7), 1.5, 1.5);
        p.drawRoundedRect(QRectF(13.5, 3.5, 7, 7), 1.5, 1.5);
        p.drawRoundedRect(QRectF(3.5, 13.5, 7, 7), 1.5, 1.5);
        p.drawRoundedRect(QRectF(13.5, 13.5, 7, 7), 1.5, 1.5);
        break;

    case Name::Search:
        p.drawEllipse(QPointF(10.5, 10.5), 6, 6);
        p.drawLine(QPointF(15, 15), QPointF(20, 20));
        break;

    case Name::Undo:
        p.drawPolyline(QPolygonF({{9, 7}, {4.5, 11.5}, {9, 16}}));
        p.drawArc(QRectF(4.5, 11.5, 14.5, 8), 0, 180 * 16);
        break;

    case Name::Redo:
        p.drawPolyline(QPolygonF({{15, 7}, {19.5, 11.5}, {15, 16}}));
        p.drawArc(QRectF(5, 11.5, 14.5, 8), 0, 180 * 16);
        break;

    case Name::Play: {
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawPolygon(QPolygonF({{7, 5}, {19, 12}, {7, 19}}));
        break;
    }

    case Name::Stop:
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawRoundedRect(QRectF(6, 6, 12, 12), 2, 2);
        break;

    case Name::Validate:
        p.drawEllipse(QPointF(12, 12), 8.5, 8.5);
        p.drawPolyline(QPolygonF({{8.5, 12.2}, {11, 14.8}, {16, 9.5}}));
        break;

    case Name::Export:
        p.drawPolyline(QPolygonF({{4, 15}, {4, 19.5}, {20, 19.5}, {20, 15}}));
        p.drawLine(QPointF(12, 4.5), QPointF(12, 15));
        p.drawPolyline(QPolygonF({{8, 8.5}, {12, 4.5}, {16, 8.5}}));
        break;

    case Name::Sun:
        p.drawEllipse(QPointF(12, 12), 4, 4);
        for (int i = 0; i < 8; ++i) {
            p.save();
            p.translate(12, 12);
            p.rotate(i * 45.0);
            p.drawLine(QPointF(0, -7), QPointF(0, -9));
            p.restore();
        }
        break;

    case Name::Moon: {
        QPainterPath path;
        path.moveTo(15.5, 4.5);
        path.arcTo(QRectF(4.5, 4.5, 15, 15), 75, 225);
        path.quadTo(QPointF(11.5, 12.5), QPointF(15.5, 4.5));
        p.drawPath(path);
        break;
    }

    case Name::Plus:
        p.drawLine(QPointF(12, 5), QPointF(12, 19));
        p.drawLine(QPointF(5, 12), QPointF(19, 12));
        break;

    case Name::Refresh:
        p.drawArc(QRectF(4.5, 4.5, 15, 15), 35 * 16, 285 * 16);
        p.drawPolyline(QPolygonF({{15.5, 4.5}, {19.5, 6.5}, {17.5, 10.5}}));
        break;

    case Name::Close:
        p.drawLine(QPointF(6.5, 6.5), QPointF(17.5, 17.5));
        p.drawLine(QPointF(17.5, 6.5), QPointF(6.5, 17.5));
        break;

    case Name::ChevronLeft:
        p.drawPolyline(QPolygonF({{15, 6}, {9, 12}, {15, 18}}));
        break;

    case Name::ChevronRight:
        p.drawPolyline(QPolygonF({{9, 6}, {15, 12}, {9, 18}}));
        break;

    case Name::ChevronDown:
        p.drawPolyline(QPolygonF({{6, 9}, {12, 15}, {18, 9}}));
        break;

    case Name::Reset:
        p.drawArc(QRectF(5, 5, 14, 14), 140 * 16, -290 * 16);
        p.drawPolyline(QPolygonF({{5, 6}, {5, 10.5}, {9.5, 10.5}}));
        break;

    case Name::ZoomIn:
        p.drawEllipse(QPointF(10.5, 10.5), 6, 6);
        p.drawLine(QPointF(15, 15), QPointF(20, 20));
        p.drawLine(QPointF(10.5, 8), QPointF(10.5, 13));
        p.drawLine(QPointF(8, 10.5), QPointF(13, 10.5));
        break;

    case Name::ZoomOut:
        p.drawEllipse(QPointF(10.5, 10.5), 6, 6);
        p.drawLine(QPointF(15, 15), QPointF(20, 20));
        p.drawLine(QPointF(8, 10.5), QPointF(13, 10.5));
        break;

    case Name::Fit:
        p.drawPolyline(QPolygonF({{4, 8.5}, {4, 4}, {8.5, 4}}));
        p.drawPolyline(QPolygonF({{15.5, 4}, {20, 4}, {20, 8.5}}));
        p.drawPolyline(QPolygonF({{4, 15.5}, {4, 20}, {8.5, 20}}));
        p.drawPolyline(QPolygonF({{15.5, 20}, {20, 20}, {20, 15.5}}));
        break;

    case Name::Arrange:
        p.drawRoundedRect(QRectF(3.5, 9, 5, 6), 1.2, 1.2);
        p.drawRoundedRect(QRectF(15.5, 4.5, 5, 5.5), 1.2, 1.2);
        p.drawRoundedRect(QRectF(15.5, 14, 5, 5.5), 1.2, 1.2);
        p.drawLine(QPointF(8.5, 12), QPointF(12, 12));
        p.drawLine(QPointF(12, 7.2), QPointF(12, 16.8));
        p.drawLine(QPointF(12, 7.2), QPointF(15.5, 7.2));
        p.drawLine(QPointF(12, 16.8), QPointF(15.5, 16.8));
        break;

    case Name::Warning:
        p.drawPolygon(QPolygonF({{12, 4}, {20.5, 19}, {3.5, 19}}));
        p.drawLine(QPointF(12, 10), QPointF(12, 14));
        p.drawPoint(QPointF(12, 16.5));
        break;

    case Name::Error:
    case Name::AlertCircle:
        p.drawEllipse(QPointF(12, 12), 8.5, 8.5);
        p.drawLine(QPointF(12, 8), QPointF(12, 13));
        p.drawPoint(QPointF(12, 16));
        break;

    case Name::Check:
        p.drawPolyline(QPolygonF({{5.5, 12.5}, {10, 17}, {18.5, 7.5}}));
        break;

    case Name::Minimize:
        p.drawLine(QPointF(6, 14), QPointF(18, 14));
        break;

    case Name::Maximize:
        p.drawRect(QRectF(6, 6, 12, 12));
        break;

    case Name::Restore:
        p.drawRect(QRectF(6, 8.5, 9.5, 9.5));
        p.drawPolyline(QPolygonF({{8.5, 8.5}, {8.5, 6}, {18, 6}, {18, 15.5}, {15.5, 15.5}}));
        break;

    case Name::Terminal:
        p.drawRoundedRect(QRectF(3.5, 4.5, 17, 15), 2, 2);
        p.drawPolyline(QPolygonF({{7, 9.5}, {10, 12}, {7, 14.5}}));
        p.drawLine(QPointF(12, 14.5), QPointF(16.5, 14.5));
        break;

    case Name::NewPipeline: {
        QPainterPath page;
        page.moveTo(13, 20.5);
        page.lineTo(6, 20.5);
        page.quadTo(5, 20.5, 5, 19.5);
        page.lineTo(5, 4.5);
        page.quadTo(5, 3.5, 6, 3.5);
        page.lineTo(13, 3.5);
        page.lineTo(18, 8.5);
        page.lineTo(18, 12);
        p.drawPath(page);
        p.drawPolyline(QPolygonF({{13, 3.5}, {13, 8.5}, {18, 8.5}}));
        p.drawLine(QPointF(18, 15), QPointF(18, 21));
        p.drawLine(QPointF(15, 18), QPointF(21, 18));
        break;
    }

    case Name::NewFolder: {
        QPainterPath path;
        path.moveTo(12, 19.5);
        path.lineTo(4, 19.5);
        path.quadTo(3, 19.5, 3, 18.5);
        path.lineTo(3, 6.5);
        path.quadTo(3, 5.5, 4, 5.5);
        path.lineTo(9.5, 5.5);
        path.lineTo(11.5, 7.5);
        path.lineTo(20, 7.5);
        path.quadTo(21, 7.5, 21, 8.5);
        path.lineTo(21, 12);
        p.drawPath(path);
        p.drawLine(QPointF(18, 14), QPointF(18, 21));
        p.drawLine(QPointF(14.5, 17.5), QPointF(21.5, 17.5));
        break;
    }

    case Name::CollapseAll:
        p.drawRoundedRect(QRectF(7.5, 3.5, 13, 13), 2, 2);
        p.drawLine(QPointF(10.5, 10), QPointF(17.5, 10));
        p.drawPolyline(QPolygonF({{3.5, 8}, {3.5, 20.5}, {16, 20.5}}));
        break;

    case Name::Activity:
        p.drawPolyline(QPolygonF({{3, 12}, {7, 12}, {9.5, 5.5}, {14, 18.5}, {16.5, 12}, {21, 12}}));
        break;
    }
}

}  // namespace

QIcon icon(Name name, const QColor& color, int px) {
    const QColor tint = color.isValid() ? color : Theme::text();
    const int dpr = 2;
    QPixmap pm(px * dpr, px * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(px / 24.0, px / 24.0);
    drawStroke(p, name, tint);
    p.end();
    return QIcon(pm);
}

}  // namespace Icons
