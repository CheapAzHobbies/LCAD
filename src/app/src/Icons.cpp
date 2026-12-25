// SPDX-License-Identifier: GPL-3.0-or-later

#include <lcad/app/Icons.h>

#include <lcad/app/Theme.h>

#include <QHash>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

#include <cmath>
#include <functional>

namespace lcad::app {

namespace {

// What an icon's drawing function gets: a painter set up for the 24 unit grid with the stroke
// pen selected, and the two colors.
struct Ink {
    QPainter& p;
    QColor stroke;
    QColor accent;

    void line(qreal x1, qreal y1, qreal x2, qreal y2) const { p.drawLine(QLineF(x1, y1, x2, y2)); }
    void poly(std::initializer_list<QPointF> points, bool closed = true) const {
        QPainterPath path;
        bool first = true;
        for (const QPointF& point : points) {
            if (first) {
                path.moveTo(point);
                first = false;
            } else {
                path.lineTo(point);
            }
        }
        if (closed) {
            path.closeSubpath();
        }
        p.drawPath(path);
    }
    void fill(std::initializer_list<QPointF> points) const {
        QPainterPath path;
        bool first = true;
        for (const QPointF& point : points) {
            if (first) {
                path.moveTo(point);
                first = false;
            } else {
                path.lineTo(point);
            }
        }
        path.closeSubpath();
        p.fillPath(path, accent);
    }
    void ellipse(qreal cx, qreal cy, qreal rx, qreal ry) const {
        p.drawEllipse(QPointF(cx, cy), rx, ry);
    }
    void arc(qreal cx, qreal cy, qreal rx, qreal ry, qreal startDegrees, qreal spanDegrees) const {
        p.drawArc(QRectF(cx - rx, cy - ry, 2 * rx, 2 * ry), qRound(startDegrees * 16),
                  qRound(spanDegrees * 16));
    }
};

using Drawing = std::function<void(const Ink&)>;

// The outline of a box seen from above its front right corner. Several icons build on it.
void isoBox(const Ink& ink, bool tinted) {
    if (tinted) {
        ink.fill({{12, 4}, {20, 8.5}, {12, 13}, {4, 8.5}});
    }
    ink.poly({{12, 4}, {20, 8.5}, {20, 16}, {12, 20.5}, {4, 16}, {4, 8.5}});
    ink.poly({{4, 8.5}, {12, 13}, {20, 8.5}}, false);
    ink.line(12, 13, 12, 20.5);
}

// A filled dot: an end, a center, a point of a sketch.
void node(const Ink& ink, qreal x, qreal y) {
    QPainterPath dot;
    dot.addEllipse(QPointF(x, y), 1.9, 1.9);
    ink.p.fillPath(dot, ink.accent);
}

const QHash<QString, Drawing>& drawings() {
    static const QHash<QString, Drawing> table{
        // Documents
        {QStringLiteral("new"),
         [](const Ink& i) {
             i.poly({{6, 3.5}, {14, 3.5}, {18, 7.5}, {18, 20.5}, {6, 20.5}});
             i.poly({{14, 3.5}, {14, 7.5}, {18, 7.5}}, false);
             i.line(12, 11, 12, 17);
             i.line(9, 14, 15, 14);
         }},
        {QStringLiteral("open"),
         [](const Ink& i) {
             i.poly({{3.5, 19}, {3.5, 5.5}, {9, 5.5}, {11, 8}, {19, 8}, {19, 11}}, false);
             i.poly({{3.5, 19}, {6.5, 11}, {21, 11}, {18, 19}});
         }},
        {QStringLiteral("save"),
         [](const Ink& i) {
             i.poly({{4, 4}, {16.5, 4}, {20, 7.5}, {20, 20}, {4, 20}});
             i.poly({{8, 4}, {8, 9}, {15, 9}, {15, 4}}, false);
             i.poly({{7.5, 20}, {7.5, 14}, {16.5, 14}, {16.5, 20}}, false);
         }},
        {QStringLiteral("undo"),
         [](const Ink& i) {
             i.poly({{9, 5.5}, {4.5, 10}, {9, 14.5}}, false);
             QPainterPath path(QPointF(4.5, 10));
             path.lineTo(14, 10);
             path.cubicTo(18, 10, 20, 12.5, 20, 15);
             path.cubicTo(20, 17.5, 18, 19.5, 14, 19.5);
             path.lineTo(11, 19.5);
             i.p.drawPath(path);
         }},
        {QStringLiteral("redo"),
         [](const Ink& i) {
             i.poly({{15, 5.5}, {19.5, 10}, {15, 14.5}}, false);
             QPainterPath path(QPointF(19.5, 10));
             path.lineTo(10, 10);
             path.cubicTo(6, 10, 4, 12.5, 4, 15);
             path.cubicTo(4, 17.5, 6, 19.5, 10, 19.5);
             path.lineTo(13, 19.5);
             i.p.drawPath(path);
         }},
        {QStringLiteral("close"),
         [](const Ink& i) {
             i.line(7, 7, 17, 17);
             i.line(17, 7, 7, 17);
         }},
        {QStringLiteral("plus"),
         [](const Ink& i) {
             i.line(12, 5.5, 12, 18.5);
             i.line(5.5, 12, 18.5, 12);
         }},
        {QStringLiteral("delete"),
         [](const Ink& i) {
             i.line(4.5, 7, 19.5, 7);
             i.poly({{9, 7}, {9.5, 4}, {14.5, 4}, {15, 7}}, false);
             i.poly({{6.5, 7}, {7.5, 20}, {16.5, 20}, {17.5, 7}}, false);
             i.line(10.5, 10.5, 10.5, 16.5);
             i.line(13.5, 10.5, 13.5, 16.5);
         }},
        {QStringLiteral("search"),
         [](const Ink& i) {
             i.ellipse(10.5, 10.5, 6, 6);
             i.line(15, 15, 20, 20);
         }},
        {QStringLiteral("keyboard"),
         [](const Ink& i) {
             i.poly({{3, 7}, {21, 7}, {21, 17.5}, {3, 17.5}});
             i.line(6.5, 10.5, 7.5, 10.5);
             i.line(11.5, 10.5, 12.5, 10.5);
             i.line(16.5, 10.5, 17.5, 10.5);
             i.line(8, 14, 16, 14);
         }},
        // Solids
        {QStringLiteral("box"), [](const Ink& i) { isoBox(i, true); }},
        {QStringLiteral("cylinder"),
         [](const Ink& i) {
             QPainterPath top;
             top.addEllipse(QPointF(12, 6.5), 6.5, 3);
             i.p.fillPath(top, i.accent);
             i.ellipse(12, 6.5, 6.5, 3);
             i.line(5.5, 6.5, 5.5, 17.5);
             i.line(18.5, 6.5, 18.5, 17.5);
             i.arc(12, 17.5, 6.5, 3, 180, 180);
         }},
        {QStringLiteral("sphere"),
         [](const Ink& i) {
             i.ellipse(12, 12, 8, 8);
             i.arc(12, 12, 8, 3, 180, 180);
             i.arc(12, 12, 3, 8, 90, 180);
         }},
        {QStringLiteral("cone"),
         [](const Ink& i) {
             i.poly({{5.5, 17.5}, {12, 4}, {18.5, 17.5}}, false);
             i.arc(12, 17.5, 6.5, 3, 180, 180);
             i.arc(12, 17.5, 6.5, 3, 0, 180);
         }},
        {QStringLiteral("torus"),
         [](const Ink& i) {
             i.ellipse(12, 12, 9, 5.5);
             i.ellipse(12, 11.5, 3.5, 1.6);
         }},
        // Features
        {QStringLiteral("pull"),
         [](const Ink& i) {
             // A flat outline, and the arrow it is pulled along.
             i.fill({{3.5, 18.5}, {13.5, 18.5}, {20.5, 13.5}, {10.5, 13.5}});
             i.poly({{3.5, 18.5}, {13.5, 18.5}, {20.5, 13.5}, {10.5, 13.5}});
             i.line(12, 16, 12, 3.5);
             i.poly({{8.5, 7}, {12, 3.5}, {15.5, 7}}, false);
         }},
        {QStringLiteral("revolve"),
         [](const Ink& i) {
             // An outline beside an axis, and the turn about it.
             i.p.save();
             QPen dashed = i.p.pen();
             dashed.setStyle(Qt::DashLine);
             i.p.setPen(dashed);
             i.line(6, 3, 6, 21);
             i.p.restore();
             i.fill({{9, 6}, {15, 6}, {15, 13}, {9, 13}});
             i.poly({{9, 6}, {15, 6}, {15, 13}, {9, 13}});
             i.arc(6, 17.5, 13, 3, 200, 290);
             i.poly({{16.5, 14}, {19.2, 16.3}, {16, 18}}, false);
         }},
        {QStringLiteral("surface-pull"),
         [](const Ink& i) {
             // A curved sheet standing up from a curve, open at its ends.
             QPainterPath sheet(QPointF(3, 19));
             sheet.cubicTo(QPointF(8, 14), QPointF(14, 22), QPointF(21, 16));
             sheet.lineTo(21, 7);
             sheet.cubicTo(QPointF(14, 13), QPointF(8, 5), QPointF(3, 10));
             sheet.closeSubpath();
             i.p.fillPath(sheet, i.accent);
             i.p.drawPath(sheet);
         }},
        {QStringLiteral("surface-loft"),
         [](const Ink& i) {
             // A curve below, a differently curved one above, and the sheet through both.
             QPainterPath sheet(QPointF(3, 19));
             sheet.cubicTo(QPointF(9, 15), QPointF(15, 23), QPointF(21, 19));
             sheet.lineTo(18, 5);
             sheet.cubicTo(QPointF(14, 9), QPointF(10, 2), QPointF(6, 5));
             sheet.closeSubpath();
             i.p.fillPath(sheet, i.accent);
             i.p.drawPath(sheet);
         }},
        {QStringLiteral("surface-sweep"),
         [](const Ink& i) {
             // A sheet following a bent path, open at its ends.
             QPainterPath sheet(QPointF(4, 21));
             sheet.lineTo(4, 11);
             sheet.arcTo(QRectF(4, 3, 16, 16), 180, -90);
             sheet.lineTo(21, 3);
             sheet.lineTo(21, 8);
             sheet.lineTo(12, 8);
             sheet.arcTo(QRectF(9, 8, 6, 6), 90, 90);
             sheet.lineTo(9, 21);
             sheet.closeSubpath();
             i.p.fillPath(sheet, i.accent);
             i.p.drawPath(sheet);
         }},
        {QStringLiteral("patch"),
         [](const Ink& i) {
             // An outline, and the flat face filling it.
             i.fill({{4, 8}, {14, 4}, {20, 10}, {16, 20}, {6, 18}});
             i.poly({{4, 8}, {14, 4}, {20, 10}, {16, 20}, {6, 18}});
         }},
        {QStringLiteral("stitch"),
         [](const Ink& i) {
             // Two sheets meeting at a seam, stitched across it.
             i.fill({{3, 6}, {11, 6}, {11, 18}, {3, 18}});
             i.poly({{3, 6}, {11, 6}, {11, 18}, {3, 18}});
             i.fill({{13, 6}, {21, 6}, {21, 18}, {13, 18}});
             i.poly({{13, 6}, {21, 6}, {21, 18}, {13, 18}});
             for (int k = 0; k < 3; ++k) {
                 i.line(9, 8 + 4 * k, 15, 10 + 4 * k);
             }
         }},
        {QStringLiteral("thicken"),
         [](const Ink& i) {
             // A thin sheet, and the slab it becomes.
             i.line(3, 6, 21, 6);
             i.fill({{3, 11}, {21, 11}, {21, 18}, {3, 18}});
             i.poly({{3, 11}, {21, 11}, {21, 18}, {3, 18}});
             i.line(12, 7, 12, 10);
         }},
        {QStringLiteral("text"),
         [](const Ink& i) {
             // A capital A raised from a slab.
             i.fill({{3, 18}, {21, 18}, {21, 21}, {3, 21}});
             i.poly({{3, 18}, {21, 18}, {21, 21}, {3, 21}});
             i.poly({{6, 16}, {12, 3}, {18, 16}}, false);
             i.line(8.5, 11, 15.5, 11);
         }},
        {QStringLiteral("combine"),
         [](const Ink& i) {
             // Two blocks overlapping, made one.
             i.fill({{3, 9}, {14, 9}, {14, 4}, {21, 4}, {21, 15}, {10, 15}, {10, 20}, {3, 20}});
             i.poly({{3, 9}, {14, 9}, {14, 4}, {21, 4}, {21, 15}, {10, 15}, {10, 20}, {3, 20}});
         }},
        {QStringLiteral("move-body"),
         [](const Ink& i) {
             // A block, and arrows out of it four ways.
             i.fill({{9, 9}, {15, 9}, {15, 15}, {9, 15}});
             i.poly({{9, 9}, {15, 9}, {15, 15}, {9, 15}});
             i.line(12, 2, 12, 7);
             i.line(12, 17, 12, 22);
             i.line(2, 12, 7, 12);
             i.line(17, 12, 22, 12);
             i.poly({{10, 4}, {12, 2}, {14, 4}}, false);
             i.poly({{20, 10}, {22, 12}, {20, 14}}, false);
         }},
        {QStringLiteral("pipe"),
         [](const Ink& i) {
             // A tube bending round a corner, and its round end.
             QPainterPath tube(QPointF(4, 21));
             tube.lineTo(4, 12);
             tube.arcTo(QRectF(4, 4, 16, 16), 180, -90);
             tube.lineTo(21, 4);
             tube.lineTo(21, 10);
             tube.lineTo(12, 10);
             tube.arcTo(QRectF(10, 10, 4, 4), 90, 90);
             tube.lineTo(10, 21);
             tube.closeSubpath();
             i.p.fillPath(tube, i.accent);
             i.p.drawPath(tube);
             i.ellipse(7, 21, 3, 1.2);
         }},
        {QStringLiteral("coil"),
         [](const Ink& i) {
             // Turns of a spring, seen from the side.
             for (int k = 0; k < 4; ++k) {
                 i.ellipse(12, 5 + 4.5 * k, 7, 2);
             }
             i.line(5, 5, 5, 18.5);
             i.line(19, 5, 19, 18.5);
         }},
        {QStringLiteral("thread"),
         [](const Ink& i) {
             // A rod with the slanting crests of a thread.
             i.fill({{8, 3}, {16, 3}, {16, 21}, {8, 21}});
             i.poly({{8, 3}, {16, 3}, {16, 21}, {8, 21}});
             for (int k = 0; k < 5; ++k) {
                 const qreal y = 5 + 3.5 * k;
                 i.line(8, y + 1.5, 16, y);
             }
         }},
        {QStringLiteral("draft"),
         [](const Ink& i) {
             // A block whose sides lean in, and the plane they lean from.
             i.fill({{5, 19}, {19, 19}, {16, 6}, {8, 6}});
             i.poly({{5, 19}, {19, 19}, {16, 6}, {8, 6}});
             i.p.save();
             QPen dashed = i.p.pen();
             dashed.setStyle(Qt::DashLine);
             i.p.setPen(dashed);
             i.line(5, 19, 5, 6);
             i.line(19, 19, 19, 6);
             i.p.restore();
             i.line(2, 21, 22, 21);
         }},
        {QStringLiteral("split"),
         [](const Ink& i) {
             // A block cut in two, the halves apart, and the plane between them.
             i.fill({{3, 6}, {10, 6}, {10, 18}, {3, 18}});
             i.poly({{3, 6}, {10, 6}, {10, 18}, {3, 18}});
             i.fill({{14, 6}, {21, 6}, {21, 18}, {14, 18}});
             i.poly({{14, 6}, {21, 6}, {21, 18}, {14, 18}});
             i.p.save();
             QPen dashed = i.p.pen();
             dashed.setStyle(Qt::DashLine);
             i.p.setPen(dashed);
             i.line(12, 2, 12, 22);
             i.p.restore();
         }},
        {QStringLiteral("trim-surface"),
         [](const Ink& i) {
             // A sheet, the part past a cutting line kept, the rest dashed away.
             i.fill({{3, 7}, {13, 7}, {13, 19}, {3, 19}});
             i.poly({{3, 7}, {13, 7}, {13, 19}, {3, 19}});
             i.p.save();
             QPen dashed = i.p.pen();
             dashed.setStyle(Qt::DashLine);
             i.p.setPen(dashed);
             i.poly({{13, 7}, {21, 7}, {21, 19}, {13, 19}}, false);
             i.p.restore();
             i.line(13, 3, 13, 22);
         }},
        {QStringLiteral("extend-surface"),
         [](const Ink& i) {
             // A sheet, and the part it is carried on by past its edge, tinted, with an arrow.
             i.poly({{3, 8}, {13, 8}, {13, 20}, {3, 20}});
             i.fill({{13, 8}, {19, 8}, {19, 20}, {13, 20}});
             i.p.save();
             QPen dashed = i.p.pen();
             dashed.setStyle(Qt::DashLine);
             i.p.setPen(dashed);
             i.poly({{13, 8}, {19, 8}, {19, 20}, {13, 20}}, false);
             i.p.restore();
             i.line(9, 4, 21, 4);
             i.poly({{18.5, 1.5}, {21, 4}, {18.5, 6.5}}, false);
         }},
        {QStringLiteral("fill-surface"),
         [](const Ink& i) {
             // An open tube, its top rim filled with a tinted cap that bulges a little.
             i.line(5, 9, 5, 20);
             i.line(19, 9, 19, 20);
             i.arc(12, 20, 7, 2.5, 180, 180);
             QPainterPath cap(QPointF(5, 9));
             cap.cubicTo(QPointF(5, 3), QPointF(19, 3), QPointF(19, 9));
             cap.cubicTo(QPointF(19, 11.5), QPointF(5, 11.5), QPointF(5, 9));
             i.p.fillPath(cap, i.accent);
             i.p.drawPath(cap);
         }},
        {QStringLiteral("analysis"),
         [](const Ink& i) {
             // A dome painted in bands, as an analysis paints a body.
             QPainterPath dome(QPointF(3, 20));
             dome.cubicTo(QPointF(3, 4), QPointF(21, 4), QPointF(21, 20));
             dome.closeSubpath();
             i.p.save();
             i.p.setClipPath(dome);
             i.p.fillRect(QRectF(0, 0, 24, 11), i.accent);
             QColor faint = i.accent;
             faint.setAlpha(115);
             i.p.fillRect(QRectF(0, 11, 24, 5), faint);
             i.p.restore();
             i.p.drawPath(dome);
         }},
        {QStringLiteral("explode"),
         [](const Ink& i) {
             // Three blocks of a stack drawn apart, the middle one tinted, arrows outward.
             i.fill({{8, 10}, {16, 10}, {16, 14}, {8, 14}});
             i.poly({{8, 10}, {16, 10}, {16, 14}, {8, 14}});
             i.poly({{8, 3}, {16, 3}, {16, 6}, {8, 6}});
             i.poly({{8, 18}, {16, 18}, {16, 21}, {8, 21}});
             i.line(4, 4, 4, 9);
             i.poly({{2.5, 5.5}, {4, 3.5}, {5.5, 5.5}}, false);
             i.line(20, 15, 20, 20);
             i.poly({{18.5, 18.5}, {20, 20.5}, {21.5, 18.5}}, false);
         }},
        {QStringLiteral("folder"),
         [](const Ink& i) {
             // A closed folder, its tab tinted.
             i.fill({{3, 6}, {9, 6}, {11, 8}, {3, 8}});
             i.poly({{3, 6}, {9, 6}, {11, 8}, {21, 8}, {21, 19}, {3, 19}});
         }},
        {QStringLiteral("folder-open"),
         [](const Ink& i) {
             // A folder opened forwards, its open side tinted.
             i.fill({{3, 19}, {6, 11}, {22, 11}, {19, 19}});
             i.poly({{3, 19}, {3, 6}, {9, 6}, {11, 8}, {19, 8}, {19, 11}});
             i.poly({{3, 19}, {6, 11}, {22, 11}, {19, 19}});
         }},
        {QStringLiteral("split-face"),
         [](const Ink& i) {
             // A block whole, one face divided along a line, its upper part tinted.
             i.fill({{4, 5}, {20, 5}, {20, 12}, {4, 12}});
             i.poly({{4, 5}, {20, 5}, {20, 19}, {4, 19}});
             i.line(4, 12, 20, 12);
         }},
        {QStringLiteral("replace-face"),
         [](const Ink& i) {
             // A block whose top, dashed where it was, is carried up to a slanting surface.
             i.fill({{4, 14}, {20, 14}, {20, 7}, {4, 11}});
             i.poly({{4, 20}, {4, 11}, {20, 7}, {20, 20}});
             i.p.save();
             QPen dashed = i.p.pen();
             dashed.setStyle(Qt::DashLine);
             i.p.setPen(dashed);
             i.line(4, 14, 20, 14);
             i.p.restore();
             i.line(1, 11.75, 23, 6.25);
         }},
        {QStringLiteral("loft"),
         [](const Ink& i) {
             // A wide outline below, a narrow one above, and the solid between them.
             i.fill({{3, 19}, {21, 19}, {16, 6}, {8, 6}});
             i.poly({{3, 19}, {21, 19}, {16, 6}, {8, 6}});
             i.p.save();
             QPen dashed = i.p.pen();
             dashed.setStyle(Qt::DashLine);
             i.p.setPen(dashed);
             i.line(3, 19, 8, 6);
             i.line(21, 19, 16, 6);
             i.p.restore();
             i.line(6, 3, 18, 3);
             i.line(1, 22, 23, 22);
         }},
        {QStringLiteral("sweep"),
         [](const Ink& i) {
             // A section, and the bent path it is moved along.
             QPainterPath bent(QPointF(5, 20));
             bent.lineTo(5, 12);
             bent.arcTo(QRectF(5, 4, 16, 16), 180, -90);
             bent.lineTo(20, 4);
             bent.lineTo(20, 10);
             bent.lineTo(13, 10);
             bent.arcTo(QRectF(11, 10, 4, 4), 90, 90);
             bent.lineTo(11, 20);
             bent.closeSubpath();
             i.p.fillPath(bent, i.accent);
             i.p.drawPath(bent);
         }},
        {QStringLiteral("fillet"),
         [](const Ink& i) {
             QPainterPath body(QPointF(4, 20));
             body.lineTo(4, 12);
             body.arcTo(QRectF(4, 4, 16, 16), 180, -90);
             body.lineTo(20, 4);
             body.lineTo(20, 20);
             body.closeSubpath();
             i.p.fillPath(body, i.accent);
             i.p.drawPath(body);
         }},
        {QStringLiteral("chamfer"),
         [](const Ink& i) {
             i.fill({{4, 20}, {4, 11}, {11, 4}, {20, 4}, {20, 20}});
             i.poly({{4, 20}, {4, 11}, {11, 4}, {20, 4}, {20, 20}});
         }},
        {QStringLiteral("shell"),
         [](const Ink& i) {
             // A hollowed solid cut through: walls, and a floor.
             i.fill({{4, 4},
                     {4, 20},
                     {20, 20},
                     {20, 4},
                     {16.5, 4},
                     {16.5, 16.5},
                     {7.5, 16.5},
                     {7.5, 4}});
             i.poly({{4, 4},
                     {4, 20},
                     {20, 20},
                     {20, 4},
                     {16.5, 4},
                     {16.5, 16.5},
                     {7.5, 16.5},
                     {7.5, 4}});
         }},
        {QStringLiteral("hole"),
         [](const Ink& i) {
             // A block with a hole drilled down into it, a point at the bottom.
             i.poly({{3, 8}, {21, 8}, {21, 20}, {3, 20}});
             QPainterPath bore(QPointF(9, 8));
             bore.lineTo(9, 15);
             bore.lineTo(12, 18);
             bore.lineTo(15, 15);
             bore.lineTo(15, 8);
             bore.closeSubpath();
             i.p.fillPath(bore, i.accent);
             i.p.drawPath(bore);
             i.line(12, 2.5, 12, 6);
             i.poly({{10, 4.5}, {12, 6.5}, {14, 4.5}}, false);
         }},
        {QStringLiteral("plane"),
         [](const Ink& i) {
             // A plane seen at a slant, and the line it is offset along.
             i.fill({{3, 15}, {14, 15}, {21, 9}, {10, 9}});
             i.poly({{3, 15}, {14, 15}, {21, 9}, {10, 9}});
             i.line(12, 12, 12, 21);
             i.p.save();
             QPen dashed = i.p.pen();
             dashed.setStyle(Qt::DashLine);
             i.p.setPen(dashed);
             i.line(12, 3, 12, 9);
             i.p.restore();
         }},
        {QStringLiteral("axis"),
         [](const Ink& i) {
             // A cylinder, tinted, and the axis through it, dashed past its ends.
             i.fill({{8, 7}, {16, 7}, {16, 17}, {8, 17}});
             i.ellipse(12, 7, 4, 1.6);
             i.line(8, 7, 8, 17);
             i.line(16, 7, 16, 17);
             i.arc(12, 17, 4, 1.6, 180, 180);
             i.p.save();
             QPen dashed = i.p.pen();
             dashed.setStyle(Qt::DashLine);
             i.p.setPen(dashed);
             i.line(12, 2, 12, 22);
             i.p.restore();
         }},
        {QStringLiteral("construction-point"),
         [](const Ink& i) {
             // A block, and a tinted point on its nearest top corner.
             isoBox(i, false);
             QPainterPath dot;
             dot.addEllipse(QPointF(12, 13), 3.2, 3.2);
             i.p.fillPath(dot, i.accent);
             i.ellipse(12, 13, 3.2, 3.2);
         }},
        {QStringLiteral("offset-face"),
         [](const Ink& i) {
             // A block whose top face, tinted, is pushed up, with the arrow it moves along.
             i.poly({{3, 21}, {16, 21}, {16, 13}, {3, 13}});
             i.fill({{3, 9}, {16, 9}, {16, 11}, {3, 11}});
             i.poly({{3, 9}, {16, 9}, {16, 11}, {3, 11}});
             i.p.save();
             QPen dashed = i.p.pen();
             dashed.setStyle(Qt::DashLine);
             i.p.setPen(dashed);
             i.line(3, 13, 3, 11);
             i.line(16, 13, 16, 11);
             i.p.restore();
             i.line(20, 18, 20, 4);
             i.poly({{17.5, 6.5}, {20, 4}, {22.5, 6.5}}, false);
         }},
        {QStringLiteral("move-face"),
         [](const Ink& i) {
             // A plate with a hole, tinted where it was, and the arrow it moved along.
             i.poly({{2, 8}, {22, 8}, {22, 20}, {2, 20}});
             i.p.save();
             QPen dashed = i.p.pen();
             dashed.setStyle(Qt::DashLine);
             i.p.setPen(dashed);
             i.ellipse(7.5, 14, 2.8, 2.8);
             i.p.restore();
             QPainterPath hole;
             hole.addEllipse(QPointF(16.5, 14), 2.8, 2.8);
             i.p.fillPath(hole, i.accent);
             i.ellipse(16.5, 14, 2.8, 2.8);
             i.line(7, 4, 17, 4);
             i.poly({{14.5, 1.5}, {17, 4}, {14.5, 6.5}}, false);
         }},
        {QStringLiteral("delete-face"),
         [](const Ink& i) {
             // A corner that was rounded, its round face struck out, made square again.
             i.poly({{3, 21}, {3, 6}, {21, 6}, {21, 21}}, false);
             i.p.save();
             QPen dashed = i.p.pen();
             dashed.setStyle(Qt::DashLine);
             i.p.setPen(dashed);
             i.arc(13, 14, 8, 8, 0, 90);
             i.p.restore();
             i.p.save();
             QPen cross = i.p.pen();
             cross.setColor(i.accent);
             i.p.setPen(cross);
             i.line(14, 8, 22, 16);
             i.line(22, 8, 14, 16);
             i.p.restore();
         }},
        {QStringLiteral("repair"),
         [](const Ink& i) {
             // A cube with a gap in an edge, and the stitch that closes it.
             isoBox(i, true);
             i.p.save();
             QPen stitch = i.p.pen();
             stitch.setColor(i.accent);
             i.p.setPen(stitch);
             i.line(16.5, 12, 19, 14);
             i.line(16.5, 15, 19, 17);
             i.p.restore();
         }},
        {QStringLiteral("import"),
         [](const Ink& i) {
             // An arrow into a tray.
             i.poly({{3, 14}, {3, 21}, {21, 21}, {21, 14}}, false);
             i.line(12, 2, 12, 15);
             i.poly({{8, 11}, {12, 15}, {16, 11}}, false);
         }},
        {QStringLiteral("export"),
         [](const Ink& i) {
             // An arrow out of a tray.
             i.poly({{3, 14}, {3, 21}, {21, 21}, {21, 14}}, false);
             i.line(12, 16, 12, 3);
             i.poly({{8, 7}, {12, 3}, {16, 7}}, false);
         }},
        {QStringLiteral("check"),
         [](const Ink& i) {
             // A cube with a tick.
             isoBox(i, false);
             i.p.save();
             QPen tick = i.p.pen();
             tick.setColor(i.accent);
             tick.setWidthF(tick.widthF() * 1.4);
             i.p.setPen(tick);
             i.poly({{14, 17}, {17, 20}, {23, 12}}, false);
             i.p.restore();
         }},
        {QStringLiteral("pattern-rectangular"),
         [](const Ink& i) {
             // The original, tinted, and its copies in rows and columns.
             i.fill({{4, 4}, {9, 4}, {9, 9}, {4, 9}});
             for (const qreal x : {4.0, 15.0}) {
                 for (const qreal y : {4.0, 15.0}) {
                     i.poly({{x, y}, {x + 5, y}, {x + 5, y + 5}, {x, y + 5}});
                 }
             }
         }},
        {QStringLiteral("pattern-circular"),
         [](const Ink& i) {
             // The original, tinted, and its copies around a center.
             i.p.save();
             QPen dashed = i.p.pen();
             dashed.setStyle(Qt::DotLine);
             i.p.setPen(dashed);
             i.ellipse(12, 12, 7.5, 7.5);
             i.p.restore();
             QPainterPath first;
             first.addEllipse(QPointF(12, 4.5), 2.6, 2.6);
             i.p.fillPath(first, i.accent);
             i.ellipse(12, 4.5, 2.6, 2.6);
             i.ellipse(19.5, 12, 2.6, 2.6);
             i.ellipse(12, 19.5, 2.6, 2.6);
             i.ellipse(4.5, 12, 2.6, 2.6);
         }},
        {QStringLiteral("rib"),
         [](const Ink& i) {
             // An L seen from the side, with a rib, tinted, across its inside corner.
             i.fill({{7, 7}, {16, 18}, {7, 18}});
             i.poly({{3, 3}, {7, 3}, {7, 18}, {21, 18}, {21, 21}, {3, 21}});
             i.line(7, 7, 16, 18);
         }},
        {QStringLiteral("web"),
         [](const Ink& i) {
             // A tray seen from above, with two walls, tinted, crossing its hollow.
             i.fill({{6, 11}, {18, 11}, {18, 13}, {6, 13}});
             i.fill({{11, 6}, {13, 6}, {13, 18}, {11, 18}});
             i.poly({{3, 3}, {21, 3}, {21, 21}, {3, 21}});
             i.poly({{6, 6}, {18, 6}, {18, 18}, {6, 18}});
         }},
        {QStringLiteral("pattern-path"),
         [](const Ink& i) {
             // The original, tinted, and its copies along a curve.
             i.p.save();
             QPen dashed = i.p.pen();
             dashed.setStyle(Qt::DotLine);
             i.p.setPen(dashed);
             QPainterPath curve;
             curve.moveTo(3, 19);
             curve.cubicTo(8, 2, 16, 22, 21, 5);
             i.p.drawPath(curve);
             i.p.restore();
             QPainterPath first;
             first.addEllipse(QPointF(4, 17), 2.4, 2.4);
             i.p.fillPath(first, i.accent);
             i.ellipse(4, 17, 2.4, 2.4);
             i.ellipse(9.5, 10.5, 2.4, 2.4);
             i.ellipse(14.5, 13.5, 2.4, 2.4);
             i.ellipse(20, 7, 2.4, 2.4);
         }},
        // View
        {QStringLiteral("fit"),
         [](const Ink& i) {
             i.poly({{4, 9}, {4, 4}, {9, 4}}, false);
             i.poly({{15, 4}, {20, 4}, {20, 9}}, false);
             i.poly({{20, 15}, {20, 20}, {15, 20}}, false);
             i.poly({{9, 20}, {4, 20}, {4, 15}}, false);
             i.poly({{9, 9}, {15, 9}, {15, 15}, {9, 15}});
         }},
        {QStringLiteral("fit-selection"),
         [](const Ink& i) {
             i.poly({{4, 9}, {4, 4}, {9, 4}}, false);
             i.poly({{15, 4}, {20, 4}, {20, 9}}, false);
             i.poly({{20, 15}, {20, 20}, {15, 20}}, false);
             i.poly({{9, 20}, {4, 20}, {4, 15}}, false);
             i.fill({{9, 9}, {15, 9}, {15, 15}, {9, 15}});
             i.poly({{9, 9}, {15, 9}, {15, 15}, {9, 15}});
         }},
        {QStringLiteral("home"),
         [](const Ink& i) {
             i.poly({{3.5, 12}, {12, 4.5}, {20.5, 12}}, false);
             i.poly({{6, 10.5}, {6, 19.5}, {18, 19.5}, {18, 10.5}}, false);
             i.poly({{10, 19.5}, {10, 14}, {14, 14}, {14, 19.5}}, false);
         }},
        {QStringLiteral("view"), [](const Ink& i) { isoBox(i, false); }},
        {QStringLiteral("perspective"),
         [](const Ink& i) {
             i.poly({{4, 6}, {14, 8}, {14, 16}, {4, 18}});
             i.poly({{14, 8}, {20, 9.5}, {20, 14.5}, {14, 16}}, false);
         }},
        {QStringLiteral("grid"),
         [](const Ink& i) {
             i.poly({{4, 4}, {20, 4}, {20, 20}, {4, 20}});
             i.line(9.3, 4, 9.3, 20);
             i.line(14.7, 4, 14.7, 20);
             i.line(4, 9.3, 20, 9.3);
             i.line(4, 14.7, 20, 14.7);
         }},
        {QStringLiteral("axes"),
         [](const Ink& i) {
             i.line(12, 13, 12, 4);
             i.line(12, 13, 4.5, 18);
             i.line(12, 13, 19.5, 18);
             i.poly({{10, 6.5}, {12, 4}, {14, 6.5}}, false);
         }},
        {QStringLiteral("eye"),
         [](const Ink& i) {
             QPainterPath path(QPointF(2.5, 12));
             path.quadTo(12, 2.5, 21.5, 12);
             path.quadTo(12, 21.5, 2.5, 12);
             i.p.drawPath(path);
             i.ellipse(12, 12, 3, 3);
         }},
        {QStringLiteral("eye-off"),
         [](const Ink& i) {
             QPainterPath path(QPointF(2.5, 12));
             path.quadTo(12, 2.5, 21.5, 12);
             path.quadTo(12, 21.5, 2.5, 12);
             i.p.drawPath(path);
             i.line(5, 19.5, 19, 4.5);
         }},
        {QStringLiteral("isolate"),
         [](const Ink& i) {
             i.fill({{8, 8}, {16, 8}, {16, 16}, {8, 16}});
             i.poly({{8, 8}, {16, 8}, {16, 16}, {8, 16}});
             i.line(4, 4, 6.5, 4);
             i.line(17.5, 4, 20, 4);
             i.line(4, 20, 6.5, 20);
             i.line(17.5, 20, 20, 20);
             i.line(4, 4, 4, 6.5);
             i.line(20, 4, 20, 6.5);
             i.line(4, 17.5, 4, 20);
             i.line(20, 17.5, 20, 20);
         }},
        // Display styles
        {QStringLiteral("style-shaded-edges"), [](const Ink& i) { isoBox(i, true); }},
        {QStringLiteral("style-shaded"),
         [](const Ink& i) {
             i.fill({{12, 4}, {20, 8.5}, {20, 16}, {12, 20.5}, {4, 16}, {4, 8.5}});
             i.poly({{12, 4}, {20, 8.5}, {20, 16}, {12, 20.5}, {4, 16}, {4, 8.5}});
         }},
        {QStringLiteral("style-wireframe"),
         [](const Ink& i) {
             isoBox(i, false);
             i.line(12, 4, 12, 11.5);
             i.poly({{4, 16}, {12, 11.5}, {20, 16}}, false);
         }},
        {QStringLiteral("style-hidden-line"), [](const Ink& i) { isoBox(i, false); }},
        {QStringLiteral("style-transparent"),
         [](const Ink& i) {
             isoBox(i, false);
             i.p.setOpacity(0.35);
             i.fill({{12, 4}, {20, 8.5}, {20, 16}, {12, 20.5}, {4, 16}, {4, 8.5}});
             i.p.setOpacity(1.0);
         }},
        // Sketching
        {QStringLiteral("sketch"),
         [](const Ink& i) {
             i.poly({{3.5, 19.5}, {8, 11.5}, {20.5, 11.5}, {16, 19.5}});
             i.line(10, 15.5, 18, 4.5);
             i.fill({{10, 15.5}, {10.6, 12.6}, {12.6, 14.1}});
         }},
        {QStringLiteral("finish"),
         [](const Ink& i) { i.poly({{5, 12.5}, {10, 17.5}, {19.5, 6.5}}, false); }},
        {QStringLiteral("line"),
         [](const Ink& i) {
             i.line(6, 18, 18, 6);
             node(i, 6, 18);
             node(i, 18, 6);
         }},
        {QStringLiteral("rectangle"),
         [](const Ink& i) {
             i.poly({{4.5, 7}, {19.5, 7}, {19.5, 17}, {4.5, 17}});
             node(i, 4.5, 17);
             node(i, 19.5, 7);
         }},
        {QStringLiteral("circle"),
         [](const Ink& i) {
             i.ellipse(12, 12, 7.5, 7.5);
             node(i, 12, 12);
         }},
        {QStringLiteral("arc"),
         [](const Ink& i) {
             i.arc(6, 18.5, 12.5, 12.5, 0, 90);
             node(i, 18.5, 18.5);
             node(i, 6, 6);
             node(i, 6, 18.5);
         }},
        {QStringLiteral("rectangle-center"),
         [](const Ink& i) {
             i.poly({{4.5, 7}, {19.5, 7}, {19.5, 17}, {4.5, 17}});
             node(i, 12, 12);
             node(i, 19.5, 7);
         }},
        {QStringLiteral("rectangle-3point"),
         [](const Ink& i) {
             // A tilted rectangle by two corners and a point across.
             i.poly({{4, 14}, {14, 4}, {20, 10}, {10, 20}});
             node(i, 4, 14);
             node(i, 14, 4);
             node(i, 20, 10);
         }},
        {QStringLiteral("circle-3point"),
         [](const Ink& i) {
             i.ellipse(12, 12, 7.5, 7.5);
             node(i, 4.5, 12);
             node(i, 17.3, 6.7);
             node(i, 17.3, 17.3);
         }},
        {QStringLiteral("arc-3point"),
         [](const Ink& i) {
             i.arc(12, 17, 8, 8, 0, 180);
             node(i, 4, 17);
             node(i, 20, 17);
             node(i, 12, 9);
         }},
        {QStringLiteral("arc-tangent"),
         [](const Ink& i) {
             i.line(3, 18, 11, 18);
             i.arc(11, 10, 8, 8, 270, 90);
             node(i, 11, 18);
             node(i, 19, 10);
         }},
        {QStringLiteral("chamfer-sketch"),
         [](const Ink& i) {
             i.poly({{5, 19}, {5, 5}, {12, 5}, {19, 12}, {19, 19}}, false);
             node(i, 12, 5);
             node(i, 19, 12);
         }},
        {QStringLiteral("point"),
         [](const Ink& i) {
             i.line(12, 4.5, 12, 8.5);
             i.line(12, 15.5, 12, 19.5);
             i.line(4.5, 12, 8.5, 12);
             i.line(15.5, 12, 19.5, 12);
             node(i, 12, 12);
         }},
        {QStringLiteral("polygon"),
         [](const Ink& i) {
             i.poly(
                 {{12, 3.5}, {19.4, 7.75}, {19.4, 16.25}, {12, 20.5}, {4.6, 16.25}, {4.6, 7.75}});
         }},
        {QStringLiteral("slot"),
         [](const Ink& i) {
             QPainterPath path;
             path.addRoundedRect(QRectF(3.5, 8, 17, 8), 4, 4);
             i.p.drawPath(path);
         }},
        {QStringLiteral("ellipse"),
         [](const Ink& i) {
             i.ellipse(12, 12, 9, 5.5);
             node(i, 12, 12);
             node(i, 21, 12);
         }},
        {QStringLiteral("spline"),
         [](const Ink& i) {
             QPainterPath curve(QPointF(3.5, 17));
             curve.cubicTo(7, 3, 15, 21, 20.5, 7);
             i.p.drawPath(curve);
             node(i, 3.5, 17);
             node(i, 20.5, 7);
         }},
        {QStringLiteral("dimension"),
         [](const Ink& i) {
             i.line(5, 5, 5, 13);
             i.line(19, 5, 19, 13);
             i.line(5, 8, 19, 8);
             i.poly({{8, 6}, {5.4, 8}, {8, 10}}, false);
             i.poly({{16, 6}, {18.6, 8}, {16, 10}}, false);
             i.line(5, 18.5, 19, 18.5);
         }},
        {QStringLiteral("trim"),
         [](const Ink& i) {
             i.line(8.5, 4.5, 8.5, 19.5);
             i.line(15.5, 4.5, 15.5, 19.5);
             i.line(3.5, 12, 8.5, 12);
             i.line(15.5, 12, 20.5, 12);
             i.p.setPen(QPen(i.accent, 1.6, Qt::SolidLine, Qt::RoundCap));
             i.line(10.6, 10.6, 13.4, 13.4);
             i.line(13.4, 10.6, 10.6, 13.4);
         }},
        {QStringLiteral("extend"),
         [](const Ink& i) {
             i.line(19.5, 4.5, 19.5, 19.5);
             i.line(3.5, 12, 10, 12);
             i.p.setPen(QPen(i.accent, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
             i.line(12, 12, 17.5, 12);
             i.poly({{14.8, 9.3}, {17.5, 12}, {14.8, 14.7}}, false);
         }},
        {QStringLiteral("break"),
         [](const Ink& i) {
             i.line(3.5, 15, 10, 12);
             i.line(14, 10, 20.5, 7);
             i.p.setPen(QPen(i.accent, 1.6, Qt::SolidLine, Qt::RoundCap));
             i.line(10, 7, 14, 15);
         }},
        {QStringLiteral("offset"),
         [](const Ink& i) {
             i.poly({{4.5, 19.5}, {4.5, 5}, {19.5, 5}}, false);
             i.p.setPen(QPen(i.accent, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
             i.poly({{9.5, 19.5}, {9.5, 10}, {19.5, 10}}, false);
         }},
        {QStringLiteral("mirror"),
         [](const Ink& i) {
             i.poly({{4, 17.5}, {9.5, 17.5}, {9.5, 7}});
             i.poly({{20, 17.5}, {14.5, 17.5}, {14.5, 7}});
             i.p.setPen(QPen(i.accent, 1.4, Qt::DashLine, Qt::RoundCap));
             i.line(12, 3.5, 12, 20.5);
         }},
        {QStringLiteral("project"),
         [](const Ink& i) {
             i.poly({{3.5, 20.5}, {8, 13.5}, {20.5, 13.5}, {16, 20.5}});
             i.line(7, 5, 17, 5);
             i.p.setPen(QPen(i.accent, 1.5, Qt::DotLine, Qt::RoundCap));
             i.line(7, 5, 7, 17);
             i.line(17, 5, 17, 17);
             i.p.setPen(QPen(i.accent, 1.8, Qt::SolidLine, Qt::RoundCap));
             i.line(7, 17, 17, 17);
         }},
        {QStringLiteral("intersect"),
         [](const Ink& i) {
             // A sketch plane through an upright block, and the block's outline where it
             // crosses, in the accent color.
             i.poly({{3.5, 19.5}, {8, 12.5}, {20.5, 12.5}, {16, 19.5}});
             i.poly({{9, 3}, {15, 3}, {15, 21}, {9, 21}}, false);
             i.p.setPen(QPen(i.accent, 1.8, Qt::SolidLine, Qt::RoundCap));
             i.poly({{8.5, 14.5}, {15.5, 14.5}, {14, 17.5}, {7, 17.5}});
         }},
        {QStringLiteral("construction"),
         [](const Ink& i) {
             i.line(4.5, 19.5, 8, 16);
             i.line(10.5, 13.5, 13.5, 10.5);
             i.line(16, 8, 19.5, 4.5);
         }},
        {QStringLiteral("inference"),
         [](const Ink& i) {
             i.line(4.5, 17.5, 12, 10);
             i.poly({{12, 6}, {16, 10}, {12, 14}, {8, 10}});
             node(i, 18.5, 17.5);
         }},
        {QStringLiteral("c-coincident"),
         [](const Ink& i) {
             i.ellipse(12, 12, 5.5, 5.5);
             node(i, 12, 12);
         }},
        {QStringLiteral("c-horizontal"),
         [](const Ink& i) {
             i.line(4.5, 12, 19.5, 12);
             node(i, 4.5, 12);
             node(i, 19.5, 12);
         }},
        {QStringLiteral("c-vertical"),
         [](const Ink& i) {
             i.line(12, 4.5, 12, 19.5);
             node(i, 12, 4.5);
             node(i, 12, 19.5);
         }},
        {QStringLiteral("c-parallel"),
         [](const Ink& i) {
             i.line(5, 19, 11, 5);
             i.line(13, 19, 19, 5);
         }},
        {QStringLiteral("c-perpendicular"),
         [](const Ink& i) {
             i.line(4.5, 18.5, 19.5, 18.5);
             i.line(12, 18.5, 12, 5);
         }},
        {QStringLiteral("c-tangent"),
         [](const Ink& i) {
             i.ellipse(11, 14, 6, 6);
             i.line(4, 8, 20.5, 8);
         }},
        {QStringLiteral("c-smooth"),
         [](const Ink& i) {
             // A line that eases into a curve without a kink.
             QPainterPath path(QPointF(3.5, 18.5));
             path.lineTo(10, 18.5);
             path.cubicTo(QPointF(16, 18.5), QPointF(20, 14), QPointF(20.5, 5));
             i.p.drawPath(path);
             node(i, 10, 18.5);
         }},
        {QStringLiteral("c-equal"),
         [](const Ink& i) {
             i.line(5.5, 9.5, 18.5, 9.5);
             i.line(5.5, 14.5, 18.5, 14.5);
         }},
        {QStringLiteral("c-concentric"),
         [](const Ink& i) {
             i.ellipse(12, 12, 8, 8);
             i.ellipse(12, 12, 3.5, 3.5);
         }},
        {QStringLiteral("c-midpoint"),
         [](const Ink& i) {
             i.line(4, 17.5, 20, 17.5);
             i.poly({{12, 17}, {8.5, 9}, {15.5, 9}});
         }},
        {QStringLiteral("c-symmetric"),
         [](const Ink& i) {
             i.line(12, 4, 12, 20);
             i.poly({{3.5, 12}, {8.5, 8.5}, {8.5, 15.5}});
             i.poly({{20.5, 12}, {15.5, 8.5}, {15.5, 15.5}});
         }},
        {QStringLiteral("c-collinear"),
         [](const Ink& i) {
             i.line(4, 20, 9.5, 14.5);
             i.line(14.5, 9.5, 20, 4);
             node(i, 12, 12);
         }},
        {QStringLiteral("c-fix"),
         [](const Ink& i) {
             i.poly({{7, 11}, {17, 11}, {17, 19.5}, {7, 19.5}});
             i.arc(12, 11, 3.5, 5, 0, 180);
         }},
        // Window
        {QStringLiteral("layout"),
         [](const Ink& i) {
             i.poly({{3.5, 4.5}, {20.5, 4.5}, {20.5, 19.5}, {3.5, 19.5}});
             i.line(9, 4.5, 9, 19.5);
             i.line(9, 15, 20.5, 15);
         }},
        {QStringLiteral("focus"),
         [](const Ink& i) {
             i.poly({{3.5, 4.5}, {20.5, 4.5}, {20.5, 19.5}, {3.5, 19.5}});
             i.fill({{6.5, 7.5}, {17.5, 7.5}, {17.5, 16.5}, {6.5, 16.5}});
         }},
        {QStringLiteral("theme"),
         [](const Ink& i) {
             i.ellipse(12, 12, 8, 8);
             QPainterPath half;
             half.moveTo(12, 4);
             half.arcTo(QRectF(4, 4, 16, 16), 90, 180);
             half.closeSubpath();
             i.p.fillPath(half, i.stroke);
         }},
        // Assemblies
        {QStringLiteral("component"),
         [](const Ink& i) {
             // A box, with a smaller one set into its top: a part of an assembly.
             isoBox(i, false);
             i.fill({{12, 6.5}, {15.5, 8.5}, {12, 10.5}, {8.5, 8.5}});
         }},
        {QStringLiteral("new-component"),
         [](const Ink& i) {
             // A component, and a plus.
             i.poly({{10, 5}, {16, 8.3}, {16, 15}, {10, 18.3}, {4, 15}, {4, 8.3}});
             i.poly({{4, 8.3}, {10, 11.6}, {16, 8.3}}, false);
             i.line(10, 11.6, 10, 18.3);
             i.line(19, 14, 19, 22);
             i.line(15, 18, 23, 18);
         }},
        {QStringLiteral("component-linked"),
         [](const Ink& i) {
             // A component, and two links of a chain: it lives in another file.
             i.poly({{10, 3}, {16, 6.3}, {16, 13}, {10, 16.3}, {4, 13}, {4, 6.3}});
             i.poly({{4, 6.3}, {10, 9.6}, {16, 6.3}}, false);
             i.line(10, 9.6, 10, 16.3);
             i.p.save();
             i.p.translate(16, 18);
             i.p.rotate(-35);
             i.p.drawRoundedRect(QRectF(-5.5, -2, 6, 4), 2, 2);
             i.p.drawRoundedRect(QRectF(-0.5, -2, 6, 4), 2, 2);
             i.p.restore();
         }},
        {QStringLiteral("insert-part"),
         [](const Ink& i) {
             // A component, and an arrow coming into it from above.
             i.poly({{12, 9}, {19, 12.8}, {19, 18.5}, {12, 22.3}, {5, 18.5}, {5, 12.8}});
             i.poly({{5, 12.8}, {12, 16.6}, {19, 12.8}}, false);
             i.line(12, 16.6, 12, 22.3);
             i.line(12, 1.5, 12, 11);
             i.poly({{8.5, 7.5}, {12, 11}, {15.5, 7.5}}, false);
         }},
        {QStringLiteral("joint"),
         [](const Ink& i) {
             // Two parts held together by a pin.
             i.poly({{2.5, 8}, {10, 8}, {10, 16}, {2.5, 16}});
             i.poly({{14, 8}, {21.5, 8}, {21.5, 16}, {14, 16}});
             QPainterPath pin;
             pin.addEllipse(QPointF(12, 12), 3.5, 3.5);
             i.p.fillPath(pin, i.accent);
             i.p.drawPath(pin);
         }},
        {QStringLiteral("rigid-group"),
         [](const Ink& i) {
             // Three parts, and a tinted band that holds them as one.
             i.p.drawRect(QRectF(2.5, 4, 8, 7));
             i.p.drawRect(QRectF(13.5, 4, 8, 7));
             i.p.drawRect(QRectF(8, 14, 8, 7));
             i.fill({{6.5, 11}, {17.5, 11}, {12, 14}});
             i.poly({{6.5, 11}, {17.5, 11}, {12, 14}});
         }},
        {QStringLiteral("edge-flange"),
         [](const Ink& i) {
             // A sheet seen end on, bent up round a curve at its edge into a flange.
             QPainterPath sheet;
             sheet.moveTo(2, 20);
             sheet.lineTo(14, 20);
             sheet.arcTo(QRectF(9, 10, 10, 10), 270, 90);
             sheet.lineTo(19, 3);
             sheet.lineTo(22, 3);
             sheet.lineTo(22, 15);
             sheet.arcTo(QRectF(6, 7, 16, 16), 0, -90);
             sheet.lineTo(2, 23);
             sheet.closeSubpath();
             i.p.drawPath(sheet);
             i.line(16, 6, 16, 11);
             i.line(14.8, 7.2, 16, 6);
             i.line(17.2, 7.2, 16, 6);
         }},
        {QStringLiteral("flat-pattern"),
         [](const Ink& i) {
             // A bent sheet, and the same sheet laid out flat below it, its bend marked.
             i.line(3, 4, 3, 9);
             i.line(3, 9, 11, 9);
             i.line(5, 4, 5, 7);
             i.line(5, 7, 11, 7);
             i.line(13.5, 8, 16.5, 8);
             i.line(15.5, 7, 16.5, 8);
             i.line(15.5, 9, 16.5, 8);
             i.poly({{3, 14}, {21, 14}, {21, 19}, {3, 19}});
             i.fill({{10, 14}, {13, 14}, {13, 19}, {10, 19}});
         }},
        {QStringLiteral("contact-set"),
         [](const Ink& i) {
             // Two parts come together and stop: where they meet is marked.
             i.poly({{2.5, 6}, {10.5, 6}, {10.5, 18}, {2.5, 18}});
             i.poly({{13.5, 6}, {21.5, 6}, {21.5, 18}, {13.5, 18}});
             i.fill({{10.5, 9}, {13.5, 9}, {13.5, 15}, {10.5, 15}});
             i.line(5, 12, 8.5, 12);
             i.line(7, 10.5, 8.5, 12);
             i.line(7, 13.5, 8.5, 12);
             i.line(19, 12, 15.5, 12);
             i.line(17, 10.5, 15.5, 12);
             i.line(17, 13.5, 15.5, 12);
         }},
        {QStringLiteral("motion-link"),
         [](const Ink& i) {
             // Two gears that mesh: one turns the other.
             const auto gear = [&i](double x, double y, double r, int teeth) {
                 i.p.drawEllipse(QPointF(x, y), r, r);
                 for (int t = 0; t < teeth; ++t) {
                     const double a = 2.0 * 3.14159265358979 * t / teeth;
                     i.line(x + r * std::cos(a), y + r * std::sin(a), x + (r + 2.2) * std::cos(a),
                            y + (r + 2.2) * std::sin(a));
                 }
             };
             gear(8, 9, 4.5, 8);
             gear(16.5, 16.5, 3.2, 6);
             QPainterPath hub;
             hub.addEllipse(QPointF(8, 9), 1.6, 1.6);
             i.p.fillPath(hub, i.accent);
         }},
        {QStringLiteral("ground"),
         [](const Ink& i) {
             // A block standing on hatched ground.
             i.poly({{7, 5}, {17, 5}, {17, 14}, {7, 14}});
             i.fill({{7, 5}, {17, 5}, {17, 8}, {7, 8}});
             i.line(3, 17, 21, 17);
             for (int x = 5; x <= 19; x += 4) {
                 i.line(x, 17, x - 2.5, 21);
             }
         }},
        {QStringLiteral("move-component"),
         [](const Ink& i) {
             // Arrows four ways from a tinted middle.
             i.fill({{9.5, 9.5}, {14.5, 9.5}, {14.5, 14.5}, {9.5, 14.5}});
             i.line(12, 2.5, 12, 21.5);
             i.line(2.5, 12, 21.5, 12);
             i.poly({{9.5, 5}, {12, 2.5}, {14.5, 5}}, false);
             i.poly({{9.5, 19}, {12, 21.5}, {14.5, 19}}, false);
             i.poly({{5, 9.5}, {2.5, 12}, {5, 14.5}}, false);
             i.poly({{19, 9.5}, {21.5, 12}, {19, 14.5}}, false);
         }},
        {QStringLiteral("interference"),
         [](const Ink& i) {
             // Two parts that overlap, the shared part tinted.
             i.fill({{10, 10}, {15, 10}, {15, 15}, {10, 15}});
             i.poly({{3, 3}, {15, 3}, {15, 15}, {3, 15}});
             i.poly({{10, 10}, {21, 10}, {21, 21}, {10, 21}});
         }},
        {QStringLiteral("mass"),
         [](const Ink& i) {
             // A weight with its handle.
             i.fill({{6, 20.5}, {18, 20.5}, {16, 9}, {8, 9}});
             i.poly({{6, 20.5}, {18, 20.5}, {16, 9}, {8, 9}});
             i.ellipse(12, 6, 2.8, 2.8);
         }},
        {QStringLiteral("material"),
         [](const Ink& i) {
             // A swatch: a sphere with its lit side tinted.
             i.ellipse(12, 12, 8.5, 8.5);
             QPainterPath lit;
             lit.addEllipse(QPointF(9.5, 9.5), 3.5, 3.5);
             i.p.fillPath(lit, i.accent);
         }},
        {QStringLiteral("package"),
         [](const Ink& i) {
             // A carton, tinted on top, with its flaps.
             isoBox(i, true);
             i.line(8, 6.3, 16, 10.8);
         }},
        {QStringLiteral("links"),
         [](const Ink& i) {
             // Two links of a chain.
             i.p.save();
             i.p.translate(12, 12);
             i.p.rotate(-35);
             i.p.drawRoundedRect(QRectF(-9.5, -3.5, 11, 7), 3.5, 3.5);
             i.p.drawRoundedRect(QRectF(-1.5, -3.5, 11, 7), 3.5, 3.5);
             i.p.restore();
         }},
        {QStringLiteral("drawing"),
         [](const Ink& i) {
             // A sheet with its title block.
             i.p.drawRect(QRectF(3.5, 5.5, 17, 13));
             i.line(11, 18.5, 11, 15);
             i.line(11, 15, 20.5, 15);
             i.poly({{6, 12}, {9, 8}, {14, 8}, {11, 12}});
         }},
        {QStringLiteral("view"),
         [](const Ink& i) {
             // A part in a frame of corners.
             i.p.drawRect(QRectF(8, 8, 8, 8));
             i.poly({{3.5, 7}, {3.5, 3.5}, {7, 3.5}}, false);
             i.poly({{17, 3.5}, {20.5, 3.5}, {20.5, 7}}, false);
             i.poly({{20.5, 17}, {20.5, 20.5}, {17, 20.5}}, false);
             i.poly({{7, 20.5}, {3.5, 20.5}, {3.5, 17}}, false);
         }},
        {QStringLiteral("section"),
         [](const Ink& i) {
             // A part cut through, the cut hatched.
             i.p.drawRect(QRectF(4.5, 6.5, 15, 11));
             i.line(4.5, 13, 11, 6.5);
             i.line(7, 17.5, 16, 8.5);
             i.line(13, 17.5, 19.5, 11);
         }},
        {QStringLiteral("detail"),
         [](const Ink& i) {
             // A circle around a corner of a part.
             i.ellipse(14, 10, 6.5, 6.5);
             i.poly({{3.5, 20.5}, {3.5, 10}, {14, 10}}, false);
         }},
        {QStringLiteral("auxiliary"),
         [](const Ink& i) {
             // A part with a slanted face, and an arrow looking square at that face.
             i.poly({{3.5, 20.5}, {3.5, 10}, {9, 10}, {15, 16}, {15, 20.5}});
             i.line(21, 4, 16.5, 8.5);
             i.fill({{14.5, 10.5}, {17.7, 9.4}, {15.6, 7.3}});
         }},
        {QStringLiteral("break"),
         [](const Ink& i) {
             // A long part broken off in its middle: two zigzags with a gap between.
             i.poly({{10, 8}, {3.5, 8}, {3.5, 16}, {10, 16}}, false);
             i.poly({{14, 8}, {20.5, 8}, {20.5, 16}, {14, 16}}, false);
             i.poly({{10, 5}, {10, 10.5}, {8.5, 11.5}, {11.5, 12.5}, {10, 13.5}, {10, 19}}, false);
             i.poly({{14, 5}, {14, 10.5}, {12.5, 11.5}, {15.5, 12.5}, {14, 13.5}, {14, 19}}, false);
         }},
        {QStringLiteral("tolerance"),
         [](const Ink& i) {
             // A feature control frame: three boxes, the first with the sign of position.
             i.p.drawRect(QRectF(2.5, 7.5, 19, 9));
             i.line(10.5, 7.5, 10.5, 16.5);
             i.line(17, 7.5, 17, 16.5);
             i.ellipse(6.5, 12, 2, 2);
             i.line(3.8, 12, 9.2, 12);
             i.line(6.5, 9.3, 6.5, 14.7);
             i.line(12.5, 12, 15, 12);
         }},
        {QStringLiteral("datum"),
         [](const Ink& i) {
             // A datum's box, and the filled triangle it stands on.
             i.p.drawRect(QRectF(7, 2.5, 10, 9));
             i.line(12, 11.5, 12, 15.5);
             i.fill({{7.5, 20.5}, {16.5, 20.5}, {12, 15.5}});
             i.poly({{7.5, 20.5}, {16.5, 20.5}, {12, 15.5}});
             i.poly({{9.5, 9.5}, {12, 4.5}, {14.5, 9.5}}, false);
         }},
        {QStringLiteral("finish"),
         [](const Ink& i) {
             // The check mark of a surface finish, closed for machined, on a surface.
             i.line(2.5, 20.5, 21.5, 20.5);
             i.poly({{6, 13}, {9.5, 20}, {16, 6.5}, {21.5, 6.5}}, false);
             i.line(6, 13, 12.9, 13);
         }},
        {QStringLiteral("weld"),
         [](const Ink& i) {
             // An arrow to a joint, the reference line, and a fillet weld's triangle under it.
             i.line(9, 9, 21.5, 9);
             i.line(9, 9, 4, 19);
             i.fill({{2.8, 21.5}, {3.3, 17.2}, {5.9, 18.5}});
             i.poly({{13, 9}, {13, 15}, {19, 9}}, false);
         }},
        {QStringLiteral("note"),
         [](const Ink& i) {
             // Lines of text.
             i.line(4, 6.5, 20, 6.5);
             i.line(4, 12, 20, 12);
             i.line(4, 17.5, 14, 17.5);
         }},
        {QStringLiteral("balloon"),
         [](const Ink& i) {
             // A numbered circle with a leader down to a dot.
             i.p.drawEllipse(QPointF(14.5, 9), 5.5, 5.5);
             i.line(13, 7, 14.5, 6);
             i.line(14.5, 6, 14.5, 12);
             i.p.setPen(QPen(i.accent, 1.6, Qt::SolidLine, Qt::RoundCap));
             i.line(10.5, 13, 5.5, 18.5);
             i.p.setBrush(i.accent);
             i.p.drawEllipse(QPointF(5, 19), 1.3, 1.3);
         }},
        {QStringLiteral("setup"),
         [](const Ink& i) {
             // A block on a table, with zero marked on it.
             i.p.drawRect(QRectF(5.5, 8.5, 13, 8));
             i.line(3, 19.5, 21, 19.5);
             i.fill({{5.5, 5.5}, {9, 5.5}, {5.5, 9}});
         }},
        {QStringLiteral("cut-tool"),
         [](const Ink& i) {
             // An end mill coming down on a surface.
             i.poly({{9, 3.5}, {15, 3.5}, {15, 15}, {12, 17}, {9, 15}});
             i.line(9, 8, 15, 11);
             i.line(3.5, 20.5, 20.5, 20.5);
         }},
        {QStringLiteral("operation-face"),
         [](const Ink& i) {
             // To and fro over the top of a block.
             i.poly({{4, 7}, {20, 7}, {20, 10}, {4, 10}, {4, 13}, {20, 13}}, false);
             i.p.drawRect(QRectF(3.5, 16.5, 17, 4));
         }},
        {QStringLiteral("operation-pocket"),
         [](const Ink& i) {
             // A rounded opening with rings inside.
             i.p.drawRoundedRect(QRectF(3.5, 5.5, 17, 13), 3, 3);
             i.p.drawRoundedRect(QRectF(7.5, 9, 9, 6), 2, 2);
         }},
        {QStringLiteral("operation-contour"),
         [](const Ink& i) {
             // A dashed path around a part.
             i.p.drawRect(QRectF(7.5, 7.5, 9, 9));
             QPen pen = i.p.pen();
             pen.setStyle(Qt::DashLine);
             i.p.setPen(pen);
             i.p.drawRoundedRect(QRectF(3.5, 3.5, 17, 17), 3, 3);
         }},
        {QStringLiteral("operation-drill"),
         [](const Ink& i) {
             // A drill's point going into a block.
             i.poly({{9.5, 3}, {14.5, 3}, {14.5, 13}, {12, 17}, {9.5, 13}});
             i.poly({{3.5, 12}, {8, 12}, {8, 20.5}, {16, 20.5}, {16, 12}, {20.5, 12}}, false);
         }},
        {QStringLiteral("animate"),
         [](const Ink& i) {
             // A play mark in a circle.
             i.ellipse(12, 12, 8.5, 8.5);
             i.fill({{10, 8}, {16, 12}, {10, 16}});
             i.poly({{10, 8}, {16, 12}, {10, 16}});
         }},
        {QStringLiteral("select"),
         [](const Ink& i) {
             i.poly({{6, 3.5},
                     {6, 18},
                     {10, 14.5},
                     {13, 20.5},
                     {15.5, 19.3},
                     {12.6, 13.5},
                     {18, 13.5}});
         }},
        {QStringLiteral("info"),
         [](const Ink& i) {
             i.ellipse(12, 12, 8.5, 8.5);
             i.line(12, 11, 12, 16.5);
             i.line(12, 7.5, 12, 7.6);
         }},
    };
    return table;
}

class LineIconEngine : public QIconEngine {
public:
    explicit LineIconEngine(QString name) : m_name(std::move(name)) {}

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State) override {
        const auto drawing = drawings().constFind(m_name);
        if (drawing == drawings().constEnd()) {
            return;
        }
        const ThemeTokens& tokens = Theme::instance().tokens();
        const QColor stroke = mode == QIcon::Disabled   ? tokens.textDisabled
                              : mode == QIcon::Selected ? tokens.accentText
                                                        : tokens.text;
        QColor accent = tokens.accent;
        if (mode == QIcon::Disabled) {
            accent = tokens.textDisabled;
            accent.setAlphaF(0.4F);
        }
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->translate(rect.topLeft());
        painter->scale(rect.width() / 24.0, rect.height() / 24.0);
        // One stroke width for every icon, with round ends and corners.
        painter->setPen(QPen(stroke, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->setBrush(Qt::NoBrush);
        (*drawing)(Ink{*painter, stroke, accent});
        painter->restore();
    }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        QPixmap pixmap(size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        paint(&painter, QRect(QPoint(0, 0), size), mode, state);
        return pixmap;
    }

    QIconEngine* clone() const override { return new LineIconEngine(m_name); }

private:
    QString m_name;
};

} // namespace

QIcon icon(const QString& name) {
    if (!drawings().contains(name)) {
        return {};
    }
    return QIcon(new LineIconEngine(name));
}

QStringList iconNames() {
    QStringList names = drawings().keys();
    names.sort();
    return names;
}

} // namespace lcad::app
