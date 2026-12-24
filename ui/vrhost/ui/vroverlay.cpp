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
#include <algorithm>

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

QColor shadeColor(const QColor &base, double light)
{
    const double k = qBound(0.35, light, 1.35);
    return QColor(qBound(0, int(base.red() * k), 255),
                  qBound(0, int(base.green() * k), 255),
                  qBound(0, int(base.blue() * k), 255),
                  base.alpha());
}

void paintControllerModel(QPainter &p, const Projector &proj,
                          const VrOverlayController &ctrl)
{
    if (!ctrl.valid)
        return;
    const QVector3D center = ctrl.pos;
    const QQuaternion rot = ctrl.rot;
    const QVector3D lightDir = (proj.up * 0.85f - proj.forward * 0.25f +
                                proj.right * 0.35f).normalized();
    auto world = [&](const QVector3D &local) {
        return center + rot.rotatedVector(local);
    };
    auto visiblePoint = [&](const QVector3D &w, QPointF &out) {
        return proj.project(w, out);
    };
    struct Face
    {
        QVector3D pts[4];
        int count = 0;
        QColor color;
        double depth = 0.0;
    };
    QList<Face> faces;
    auto addFace = [&](const QVector<QVector3D> &localPts, const QColor &base,
                       const QVector3D &outwardHintLocal) {
        if (localPts.size() < 3)
            return;
        QVector3D wp[4];
        QPointF pp[4];
        for (int i = 0; i < localPts.size() && i < 4; ++i)
        {
            wp[i] = world(localPts.at(i));
            if (!visiblePoint(wp[i], pp[i]))
                return;
        }
        QVector3D normal = QVector3D::crossProduct(wp[1] - wp[0], wp[2] - wp[0]).normalized();
        if (normal.lengthSquared() < 1e-5f)
            return;
        const QVector3D outward = rot.rotatedVector(outwardHintLocal).normalized();
        if (QVector3D::dotProduct(normal, outward) < 0.0f)
            normal = -normal;
        const QVector3D avg = (wp[0] + wp[1] + wp[2] + (localPts.size() > 3 ? wp[3] : wp[0])) *
                (localPts.size() > 3 ? 0.25f : 0.333f);
        if (QVector3D::dotProduct(normal, (proj.eye - avg).normalized()) <= 0.0f)
            return;
        const double light = 0.52 + 0.55 * qMax(0.0f, QVector3D::dotProduct(normal, lightDir));
        Face f;
        f.count = localPts.size();
        for (int i = 0; i < f.count; ++i)
            f.pts[i] = wp[i];
        f.color = shadeColor(base, light);
        f.depth = QVector3D::dotProduct(avg - proj.eye, proj.forward);
        faces << f;
    };

    const QColor shell(64u, 73u, 88u, 248u);
    const QColor shellDark(42u, 49u, 62u, 248u);
    struct Ring { float y, rx, rz, zOff; };
    const Ring rings[] = {
        { -0.072f, 0.011f, 0.010f, 0.000f },
        { -0.052f, 0.021f, 0.017f, 0.002f },
        { -0.018f, 0.027f, 0.022f, 0.004f },
        { 0.020f, 0.030f, 0.023f, 0.004f },
        { 0.058f, 0.032f, 0.021f, 0.002f },
        { 0.086f, 0.024f, 0.015f, 0.000f },
        { 0.100f, 0.010f, 0.007f, 0.000f }
    };
    const int nr = int(sizeof(rings) / sizeof(rings[0]));
    const int segs = 10;
    QVector3D verts[7][10];
    for (int r = 0; r < nr; ++r)
    {
        for (int s = 0; s < segs; ++s)
        {
            const float a = float(2.0 * M_PI * s / segs);
            verts[r][s] = QVector3D(rings[r].rx * qCos(a), rings[r].y,
                                    rings[r].zOff + rings[r].rz * qSin(a));
        }
    }
    for (int r = 0; r < nr - 1; ++r)
    {
        for (int s = 0; s < segs; ++s)
        {
            const int s1 = (s + 1) % segs;
            QVector<QVector3D> quad;
            quad << verts[r][s] << verts[r + 1][s] << verts[r + 1][s1] << verts[r][s1];
            const QVector3D mid = (verts[r][s] + verts[r][s1] + verts[r + 1][s]) * 0.333f;
            QVector3D outward(mid.x(), 0.0f, mid.z() - rings[r].zOff);
            if (outward.lengthSquared() < 1e-6f)
                outward = QVector3D(0, 0, 1);
            addFace(quad, (r == 0 || r == nr - 2) ? shellDark : shell, outward.normalized());
        }
    }
    // End caps.
    for (int end = 0; end < 2; ++end)
    {
        const int r = end == 0 ? 0 : nr - 1;
        for (int s = 0; s < segs; ++s)
        {
            const int s1 = (s + 1) % segs;
            QVector<QVector3D> tri;
            tri << QVector3D(0, rings[r].y, rings[r].zOff) << verts[r][s] << verts[r][s1];
            addFace(tri, shellDark, QVector3D(0, end == 0 ? -1 : 1, 0));
        }
    }
    std::sort(faces.begin(), faces.end(), [](const Face &a, const Face &b) {
        return a.depth > b.depth;
    });
    p.setPen(QPen(QColor(14, 20, 28, 230), 1.0));
    for (const Face &f : faces)
    {
        QPolygonF poly;
        for (int i = 0; i < f.count; ++i)
        {
            QPointF pt;
            if (proj.project(f.pts[i], pt))
                poly << pt;
        }
        if (poly.size() < 3)
            continue;
        p.setBrush(f.color);
        p.setPen(QPen(QColor(14, 20, 28, 220), 1.0));
        p.drawPolygon(poly);
    }

    // Raised controls: thumbstick, face buttons, trigger and a front accent.
    auto drawDisc = [&](const QVector3D &cLocal, const QVector3D &nLocal,
                        double radius, const QColor &base) {
        const QVector3D cw = world(cLocal);
        const QVector3D nw = rot.rotatedVector(nLocal).normalized();
        if (QVector3D::dotProduct(nw, (proj.eye - cw).normalized()) <= 0.02f)
            return;
        QVector3D t1 = QVector3D::crossProduct(nLocal, QVector3D(0, 1, 0));
        if (t1.lengthSquared() < 1e-4f)
            t1 = QVector3D::crossProduct(nLocal, QVector3D(1, 0, 0));
        t1.normalize();
        const QVector3D t2 = QVector3D::crossProduct(nLocal, t1).normalized();
        QPolygonF poly;
        for (int i = 0; i < 12; ++i)
        {
            const float a = float(2.0 * M_PI * i / 12.0);
            const QVector3D local = cLocal + (t1 * qCos(a) + t2 * qSin(a)) * float(radius);
            QPointF pt;
            if (!proj.project(world(local), pt))
                return;
            poly << pt;
        }
        const double light = 0.55 + 0.55 * qMax(0.0f, QVector3D::dotProduct(nw, lightDir));
        p.setBrush(shadeColor(base, light));
        p.setPen(QPen(QColor(16, 22, 30, 220), 1.0));
        p.drawPolygon(poly);
    };
    drawDisc(QVector3D(0.0f, 0.050f, 0.030f), QVector3D(0, 0, 1), 0.012, QColor(38, 44, 54));
    drawDisc(QVector3D(0.0f, 0.050f, 0.038f), QVector3D(0, 0, 1), 0.0085, QColor(92, 104, 120));
    drawDisc(QVector3D(-0.013f, 0.080f, 0.021f), QVector3D(0, 0.15f, 1), 0.0065,
             QColor(128, 205, 255));
    drawDisc(QVector3D(0.014f, 0.084f, 0.020f), QVector3D(0, 0.15f, 1), 0.0065,
             QColor(140, 225, 170));
    drawDisc(QVector3D(0.0f, 0.060f, -0.021f), QVector3D(0, 0.1f, -1), 0.011,
             ctrl.triggerDown ? QColor(120, 245, 185) : QColor(86, 96, 110));
    drawDisc(QVector3D(-0.031f, 0.020f, 0.004f), QVector3D(-1, 0, 0), 0.007,
             QColor(78, 88, 102));
    drawDisc(QVector3D(0.0f, 0.101f, 0.0f), QVector3D(0, 1, 0), 0.0055,
             QColor(165, 215, 245));
}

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

    // Link tool: show truss port markers (free/linked), hover and selected source.
    if (frame.preview.tool == VrTool::Link && !frame.preview.linkPorts.isEmpty())
    {
        QPointF sourcePoint, hoverPoint;
        bool hasSource = false, hasHover = false;
        for (const VrLinkPortPreview &port : frame.preview.linkPorts)
        {
            QPointF pt;
            if (!proj.project(port.pos, pt))
                continue;
            if (port.source)
            {
                sourcePoint = pt;
                hasSource = true;
            }
            if (port.hovered)
            {
                hoverPoint = pt;
                hasHover = true;
            }
            const QColor color = port.source ? QColor(255, 196, 64, 255)
                    : (port.hovered ? (port.linked ? QColor(255, 120, 90, 255)
                                                   : QColor(140, 255, 190, 255))
                                    : (port.linked ? QColor(110, 125, 140, 185)
                                                   : QColor(120, 220, 255, 235)));
            const double radius = port.source ? 8.0
                    : (port.hovered ? 8.0 : (port.linked ? 3.2 : 5.5));
            if (!port.linked && port.direction.lengthSquared() > 1e-6f)
            {
                QPointF end;
                if (proj.project(port.pos + port.direction.normalized() * 0.12f, end))
                {
                    p.setPen(QPen(color, port.hovered ? 2.0 : 1.3));
                    p.drawLine(pt, end);
                }
            }
            p.setPen(QPen(QColor(12, 18, 26, 220), 1.4));
            p.setBrush(color);
            p.drawEllipse(pt, radius, radius);
            if (port.source || (port.hovered && !port.linked))
            {
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QColor(255, 255, 255, 190), 1.4));
                p.drawEllipse(pt, radius + 3.0, radius + 3.0);
            }
        }
        if (hasSource && hasHover && sourcePoint != hoverPoint)
        {
            p.setPen(QPen(QColor(255, 210, 110, 200), 1.8, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawLine(sourcePoint, hoverPoint);
        }
    }

    // Molleton tool: outline every detected stage wall while the tool is active.
    if (frame.preview.tool == VrTool::Molleton && !frame.molletons.isEmpty())
    {
        for (const VrOverlayMolleton &wall : frame.molletons)
        {
            const QVector3D tangent = wall.tangent.normalized();
            const QVector3D center = wall.center;
            const float halfW = float(wall.width * 0.5);
            const float halfH = float(wall.height * 0.5);
            const QVector3D corners[4] = {
                center - tangent * halfW - QVector3D(0, 0, halfH),
                center + tangent * halfW - QVector3D(0, 0, halfH),
                center + tangent * halfW + QVector3D(0, 0, halfH),
                center - tangent * halfW + QVector3D(0, 0, halfH)
            };
            QPolygonF poly;
            for (int i = 0; i < 4; ++i)
                poly << projectOrClamp(proj, corners[i]);
            QColor color;
            if (wall.enabled)
                color = wall.hovered ? QColor(255, 224, 120, 255)
                                     : QColor(255, 178, 64, 215);
            else
                color = wall.hovered ? QColor(170, 250, 255, 255)
                                     : QColor(112, 200, 255, 175);
            if (wall.hovered)
            {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(color.red(), color.green(), color.blue(), 28));
                p.drawPolygon(poly);
            }
            p.setPen(QPen(color, wall.hovered ? 3.0 : 2.0,
                          wall.enabled ? Qt::SolidLine : Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawPolygon(poly);
        }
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

    // Controllers: stylized 3D model plus aim ray ending at the first hit.
    for (int i = 0; i < 2; ++i)
    {
        const VrOverlayController &ctrl = frame.controllers[i];
        if (!ctrl.valid)
            continue;
        paintControllerModel(p, proj, ctrl);
        if (ctrl.aimValid)
        {
            const QVector3D dir = ctrl.aimDirection.normalized();
            const QVector3D end = ctrl.hasRayEnd ? ctrl.rayEnd
                                                 : ctrl.aimOrigin + dir * 3.0f;
            const QPointF a = projectOrClamp(proj, ctrl.aimOrigin);
            const QPointF b = projectOrClamp(proj, end);
            QColor rayColor(120, 220, 255, 170);
            if (ctrl.triggerDown)
                rayColor = QColor(140, 255, 190, 215);
            else if (ctrl.rayClickable)
                rayColor = QColor(170, 240, 255, 210);
            p.setPen(QPen(rayColor, 1.7));
            p.setBrush(Qt::NoBrush);
            p.drawLine(a, b);
            if (ctrl.hasRayEnd && ctrl.rayHit && ctrl.rayClickable)
            {
                QColor dotColor = ctrl.triggerDown
                        ? QColor(150, 255, 200) : QColor(185, 245, 255);
                p.setPen(QPen(QColor(10, 18, 26, 230), 1.5));
                p.setBrush(dotColor);
                p.drawEllipse(b, 6.0, 6.0);
            }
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
