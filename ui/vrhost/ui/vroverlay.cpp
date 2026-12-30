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
#include <cmath>
#include <functional>
#include <vector>

#include "vroverlay.h"
#include "quest3_controllermesh.h"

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

namespace
{

struct OverlayFace
{
    QPolygonF poly;
    QColor color;
    QColor edge;
    double depth = 0.0;
};

/** Small depth-sorted polygon mesh painter shared by controller and hand models. */
class OverlayMesh
{
public:
    explicit OverlayMesh(const Projector &projector)
        : m_proj(projector)
    {
        m_lightDir = (m_proj.up * 0.85f - m_proj.forward * 0.25f +
                      m_proj.right * 0.35f).normalized();
    }

    void setLighting(double ambient, double diffuse, double fill,
                     double specular, double shininess = 18.0)
    {
        m_ambient = ambient;
        m_diffuse = diffuse;
        m_fill = fill;
        m_specular = specular;
        m_shininess = shininess;
    }

    void addFace(const QList<QVector3D> &worldPts, const QColor &base,
                 const QVector3D &outwardHint = QVector3D(),
                 bool doubleSided = false)
    {
        if (worldPts.size() < 3)
            return;
        QVector3D normal = QVector3D::crossProduct(worldPts.at(1) - worldPts.at(0),
                                                   worldPts.at(2) - worldPts.at(0));
        if (normal.lengthSquared() < 1e-10f)
            return;
        normal.normalize();
        if (outwardHint.lengthSquared() > 1e-10f &&
            QVector3D::dotProduct(normal, outwardHint) < 0.0f)
            normal = -normal;
        QVector3D center;
        for (const QVector3D &p : worldPts)
            center += p;
        center /= float(worldPts.size());
        const QVector3D viewDir = (m_proj.eye - center).normalized();
        const double facing = double(QVector3D::dotProduct(normal, viewDir));
        if (!doubleSided && facing <= 0.0)
            return;
        if (doubleSided && facing < 0.0)
            normal = -normal;
        QPolygonF poly;
        for (const QVector3D &p : worldPts)
        {
            QPointF pt;
            if (!m_proj.project(p, pt))
                return;
            poly << pt;
        }
        const double diffuse = qMax(0.0f, QVector3D::dotProduct(normal, m_lightDir));
        const QVector3D fillDir = (-m_proj.right * 0.55f + m_proj.up * 0.25f -
                                   m_proj.forward * 0.35f).normalized();
        const double fill = qMax(0.0f, QVector3D::dotProduct(normal, fillDir));
        const QVector3D halfVec = (m_lightDir + viewDir).normalized();
        const double spec = qPow(qMax(0.0f, QVector3D::dotProduct(normal, halfVec)),
                                 m_shininess) * m_specular;
        OverlayFace face;
        face.poly = poly;
        face.color = shadeColor(base, m_ambient + m_diffuse * diffuse +
                                      m_fill * fill + spec);
        face.edge = base.darker(170);
        face.edge.setAlpha(185);
        face.depth = QVector3D::dotProduct(center - m_proj.eye, m_proj.forward);
        m_faces << face;
    }

    void addBoxWorld(const QVector3D &center, const QQuaternion &rot,
                     const QVector3D &size, const QColor &base)
    {
        const QVector3D h = size * 0.5f;
        const QVector3D local[8] = {
            QVector3D(-h.x(), -h.y(), -h.z()), QVector3D(h.x(), -h.y(), -h.z()),
            QVector3D(h.x(), h.y(), -h.z()), QVector3D(-h.x(), h.y(), -h.z()),
            QVector3D(-h.x(), -h.y(), h.z()), QVector3D(h.x(), -h.y(), h.z()),
            QVector3D(h.x(), h.y(), h.z()), QVector3D(-h.x(), h.y(), h.z())
        };
        QVector3D world[8];
        for (int i = 0; i < 8; ++i)
            world[i] = center + rot.rotatedVector(local[i]);
        static const int faces[6][4] = {
            {0, 3, 2, 1}, {4, 5, 6, 7}, {0, 1, 5, 4},
            {3, 7, 6, 2}, {0, 4, 7, 3}, {1, 2, 6, 5}
        };
        static const QVector3D normals[6] = {
            QVector3D(0, 0, -1), QVector3D(0, 0, 1), QVector3D(0, -1, 0),
            QVector3D(0, 1, 0), QVector3D(-1, 0, 0), QVector3D(1, 0, 0)
        };
        for (int f = 0; f < 6; ++f)
        {
            QList<QVector3D> pts;
            for (int k = 0; k < 4; ++k)
                pts << world[faces[f][k]];
            addFace(pts, base, rot.rotatedVector(normals[f]));
        }
    }

    void addCylinderWorld(const QVector3D &a, const QVector3D &b,
                          double ra, double rb, const QColor &base,
                          int segs = 8, bool capA = true, bool capB = true)
    {
        const QVector3D axisVec = b - a;
        const double len = axisVec.length();
        if (len < 1e-5)
            return;
        const QVector3D axis = axisVec / float(len);
        const QVector3D ref = qAbs(axis.z()) < 0.9f ? QVector3D(0, 0, 1) : QVector3D(1, 0, 0);
        const QVector3D u = QVector3D::crossProduct(axis, ref).normalized();
        const QVector3D v = QVector3D::crossProduct(axis, u).normalized();
        QList<QVector3D> ringA, ringB, radial;
        for (int i = 0; i < segs; ++i)
        {
            const float ang = float(2.0 * M_PI * i / segs);
            const QVector3D r = u * qCos(ang) + v * qSin(ang);
            radial << r;
            ringA << a + r * float(ra);
            ringB << b + r * float(rb);
        }
        for (int i = 0; i < segs; ++i)
        {
            const int j = (i + 1) % segs;
            const QVector3D hint = (radial.at(i) + radial.at(j)).normalized();
            addFace({ ringA.at(i), ringA.at(j), ringB.at(j), ringB.at(i) }, base, hint);
        }
        if (capA && ra > 0.0005)
            addFace(ringA, base, -axis);
        if (capB && rb > 0.0005)
            addFace(ringB, base, axis);
    }

    void addEllipsoidWorld(const QVector3D &center, const QQuaternion &rot,
                           const QVector3D &radii, const QColor &base,
                           int segs = 10, int rings = 5)
    {
        auto point = [&](int r, int s) {
            const float phi = float(M_PI * r / rings);
            const float theta = float(2.0 * M_PI * (s % segs) / segs);
            const QVector3D local(qSin(phi) * qCos(theta) * radii.x(),
                                  qCos(phi) * radii.y(),
                                  qSin(phi) * qSin(theta) * radii.z());
            return center + rot.rotatedVector(local);
        };
        for (int r = 0; r < rings; ++r)
        {
            for (int s = 0; s < segs; ++s)
            {
                QList<QVector3D> pts;
                if (r == 0)
                {
                    pts << point(0, 0) << point(1, s) << point(1, s + 1);
                }
                else if (r == rings - 1)
                {
                    pts << point(r, s) << point(rings, 0) << point(r, s + 1);
                }
                else
                {
                    pts << point(r, s) << point(r + 1, s)
                        << point(r + 1, s + 1) << point(r, s + 1);
                }
                QVector3D avg;
                for (const QVector3D &p : pts)
                    avg += p;
                avg /= float(pts.size());
                addFace(pts, base, avg - center);
            }
        }
    }

    void addTorusWorld(const QVector3D &center, const QVector3D &axisU,
                       const QVector3D &axisV, double majorRadiusU,
                       double majorRadiusV, double tubeRadius, const QColor &base,
                       int majorSegs = 14, int tubeSegs = 5)
    {
        const QVector3D u = axisU.normalized();
        const QVector3D v = axisV.normalized();
        const QVector3D w = QVector3D::crossProduct(u, v).normalized();
        const int major = qBound(6, majorSegs, 18);
        const int tube = qBound(3, tubeSegs, 8);
        QVector<QVector<QVector3D>> grid;
        for (int i = 0; i < major; ++i)
        {
            const float a = float(2.0 * M_PI * i / major);
            const QVector3D radialDir = (u * qCos(a) + v * qSin(a)).normalized();
            const QVector3D circleCenter = center + u * float(qCos(a) * majorRadiusU) +
                    v * float(qSin(a) * majorRadiusV);
            QVector<QVector3D> ring;
            for (int j = 0; j < tube; ++j)
            {
                const float b = float(2.0 * M_PI * j / tube);
                const QVector3D out = radialDir * qCos(b) + w * qSin(b);
                ring << circleCenter + out * float(tubeRadius);
            }
            grid << ring;
        }
        for (int i = 0; i < major; ++i)
        {
            const int ni = (i + 1) % major;
            for (int j = 0; j < tube; ++j)
            {
                const int nj = (j + 1) % tube;
                const QVector3D avg = (grid.at(i).at(j) + grid.at(ni).at(j) +
                                       grid.at(ni).at(nj) + grid.at(i).at(nj)) * 0.25f;
                const float a = float(2.0 * M_PI * i / major);
                const QVector3D ringCenter = center + u * float(qCos(a) * majorRadiusU) +
                        v * float(qSin(a) * majorRadiusV);
                addFace({ grid.at(i).at(j), grid.at(ni).at(j),
                          grid.at(ni).at(nj), grid.at(i).at(nj) },
                        base, avg - ringCenter);
            }
        }
    }

    void paint(QPainter &p, double outlineWidth = 0.55, double edgeAlpha = 1.0) const
    {
        QList<OverlayFace> sorted = m_faces;
        std::sort(sorted.begin(), sorted.end(), [](const OverlayFace &a, const OverlayFace &b) {
            return a.depth > b.depth;
        });
        for (const OverlayFace &f : sorted)
        {
            if (f.poly.size() < 3)
                continue;
            QColor edge = f.edge;
            edge.setAlpha(qBound(0, int(edge.alpha() * qBound(0.0, edgeAlpha, 1.0)), 255));
            QPen outline(edge, outlineWidth);
            outline.setJoinStyle(Qt::RoundJoin);
            p.setBrush(f.color);
            p.setPen(outline);
            p.drawPolygon(f.poly);
        }
    }

private:
    const Projector &m_proj;
    QVector3D m_lightDir;
    QList<OverlayFace> m_faces;
    double m_ambient = 0.56;
    double m_diffuse = 0.46;
    double m_fill = 0.12;
    double m_specular = 0.22;
    double m_shininess = 18.0;
};

QColor blendColor(const QColor &a, const QColor &b, double t)
{
    t = qBound(0.0, t, 1.0);
    return QColor(int(a.red() + (b.red() - a.red()) * t),
                  int(a.green() + (b.green() - a.green()) * t),
                  int(a.blue() + (b.blue() - a.blue()) * t),
                  int(a.alpha() + (b.alpha() - a.alpha()) * t));
}

// Reusable hand joint chain indices (OpenXR XR_HAND_JOINT_*_EXT).
const int kThumbChain[] = { 2, 3, 4, 5 };
const int kIndexChain[] = { 6, 7, 8, 9, 10 };
const int kMiddleChain[] = { 11, 12, 13, 14, 15 };
const int kRingChain[] = { 16, 17, 18, 19, 20 };
const int kLittleChain[] = { 21, 22, 23, 24, 25 };

float handJointFallbackRadius(int joint)
{
    switch (joint)
    {
    case 0: return 0.021f;   // palm
    case 1: return 0.020f;   // wrist
    case 2: return 0.016f;   // thumb metacarpal
    case 3: return 0.012f;
    case 4: return 0.010f;
    case 5: return 0.0085f;
    case 6: case 11: case 16: case 21: return 0.011f;
    case 7: case 12: case 17: case 22: return 0.010f;
    case 8: case 13: case 18: case 23: return 0.009f;
    case 9: case 14: case 19: case 24: return 0.0082f;
    case 10: case 15: case 20: case 25: return 0.0075f;
    default: return 0.008f;
    }
}

float handJointRadius(const VrOverlayHandJoint &joint, int index)
{
    const float fallback = handJointFallbackRadius(index);
    const float r = joint.radius > 0.0015f ? joint.radius : fallback;
    return qBound(fallback * 0.62f, r, fallback * 1.45f);
}

} // namespace

QList<QPointF> convexHull2D(QList<QPointF> points)
{
    if (points.size() < 3)
        return points;
    std::sort(points.begin(), points.end(), [](const QPointF &a, const QPointF &b) {
        if (a.x() != b.x())
            return a.x() < b.x();
        return a.y() < b.y();
    });
    QList<QPointF> unique;
    for (const QPointF &pt : points)
        if (unique.isEmpty() || pt.x() != unique.last().x() || pt.y() != unique.last().y())
            unique << pt;
    if (unique.size() < 3)
        return unique;
    auto cross = [](const QPointF &o, const QPointF &a, const QPointF &b) {
        return (a.x() - o.x()) * (b.y() - o.y()) - (a.y() - o.y()) * (b.x() - o.x());
    };
    QList<QPointF> hull;
    for (const QPointF &pt : unique)
    {
        while (hull.size() >= 2 &&
               cross(hull.at(hull.size() - 2), hull.last(), pt) <= 0.0)
            hull.removeLast();
        hull << pt;
    }
    const int lowerSize = hull.size();
    for (int i = unique.size() - 2; i >= 0; --i)
    {
        const QPointF &pt = unique.at(i);
        while (hull.size() > lowerSize &&
               cross(hull.at(hull.size() - 2), hull.last(), pt) <= 0.0)
            hull.removeLast();
        hull << pt;
    }
    hull.removeLast();
    return hull;
}

QPainterPath capsulePath(const QPointF &a, const QPointF &b,
                         double ra, double rb, int arcSteps = 10)
{
    QPainterPath path;
    const QPointF delta = b - a;
    const double len = qSqrt(delta.x() * delta.x() + delta.y() * delta.y());
    const QPointF u = len > 1e-4 ? QPointF(delta.x() / len, delta.y() / len)
                                 : QPointF(1.0, 0.0);
    const QPointF v(-u.y(), u.x());
    path.moveTo(a + v * ra);
    path.lineTo(b + v * rb);
    for (int i = 1; i <= arcSteps; ++i)
    {
        const double ang = M_PI * 0.5 - M_PI * double(i) / double(arcSteps);
        path.lineTo(b + u * (qCos(ang) * rb) + v * (qSin(ang) * rb));
    }
    path.lineTo(a - v * ra);
    for (int i = 1; i <= arcSteps; ++i)
    {
        const double ang = -M_PI * 0.5 - M_PI * double(i) / double(arcSteps);
        path.lineTo(a + u * (qCos(ang) * ra) + v * (qSin(ang) * ra));
    }
    path.closeSubpath();
    return path;
}

QPainterPath ellipsePath(const QPointF &center, const QPointF &axisU,
                         const QPointF &axisV)
{
    QPainterPath unit;
    unit.addEllipse(QPointF(0.0, 0.0), 1.0, 1.0);
    QTransform tr(axisU.x(), axisU.y(), axisV.x(), axisV.y(),
                  center.x(), center.y());
    return tr.map(unit);
}

void paintHand(QPainter &p, const Projector &proj, const VrOverlayHand &hand,
               int handIndex)
{
    if (!hand.valid || hand.joints.isEmpty())
        return;
    auto jointAt = [&](int index) -> const VrOverlayHandJoint * {
        if (index < 0 || index >= hand.joints.size())
            return nullptr;
        const VrOverlayHandJoint &j = hand.joints.at(index);
        return j.valid ? &j : nullptr;
    };

    const QColor skinLight(252, 218, 196);
    const QColor skinMid(234, 190, 163);
    const QColor skinWarm(220, 170, 142);
    const QColor skinShadow(193, 140, 114);
    const QColor nailLight(251, 230, 221, 236);
    const QColor nailMid(245, 217, 208, 236);
    const QColor nailRoot(221, 184, 174, 228);
    const QColor cuffDark(35, 41, 52);
    const QColor cuffMid(50, 58, 72);
    const QColor cuffShadow(25, 30, 39);
    const QColor accent = handIndex == 0 ? QColor(74, 162, 244) : QColor(80, 208, 156);

    const VrOverlayHandJoint *palm = jointAt(0);
    const VrOverlayHandJoint *wrist = jointAt(1);
    const VrOverlayHandJoint *thumbBase = jointAt(2);
    const VrOverlayHandJoint *im = jointAt(6);
    const VrOverlayHandJoint *mm = jointAt(11);
    const VrOverlayHandJoint *lm = jointAt(21);

    QVector3D longAxis(0, 1, 0);
    if (wrist != nullptr && mm != nullptr)
        longAxis = mm->pos - wrist->pos;
    else if (palm != nullptr && mm != nullptr)
        longAxis = mm->pos - palm->pos;
    else if (palm != nullptr)
        longAxis = palm->rot.rotatedVector(QVector3D(0, 1, 0));
    if (longAxis.lengthSquared() < 1e-8f)
        longAxis = QVector3D(0, 1, 0);
    longAxis.normalize();

    QVector3D sideAxis;
    if (im != nullptr && lm != nullptr)
        sideAxis = lm->pos - im->pos;
    else if (palm != nullptr)
        sideAxis = palm->rot.rotatedVector(QVector3D(1, 0, 0));
    sideAxis -= longAxis * QVector3D::dotProduct(sideAxis, longAxis);
    if (sideAxis.lengthSquared() < 1e-8f)
    {
        const QVector3D ref = qAbs(longAxis.z()) < 0.9f ? QVector3D(0, 0, 1) : QVector3D(1, 0, 0);
        sideAxis = QVector3D::crossProduct(longAxis, ref);
    }
    sideAxis.normalize();
    QVector3D normalAxis = QVector3D::crossProduct(sideAxis, longAxis).normalized();
    if (normalAxis.lengthSquared() < 1e-6f)
        normalAxis = QVector3D::crossProduct(longAxis, sideAxis).normalized();
    if (palm != nullptr)
    {
        const QVector3D palmDorsal = palm->rot.rotatedVector(QVector3D(0, 0, 1));
        if (palmDorsal.lengthSquared() > 1e-5f &&
            QVector3D::dotProduct(palmDorsal.normalized(), normalAxis) < -0.25f)
        {
            normalAxis = -normalAxis;
            sideAxis = QVector3D::crossProduct(longAxis, normalAxis).normalized();
        }
    }
    const QVector3D lightWorld = (proj.up * 0.80f - proj.forward * 0.20f +
                                  proj.right * 0.30f).normalized();

    auto pixelsPerMeter = [&](const QVector3D &worldPos) {
        QPointF a, b;
        if (!proj.project(worldPos, a) || !proj.project(worldPos + proj.up * 0.01f, b))
            return 0.0;
        const double dx = b.x() - a.x();
        const double dy = b.y() - a.y();
        return qSqrt(dx * dx + dy * dy) / 0.01;
    };
    auto screenLightDir = [&](const QVector3D &worldPos) {
        QPointF a, b;
        if (proj.project(worldPos, a) && proj.project(worldPos + lightWorld * 0.02f, b))
        {
            const double dx = b.x() - a.x();
            const double dy = b.y() - a.y();
            const double len = qSqrt(dx * dx + dy * dy);
            if (len > 1e-5)
                return QPointF(dx / len, dy / len);
        }
        return QPointF(-0.55, -0.835);
    };
    auto skinGradient = [&](const QPointF &a, const QPointF &b,
                            double ra, double rb, const QVector3D &worldMid) {
        const QPointF delta = b - a;
        const double len = qSqrt(delta.x() * delta.x() + delta.y() * delta.y());
        const QPointF u = len > 1e-4 ? QPointF(delta.x() / len, delta.y() / len)
                                     : QPointF(1.0, 0.0);
        QPointF v(-u.y(), u.x());
        const QPointF light = screenLightDir(worldMid);
        if (v.x() * light.x() + v.y() * light.y() < 0.0)
            v = -v;
        const double radius = qMax(1.0, qMax(ra, rb));
        const QPointF mid = (a + b) * 0.5;
        QLinearGradient grad(mid + v * radius * 1.05, mid - v * radius * 1.05);
        grad.setColorAt(0.00, skinLight);
        grad.setColorAt(0.30, skinMid);
        grad.setColorAt(0.72, skinWarm);
        grad.setColorAt(1.00, skinShadow);
        return grad;
    };

    const bool havePalm = (palm != nullptr || wrist != nullptr || mm != nullptr);
    float palmLength = 0.095f;
    if (wrist != nullptr && mm != nullptr)
        palmLength = qBound(0.065f, (mm->pos - wrist->pos).length(), 0.135f);
    else if (palm != nullptr && mm != nullptr)
        palmLength = qBound(0.065f, (mm->pos - palm->pos).length() * 1.35f, 0.135f);
    float palmWidth = 0.070f;
    if (im != nullptr && lm != nullptr)
        palmWidth = qBound(0.050f, (lm->pos - im->pos).length() * 1.38f, 0.098f);
    const float halfWidth = palmWidth * 0.5f;
    const float halfLen = qBound(0.032f, palmLength * 0.58f, 0.070f);
    const float halfThick = qBound(0.010f,
            palm != nullptr ? handJointRadius(*palm, 0) * 0.74f : 0.015f, 0.022f);
    const QVector3D palmCenter = (wrist != nullptr && mm != nullptr)
            ? wrist->pos + longAxis * (palmLength * 0.52f)
            : (palm != nullptr ? palm->pos :
               (wrist != nullptr ? wrist->pos + longAxis * 0.045f : QVector3D()));
    const QVector3D palmStart = palmCenter - longAxis * halfLen;
    const QVector3D palmEnd = palmCenter + longAxis * halfLen;

    // Forearm cuff and wrist bridge sit behind the palm silhouette.
    if (wrist != nullptr)
    {
        const float wr = handJointRadius(*wrist, 1);
        const QVector3D armDir = -longAxis;
        const QVector3D cuffStart = wrist->pos + armDir * (wr * 0.34f);
        const QVector3D cuffEnd = cuffStart + armDir * 0.050f;
        QPointF pa, pb;
        const double ppmA = pixelsPerMeter(cuffStart);
        const double ppmB = pixelsPerMeter(cuffEnd);
        if (proj.project(cuffStart, pa) && proj.project(cuffEnd, pb) &&
            ppmA > 0.0 && ppmB > 0.0)
        {
            const double ra = wr * 1.19 * ppmA;
            const double rb = wr * 1.27 * ppmB;
            const QPainterPath cuffPath = capsulePath(pa, pb, ra, rb, 12);
            QPointF delta = pb - pa;
            const double len = qSqrt(delta.x() * delta.x() + delta.y() * delta.y());
            const QPointF u = len > 1e-4 ? QPointF(delta.x() / len, delta.y() / len)
                                         : QPointF(0.0, 1.0);
            QPointF v(-u.y(), u.x());
            const QPointF light = screenLightDir(cuffStart);
            if (v.x() * light.x() + v.y() * light.y() < 0.0)
                v = -v;
            const QPointF mid = (pa + pb) * 0.5;
            const double radius = qMax(ra, rb);
            QLinearGradient grad(mid + v * radius * 1.05, mid - v * radius * 1.05);
            grad.setColorAt(0.00, cuffMid);
            grad.setColorAt(0.45, cuffDark);
            grad.setColorAt(1.00, cuffShadow);
            p.setPen(QPen(QColor(18, 22, 30, 150), 0.9));
            p.setBrush(grad);
            p.drawPath(cuffPath);

            auto drawRing = [&](const QVector3D &center, double radiusWorld,
                                const QColor &color, double widthWorld)
            {
                const double ppm = pixelsPerMeter(center);
                if (ppm <= 0.0)
                    return;
                QPolygonF ring;
                for (int j = 0; j < 30; ++j)
                {
                    const float ang = float(2.0 * M_PI * j / 30);
                    const QVector3D point = center +
                            sideAxis * (float(qCos(ang) * radiusWorld)) +
                            normalAxis * (float(qSin(ang) * radiusWorld));
                    QPointF screen;
                    if (!proj.project(point, screen))
                        return;
                    ring << screen;
                }
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(color, qBound(0.8, widthWorld * ppm, 4.0)));
                p.drawPolygon(ring);
            };
            for (int i = 0; i < 3; ++i)
                drawRing(cuffStart + armDir * (0.008f + i * 0.013f),
                         wr * (1.21f + i * 0.012f), QColor(72, 82, 100, 185), 0.0015f);
            drawRing(cuffStart + armDir * 0.0045f, wr * 1.205f,
                     QColor(accent.red(), accent.green(), accent.blue(), 220), 0.0016f);
        }

        // Wrist skin bridge blending from the palm heel into the cuff.
        QPointF wa, wb;
        const QVector3D wristStart = palmStart + longAxis * (halfLen * 0.25f);
        const double ppmWa = pixelsPerMeter(wristStart);
        const double ppmWb = pixelsPerMeter(wrist->pos);
        if (proj.project(wristStart, wa) && proj.project(wrist->pos, wb) &&
            ppmWa > 0.0 && ppmWb > 0.0)
        {
            const double ra = qMax(1.0, halfWidth * 0.58 * ppmWa);
            const double rb = qMax(1.0, wr * 1.12 * ppmWb);
            const QPainterPath wristPath = capsulePath(wa, wb, ra, rb, 10);
            p.setPen(QPen(QColor(123, 83, 65, 55), 0.8));
            p.setBrush(skinGradient(wa, wb, ra, rb, wrist->pos));
            p.drawPath(wristPath);
        }
    }

    // Proximal/metacarpal finger roots are drawn under the palm silhouette so
    // fingers emerge cleanly from the knuckle line.
    {
        const int *chains[] = { kThumbChain, kIndexChain, kMiddleChain,
                                kRingChain, kLittleChain };
        const int counts[] = { int(sizeof(kThumbChain) / sizeof(kThumbChain[0])),
                               int(sizeof(kIndexChain) / sizeof(kIndexChain[0])),
                               int(sizeof(kMiddleChain) / sizeof(kMiddleChain[0])),
                               int(sizeof(kRingChain) / sizeof(kRingChain[0])),
                               int(sizeof(kLittleChain) / sizeof(kLittleChain[0])) };
        for (int c = 0; c < 5; ++c)
        {
            const VrOverlayHandJoint *a = jointAt(chains[c][0]);
            const VrOverlayHandJoint *b = jointAt(chains[c][1]);
            if (a == nullptr || b == nullptr || counts[c] < 2)
                continue;
            QPointF pa, pb;
            const double ppmA = pixelsPerMeter(a->pos);
            const double ppmB = pixelsPerMeter(b->pos);
            if (!proj.project(a->pos, pa) || !proj.project(b->pos, pb) ||
                ppmA <= 0.0 || ppmB <= 0.0)
                continue;
            const double ra = handJointRadius(*a, chains[c][0]) * 0.86 * ppmA;
            const double rb = handJointRadius(*b, chains[c][1]) * 0.88 * ppmB;
            if (ra < 0.5 && rb < 0.5)
                continue;
            const QVector3D mid = (a->pos + b->pos) * 0.5f;
            p.setPen(QPen(QColor(123, 83, 65, 40),
                          qBound(0.5, qMin(ra, rb) * 0.03, 1.0)));
            p.setBrush(skinGradient(pa, pb, ra, rb, mid));
            p.drawPath(capsulePath(pa, pb, ra, rb, 12));
        }
    }

    // Smooth lofted palm silhouette with soft anatomical shading.
    if (havePalm)
    {
        const int palmSegs = 30;
        const int palmRings = 9;
        const float ringT[palmRings] = { 0.02f, 0.14f, 0.27f, 0.40f, 0.53f,
                                         0.66f, 0.78f, 0.90f, 1.00f };
        const float ringW[palmRings] = { 0.74f, 0.84f, 0.91f, 0.96f, 0.99f,
                                         1.00f, 0.98f, 0.93f, 0.82f };
        const float ringH[palmRings] = { 0.72f, 0.85f, 0.94f, 0.99f, 1.00f,
                                         0.98f, 0.93f, 0.84f, 0.55f };
        QList<QPointF> projected;
        for (int ri = 0; ri < palmRings; ++ri)
        {
            const QVector3D c = palmStart + longAxis * ((palmEnd - palmStart).length() * ringT[ri]);
            const float w = halfWidth * ringW[ri];
            const float h = halfThick * ringH[ri];
            for (int j = 0; j < palmSegs; ++j)
            {
                const float ang = float(2.0 * M_PI * j / palmSegs);
                const float cx = qCos(ang);
                const float sy = qSin(ang);
                const float sxr = (cx >= 0.0f ? 1.0f : -1.0f) * qPow(qAbs(cx), 0.88f);
                const float szr = (sy >= 0.0f ? 1.0f : -1.0f) * qPow(qAbs(sy), 0.88f);
                const QVector3D point = c + sideAxis * (w * sxr) + normalAxis * (h * szr);
                QPointF screen;
                if (proj.project(point, screen))
                    projected << screen;
            }
        }
        const QList<QPointF> hull = convexHull2D(projected);
        if (hull.size() >= 3)
        {
            QPainterPath palmPath;
            palmPath.moveTo(hull.first());
            for (int i = 1; i < hull.size(); ++i)
                palmPath.lineTo(hull.at(i));
            palmPath.closeSubpath();
            const QPointF center2 = projectOrClamp(proj, palmCenter);
            const double palmPpm = qMax(1.0, pixelsPerMeter(palmCenter));
            const QPointF light = screenLightDir(palmCenter);
            const double span = qMax(palmWidth, palmLength) * palmPpm * 0.55;
            QLinearGradient grad(center2 + light * span, center2 - light * span);
            grad.setColorAt(0.00, skinLight);
            grad.setColorAt(0.34, skinMid);
            grad.setColorAt(0.74, skinWarm);
            grad.setColorAt(1.00, skinShadow);
            p.save();
            p.setPen(QPen(QColor(126, 86, 67, 65), 0.9));
            p.setBrush(grad);
            p.drawPath(palmPath);
            p.setClipPath(palmPath);

            auto drawSoftEllipse = [&](const QVector3D &center, const QVector3D &uAxis,
                                       const QVector3D &vAxis, double ru, double rv,
                                       const QColor &centerColor, const QColor &edgeColor)
            {
                QPointF c, pu, pv;
                if (!proj.project(center, c) || !proj.project(center + uAxis * float(ru), pu) ||
                    !proj.project(center + vAxis * float(rv), pv))
                    return;
                const QPointF u = pu - c;
                const QPointF v = pv - c;
                const double radius = qMax(qSqrt(u.x() * u.x() + u.y() * u.y()),
                                           qSqrt(v.x() * v.x() + v.y() * v.y()));
                if (radius < 1.0)
                    return;
                const QPainterPath path = ellipsePath(c, u, v);
                const QPointF lightAt = screenLightDir(center);
                QRadialGradient blob(c, radius, c + lightAt * radius * 0.25);
                blob.setColorAt(0.0, centerColor);
                blob.setColorAt(1.0, edgeColor);
                p.setPen(Qt::NoPen);
                p.setBrush(blob);
                p.drawPath(path);
            };

            if (thumbBase != nullptr)
            {
                const QVector3D thenarCenter = palmCenter * 0.42f + thumbBase->pos * 0.45f -
                        sideAxis * (halfWidth * 0.36f) - normalAxis * (halfThick * 0.10f);
                drawSoftEllipse(thenarCenter, sideAxis, longAxis,
                                halfWidth * 0.44, halfLen * 0.54,
                                QColor(250, 214, 190, 150), QColor(250, 214, 190, 0));
            }
            const QVector3D hypoCenter = palmCenter + sideAxis * (halfWidth * 0.55f) -
                    longAxis * (halfLen * 0.08f);
            drawSoftEllipse(hypoCenter, sideAxis, longAxis,
                            halfWidth * 0.32, halfLen * 0.60,
                            QColor(207, 154, 127, 80), QColor(207, 154, 127, 0));
            drawSoftEllipse(palmCenter - normalAxis * (halfThick * 0.15f),
                            sideAxis, longAxis, halfWidth * 0.58, halfLen * 0.50,
                            QColor(255, 232, 213, 80), QColor(255, 232, 213, 0));

            // Soft knuckle pad highlights near the finger roots.
            const int knuckles[] = { 6, 11, 16, 21 };
            for (int idx : knuckles)
            {
                if (const VrOverlayHandJoint *k = jointAt(idx))
                {
                    const float r = handJointRadius(*k, idx);
                    drawSoftEllipse(k->pos + normalAxis * (halfThick * 0.16f),
                                    sideAxis, longAxis, r * 0.94, r * 1.05,
                                    QColor(252, 220, 198, 120), QColor(252, 220, 198, 0));
                }
            }
            p.restore();
        }
    }

    // Digits are projected as smooth shaded capsules/joints with nails and
    // depth-sorted far-to-near for correct occlusion.
    struct Primitive
    {
        double depth = 0.0;
        std::function<void()> draw;
    };
    QList<Primitive> primitives;

    auto addChain = [&](const int *chain, int count)
    {
        for (int k = 1; k + 1 < count; ++k)
        {
            const VrOverlayHandJoint *a = jointAt(chain[k]);
            const VrOverlayHandJoint *b = jointAt(chain[k + 1]);
            if (a == nullptr || b == nullptr)
                continue;
            QPointF pa, pb;
            const double ppmA = pixelsPerMeter(a->pos);
            const double ppmB = pixelsPerMeter(b->pos);
            if (!proj.project(a->pos, pa) || !proj.project(b->pos, pb) ||
                ppmA <= 0.0 || ppmB <= 0.0)
                continue;
            const float raWorld = handJointRadius(*a, chain[k]) *
                    (k == count - 2 ? 0.84f : 0.89f);
            const float rbWorld = handJointRadius(*b, chain[k + 1]) *
                    (k == count - 2 ? 0.82f : 0.89f);
            const double ra = raWorld * ppmA;
            const double rb = rbWorld * ppmB;
            if (ra < 0.5 && rb < 0.5)
                continue;
            const QVector3D mid = (a->pos + b->pos) * 0.5f;
            const QPainterPath path = capsulePath(pa, pb, ra, rb, 12);
            const double depth = QVector3D::dotProduct(mid - proj.eye, proj.forward);
            primitives.append(Primitive{ depth,
                [&, pa, pb, ra, rb, mid, path]() {
                    p.setPen(QPen(QColor(123, 83, 65, 38),
                                  qBound(0.5, qMin(ra, rb) * 0.03, 1.0)));
                    p.setBrush(skinGradient(pa, pb, ra, rb, mid));
                    p.drawPath(path);
                } });
        }

        const VrOverlayHandJoint *distal = jointAt(chain[count - 2]);
        const VrOverlayHandJoint *tip = jointAt(chain[count - 1]);
        if (distal != nullptr && tip != nullptr)
        {
            QVector3D tipDir = tip->pos - distal->pos;
            const float tipLen = tipDir.length();
            if (tipLen > 0.003f)
            {
                tipDir /= tipLen;
                QVector3D dorsal = normalAxis -
                        tipDir * QVector3D::dotProduct(normalAxis, tipDir);
                if (dorsal.lengthSquared() < 1e-6f)
                {
                    const QVector3D ref = qAbs(tipDir.z()) < 0.9f
                            ? QVector3D(0, 0, 1) : QVector3D(1, 0, 0);
                    dorsal = QVector3D::crossProduct(tipDir, ref);
                }
                dorsal.normalize();
                const QVector3D lateral = QVector3D::crossProduct(tipDir, dorsal).normalized();
                const float tipR = handJointRadius(*tip, chain[count - 1]);
                const float distalR = handJointRadius(*distal, chain[count - 2]);
                const float nailLen = qBound(0.0050f, tipLen * 0.64f, 0.0125f);
                const float nailWidth = qBound(0.0034f, qMin(tipR, distalR) * 0.74f, 0.0068f);
                const QVector3D centre = distal->pos * 0.36f + tip->pos * 0.64f +
                        dorsal * (qMax(tipR, distalR) * 0.86f);
                const QVector3D toEye = proj.eye - centre;
                if (QVector3D::dotProduct(dorsal, toEye) >
                    0.08f * toEye.length())
                {
                    QPointF c, pTip, pLat;
                    if (proj.project(centre, c) &&
                        proj.project(centre + tipDir * (nailLen * 0.5f), pTip) &&
                        proj.project(centre + lateral * (nailWidth * 0.5f), pLat))
                    {
                        const QPointF u = pTip - c;
                        const QPointF v = pLat - c;
                        const double halfPx = qMax(qSqrt(u.x() * u.x() + u.y() * u.y()),
                                                   qSqrt(v.x() * v.x() + v.y() * v.y()));
                        if (halfPx >= 1.2)
                        {
                            const QPainterPath nailPath = ellipsePath(c, u, v);
                            const QVector3D worldCentre = centre;
                            const double depth = QVector3D::dotProduct(
                                        worldCentre - proj.eye, proj.forward) - 0.0006;
                            primitives.append(Primitive{ depth,
                                [&, c, u, v, halfPx, nailPath, worldCentre]() {
                                    const QPointF lightAt = screenLightDir(worldCentre);
                                    QLinearGradient nailGrad(c + lightAt * halfPx * 0.9,
                                                             c - lightAt * halfPx * 0.9);
                                    nailGrad.setColorAt(0.00, nailLight);
                                    nailGrad.setColorAt(0.52, nailMid);
                                    nailGrad.setColorAt(1.00, nailRoot);
                                    p.setPen(QPen(QColor(150, 105, 94, 115),
                                                  qBound(0.5, halfPx * 0.06, 1.1)));
                                    p.setBrush(nailGrad);
                                    p.drawPath(nailPath);
                                    const QPointF highlight = c + lightAt * halfPx * 0.30;
                                    p.setPen(Qt::NoPen);
                                    p.setBrush(QColor(255, 255, 255, 55));
                                    p.drawPath(ellipsePath(highlight, u * 0.42, v * 0.24));
                                } });
                        }
                    }
                }
            }
        }
    };

    addChain(kThumbChain, int(sizeof(kThumbChain) / sizeof(kThumbChain[0])));
    addChain(kIndexChain, int(sizeof(kIndexChain) / sizeof(kIndexChain[0])));
    addChain(kMiddleChain, int(sizeof(kMiddleChain) / sizeof(kMiddleChain[0])));
    addChain(kRingChain, int(sizeof(kRingChain) / sizeof(kRingChain[0])));
    addChain(kLittleChain, int(sizeof(kLittleChain) / sizeof(kLittleChain[0])));

    std::sort(primitives.begin(), primitives.end(),
              [](const Primitive &a, const Primitive &b) {
                  return a.depth > b.depth;
              });
    for (const Primitive &primitive : primitives)
        primitive.draw();
}

void paintControllerModel(QPainter &p, const Projector &proj,
                          const VrOverlayController &ctrl, int handIndex)
{
    if (!ctrl.valid)
        return;
    using namespace quest3mesh;
    if (kVertexCount <= 0 || kIndexCount < 3)
        return;

    // The scanned local frame matches the left controller; the right one
    // mirrors X so the thumbstick and buttons sit on the correct sides.
    const float side = handIndex == 0 ? 1.0f : -1.0f;
    const QVector3D center = ctrl.pos;
    const QQuaternion rot = ctrl.rot;
    const QVector3D lightDir = (proj.up * 0.85f - proj.forward * 0.25f +
                                proj.right * 0.35f).normalized();
    const QVector3D fillDir = (-proj.right * 0.55f + proj.up * 0.25f -
                               proj.forward * 0.35f).normalized();
    const float triggerAmount = qBound(0.0f,
            qMax(ctrl.trigger, (ctrl.triggerDown && ctrl.trigger <= 0.001f) ? 1.0f : 0.0f),
            1.0f);
    const float squeezeAmount = qBound(0.0f,
            qMax(ctrl.squeeze, (ctrl.gripDown && ctrl.squeeze <= 0.001f) ? 1.0f : 0.0f),
            1.0f);

    enum Material
    {
        Shell = 0,
        Faceplate = 1,
        ThumbCollar = 2,
        ThumbCap = 3,
        PrimaryButton = 4,
        SecondaryButton = 5,
        MenuButton = 6,
        TriggerButton = 7,
        GripButton = 8,
        MaterialCount = 9
    };
    const QColor shellColor(228, 231, 235);
    const QColor buttonColor(27, 29, 32);
    QColor materials[MaterialCount];
    materials[Shell] = shellColor;                    // white matte shell
    materials[Faceplate] = QColor(48, 49, 51);        // charcoal matte faceplate
    materials[ThumbCollar] = QColor(24, 25, 27);      // dark thumbstick well
    materials[ThumbCap] = QColor(18, 19, 21);         // black rubber cap
    materials[PrimaryButton] = ctrl.primary
            ? blendColor(buttonColor, QColor(84, 160, 246), 0.58) : buttonColor;
    materials[SecondaryButton] = ctrl.secondary
            ? blendColor(buttonColor, QColor(78, 204, 154), 0.58) : buttonColor;
    materials[MenuButton] = ctrl.menu
            ? blendColor(buttonColor, QColor(76, 178, 255), 0.58) : buttonColor;
    // The trigger and grip lever are moulded in the same white plastic as
    // the handle on the Touch Plus; only give them a subtle active tint.
    materials[TriggerButton] = triggerAmount > 0.001f
            ? blendColor(shellColor, QColor(76, 154, 240), triggerAmount * 0.28f)
            : shellColor;
    materials[GripButton] = squeezeAmount > 0.001f
            ? blendColor(shellColor, QColor(76, 196, 150), squeezeAmount * 0.28f)
            : shellColor;

    // The controller is a single fused scan, so the colour split is evaluated
    // analytically per fragment in the controller's local frame (millimetres).
    const QVector3D faceNormalMm(-0.39636273f, 0.38477188f, 0.83357495f);
    const QVector3D faceOriginMm(0.0f, 0.0f, 23.42174182f);
    auto classifyMaterial = [&](const QVector3D &local) -> int {
        // Undo the left-hand X mirror so the right-controller layout applies.
        const float x = local.x() * 1000.0f * side;
        const float y = local.y() * 1000.0f;
        const float z = local.z() * 1000.0f;
        const float dx = (x - 14.0f) / 17.0f;
        const float dy = (y - 27.0f) / 21.0f;
        if (z < -4.0f && dx * dx + dy * dy < 1.0f)
            return TriggerButton;
        const float ga = qAbs((y + 13.0f + 0.55f * (z - 6.5f)) / 7.5f);
        const float gb = qAbs((-0.55f * (y + 13.0f) + (z - 6.5f)) / 11.5f);
        if (x > 8.5f && ga * ga * ga * ga + gb * gb * gb * gb < 1.0f)
            return GripButton;
        const float res = QVector3D::dotProduct(QVector3D(x, y, z) - faceOriginMm,
                                                faceNormalMm);
        if (res >= -9.0f)
        {
            const float ex = x / 42.0f;
            const float ey = (y - 23.0f) / 32.5f;
            if (ex * ex + ey * ey < 1.0f)
            {
                auto inside = [&](float cx, float cy, float radius) {
                    const float ux = x - cx;
                    const float uy = y - cy;
                    return ux * ux + uy * uy < radius * radius;
                };
                if (inside(-22.5f, 14.0f, 5.2f))
                    return MenuButton;
                if (inside(-14.0f, 31.0f, 10.5f))
                    return inside(-14.0f, 31.0f, 6.6f) ? ThumbCap : ThumbCollar;
                if (inside(5.0f, 30.0f, 5.5f))
                    return PrimaryButton;
                if (inside(-6.0f, 17.0f, 5.5f))
                    return SecondaryButton;
                return Faceplate;
            }
        }
        return Shell;
    };

    struct Scratch
    {
        std::vector<QVector3D> worldPos;
        std::vector<QVector3D> localPos;
        std::vector<float> screenX;
        std::vector<float> screenY;
        std::vector<float> invDepth;
        std::vector<float> shade;
        std::vector<uint8_t> valid;
        std::vector<float> depthBuffer;
        std::vector<uint32_t> hiBuffer;
        QImage layer;
    };
    static thread_local Scratch scratch;

    scratch.worldPos.resize(kVertexCount);
    scratch.localPos.resize(kVertexCount);
    scratch.screenX.resize(kVertexCount);
    scratch.screenY.resize(kVertexCount);
    scratch.invDepth.resize(kVertexCount);
    scratch.shade.resize(kVertexCount);
    scratch.valid.resize(kVertexCount);

    double minX = 1e9, minY = 1e9, maxX = -1e9, maxY = -1e9;
    int validCount = 0;
    for (int i = 0; i < kVertexCount; ++i)
    {
        const QVector3D local(
                    float(kPositions[i * 3 + 0]) * kPositionUnitMeters * side,
                    float(kPositions[i * 3 + 1]) * kPositionUnitMeters,
                    float(kPositions[i * 3 + 2]) * kPositionUnitMeters);
        const QVector3D world = center + rot.rotatedVector(local);
        QVector3D nLocal(
                    float(kNormals[i * 3 + 0]) / 127.0f * side,
                    float(kNormals[i * 3 + 1]) / 127.0f,
                    float(kNormals[i * 3 + 2]) / 127.0f);
        if (nLocal.lengthSquared() < 1e-6f)
            nLocal = QVector3D(0, 0, 1);
        nLocal.normalize();
        const QVector3D worldNormal = rot.rotatedVector(nLocal).normalized();
        scratch.worldPos[i] = world;
        scratch.localPos[i] = local;

        QPointF pt;
        const bool projected = proj.project(world, pt);
        scratch.valid[i] = projected ? 1 : 0;
        if (projected)
        {
            scratch.screenX[i] = float(pt.x());
            scratch.screenY[i] = float(pt.y());
            minX = qMin(minX, pt.x());
            maxX = qMax(maxX, pt.x());
            minY = qMin(minY, pt.y());
            maxY = qMax(maxY, pt.y());
            ++validCount;
        }
        const float camDepth = qMax(0.001f,
                QVector3D::dotProduct(world - proj.eye, proj.forward));
        scratch.invDepth[i] = 1.0f / camDepth;

        const QVector3D viewDir = (proj.eye - world).normalized();
        const float diffuse = qMax(0.0f, QVector3D::dotProduct(worldNormal, lightDir));
        const float fill = qMax(0.0f, QVector3D::dotProduct(worldNormal, fillDir));
        const QVector3D halfVec = (lightDir + viewDir).normalized();
        const float spec = qPow(qMax(0.0f, QVector3D::dotProduct(worldNormal, halfVec)),
                                26.0f) * 0.20f;
        scratch.shade[i] = 0.54f + 0.47f * diffuse + 0.12f * fill + spec;
    }
    if (validCount == 0)
        return;

    const int x0 = int(qFloor(qMax(0.0, minX - 1.0)));
    const int y0 = int(qFloor(qMax(0.0, minY - 1.0)));
    const int x1 = int(qCeil(qMin(proj.width, maxX + 1.0)));
    const int y1 = int(qCeil(qMin(proj.height, maxY + 1.0)));
    if (x1 <= x0 || y1 <= y0)
        return;
    const int w = x1 - x0;
    const int h = y1 - y0;
    const int ss = qint64(w) * qint64(h) <= 700000 ? 2 : 1;
    const int sw = w * ss;
    const int sh = h * ss;
    if (sw <= 0 || sh <= 0 || sw > 4096 || sh > 4096)
        return;

    for (int i = 0; i < kVertexCount; ++i)
    {
        if (!scratch.valid[i])
            continue;
        scratch.screenX[i] = (scratch.screenX[i] - float(x0)) * float(ss);
        scratch.screenY[i] = (scratch.screenY[i] - float(y0)) * float(ss);
    }
    scratch.hiBuffer.assign(size_t(sw) * size_t(sh), 0u);
    scratch.depthBuffer.assign(size_t(sw) * size_t(sh), 0.0f);

    for (int t = 0; t < kIndexCount; t += 3)
    {
        int ia = int(kIndices[t + 0]);
        int ib = int(kIndices[t + 1]);
        int ic = int(kIndices[t + 2]);
        if (side < 0.0f)
            qSwap(ib, ic);
        if (!scratch.valid[ia] || !scratch.valid[ib] || !scratch.valid[ic])
            continue;
        const QVector3D &wa = scratch.worldPos[ia];
        const QVector3D &wb = scratch.worldPos[ib];
        const QVector3D &wc = scratch.worldPos[ic];
        const QVector3D faceNormal = QVector3D::crossProduct(wb - wa, wc - wa);
        if (QVector3D::dotProduct(faceNormal, proj.eye - wa) <= 0.0f)
            continue;

        const float ax = scratch.screenX[ia], ay = scratch.screenY[ia];
        const float bx = scratch.screenX[ib], by = scratch.screenY[ib];
        const float cx = scratch.screenX[ic], cy = scratch.screenY[ic];
        const float denom = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy);
        if (qAbs(denom) < 1e-6f)
            continue;

        const int tx0 = qMax(0, int(qFloor(qMin(ax, qMin(bx, cx)))));
        const int tx1 = qMin(sw - 1, int(qCeil(qMax(ax, qMax(bx, cx)))));
        const int ty0 = qMax(0, int(qFloor(qMin(ay, qMin(by, cy)))));
        const int ty1 = qMin(sh - 1, int(qCeil(qMax(ay, qMax(by, cy)))));
        if (tx1 < tx0 || ty1 < ty0)
            continue;

        const float invDenom = 1.0f / denom;
        const float da = scratch.invDepth[ia];
        const float db = scratch.invDepth[ib];
        const float dc = scratch.invDepth[ic];
        const float sa = scratch.shade[ia];
        const float sb = scratch.shade[ib];
        const float sc = scratch.shade[ic];
        const QVector3D &la = scratch.localPos[ia];
        const QVector3D &lb = scratch.localPos[ib];
        const QVector3D &lc = scratch.localPos[ic];

        for (int py = ty0; py <= ty1; ++py)
        {
            const float fy = float(py) + 0.5f;
            const size_t rowOffset = size_t(py) * size_t(sw);
            for (int px = tx0; px <= tx1; ++px)
            {
                const float fx = float(px) + 0.5f;
                const float l0 = ((by - cy) * (fx - cx) + (cx - bx) * (fy - cy)) * invDenom;
                if (l0 < -1e-4f)
                    continue;
                const float l1 = ((cy - ay) * (fx - cx) + (ax - cx) * (fy - cy)) * invDenom;
                if (l1 < -1e-4f || l0 + l1 > 1.0001f)
                    continue;
                const float l2 = 1.0f - l0 - l1;
                const float invW = l0 * da + l1 * db + l2 * dc;
                const size_t idx = rowOffset + size_t(px);
                if (invW <= scratch.depthBuffer[idx])
                    continue;
                scratch.depthBuffer[idx] = invW;
                const float invWCorr = 1.0f / invW;
                const float k0 = l0 * da * invWCorr;
                const float k1 = l1 * db * invWCorr;
                const float k2 = l2 * dc * invWCorr;
                const QVector3D local = la * k0 + lb * k1 + lc * k2;
                const int materialIndex = qBound(0, classifyMaterial(local),
                                                 int(MaterialCount) - 1);
                const QColor &base = materials[materialIndex];
                const float shade = qMax(0.2f, k0 * sa + k1 * sb + k2 * sc);
                const int r = qBound(0, int(base.red() * shade), 255);
                const int g = qBound(0, int(base.green() * shade), 255);
                const int b = qBound(0, int(base.blue() * shade), 255);
                scratch.hiBuffer[idx] = 0xFF000000u | (uint32_t(r) << 16) |
                        (uint32_t(g) << 8) | uint32_t(b);
            }
        }
    }

    if (scratch.layer.size() != QSize(w, h) ||
        scratch.layer.format() != QImage::Format_ARGB32_Premultiplied)
        scratch.layer = QImage(w, h, QImage::Format_ARGB32_Premultiplied);
    else
        scratch.layer.fill(Qt::transparent);
    const int samples = ss * ss;
    for (int y = 0; y < h; ++y)
    {
        QRgb *out = reinterpret_cast<QRgb *>(scratch.layer.scanLine(y));
        for (int x = 0; x < w; ++x)
        {
            int rSum = 0, gSum = 0, bSum = 0, covered = 0;
            for (int sy = 0; sy < ss; ++sy)
            {
                const int srcRow = y * ss + sy;
                for (int sx = 0; sx < ss; ++sx)
                {
                    const uint32_t c = scratch.hiBuffer[size_t(srcRow) * size_t(sw) +
                            size_t(x * ss + sx)];
                    if ((c >> 24) == 0)
                        continue;
                    rSum += int((c >> 16) & 0xFFu);
                    gSum += int((c >> 8) & 0xFFu);
                    bSum += int(c & 0xFFu);
                    ++covered;
                }
            }
            if (covered == 0)
            {
                out[x] = 0;
                continue;
            }
            const int alpha = (255 * covered) / samples;
            const int r = rSum / samples;
            const int g = gSum / samples;
            const int b = bSum / samples;
            out[x] = qRgba(r, g, b, alpha);
        }
    }
    p.drawImage(QPointF(x0, y0), scratch.layer);

    // Projected glyphs on the face controls.
    const QVector3D faceNormalLocal = QVector3D(
                faceNormalMm.x() * side, faceNormalMm.y(),
                faceNormalMm.z()).normalized();
    const QVector3D faceNormal = rot.rotatedVector(faceNormalLocal).normalized();
    const QVector3D faceRight = rot.rotatedVector(QVector3D(1, 0, 0)).normalized();
    const QVector3D primaryWorldLocal(0.00503f * side, 0.03027f, 0.01522f);
    const QVector3D secondaryWorldLocal(-0.00519f * side, 0.01730f, 0.01656f);
    const QVector3D menuWorldLocal(-0.0228f * side, 0.0140f, 0.0054f);

    auto projectDecal = [&](const QVector3D &localPoint, QPointF &at,
                            double &pxPerMeter) {
        const QVector3D world = center + rot.rotatedVector(localPoint +
                faceNormalLocal * 0.0008f);
        const QVector3D toEye = proj.eye - world;
        if (QVector3D::dotProduct(faceNormal, toEye) <= 0.12f * toEye.length())
            return false;
        QPointF edge;
        if (!proj.project(world, at) || !proj.project(world + faceRight * 0.01f, edge))
            return false;
        const double dx = edge.x() - at.x();
        const double dy = edge.y() - at.y();
        pxPerMeter = qSqrt(dx * dx + dy * dy) / 0.01;
        return qIsFinite(pxPerMeter) && pxPerMeter > 1.0;
    };

    auto drawGlyph = [&](const QVector3D &localPoint, const QString &text, double heightMeters)
    {
        QPointF at;
        double ppm = 0.0;
        if (!projectDecal(localPoint, at, ppm))
            return;
        const double size = qMax(4.0, heightMeters * ppm);
        QFont f = p.font();
        f.setPixelSize(qMax(4, int(qRound(size))));
        f.setBold(true);
        p.save();
        p.setFont(f);
        p.setPen(QColor(205, 210, 217));
        const QRectF box(at.x() - size * 0.8, at.y() - size * 0.65,
                         size * 1.6, size * 1.3);
        p.drawText(box, Qt::AlignCenter, text);
        p.restore();
    };

    drawGlyph(primaryWorldLocal,
              handIndex == 0 ? QStringLiteral("Y") : QStringLiteral("B"), 0.0050);
    drawGlyph(secondaryWorldLocal,
              handIndex == 0 ? QStringLiteral("X") : QStringLiteral("A"), 0.0050);

    QPointF menuAt;
    double menuPpm = 0.0;
    if (projectDecal(menuWorldLocal, menuAt, menuPpm))
    {
        const double size = qMax(4.0, 0.0038 * menuPpm);
        p.save();
        QPen pen(QColor(205, 210, 217), qMax(1.0, size * 0.15));
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        if (handIndex == 0)
        {
            const double halfW = size * 0.48;
            const double gap = size * 0.23;
            for (int i = -1; i <= 1; ++i)
                p.drawLine(QPointF(menuAt.x() - halfW, menuAt.y() + i * gap),
                           QPointF(menuAt.x() + halfW, menuAt.y() + i * gap));
        }
        else
        {
            const double r = size * 0.54;
            QPainterPath logo;
            logo.moveTo(menuAt.x(), menuAt.y());
            logo.cubicTo(menuAt.x() - r * 0.35, menuAt.y() - r * 1.10,
                         menuAt.x() - r * 1.85, menuAt.y() - r * 0.90,
                         menuAt.x() - r * 1.85, menuAt.y());
            logo.cubicTo(menuAt.x() - r * 1.85, menuAt.y() + r * 0.90,
                         menuAt.x() - r * 0.35, menuAt.y() + r * 1.10,
                         menuAt.x(), menuAt.y());
            logo.cubicTo(menuAt.x() + r * 0.35, menuAt.y() - r * 1.10,
                         menuAt.x() + r * 1.85, menuAt.y() - r * 0.90,
                         menuAt.x() + r * 1.85, menuAt.y());
            logo.cubicTo(menuAt.x() + r * 1.85, menuAt.y() + r * 0.90,
                         menuAt.x() + r * 0.35, menuAt.y() + r * 1.10,
                         menuAt.x(), menuAt.y());
            p.drawPath(logo);
        }
        p.restore();
    }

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
        const double opacity = qBound(0.0, panel.opacity, 1.0);
        if (opacity <= 0.001)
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
            p.setOpacity(opacity);
            p.drawImage(0, 0, panel.image);
            p.restore();
        }
        p.save();
        QColor outline = QColor(120, 190, 250, 180);
        outline.setAlpha(int(outline.alpha() * opacity));
        p.setPen(QPen(outline, 1.5));
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(target);
        p.restore();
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
            const double pulse = frame.timeSeconds > 0.0
                    ? (port.hovered || port.source
                       ? 0.5 + 0.5 * qSin(frame.timeSeconds * 6.0) : 0.0)
                    : 0.0;
            const double radius = port.source ? 8.0
                    : (port.hovered ? 8.0 + pulse * 1.5
                                    : (port.linked ? 3.2 : 5.5 + pulse * 1.2));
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
            const double pulse = (wall.hovered && frame.timeSeconds > 0.0)
                    ? 0.5 + 0.5 * qSin(frame.timeSeconds * 6.0) : 0.0;
            if (wall.hovered)
            {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(color.red(), color.green(), color.blue(),
                                  int(28 + 16 * pulse)));
                p.drawPolygon(poly);
            }
            QPen wallPen(color, wall.hovered ? 3.0 + pulse * 0.5 : 2.0,
                         wall.enabled ? Qt::SolidLine : Qt::DashLine);
            if (frame.timeSeconds > 0.0)
                wallPen.setDashOffset(-frame.timeSeconds * 20.0);
            p.setPen(wallPen);
            p.setBrush(Qt::NoBrush);
            p.drawPolygon(poly);
        }
    }

    // Screen tool (and screen selections): outline the displays in the scene.
    if (!frame.screens.isEmpty() &&
        (frame.preview.tool == VrTool::Screen ||
         frame.preview.selected.type == VrObjectType::Screen ||
         frame.preview.hover.type == VrObjectType::Screen))
    {
        for (const VrOverlayScreen &screen : frame.screens)
        {
            if (!screen.selected && !screen.hovered &&
                frame.preview.tool != VrTool::Screen)
                continue;
            QPolygonF poly;
            for (int i = 0; i < 4; ++i)
                poly << projectOrClamp(proj, screen.corners[i]);
            const QColor color = screen.selected ? QColor(255, 196, 64, 245)
                    : (screen.hovered ? QColor(160, 250, 255, 245)
                                      : (screen.enabled ? QColor(120, 220, 255, 205)
                                                        : QColor(120, 134, 150, 175)));
            const double pulse = ((screen.hovered || screen.selected) && frame.timeSeconds > 0.0)
                    ? 0.5 + 0.5 * qSin(frame.timeSeconds * 6.0) : 0.0;
            if (screen.hovered || screen.selected)
            {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(color.red(), color.green(), color.blue(),
                                  int(26 + 14 * pulse)));
                p.drawPolygon(poly);
            }
            QPen screenPen(color, (screen.selected || screen.hovered)
                           ? 2.8 + 0.4 * pulse : 1.8,
                           screen.enabled ? Qt::SolidLine : Qt::DashLine);
            if (frame.timeSeconds > 0.0)
                screenPen.setDashOffset(-frame.timeSeconds * 18.0);
            p.setPen(screenPen);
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
        const double pulse = frame.timeSeconds > 0.0
                ? 0.5 + 0.5 * qSin(frame.timeSeconds * 4.5) : 0.0;
        QColor glowColor(255, 196, 64, int(42 + 24 * pulse));
        p.setPen(QPen(glowColor, 5.0 + pulse * 1.5));
        p.setBrush(Qt::NoBrush);
        for (const auto &e : edges)
            p.drawLine(projectOrClamp(proj, corners[e[0]]),
                       projectOrClamp(proj, corners[e[1]]));
        QPen selectionPen(QColor(255, 196, 64, 235), 2.0, Qt::DashLine);
        if (frame.timeSeconds > 0.0)
            selectionPen.setDashOffset(-frame.timeSeconds * 26.0);
        p.setPen(selectionPen);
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
        if (!frame.modeBadge.isEmpty() && frame.modeBadgeOpacity > 0.001)
        {
            const double badgeOpacity = qBound(0.0, frame.modeBadgeOpacity, 1.0);
            const QFontMetrics fm(font);
            const int w = fm.horizontalAdvance(frame.modeBadge) + 18;
            const QRect box(10 - int((1.0 - badgeOpacity) * 18.0), 10, w, 28);
            p.save();
            p.setOpacity(badgeOpacity);
            p.setPen(Qt::NoPen);
            p.setBrush(frame.preview.operateMode ? QColor(140, 72, 18, 225)
                                                 : QColor(20, 72, 118, 225));
            p.drawRoundedRect(box, 6, 6);
            p.setPen(QColor(245, 248, 252));
            p.drawText(box, Qt::AlignCenter, frame.modeBadge);
            p.restore();
        }
        if (!frame.trackingValid)
        {
            const double pulse = frame.timeSeconds > 0.0
                    ? 0.85 + 0.15 * (0.5 + 0.5 * qSin(frame.timeSeconds * 4.0)) : 1.0;
            const QRect box(10, 44, 230, 28);
            p.save();
            p.setOpacity(pulse);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(140, 30, 30, 230));
            p.drawRoundedRect(box, 6, 6);
            p.setPen(Qt::white);
            p.drawText(box, Qt::AlignCenter, QStringLiteral("Tracking lost - interaction paused"));
            p.restore();
        }
        if (!frame.notice.isEmpty() && frame.noticeOpacity > 0.001)
        {
            const double noticeOpacity = qBound(0.0, frame.noticeOpacity, 1.0);
            const QFontMetrics fm(font);
            const QString text = fm.elidedText(frame.notice, Qt::ElideRight, frame.width - 32);
            const int w = fm.horizontalAdvance(text) + 20;
            const QRect box(10, frame.height - 42 + int(frame.noticeOffset),
                            qMin(frame.width - 20, w), 30);
            p.save();
            p.setOpacity(noticeOpacity);
            p.setPen(Qt::NoPen);
            p.setBrush(frame.noticeError ? QColor(142, 36, 36, 232)
                                         : QColor(18, 26, 38, 220));
            p.drawRoundedRect(box, 6, 6);
            p.setPen(QColor(244, 246, 250));
            p.drawText(box, Qt::AlignCenter, text);
            p.restore();
        }
    }

    // Hands and controllers: automatically show tracked hands when available,
    // otherwise the improved controller model plus its aim ray.
    for (int i = 0; i < 2; ++i)
    {
        const VrOverlayHand &hand = frame.hands[i];
        if (hand.valid && !hand.joints.isEmpty())
        {
            paintHand(p, proj, hand, i);
            if (hand.aimValid)
            {
                const QVector3D dir = hand.aimDirection.normalized();
                const QVector3D end = hand.hasRayEnd ? hand.rayEnd
                                                     : hand.aimOrigin + dir * 3.0f;
                const QPointF a = projectOrClamp(proj, hand.aimOrigin);
                const QPointF b = projectOrClamp(proj, end);
                const double pulse = frame.timeSeconds > 0.0
                        ? 0.5 + 0.5 * qSin(frame.timeSeconds * 7.0) : 0.0;
                QColor rayColor(130, 225, 255, 150);
                if (hand.rayClickable)
                    rayColor = QColor(175, 242, 255, int(205 + 25 * pulse));
                p.setPen(QPen(rayColor, 1.4 + (hand.rayClickable ? 0.3 * pulse : 0.0)));
                p.setBrush(Qt::NoBrush);
                p.drawLine(a, b);
                if (hand.hasRayEnd && hand.rayHit && hand.rayClickable)
                {
                    p.setPen(QPen(QColor(10, 18, 26, 230), 1.5));
                    p.setBrush(QColor(190, 248, 255));
                    p.drawEllipse(b, 5.5 + pulse * 1.0, 5.5 + pulse * 1.0);
                }
            }
            continue;
        }
        const VrOverlayController &ctrl = frame.controllers[i];
        if (!ctrl.valid)
            continue;
        paintControllerModel(p, proj, ctrl, i);
        if (ctrl.aimValid)
        {
            const QVector3D dir = ctrl.aimDirection.normalized();
            const QVector3D end = ctrl.hasRayEnd ? ctrl.rayEnd
                                                 : ctrl.aimOrigin + dir * 3.0f;
            const QPointF a = projectOrClamp(proj, ctrl.aimOrigin);
            const QPointF b = projectOrClamp(proj, end);
            const double pulse = frame.timeSeconds > 0.0
                    ? 0.5 + 0.5 * qSin(frame.timeSeconds * 7.0) : 0.0;
            QColor rayColor(120, 220, 255, 170);
            if (ctrl.triggerDown)
                rayColor = QColor(140, 255, 190, 215);
            else if (ctrl.rayClickable)
                rayColor = QColor(170, 240, 255, int(210 + 25 * pulse));
            p.setPen(QPen(rayColor, 1.7 + (ctrl.rayClickable ? 0.4 * pulse : 0.0)));
            p.setBrush(Qt::NoBrush);
            p.drawLine(a, b);
            if (ctrl.hasRayEnd && ctrl.rayHit && ctrl.rayClickable)
            {
                QColor dotColor = ctrl.triggerDown
                        ? QColor(150, 255, 200) : QColor(185, 245, 255);
                const double dotRadius = 6.0 + pulse * 1.2;
                if (pulse > 0.01)
                {
                    p.setPen(QPen(QColor(190, 248, 255, int(110 * pulse)), 1.4));
                    p.setBrush(Qt::NoBrush);
                    p.drawEllipse(b, dotRadius + 4.0 + pulse * 2.0, dotRadius + 4.0 + pulse * 2.0);
                }
                p.setPen(QPen(QColor(10, 18, 26, 230), 1.5));
                p.setBrush(dotColor);
                p.drawEllipse(b, dotRadius, dotRadius);
            }
        }
    }

    // Manipulation / creation ghost.
    const VrGhostPreview &ghost = frame.preview.ghost;
    if (ghost.active)
    {
        const double ghostPulse = frame.timeSeconds > 0.0
                ? 0.5 + 0.5 * qSin(frame.timeSeconds * 5.0) : 0.0;
        const QColor ghostColor(ghost.color.red(), ghost.color.green(), ghost.color.blue(),
                                int(190 + 35 * ghostPulse));
        QPen ghostPen(ghostColor, 2.0, Qt::DashLine);
        if (frame.timeSeconds > 0.0)
            ghostPen.setDashOffset(-frame.timeSeconds * 24.0);
        p.setPen(ghostPen);
        p.setBrush(QColor(ghostColor.red(), ghostColor.green(), ghostColor.blue(),
                          int(35 + 14 * ghostPulse)));
        if (ghost.isTruss)
        {
            const double halfLen = qMax(0.2, ghost.length * 0.5);
            const QVector3D a = ghost.pos - ghost.rot.rotatedVector(QVector3D(halfLen, 0, 0));
            const QVector3D b = ghost.pos + ghost.rot.rotatedVector(QVector3D(halfLen, 0, 0));
            const QPointF pa = projectOrClamp(proj, a);
            const QPointF pb = projectOrClamp(proj, b);
            QPen thickPen(ghostColor, 4.0 + ghostPulse * 0.6, Qt::DashLine);
            if (frame.timeSeconds > 0.0)
                thickPen.setDashOffset(-frame.timeSeconds * 24.0);
            p.setPen(thickPen);
            p.drawLine(pa, pb);
            QPen thinPen(ghostColor, 1.5, Qt::DashLine);
            if (frame.timeSeconds > 0.0)
                thinPen.setDashOffset(-frame.timeSeconds * 24.0);
            p.setPen(thinPen);
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(projectOrClamp(proj, ghost.pos), 8.0 + ghostPulse * 1.0,
                          8.0 + ghostPulse * 1.0);
        }
        else if (ghost.isScreen)
        {
            const float halfW = qMax(0.1f, ghost.size.x() * 0.5f);
            const float halfH = qMax(0.1f, ghost.size.z() * 0.5f);
            const QVector3D corners[4] = {
                ghost.pos + ghost.rot.rotatedVector(QVector3D(-halfW, 0, halfH)),
                ghost.pos + ghost.rot.rotatedVector(QVector3D(halfW, 0, halfH)),
                ghost.pos + ghost.rot.rotatedVector(QVector3D(halfW, 0, -halfH)),
                ghost.pos + ghost.rot.rotatedVector(QVector3D(-halfW, 0, -halfH))
            };
            QPolygonF poly;
            for (int i = 0; i < 4; ++i)
                poly << projectOrClamp(proj, corners[i]);
            QPen screenGhostPen(ghostColor, 2.2, Qt::DashLine);
            if (frame.timeSeconds > 0.0)
                screenGhostPen.setDashOffset(-frame.timeSeconds * 24.0);
            p.setPen(screenGhostPen);
            p.setBrush(QColor(ghostColor.red(), ghostColor.green(), ghostColor.blue(),
                              int(35 + 14 * ghostPulse)));
            p.drawPolygon(poly);
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(projectOrClamp(proj, ghost.pos), 8.0 + ghostPulse * 1.0,
                          8.0 + ghostPulse * 1.0);
        }
        else
        {
            const double r = qMax(0.06, double(qMax(ghost.size.x(), qMax(ghost.size.y(), ghost.size.z()))) * 0.5);
            const QPointF centerPoint = projectOrClamp(proj, ghost.pos);
            p.drawEllipse(centerPoint, 14, 14);
            p.setPen(QPen(ghostColor, 1.5, Qt::DashLine));
            p.drawLine(centerPoint,
                       projectOrClamp(proj, ghost.pos + QVector3D(0, 0, float(r))));
            const QVector3D forward = ghost.rot.rotatedVector(QVector3D(0, 1, 0)).normalized();
            p.drawLine(centerPoint,
                       projectOrClamp(proj, ghost.pos + forward * float(r * 1.4)));
        }
    }

    p.end();
}

} // namespace vr
} // namespace preview3d
