/*
  Q Light Controller Plus
  vroverlay.cpp
*/

#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QRadialGradient>
#include <QTransform>
#include <QtMath>

#include "vroverlay.h"

namespace preview3d
{
namespace vr
{

namespace
{

struct Projector
{
    QVector3D eye, right, up, forward;
    double left = -1.0, rightTan = 1.0, top = 1.0, bottom = -1.0;
    double width = 1.0, height = 1.0;
    double nearZ = 0.05;

    QPointF map(const QVector3D &world, double z) const
    {
        const QVector3D d = world - eye;
        const double x = QVector3D::dotProduct(d, right);
        const double y = QVector3D::dotProduct(d, up);
        const double tx = x / z;
        const double ty = y / z;
        return QPointF(width * (tx - left) / (rightTan - left),
                       height * (top - ty) / (top - bottom));
    }

    bool project(const QVector3D &world, QPointF &out) const
    {
        const QVector3D d = world - eye;
        const double z = QVector3D::dotProduct(d, forward);
        if (z < nearZ)
            return false;
        out = map(world, z);
        return true;
    }
};

QPointF projectOrClamp(const Projector &p, const QVector3D &world)
{
    const QVector3D d = world - p.eye;
    const double z = qMax(p.nearZ, double(QVector3D::dotProduct(d, p.forward)));
    return p.map(world, z);
}

} // namespace

void paintVrOverlay(QImage &image, const VrOverlayFrame &frame)
{
    if (image.isNull())
        return;
    if (image.format() != QImage::Format_RGBA8888 &&
        image.format() != QImage::Format_ARGB32_Premultiplied &&
        image.format() != QImage::Format_RGB32)
        image = image.convertToFormat(QImage::Format_RGBA8888);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    const double scale = double(image.height()) / double(qMax(1, frame.height));
    if (qAbs(scale - 1.0) > 1e-4)
        p.scale(scale, scale);

    Projector proj;
    proj.eye = frame.eye;
    proj.right = frame.right.normalized();
    proj.up = frame.up.normalized();
    proj.forward = frame.forward.normalized();
    proj.width = double(frame.width);
    proj.height = double(frame.height);
    const double tanL = qTan(qBound(-1.5, double(frame.fovLeft), 1.5));
    const double tanR = qTan(qBound(-1.5, double(frame.fovRight), 1.5));
    const double tanU = qTan(qBound(-1.5, double(frame.fovUp), 1.5));
    const double tanD = qTan(qBound(-1.5, double(frame.fovDown), 1.5));
    if (frame.asymmetricFov && tanR > tanL + 1e-4 && tanU > tanD + 1e-4)
    {
        proj.left = tanL;
        proj.rightTan = tanR;
        proj.top = tanU;
        proj.bottom = tanD;
    }
    else
    {
        const double t = qMax(0.05, qTan(qBound(0.1, double(frame.fovY), 3.0) * 0.5));
        const double a = t * double(frame.width) / double(qMax(1, frame.height));
        proj.left = -a;
        proj.rightTan = a;
        proj.top = t;
        proj.bottom = -t;
    }

    if (frame.vignette > 0.001)
    {
        QRadialGradient vignette(QPointF(frame.width * 0.5, frame.height * 0.5),
                                 qMax(frame.width, frame.height) * 0.72);
        vignette.setColorAt(0.55, QColor(0, 0, 0, 0));
        vignette.setColorAt(1.0, QColor(0, 0, 0, qBound(0, int(220 * frame.vignette), 235)));
        p.fillRect(0, 0, frame.width, frame.height, vignette);
    }

    // Panels.
    for (const VrOverlayPanel &panel : frame.panels)
    {
        if (panel.image.isNull())
            continue;
        const double hw = panel.transform.widthMeters * 0.5;
        const double hh = panel.transform.heightMeters * 0.5;
        const QVector3D cornersLocal[4] = {
            QVector3D(-hw, hh, 0), QVector3D(hw, hh, 0),
            QVector3D(hw, -hh, 0), QVector3D(-hw, -hh, 0)
        };
        QPolygonF target;
        bool visible = true;
        for (int i = 0; i < 4; ++i)
        {
            const QVector3D world = panel.transform.center +
                    panel.transform.rotation.rotatedVector(cornersLocal[i]);
            const QVector3D d = world - proj.eye;
            if (QVector3D::dotProduct(d, proj.forward) < proj.nearZ)
            {
                visible = false;
                break;
            }
            target << projectOrClamp(proj, world);
        }
        if (!visible)
            continue;
        const QRectF source(0, 0, panel.image.width(), panel.image.height());
        QPolygonF sourceQuad;
        sourceQuad << source.topLeft() << source.topRight()
                   << source.bottomRight() << source.bottomLeft();
        QTransform transform;
        if (QTransform::quadToQuad(sourceQuad, target, transform))
        {
            p.save();
            p.setTransform(transform, true);
            p.drawImage(0, 0, panel.image);
            p.restore();
        }
        p.setPen(QPen(QColor(120, 190, 250, 180), 1.5));
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(target);
    }

    // Selection outline.
    if (frame.hasSelectionBounds && frame.preview.selected.isValid())
    {
        const QVector3D h = frame.selectionHalfExtents;
        QVector3D corners[8];
        int idx = 0;
        for (int sz = -1; sz <= 1; sz += 2)
            for (int sy = -1; sy <= 1; sy += 2)
                for (int sx = -1; sx <= 1; sx += 2)
                    corners[idx++] = frame.selectionCenter +
                            frame.selectionOrientation.rotatedVector(
                                QVector3D(h.x() * sx, h.y() * sy, h.z() * sz));
        static const int edges[12][2] = {
            {0,1},{2,3},{4,5},{6,7},{0,2},{1,3},{4,6},{5,7},
            {0,4},{1,5},{2,6},{3,7}
        };
        p.setPen(QPen(QColor(255, 196, 64, 235), 2.0, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        for (const auto &e : edges)
            p.drawLine(projectOrClamp(proj, corners[e[0]]),
                       projectOrClamp(proj, corners[e[1]]));
    }
    if (frame.preview.hasNotice || !frame.modeBadge.isEmpty() || !frame.trackingValid)
    {
        QFont font = p.font();
        font.setPixelSize(15);
        font.setBold(true);
        p.setFont(font);
        if (!frame.modeBadge.isEmpty())
        {
            const QFontMetrics fm(font);
            const int w = fm.horizontalAdvance(frame.modeBadge) + 18;
            const QRect box(10, 10, w, 28);
            p.setPen(Qt::NoPen);
            p.setBrush(frame.preview.operateMode ? QColor(140, 72, 18, 225)
                                                 : QColor(20, 72, 118, 225));
            p.drawRoundedRect(box, 6, 6);
            p.setPen(QColor(245, 248, 252));
            p.drawText(box, Qt::AlignCenter, frame.modeBadge);
        }
        if (!frame.trackingValid)
        {
            const QRect box(10, 44, 230, 28);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(140, 30, 30, 230));
            p.drawRoundedRect(box, 6, 6);
            p.setPen(Qt::white);
            p.drawText(box, Qt::AlignCenter, QStringLiteral("Tracking lost - interaction paused"));
        }
        if (!frame.notice.isEmpty())
        {
            const QFontMetrics fm(font);
            const QString text = fm.elidedText(frame.notice, Qt::ElideRight, frame.width - 32);
            const int w = fm.horizontalAdvance(text) + 20;
            const QRect box(10, frame.height - 42, qMin(frame.width - 20, w), 30);
            p.setPen(Qt::NoPen);
            p.setBrush(frame.noticeError ? QColor(142, 36, 36, 232)
                                         : QColor(18, 26, 38, 220));
            p.drawRoundedRect(box, 6, 6);
            p.setPen(QColor(244, 246, 250));
            p.drawText(box, Qt::AlignCenter, text);
        }
    }

    // Controllers and aim rays.
    for (int i = 0; i < 2; ++i)
    {
        const VrOverlayController &ctrl = frame.controllers[i];
        if (!ctrl.valid)
            continue;
        const QPointF c = projectOrClamp(proj, ctrl.pos);
        const QColor color = ctrl.triggerDown ? QColor(120, 240, 180) : QColor(90, 170, 240);
        p.setPen(QPen(color, 2.0));
        p.setBrush(QColor(color.red(), color.green(), color.blue(), 120));
        p.drawEllipse(c, 9, 9);
        const QVector3D front = ctrl.rot.rotatedVector(QVector3D(0, 1, 0));
        const QPointF c2 = projectOrClamp(proj, ctrl.pos + front * 0.08f);
        p.setPen(QPen(color.lighter(140), 3.0));
        p.drawLine(c, c2);
        if (ctrl.aimValid)
        {
            const QVector3D end = ctrl.aimOrigin + ctrl.aimDirection.normalized() * 3.0f;
            const QPointF a = projectOrClamp(proj, ctrl.aimOrigin);
            const QPointF b = projectOrClamp(proj, end);
            QColor rayColor(120, 220, 255, 170);
            if (ctrl.triggerDown)
                rayColor = QColor(140, 255, 190, 210);
            p.setPen(QPen(rayColor, 1.6));
            p.drawLine(a, b);
        }
    }

    // Manipulation / creation ghost.
    const VrGhostPreview &ghost = frame.preview.ghost;
    if (ghost.active)
    {
        const QColor ghostColor(ghost.color.red(), ghost.color.green(), ghost.color.blue(), 190);
        p.setPen(QPen(ghostColor, 2.0, Qt::DashLine));
        p.setBrush(QColor(ghostColor.red(), ghostColor.green(), ghostColor.blue(), 35));
        if (ghost.isTruss)
        {
            const double halfLen = qMax(0.2, ghost.length * 0.5);
            const QVector3D a = ghost.pos - ghost.rot.rotatedVector(QVector3D(halfLen, 0, 0));
            const QVector3D b = ghost.pos + ghost.rot.rotatedVector(QVector3D(halfLen, 0, 0));
            const QPointF pa = projectOrClamp(proj, a);
            const QPointF pb = projectOrClamp(proj, b);
            p.setPen(QPen(ghostColor, 4.0, Qt::DashLine));
            p.drawLine(pa, pb);
            p.setPen(QPen(ghostColor, 1.5, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(projectOrClamp(proj, ghost.pos), 8, 8);
        }
        else
        {
            const double r = qMax(0.06, double(qMax(ghost.size.x(), qMax(ghost.size.y(), ghost.size.z()))) * 0.5);
            p.drawEllipse(projectOrClamp(proj, ghost.pos), 14, 14);
            p.drawLine(projectOrClamp(proj, ghost.pos),
                       projectOrClamp(proj, ghost.pos + QVector3D(0, 0, float(r))));
        }
    }

    p.end();
}

} // namespace vr
} // namespace preview3d
