/*
  Q Light Controller Plus
  scenegeometry.cpp
*/

#include <QtMath>
#include <cstring>

#include "scenegeometry.h"
#include "preview3dsceneframe.h"

namespace SceneGeometry
{

QVector4D srgbToLinear(const QColor &c, float alpha)
{
    auto lin = [](float v) {
        v = qBound(0.0f, v, 1.0f);
        return (v <= 0.04045f) ? (v / 12.92f) : float(qPow((v + 0.055f) / 1.055f, 2.4f));
    };
    const QColor color = c.isValid() ? c : QColor(220, 220, 220);
    return QVector4D(lin(float(color.redF())), lin(float(color.greenF())),
                     lin(float(color.blueF())), alpha);
}

void appendVert(std::vector<P3DVertex> &out, const QVector3D &p,
                const QVector3D &n, const QVector4D &color,
                const QVector2D &uv, const QVector4D &material, float envMask)
{
    P3DVertex v{};
    v.pos[0] = p.x(); v.pos[1] = p.y(); v.pos[2] = p.z();
    v.normal[0] = n.x(); v.normal[1] = n.y(); v.normal[2] = n.z();
    v.color[0] = color.x(); v.color[1] = color.y(); v.color[2] = color.z(); v.color[3] = color.w();
    v.uv[0] = uv.x(); v.uv[1] = uv.y();
    v.material[0] = material.x(); v.material[1] = material.y();
    v.material[2] = material.z(); v.material[3] = material.w();
    v.envMask = envMask;
    out.push_back(v);
}

bool environmentActive(const Preview3DSceneFrame &frame)
{
    return frame.environment.mode == preview3d::EnvironmentMode::Imported &&
           !frame.environmentAsset.isNull() && frame.environmentAsset->isValid();
}

bool hasRoom(const Preview3DSceneFrame &frame)
{
    return frame.roomX1 > frame.roomX0 && frame.roomY1 > frame.roomY0 && frame.zTop > frame.zFloor;
}

namespace
{

/** For everything since from. Parts that shine keep theirs. */
void setMaterial(std::vector<P3DVertex> &out, size_t from, float metallic, float roughness)
{
    for (size_t i = from; i < out.size(); ++i)
    {
        out[i].material[1] = metallic;
        out[i].material[2] = roughness;
    }
}

void setShine(std::vector<P3DVertex> &out, size_t from, float brightness)
{
    for (size_t i = from; i < out.size(); ++i)
        if (out[i].color[3] < 0.5f)
            out[i].uv[0] = brightness;
}

void appendTriangle(std::vector<P3DVertex> &out, const QVector3D &a, const QVector3D &b,
                    const QVector3D &c, const QVector3D &n, const QVector4D &color,
                    float envMask = 0.0f)
{
    appendVert(out, a, n, color, QVector2D(), QVector4D(-1.0f, 0.0f, 0.6f, 0.0f), envMask);
    appendVert(out, b, n, color, QVector2D(), QVector4D(-1.0f, 0.0f, 0.6f, 0.0f), envMask);
    appendVert(out, c, n, color, QVector2D(), QVector4D(-1.0f, 0.0f, 0.6f, 0.0f), envMask);
}

void appendQuad(std::vector<P3DVertex> &out, const QVector3D &p0, const QVector3D &p1,
                const QVector3D &p2, const QVector3D &p3, const QVector3D &n,
                const QVector4D &color, float envMask = 0.0f)
{
    appendTriangle(out, p0, p1, p2, n, color, envMask);
    appendTriangle(out, p0, p2, p3, n, color, envMask);
}

void appendBox(std::vector<P3DVertex> &out, const QVector3D &center,
               const QQuaternion &rot, const QVector3D &size,
               const QVector4D &color, bool inward = false)
{
    const QVector3D h = size * 0.5f;
    const QVector3D local[8] = {
        QVector3D(-h.x(), -h.y(), -h.z()), QVector3D(h.x(), -h.y(), -h.z()),
        QVector3D(h.x(), h.y(), -h.z()), QVector3D(-h.x(), h.y(), -h.z()),
        QVector3D(-h.x(), -h.y(), h.z()), QVector3D(h.x(), -h.y(), h.z()),
        QVector3D(h.x(), h.y(), h.z()), QVector3D(-h.x(), h.y(), h.z())
    };
    QVector3D v[8];
    for (int i = 0; i < 8; ++i)
        v[i] = center + rot.rotatedVector(local[i]);

    auto face = [&](int a, int b, int c, int d, const QVector3D &localNormal)
    {
        QVector3D n = rot.rotatedVector(localNormal).normalized();
        if (inward)
            n = -n;
        if (inward)
            appendQuad(out, v[a], v[d], v[c], v[b], n, color);
        else
            appendQuad(out, v[a], v[b], v[c], v[d], n, color);
    };
    face(0, 3, 2, 1, QVector3D(0, 0, -1));
    face(4, 5, 6, 7, QVector3D(0, 0, 1));
    face(0, 1, 5, 4, QVector3D(0, -1, 0));
    face(3, 7, 6, 2, QVector3D(0, 1, 0));
    face(0, 4, 7, 3, QVector3D(-1, 0, 0));
    face(1, 2, 6, 5, QVector3D(1, 0, 0));
}

void appendCylinder(std::vector<P3DVertex> &out, const QVector3D &center,
                    const QQuaternion &rot, double radius, double length,
                    const QVector4D &color, int segs = 12)
{
    const double half = length * 0.5;
    for (int i = 0; i < segs; ++i)
    {
        const double a0 = 2.0 * M_PI * i / segs;
        const double a1 = 2.0 * M_PI * (i + 1) / segs;
        const QVector3D n0(float(qCos(a0)), 0.0f, float(qSin(a0)));
        const QVector3D n1(float(qCos(a1)), 0.0f, float(qSin(a1)));
        const QVector3D p0 = rot.rotatedVector(QVector3D(float(qCos(a0) * radius), float(-half),
                                                         float(qSin(a0) * radius)));
        const QVector3D p1 = rot.rotatedVector(QVector3D(float(qCos(a1) * radius), float(-half),
                                                         float(qSin(a1) * radius)));
        const QVector3D p2 = rot.rotatedVector(QVector3D(float(qCos(a1) * radius), float(half),
                                                         float(qSin(a1) * radius)));
        const QVector3D p3 = rot.rotatedVector(QVector3D(float(qCos(a0) * radius), float(half),
                                                         float(qSin(a0) * radius)));
        const QVector3D wn0 = rot.rotatedVector(n0).normalized();
        const QVector3D wn1 = rot.rotatedVector(n1).normalized();
        appendVert(out, center + p0, wn0, color);
        appendVert(out, center + p1, wn1, color);
        appendVert(out, center + p2, wn1, color);
        appendVert(out, center + p0, wn0, color);
        appendVert(out, center + p2, wn1, color);
        appendVert(out, center + p3, wn0, color);
    }
    const QVector3D up = rot.rotatedVector(QVector3D(0, 1, 0)).normalized();
    const QVector3D down = -up;
    for (int i = 0; i < segs; ++i)
    {
        const double a0 = 2.0 * M_PI * i / segs;
        const double a1 = 2.0 * M_PI * (i + 1) / segs;
        const QVector3D o0 = rot.rotatedVector(QVector3D(float(qCos(a0) * radius), float(half),
                                                         float(qSin(a0) * radius)));
        const QVector3D o1 = rot.rotatedVector(QVector3D(float(qCos(a1) * radius), float(half),
                                                         float(qSin(a1) * radius)));
        appendTriangle(out, center + up * float(half), center + o0, center + o1, up, color);
        const QVector3D d0 = rot.rotatedVector(QVector3D(float(qCos(a0) * radius), float(-half),
                                                         float(qSin(a0) * radius)));
        const QVector3D d1 = rot.rotatedVector(QVector3D(float(qCos(a1) * radius), float(-half),
                                                         float(qSin(a1) * radius)));
        appendTriangle(out, center + down * float(half), center + d1, center + d0, down, color);
    }
}

void appendCone(std::vector<P3DVertex> &out, const QVector3D &origin,
                const QQuaternion &rotation, double beamDeg, double length,
                const QVector4D &color, int segs = 20)
{
    const double halfAngle = qDegreesToRadians(qBound(0.5, beamDeg, 170.0) * 0.5);
    const double radius = qTan(halfAngle) * length;
    const QVector3D dir = rotation.rotatedVector(QVector3D(0, 1, 0)).normalized();
    QVector3D right = QVector3D::crossProduct(dir, QVector3D(0, 0, 1));
    if (right.lengthSquared() < 1e-6f)
        right = QVector3D(1, 0, 0);
    right.normalize();
    const QVector3D up = QVector3D::crossProduct(right, dir).normalized();
    const QVector3D endCenter = origin + dir * float(length);
    for (int i = 0; i < segs; ++i)
    {
        const double a0 = 2.0 * M_PI * i / segs;
        const double a1 = 2.0 * M_PI * (i + 1) / segs;
        const QVector3D n0 = (right * float(qCos(a0)) + up * float(qSin(a0)));
        const QVector3D n1 = (right * float(qCos(a1)) + up * float(qSin(a1)));
        const QVector3D p0 = endCenter + n0 * float(radius);
        const QVector3D p1 = endCenter + n1 * float(radius);
        appendVert(out, origin, n0, color);
        appendVert(out, p0, n0, color);
        appendVert(out, p1, n1, color);
        appendVert(out, origin, n1, color);
        appendVert(out, p1, n1, color);
        appendVert(out, p0, n0, color);
    }
}

void appendMolletonCurtain(std::vector<P3DVertex> &out,
                           const Preview3DMolletonSurfaceSnapshot &surface)
{
    if (!surface.enabled || surface.width < 0.05 || surface.height < 0.05)
        return;
    const QVector3D tangent = surface.tangent.normalized();
    QVector3D normal = surface.normal.normalized();
    if (normal.lengthSquared() < 1e-6f)
        normal = QVector3D::crossProduct(QVector3D(0, 0, 1), tangent).normalized();
    const QVector3D base(surface.center.x(), surface.center.y(), 0.0f);
    const float width = float(surface.width);
    const float bottomZ = float(surface.bottomZ);
    const float topZ = float(surface.topZ);
    const int cols = qBound(16, int(qRound(double(width) / 0.11)), 80);
    const int rows = qBound(4, int(qRound(surface.height / 0.35)), 12);
    const double folds = qMax(2.0, double(width) / 0.48);
    const double phase = double(int(surface.side)) * 1.7 + 0.4;
    const float amplitude = 0.016f;

    auto pointAt = [&](double u, double v, QVector3D &pos) {
        const double k = 2.0 * M_PI * folds * (u - 0.5) + phase;
        const float envelope = float(0.55 + 0.45 * (1.0 - v));
        const double wave = 0.68 * qSin(k) + 0.22 * qSin(2.0 * k + 0.7) +
                0.10 * qSin(3.0 * k + 1.6);
        const double sway = 0.06 * qSin(2.0 * M_PI * (u - 0.5) + 0.8 +
                                         1.5 * (1.0 - v));
        const float depth = amplitude * envelope * float(wave + sway);
        const float hem = float(0.004 * qSin(k * 0.5 + phase * 0.7) +
                                0.002 * qSin(k * 1.3 + 2.0));
        const float bottom = bottomZ + hem;
        const float z = bottom + (topZ - bottom) * float(v);
        pos = base + tangent * float((u - 0.5) * double(width)) +
                normal * depth;
        pos.setZ(z);
    };

    const int stride = cols + 1;
    std::vector<QVector3D> pts(size_t(stride * (rows + 1)));
    std::vector<QVector3D> nrm(size_t(stride * (rows + 1)));
    for (int j = 0; j <= rows; ++j)
    {
        const double v = double(j) / double(rows);
        for (int i = 0; i <= cols; ++i)
        {
            const double u = double(i) / double(cols);
            QVector3D p;
            pointAt(u, v, p);
            QVector3D pu0, pu1, pv0, pv1;
            pointAt(u - 0.002, v, pu0);
            pointAt(u + 0.002, v, pu1);
            pointAt(u, v - 0.004, pv0);
            pointAt(u, v + 0.004, pv1);
            QVector3D du = (pu1 - pu0).normalized();
            QVector3D dv = (pv1 - pv0).normalized();
            QVector3D n = QVector3D::crossProduct(du, dv);
            if (n.lengthSquared() < 1e-8f)
                n = normal;
            else
                n.normalize();
            const int index = j * stride + i;
            pts[size_t(index)] = p;
            nrm[size_t(index)] = n;
        }
    }

    const QVector4D cloth = srgbToLinear(QColor(16, 17, 20));
    for (int j = 0; j < rows; ++j)
    {
        for (int i = 0; i < cols; ++i)
        {
            const int a = j * stride + i;
            const int b = a + 1;
            const int c = b + stride;
            const int d = a + stride;
            appendVert(out, pts[size_t(a)], nrm[size_t(a)], cloth,
                       QVector2D(), QVector4D(-1.0f, 0.0f, 0.6f, 0.0f), 3.0f);
            appendVert(out, pts[size_t(b)], nrm[size_t(b)], cloth,
                       QVector2D(), QVector4D(-1.0f, 0.0f, 0.6f, 0.0f), 3.0f);
            appendVert(out, pts[size_t(c)], nrm[size_t(c)], cloth,
                       QVector2D(), QVector4D(-1.0f, 0.0f, 0.6f, 0.0f), 3.0f);
            appendVert(out, pts[size_t(a)], nrm[size_t(a)], cloth,
                       QVector2D(), QVector4D(-1.0f, 0.0f, 0.6f, 0.0f), 3.0f);
            appendVert(out, pts[size_t(c)], nrm[size_t(c)], cloth,
                       QVector2D(), QVector4D(-1.0f, 0.0f, 0.6f, 0.0f), 3.0f);
            appendVert(out, pts[size_t(d)], nrm[size_t(d)], cloth,
                       QVector2D(), QVector4D(-1.0f, 0.0f, 0.6f, 0.0f), 3.0f);
        }
    }
}
QQuaternion fixtureRot(const FixtureInstance &fi)
{
    return QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), fi.yaw)
         * QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), fi.pitch);
}

QColor fixtureColor(const FixtureInstance &fi)
{
    return fi.live ? fi.liveColor : fi.color;
}

preview3d::RoomBounds roomFromFrame(const Preview3DSceneFrame &frame)
{
    preview3d::RoomBounds room;
    room.minX = frame.roomX0;
    room.maxX = frame.roomX1;
    room.minY = frame.roomY0;
    room.maxY = frame.roomY1;
    room.minZ = frame.zFloor;
    room.maxZ = frame.zTop;
    room.stageX = frame.stageX;
    room.stageY = frame.stageY;
    return room;
}

quint64 hashCombine(quint64 h, quint64 v)
{
    h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
    return h;
}

quint64 hashFloat(quint64 h, float v)
{
    quint32 bits = 0;
    memcpy(&bits, &v, sizeof(bits));
    return hashCombine(h, bits);
}

} // namespace

void buildStatic(const Preview3DSceneFrame &frame, const QVector<int> &materialTexture,
                 std::vector<P3DVertex> &out, std::vector<P3DVertex> &blended, int &environmentTriangles)
{
    out.clear();
    blended.clear();
    environmentTriangles = 0;
    const bool envActive = environmentActive(frame);
    const bool fadeEnvironment = frame.environmentOpacity < 0.9995;
    const bool envInBlend = fadeEnvironment && (envActive || (frame.roomX1 > frame.roomX0 &&
            frame.roomY1 > frame.roomY0 && frame.zTop > frame.zFloor));
    std::vector<P3DVertex> *envTarget = envInBlend ? &blended : &out;
    if (!envActive && frame.roomX1 > frame.roomX0 && frame.roomY1 > frame.roomY0 &&
        frame.zTop > frame.zFloor)
    {
        // All faces reach a little past the corners, otherwise single pixels
        // of the background shine through the seams.
        const float over = 0.05f;
        const float z = float(frame.zFloor);
        appendQuad(*envTarget, QVector3D(float(frame.roomX0) - over, float(frame.roomY0) - over, z),
                   QVector3D(float(frame.roomX1) + over, float(frame.roomY0) - over, z),
                   QVector3D(float(frame.roomX1) + over, float(frame.roomY1) + over, z),
                   QVector3D(float(frame.roomX0) - over, float(frame.roomY1) + over, z),
                   QVector3D(0, 0, 1), srgbToLinear(QColor(54, 57, 62)), RoomFloor);
        // The walls and the ceiling are invisible, only light on them shows.
        const float x0 = float(frame.roomX0), x1 = float(frame.roomX1);
        const float y0 = float(frame.roomY0), y1 = float(frame.roomY1);
        const float z0 = float(frame.zFloor), z1 = float(frame.zTop);
        const QVector4D wall = srgbToLinear(QColor(106, 108, 112));
        const float xa = x0 - over, xb = x1 + over, ya = y0 - over, yb = y1 + over;
        const float za = z0 - over, zb = z1 + over;
        appendQuad(*envTarget, QVector3D(xa, y1, za), QVector3D(xb, y1, za),
                   QVector3D(xb, y1, zb), QVector3D(xa, y1, zb),
                   QVector3D(0, -1, 0), wall, LightWall);
        appendQuad(*envTarget, QVector3D(xa, y0, za), QVector3D(xb, y0, za),
                   QVector3D(xb, y0, zb), QVector3D(xa, y0, zb),
                   QVector3D(0, 1, 0), wall, LightWall);
        appendQuad(*envTarget, QVector3D(x0, ya, za), QVector3D(x0, yb, za),
                   QVector3D(x0, yb, zb), QVector3D(x0, ya, zb),
                   QVector3D(1, 0, 0), wall, LightWall);
        appendQuad(*envTarget, QVector3D(x1, ya, za), QVector3D(x1, yb, za),
                   QVector3D(x1, yb, zb), QVector3D(x1, ya, zb),
                   QVector3D(-1, 0, 0), wall, LightWall);
        appendQuad(*envTarget, QVector3D(xa, ya, z1), QVector3D(xb, ya, z1),
                   QVector3D(xb, yb, z1), QVector3D(xa, yb, z1),
                   QVector3D(0, 0, -1), wall, LightWall);
    }
    if (frame.stageX > 0.0 && frame.stageY > 0.0)
    {
        // Grey decks (the shader draws their joints) with a dark skirt around them.
        const float bottom = float(qMin(frame.zFloor, -0.05));
        const float x = float(frame.stageX), y = float(frame.stageY);
        appendQuad(out, QVector3D(0, 0, 0), QVector3D(x, 0, 0), QVector3D(x, y, 0), QVector3D(0, y, 0),
                   QVector3D(0, 0, 1), srgbToLinear(QColor(96, 97, 99)), Stage);
        const float rim = qMax(bottom, -0.09f);
        auto band = [&](float inset, float top, float low, const QColor &color, float roughness)
        {
            const size_t from = out.size();
            const QVector4D c = srgbToLinear(color);
            const float x0 = inset, y0 = inset, x1 = x - inset, y1 = y - inset;
            appendQuad(out, QVector3D(x0, y0, low), QVector3D(x1, y0, low), QVector3D(x1, y0, top),
                       QVector3D(x0, y0, top), QVector3D(0, -1, 0), c);
            appendQuad(out, QVector3D(x1, y1, low), QVector3D(x0, y1, low), QVector3D(x0, y1, top),
                       QVector3D(x1, y1, top), QVector3D(0, 1, 0), c);
            appendQuad(out, QVector3D(x0, y1, low), QVector3D(x0, y0, low), QVector3D(x0, y0, top),
                       QVector3D(x0, y1, top), QVector3D(-1, 0, 0), c);
            appendQuad(out, QVector3D(x1, y0, low), QVector3D(x1, y1, low), QVector3D(x1, y1, top),
                       QVector3D(x1, y0, top), QVector3D(1, 0, 0), c);
            setMaterial(out, from, roughness > 0.5f ? 0.0f : 0.7f, roughness);
        };
        band(0.0f, 0.0f, rim, QColor(150, 152, 156), 0.42f);
        if (rim > bottom + 0.01f)
            band(0.03f, rim, bottom, QColor(38, 39, 42), 0.95f);
    }
    const size_t metalFrom = out.size();
    for (const Preview3DTrussSegmentSnapshot &seg : frame.trussSegments)
    {
        const QVector3D delta = seg.b - seg.a;
        const float len = delta.length();
        if (len < 1e-4f)
            continue;
        const QVector3D dir = delta / len;
        QQuaternion rot = QQuaternion::rotationTo(QVector3D(0, 1, 0), dir);
        const QVector4D color = srgbToLinear(seg.color.darker(seg.chord ? 100 : 130));
        appendCylinder(out, (seg.a + seg.b) * 0.5f, rot, qMax(0.008, seg.radius),
                       len, color, 8);
    }
    for (const Preview3DTrussConnectorSnapshot &connector : frame.trussConnectors)
    {
        const QVector3D dir = connector.direction.normalized();
        const QVector4D color = srgbToLinear(connector.color);
        if (connector.width > 0.001 && connector.height > 0.001)
        {
            QQuaternion rot = connector.rotation;
            if (QVector3D::dotProduct(rot.rotatedVector(QVector3D(1, 0, 0)), dir) < 0.95f)
                rot = QQuaternion::rotationTo(QVector3D(1, 0, 0), dir);
            appendBox(out, connector.pos, rot,
                      QVector3D(float(connector.length), float(connector.width),
                                float(connector.height)), color);
        }
        else
        {
            const QQuaternion rot = QQuaternion::rotationTo(QVector3D(0, 1, 0), dir);
            appendCylinder(out, connector.pos, rot, connector.radius,
                           connector.length, color, 12);
        }
    }
    setMaterial(out, metalFrom, 0.75f, 0.38f);     // aluminium
    for (const Preview3DMolletonSurfaceSnapshot &surface : frame.molletonSurfaces)
        appendMolletonCurtain(out, surface);
    const size_t propsFrom = out.size();
    for (const Preview3DPropSnapshot &prop : frame.props)
    {
        if (prop.cylinder)
            appendCylinder(out, prop.pos, prop.rotation, prop.size.x() * 0.5, prop.size.y(),
                           srgbToLinear(prop.color), 14);
        else
            appendBox(out, prop.pos, prop.rotation, prop.size, srgbToLinear(prop.color));
    }

    setMaterial(out, propsFrom, 0.0f, 0.5f);

    if (!envActive)
        return;
    const preview3d::ImportedModel &model = frame.environmentAsset->model;
    const preview3d::RoomBounds room = roomFromFrame(frame);
    const QVector<int> &matTexture = materialTexture;
    for (const preview3d::ImportedMeshPart &part : model.parts)
    {
        preview3d::ImportedMaterial mat;
        if (part.materialIndex >= 0 && part.materialIndex < model.materials.size())
            mat = model.materials.at(part.materialIndex);
        const bool seeThrough = (mat.alphaMode == preview3d::ImportedMaterial::AlphaMode::Blend);
        std::vector<P3DVertex> &target = (seeThrough || envInBlend) ? blended : out;
        const QVector<quint32> *indices = &part.indices;
        if (frame.environmentLod >= 2 && !part.lod2Indices.isEmpty())
            indices = &part.lod2Indices;
        else if (frame.environmentLod >= 1 && !part.lod1Indices.isEmpty())
            indices = &part.lod1Indices;
        const int texIndex = (part.materialIndex >= 0 && part.materialIndex < matTexture.size())
                ? matTexture.at(part.materialIndex) : -1;
        double alphaCode = 0.0;
        if (seeThrough)
            alphaCode = -1.0;
        else if (mat.alphaMode == preview3d::ImportedMaterial::AlphaMode::Mask)
            alphaCode = qBound(0.001, mat.alphaCutoff > 0.0 ? mat.alphaCutoff : 0.5, 1.0);
        const QVector4D materialVec(float(texIndex), float(mat.metallic),
                                    float(qBound(0.05, mat.roughness, 1.0)), float(alphaCode));
        const QVector4D color = srgbToLinear(mat.baseColor, float(mat.baseColor.alphaF()));
        const bool hasNormals = part.normals.size() == part.positions.size();
        const bool hasUvs = part.texCoords.size() == part.positions.size();
        for (int i = 0; i + 2 < indices->size(); i += 3)
        {
            const int ia = int(indices->at(i));
            const int ib = int(indices->at(i + 1));
            const int ic = int(indices->at(i + 2));
            if (ia >= part.positions.size() || ib >= part.positions.size() ||
                ic >= part.positions.size())
                continue;
            const QVector3D la = part.positions.at(ia);
            const QVector3D lb = part.positions.at(ib);
            const QVector3D lc = part.positions.at(ic);
            const QVector3D faceNormal = QVector3D::crossProduct(lb - la, lc - la);
            if (!qIsFinite(faceNormal.x()) || faceNormal.lengthSquared() < 1e-12f)
                continue;
            const QVector3D worldA = model.worldPoint(frame.environment, room, la);
            const QVector3D worldB = model.worldPoint(frame.environment, room, lb);
            const QVector3D worldC = model.worldPoint(frame.environment, room, lc);
            const int idx[3] = { ia, ib, ic };
            const QVector3D worldPos[3] = { worldA, worldB, worldC };
            for (int k = 0; k < 3; ++k)
            {
                const int vi = idx[k];
                const QVector3D localNormal = hasNormals
                        ? part.normals.at(vi) : faceNormal.normalized();
                const QVector3D worldNormal = hasNormals
                        ? model.worldNormal(frame.environment, localNormal)
                        : [&]() {
                            QVector3D n = QVector3D::crossProduct(worldB - worldA, worldC - worldA);
                            return n.lengthSquared() > 1e-12f
                                    ? n.normalized() : QVector3D(0, 0, 1);
                          }();
                const QVector2D uv = hasUvs ? part.texCoords.at(vi) : QVector2D();
                appendVert(target, worldPos[k], worldNormal, color, uv, materialVec, 1.0f);
            }
            ++environmentTriangles;
        }
    }
}

void buildFixtures(const Preview3DSceneFrame &frame, std::vector<P3DVertex> &out)
{
    out.clear();
    const QVector4D shell = srgbToLinear(QColor(46, 47, 51));
    const QVector4D metal = srgbToLinear(QColor(78, 82, 89));
    for (const FixtureInstance &fi : frame.fixtures)
    {
        if (!fi.visible)
            continue;
        const QVector3D pos = fi.pos;
        const QVector3D size(qMax(0.05f, fi.size.x()), qMax(0.05f, fi.size.y()),
                             qMax(0.05f, fi.size.z()));
        const QQuaternion rot = fixtureRot(fi);
        const bool live = fi.live;
        const double inten = live ? fi.liveIntensity : 1.0;
        const QColor baseColor = fixtureColor(fi);
        // Emissive lenses only when actually emitting: live output in operate
        // or Design live preview, or the explicit static beam preview.
        const bool lensLit = live
                ? (fi.model == FixtureModel::Smoke
                   ? fi.lightIntensity > 0.02 : inten > 0.02)
                : frame.beamPreview;
        const QVector4D lens = lensLit
                ? srgbToLinear(baseColor, 0.2f)
                : srgbToLinear(QColor(10, 10, 12));
        const size_t from = out.size();
        // brightness of whatever shines in this fixture, set at the end
        float shine = float(3.0 + 13.0 * qBound(0.0, fi.model == FixtureModel::Smoke && live
                                                      ? fi.lightIntensity : inten, 1.0));
        const double yHalf = size.y() * 0.5;

        switch (fi.model)
        {
        case FixtureModel::Dimmer:
            appendBox(out, pos, rot, size, shell);
            appendBox(out, pos + rot.rotatedVector(QVector3D(0, yHalf + 0.004f, 0)),
                      rot, QVector3D(size.x() * 0.8f, 0.01f, size.z() * 0.65f),
                      srgbToLinear(QColor(25, 26, 30)));
            break;
        case FixtureModel::Lamp:
        {
            const double radius = qMax(0.05, qMax(size.x(), size.z()) * 0.5);
            const double len = qMax(double(size.y()), radius * 1.3);
            appendCylinder(out, pos, rot, radius, len, shell, 14);
            appendCylinder(out, pos + rot.rotatedVector(QVector3D(0, float(len * 0.5 + 0.02), 0)),
                           rot, radius * 0.8, 0.02, lens, 14);
            break;
        }
        case FixtureModel::Bar:
        {
            appendBox(out, pos, rot, size, shell);
            const int cols = qMax(1, fi.ledCols);
            const int rows = qMax(1, fi.ledRows);
            const double dx = size.x() / cols;
            const double dz = size.z() / rows;
            int drawn = 0;
            for (int r = 0; r < rows && drawn < 32; ++r)
            {
                for (int c = 0; c < cols && drawn < 32; ++c, ++drawn)
                {
                    const QVector3D local(-size.x() * 0.5f + float(dx * (c + 0.5)),
                                          float(yHalf + 0.006),
                                          -size.z() * 0.5f + float(dz * (r + 0.5)));
                    QColor pc = baseColor;
                    double headInten = inten;
                    const int idx = r * cols + c;
                    if (live && !fi.liveHeads.isEmpty())
                    {
                        pc = fi.liveHeads.at(idx % fi.liveHeads.size());
                        if (idx < fi.liveHeadIntensity.size())
                            headInten = fi.liveHeadIntensity.at(idx);
                    }
                    const bool headLit = live ? (headInten > 0.02) : frame.beamPreview;
                    const QVector4D lc = headLit
                            ? srgbToLinear(pc, 0.2f) : srgbToLinear(QColor(10, 10, 12));
                    const size_t led = out.size();
                    appendBox(out, pos + rot.rotatedVector(local), rot,
                              QVector3D(qMax(0.012f, float(qMin(dx, dz) * 0.7)),
                                        0.008f,
                                        qMax(0.012f, float(qMin(dx, dz) * 0.7))), lc);
                    setShine(out, led, float(2.0 + 9.0 * qBound(0.0, headInten, 1.0)));
                }
            }
            if (fi.hasWhiteBar)
            {
                const bool barLit = live ? (fi.whiteBarIntensity > 0.02)
                                         : frame.beamPreview;
                const QVector4D barColor = barLit
                        ? srgbToLinear(fi.whiteBarColor, 0.2f)
                        : srgbToLinear(QColor(10, 10, 12));
                appendBox(out, pos + rot.rotatedVector(QVector3D(0.0f, yHalf + 0.01f, 0.0f)),
                          rot, QVector3D(size.x() * 0.9f, 0.012f,
                                         qMax(0.012f, size.z() * 0.12f)), barColor);
            }
            break;
        }
        case FixtureModel::Derby:
        {
            const double radius = qMax(0.05, qMax(size.x(), size.y()) * 0.42);
            appendCylinder(out, pos + rot.rotatedVector(QVector3D(0, 0, -size.z() * 0.3f)),
                           rot, radius, qMax(0.04, size.z() * 0.35), shell, 14);
            appendCylinder(out, pos + rot.rotatedVector(QVector3D(0, 0, size.z() * 0.15f)),
                           rot, radius * 0.8, qMax(0.04, size.z() * 0.3), lens, 14);
            break;
        }
        case FixtureModel::MovingHead:
        {
            appendBox(out, pos + QVector3D(0, 0, size.z() * 0.42f), QQuaternion(),
                      QVector3D(size.x() * 0.85f, size.y() * 0.7f, size.z() * 0.16f), shell);
            appendBox(out, pos + QVector3D(0, 0, size.z() * 0.28f), QQuaternion(),
                      QVector3D(size.x() * 0.3f, size.y() * 0.4f, size.z() * 0.25f), metal);
            QQuaternion head = rot;
            if (live && fi.liveDirValid)
                head = QQuaternion::rotationTo(QVector3D(0, 1, 0), fi.liveDir.normalized());
            appendCylinder(out, pos + head.rotatedVector(QVector3D(0, 0.05f, 0)), head,
                           qMax(0.05, size.x() * 0.32), size.x() * 0.7, shell, 12);
            appendCylinder(out, pos + head.rotatedVector(QVector3D(0, float(size.x() * 0.36 + 0.05), 0)),
                           head, qMax(0.04, size.x() * 0.24), 0.02, lens, 12);
            break;
        }
        case FixtureModel::Scanner:
        {
            appendBox(out, pos + QVector3D(0, 0, -size.z() * 0.22f), rot,
                      QVector3D(size.x(), size.y(), size.z() * 0.55f), shell);
            QQuaternion head = rot;
            if (live && fi.liveDirValid)
                head = QQuaternion::rotationTo(QVector3D(0, 1, 0), fi.liveDir.normalized());
            appendBox(out, pos + QVector3D(0, 0, size.z() * 0.22f), head,
                      QVector3D(size.x() * 0.6f, size.y() * 0.55f, size.z() * 0.4f), metal);
            appendCylinder(out, pos + QVector3D(0, 0, size.z() * 0.24f)
                           + head.rotatedVector(QVector3D(0, size.y() * 0.3f, 0)),
                           head, qMin(size.x(), size.y()) * 0.16, 0.02, lens, 10);
            break;
        }
        case FixtureModel::Strobe:
        {
            shine = 6.0f;
            appendBox(out, pos, rot, size, shell);
            const QList<Preview3DPropSnapshot> segments = strobeSegments(fi, rot);
            for (const Preview3DPropSnapshot &segment : segments)
                appendBox(out, segment.pos, segment.rotation, segment.size,
                          srgbToLinear(segment.color, segment.color.value() > 60 ? 0.2f : 1.0f));
            if (!segments.isEmpty())
                break;
            appendBox(out, pos + rot.rotatedVector(QVector3D(0, yHalf + 0.006f, 0)),
                      rot, QVector3D(size.x() * 0.85f, 0.01f, size.z() * 0.62f), lens);
            break;
        }
        case FixtureModel::Laser:
            appendBox(out, pos, rot, size, shell);
            appendCylinder(out, pos + rot.rotatedVector(QVector3D(0, yHalf + 0.008f, 0)),
                           rot, qMin(size.x(), size.z()) * 0.16, 0.015, lens, 10);
            break;
        case FixtureModel::Smoke:
            appendBox(out, pos, rot, size, shell);
            appendCylinder(out, pos + rot.rotatedVector(
                               QVector3D(0, yHalf * 0.96f, size.z() * 0.26f)),
                           rot, qMax(0.015, qMin(size.x(), size.z()) * 0.12),
                           size.y() * 0.32, metal, 10);
            if (fi.hasLight)
            {
                const double li = live ? fi.lightIntensity : 1.0;
                const bool lightLit = live ? (li > 0.02) : frame.beamPreview;
                const QVector4D lc = lightLit
                        ? srgbToLinear(live ? fi.lightColor : fi.color, 0.2f)
                        : srgbToLinear(QColor(10, 10, 12));
                appendCylinder(out, pos + rot.rotatedVector(
                                   QVector3D(0, yHalf + 0.01f, size.z() * 0.18f)),
                               rot, qMax(0.015, qMin(size.x(), size.z()) * 0.13), 0.02, lc, 10);
            }
            break;
        default: // Par
        {
            const double radius = qMax(0.05, qMax(size.x(), size.z()) * 0.5);
            const double len = qMax(double(size.y()), radius * 1.1);
            appendCylinder(out, pos, rot, radius, len, shell, 14);
            appendCylinder(out, pos + rot.rotatedVector(QVector3D(0, float(len * 0.5 + 0.02), 0)),
                           rot, radius * 0.82, 0.02, lens, 14);
            appendBox(out, pos - rot.rotatedVector(QVector3D(0, float(len * 0.12), float(radius + 0.022))),
                      rot, QVector3D(size.x() * 0.6f, size.y() * 0.6f, 0.03f), metal);
            break;
        }
        }
        for (size_t v = from; v < out.size(); ++v)
        {
            if (out[v].color[3] < 0.5f)
            {
                if (out[v].uv[0] <= 0.0f)
                    out[v].uv[0] = shine;
            }
            else
            {
                out[v].material[1] = 0.15f;     // powder-coated metal
                out[v].material[2] = 0.45f;
            }
        }
    }
}

void buildLines(const Preview3DSceneFrame &frame, std::vector<P3DVertex> &lines)
{
    lines.clear();
    const bool envActive = environmentActive(frame);
    if (!envActive && frame.showGrid && frame.roomX1 > frame.roomX0 && frame.roomY1 > frame.roomY0)
    {
        const QVector4D gridColor = srgbToLinear(QColor(70, 92, 116), 0.65f);
        const float z = float(frame.zFloor + 0.003);
        const double minX = qCeil(frame.roomX0);
        const double maxX = qFloor(frame.roomX1);
        const double minY = qCeil(frame.roomY0);
        const double maxY = qFloor(frame.roomY1);
        auto line = [&](const QVector3D &a, const QVector3D &b) {
            appendVert(lines, a, QVector3D(0, 0, 1), gridColor, QVector2D(), QVector4D(-1, 0, 0, 0), RoomFloor);
            appendVert(lines, b, QVector3D(0, 0, 1), gridColor, QVector2D(), QVector4D(-1, 0, 0, 0), RoomFloor);
        };
        int guard = 0;
        for (double x = minX; x <= maxX && guard < 256; x += 1.0, ++guard)
            line(QVector3D(float(x), float(frame.roomY0), z),
                 QVector3D(float(x), float(frame.roomY1), z));
        guard = 0;
        for (double y = minY; y <= maxY && guard < 256; y += 1.0, ++guard)
            line(QVector3D(float(frame.roomX0), float(y), z),
                 QVector3D(float(frame.roomX1), float(y), z));
    }
    if (!envActive && frame.roomX1 > frame.roomX0 && frame.roomY1 > frame.roomY0 &&
        frame.zTop > frame.zFloor)
    {
        const QVector4D edgeColor = srgbToLinear(QColor(84, 108, 136), 0.85f);
        const QVector3D c[8] = {
            QVector3D(float(frame.roomX0), float(frame.roomY0), float(frame.zFloor)),
            QVector3D(float(frame.roomX1), float(frame.roomY0), float(frame.zFloor)),
            QVector3D(float(frame.roomX1), float(frame.roomY1), float(frame.zFloor)),
            QVector3D(float(frame.roomX0), float(frame.roomY1), float(frame.zFloor)),
            QVector3D(float(frame.roomX0), float(frame.roomY0), float(frame.zTop)),
            QVector3D(float(frame.roomX1), float(frame.roomY0), float(frame.zTop)),
            QVector3D(float(frame.roomX1), float(frame.roomY1), float(frame.zTop)),
            QVector3D(float(frame.roomX0), float(frame.roomY1), float(frame.zTop))
        };
        static const int edges[12][2] = {
            {0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7}
        };
        for (const auto &e : edges)
        {
            appendVert(lines, c[e[0]], QVector3D(0, 0, 1), edgeColor, QVector2D(), QVector4D(-1, 0, 0, 0), RoomFloor);
            appendVert(lines, c[e[1]], QVector3D(0, 0, 1), edgeColor, QVector2D(), QVector4D(-1, 0, 0, 0), RoomFloor);
        }
    }
}

void buildCones(const Preview3DSceneFrame &frame, std::vector<P3DVertex> &out)
{
    out.clear();
    for (const Preview3DBeamSnapshot &beam : frame.beams)
        appendCone(out, beam.origin, beam.rotation, beam.beamDeg, qMax(0.1, beam.length),
                   srgbToLinear(beam.color, qBound(0.0f, float(beam.alpha) / 255.0f, 1.0f)), 18);
}

quint64 staticSignature(const Preview3DSceneFrame &frame)
{
    const bool envActive = environmentActive(frame);
    quint64 ssig = 0x123456789abcdef0ULL;
    ssig = hashFloat(ssig, float(frame.roomX0));
    ssig = hashFloat(ssig, float(frame.roomX1));
    ssig = hashFloat(ssig, float(frame.roomY0));
    ssig = hashFloat(ssig, float(frame.roomY1));
    ssig = hashFloat(ssig, float(frame.zFloor));
    ssig = hashFloat(ssig, float(frame.zTop));
    ssig = hashFloat(ssig, float(frame.stageX));
    ssig = hashFloat(ssig, float(frame.stageY));
    ssig = hashCombine(ssig, envActive ? 1 : 0);
    ssig = hashCombine(ssig, frame.environmentOpacity < 0.9995 ? 1 : 0);
    if (envActive)
    {
        ssig = hashFloat(ssig, frame.environment.dimensions.x());
        ssig = hashFloat(ssig, frame.environment.dimensions.y());
        ssig = hashFloat(ssig, frame.environment.dimensions.z());
        ssig = hashFloat(ssig, frame.environment.offset.x());
        ssig = hashFloat(ssig, frame.environment.offset.y());
        ssig = hashFloat(ssig, frame.environment.offset.z());
        ssig = hashFloat(ssig, float(frame.environment.yaw));
        ssig = hashCombine(ssig, quint64(frame.environmentLod));
        for (QChar ch : frame.environment.sourceHash)
            ssig = hashCombine(ssig, ch.unicode());
        ssig = hashCombine(ssig, quint64(reinterpret_cast<quintptr>(frame.environmentAsset.data())));
        for (QChar ch : frame.environmentAsset->hash)
            ssig = hashCombine(ssig, ch.unicode());
    }
    ssig = hashCombine(ssig, quint64(frame.trussSegments.size()));
    for (const Preview3DTrussSegmentSnapshot &seg : frame.trussSegments)
    {
        ssig = hashFloat(ssig, seg.a.x()); ssig = hashFloat(ssig, seg.a.y());
        ssig = hashFloat(ssig, seg.a.z()); ssig = hashFloat(ssig, seg.b.x());
        ssig = hashFloat(ssig, seg.b.y()); ssig = hashFloat(ssig, seg.b.z());
        ssig = hashFloat(ssig, float(seg.radius));
        ssig = hashCombine(ssig, quint64(seg.color.rgba()));
        ssig = hashCombine(ssig, seg.chord ? 1 : 0);
    }
    ssig = hashCombine(ssig, quint64(frame.trussConnectors.size()));
    for (const Preview3DTrussConnectorSnapshot &connector : frame.trussConnectors)
    {
        ssig = hashFloat(ssig, connector.pos.x());
        ssig = hashFloat(ssig, connector.pos.y());
        ssig = hashFloat(ssig, connector.pos.z());
        ssig = hashFloat(ssig, connector.direction.x());
        ssig = hashFloat(ssig, connector.direction.y());
        ssig = hashFloat(ssig, connector.direction.z());
        ssig = hashFloat(ssig, connector.rotation.scalar());
        ssig = hashFloat(ssig, connector.rotation.x());
        ssig = hashFloat(ssig, connector.rotation.y());
        ssig = hashFloat(ssig, connector.rotation.z());
        ssig = hashFloat(ssig, connector.radius);
        ssig = hashFloat(ssig, connector.length);
        ssig = hashFloat(ssig, connector.width);
        ssig = hashFloat(ssig, connector.height);
        ssig = hashCombine(ssig, quint64(connector.color.rgba()));
    }
    ssig = hashCombine(ssig, quint64(frame.molletonSurfaces.size()));
    for (const Preview3DMolletonSurfaceSnapshot &surface : frame.molletonSurfaces)
    {
        ssig = hashCombine(ssig, quint64(int(surface.side)));
        ssig = hashFloat(ssig, surface.center.x());
        ssig = hashFloat(ssig, surface.center.y());
        ssig = hashFloat(ssig, surface.center.z());
        ssig = hashFloat(ssig, surface.normal.x());
        ssig = hashFloat(ssig, surface.normal.y());
        ssig = hashFloat(ssig, surface.normal.z());
        ssig = hashFloat(ssig, surface.tangent.x());
        ssig = hashFloat(ssig, surface.tangent.y());
        ssig = hashFloat(ssig, surface.tangent.z());
        ssig = hashFloat(ssig, float(surface.width));
        ssig = hashFloat(ssig, float(surface.height));
        ssig = hashFloat(ssig, float(surface.topZ));
        ssig = hashFloat(ssig, float(surface.bottomZ));
        ssig = hashCombine(ssig, surface.enabled ? 1 : 0);
    }
    ssig = hashCombine(ssig, quint64(frame.props.size()));
    for (const Preview3DPropSnapshot &prop : frame.props)
    {
        ssig = hashFloat(ssig, prop.pos.x()); ssig = hashFloat(ssig, prop.pos.y());
        ssig = hashFloat(ssig, prop.pos.z());
        ssig = hashFloat(ssig, prop.size.x()); ssig = hashFloat(ssig, prop.size.y());
        ssig = hashFloat(ssig, prop.size.z());
        ssig = hashFloat(ssig, prop.rotation.scalar()); ssig = hashFloat(ssig, prop.rotation.x());
        ssig = hashFloat(ssig, prop.rotation.y()); ssig = hashFloat(ssig, prop.rotation.z());
        ssig = hashCombine(ssig, quint64(prop.color.rgba()));
    }
    return ssig;
}

void fixtureSignatures(const Preview3DSceneFrame &frame, quint64 &shape, quint64 &look)
{
    shape = hashCombine(0xfedcba9876543210ULL, quint64(frame.fixtures.size()));
    look = hashCombine(0x0fedcba987654321ULL, frame.beamPreview ? 1 : 0);
    for (const FixtureInstance &fi : frame.fixtures)
    {
        shape = hashCombine(shape, fi.id);
        shape = hashCombine(shape, fi.visible ? 1 : 0);
        shape = hashCombine(shape, quint64(int(fi.model)));
        for (float v : { fi.pos.x(), fi.pos.y(), fi.pos.z(), fi.size.x(), fi.size.y(), fi.size.z(),
                         float(fi.yaw), float(fi.pitch) })
            shape = hashFloat(shape, v);
        // only the heads of these turn
        const bool turns = fi.live && fi.liveDirValid &&
                (fi.model == FixtureModel::MovingHead || fi.model == FixtureModel::Scanner);
        shape = hashCombine(shape, turns ? 1 : 0);
        if (turns)
            for (float v : { fi.liveDir.x(), fi.liveDir.y(), fi.liveDir.z() })
                shape = hashFloat(shape, v);
        shape = hashCombine(shape, quint64(fi.ledCols * 1000 + fi.ledRows));
        shape = hashCombine(shape, (fi.hasWhiteBar ? 1 : 0) + (fi.hasLight ? 2 : 0));

        look = hashCombine(look, fi.color.rgba());
        look = hashCombine(look, fi.live ? 1 : 0);
        look = hashFloat(look, float(fi.liveIntensity));
        look = hashCombine(look, fi.liveColor.rgba());
        look = hashFloat(look, float(fi.lightIntensity));
        look = hashCombine(look, fi.lightColor.rgba());
        for (const QColor &c : fi.liveHeads)
            look = hashCombine(look, c.rgba());
        for (double level : fi.liveHeadIntensity)
            look = hashFloat(look, float(level));
        look = hashFloat(look, float(fi.whiteBarIntensity));
        look = hashCombine(look, fi.whiteBarColor.rgba());
    }
    look = hashCombine(look, shape);
}

// --- lamps ---------------------------------------------------------------

namespace
{

struct Lamp
{
    QVector3D origin;
    QVector3D forward = QVector3D(0, 1, 0);
    QVector3D side = QVector3D(1, 0, 0);
    QVector3D color;
    double intensity = 1.0;
    double beamDeg = 25.0;
    double lens = 0.06;             // radius
    bool sharp = false;             // a spot with a clean edge
    double inFog = 1.0;             // how much of a beam it has
    int gobo = -1;
    double goboTurn = 0.0;
    bool split = false;             // two colours of the wheel at once
    QVector3D second;
    double splitTurn = 0.0;
};

/** One or more LEDs next to each other that shine alike. */
struct LedGroup
{
    QVector3D sum;
    QVector3D color;
    double intensity = 0.0;
    int count = 0;
    QVector3D first, last;
};

void addLamp(std::vector<SceneLight> &out, const Lamp &lamp)
{
    if (lamp.intensity <= 0.001 || lamp.color.lengthSquared() <= 1e-10f)
        return;
    const double half = qBound(0.6, lamp.beamDeg * 0.5, 80.0);
    // Spots have a clean border, washes and LEDs fade out softly.
    const double inner = lamp.sharp ? half * 0.86 : qMax(0.4, half * 0.25);
    double outer = lamp.sharp ? half * 1.06 + 0.15 : half * 1.6 + 4.0;
    outer = qBound(inner + 0.3, outer, 87.0);

    // The same power in a narrower beam is brighter. The exponent keeps thin
    // beams from outshining everything, as the eye or a camera would.
    const double middle = qDegreesToRadians((inner + outer) * 0.5);
    const double solid = 2.0 * M_PI * (1.0 - qCos(middle));
    const double candela = 8.0 * lamp.intensity * qPow(0.149 / qMax(solid, 1e-4), 0.60);

    const QVector3D f = lamp.forward.normalized();
    QVector3D r = lamp.side - f * QVector3D::dotProduct(lamp.side, f);
    if (r.lengthSquared() < 1e-4f)
        r = QVector3D::crossProduct(f, qAbs(f.z()) < 0.9f ? QVector3D(0, 0, 1) : QVector3D(0, 1, 0));
    r.normalize();

    SceneLight l{};
    for (int i = 0; i < 3; ++i)
    {
        l.origin[i] = lamp.origin[i];
        l.direction[i] = f[i];
        l.color[i] = lamp.color[i];
        l.right[i] = r[i];
        l.second[i] = lamp.second[i];
    }
    l.origin[3] = float(qBound(0.01, lamp.lens, 0.6));
    l.direction[3] = float(qDegreesToRadians(outer));
    l.color[3] = float(candela);
    l.cone[0] = float(qCos(qDegreesToRadians(outer)));
    l.cone[1] = float(qCos(qDegreesToRadians(inner)));
    l.cone[2] = float(lamp.gobo);
    l.cone[3] = float(lamp.goboTurn);
    l.right[3] = float(lamp.inFog);
    l.second[3] = lamp.split ? float(lamp.splitTurn) : -100.0f;
    out.push_back(l);
}

} // namespace

std::vector<SceneLight> buildLights(const Preview3DSceneFrame &frame,
                                    const std::function<int(const QString &)> &goboLayer)
{
    std::vector<SceneLight> lights;
    std::vector<std::pair<size_t, size_t>> ranges;      // lamps of one fixture

    for (const FixtureInstance &fi : frame.fixtures)
    {
        // The bulbs on a dimmer rack are not drawn, but they light the room.
        if (!fi.visible || (fi.model == FixtureModel::Dimmer && !fi.live) ||
            (fi.model == FixtureModel::Smoke && !fi.hasLight) || (!fi.live && !frame.beamPreview))
            continue;
        const size_t from = lights.size();
        const QQuaternion rot = fixtureRot(fi);
        const bool head = fi.model == FixtureModel::MovingHead || fi.model == FixtureModel::Scanner;
        const bool chosen = frame.fixtureInteractive && frame.selectedFixture == fi.id;
        const double power = qBound(0.05, double(fi.lightPowerScale), 4.0);
        const QVector3D size(qMax(0.05f, fi.size.x()), qMax(0.05f, fi.size.y()), qMax(0.05f, fi.size.z()));
        QVector3D forward = rot.rotatedVector(QVector3D(0, 1, 0)).normalized();
        if (fi.live && fi.liveDirValid && fi.liveDir.lengthSquared() > 1e-6f)
            forward = fi.liveDir.normalized();

        Lamp lamp;
        lamp.forward = forward;
        lamp.side = rot.rotatedVector(QVector3D(1, 0, 0));
        lamp.beamDeg = fi.beamDeg;
        lamp.sharp = head || fi.model == FixtureModel::Laser;
        lamp.inFog = fi.model == FixtureModel::Dimmer ? 0.02 : 1.0;
        lamp.lens = 0.4 * qMin(size.x(), size.z());
        lamp.origin = fi.pos + forward * float(size.y() * 0.5 + 0.02);
        lamp.intensity = (fi.live ? fi.liveIntensity : 1.0) * power;
        auto paint = [&](const QColor &c) { return srgbToLinear(chosen ? QColor(120, 230, 255) : c).toVector3D(); };
        lamp.color = paint(fixtureColor(fi));

        if (head)
        {
            // where buildFixtures puts the lens
            lamp.lens = qMax(0.03, size.x() * 0.22);
            if (fi.model == FixtureModel::MovingHead)
                lamp.origin = fi.pos + forward * float(size.x() * 0.36 + 0.07);
            else
                lamp.origin = fi.pos + QVector3D(0, 0, size.z() * 0.24f) + forward * float(size.y() * 0.3 + 0.03);
        }
        if (fi.live && !chosen)
        {
            if (goboLayer)
                lamp.gobo = goboLayer(fi.liveGobo);
            lamp.goboTurn = fi.liveGoboRotation;
            if (lamp.gobo >= 0)
                lamp.sharp = true;
            const int colors = fi.liveBeamColors.size();
            if (colors > 0)
            {
                const double at = (fi.liveColorWheelPhase - std::floor(fi.liveColorWheelPhase)) * colors;
                const int first = qBound(0, int(at), colors - 1);
                lamp.color = srgbToLinear(fi.liveBeamColors.at(first)).toVector3D();
                if (colors > 1)
                {
                    lamp.split = true;
                    lamp.second = srgbToLinear(fi.liveBeamColors.at((first + 1) % colors)).toVector3D();
                    lamp.splitTurn = fi.liveColorWheelPhase * 2.0 * M_PI;
                }
            }
        }

        if (fi.live && fi.whiteBarIntensity > 0.005)
        {
            Lamp bar = lamp;
            bar.color = srgbToLinear(fi.whiteBarColor).toVector3D();
            bar.intensity = fi.whiteBarIntensity * qBound(0.15, power * 10.0, 1.5);
            bar.gobo = -1;
            bar.split = false;
            bar.lens = 0.12;
            addLamp(lights, bar);
        }

        const int cells = qMax(1, fi.ledCols) * qMax(1, fi.ledRows);
        const bool leds = fi.model == FixtureModel::Bar || fi.model == FixtureModel::Strobe;
        if (fi.model == FixtureModel::Smoke)
        {
            lamp.color = paint(fi.live ? fi.lightColor : fi.color);
            lamp.intensity = (fi.live ? fi.lightIntensity : 1.0) * power;
            addLamp(lights, lamp);
        }
        else if (fi.model == FixtureModel::Derby)
        {
            // six beams out of its dome
            const QVector3D dome = fi.pos + rot.rotatedVector(QVector3D(0, 0, size.z() * 0.27f));
            for (int i = 0; i < 6; ++i)
            {
                const double a = 2.0 * M_PI * i / 6.0;
                Lamp ray = lamp;
                ray.origin = dome;
                ray.forward = rot.rotatedVector(QVector3D(float(qCos(a) * 0.783), float(qSin(a) * 0.783), -0.622f));
                ray.beamDeg = qBound(6.0, fi.beamDeg, 18.0);
                ray.sharp = true;
                ray.lens = 0.03;
                ray.intensity = lamp.intensity / 4.0;
                if (fi.live && !fi.liveHeads.isEmpty())
                {
                    ray.color = paint(fi.liveHeads.at(i % fi.liveHeads.size()));
                    ray.intensity = fi.liveHeadIntensity.value(i % fi.liveHeads.size(), fi.liveIntensity) * power / 4.0;
                }
                else if (!fi.live)
                    ray.color = paint(QColor::fromHsv((i * 60 + 20) % 360, 200, 255));
                addLamp(lights, ray);
            }
        }
        else if (fi.model == FixtureModel::Laser)
        {
            static const QColor palette[5] = { QColor(80, 255, 140), QColor(255, 70, 210), QColor(80, 190, 255),
                                               QColor(255, 230, 90), QColor(255, 255, 255) };
            for (int i = 0; i < 5; ++i)
            {
                Lamp ray = lamp;
                ray.forward = (rot * QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float((i - 2) * 4.5)))
                        .rotatedVector(QVector3D(0, 1, 0));
                ray.beamDeg = 1.4;
                ray.lens = 0.012;
                ray.intensity = lamp.intensity * 0.35;
                if (fi.live && !fi.liveHeads.isEmpty())
                    ray.color = paint(fi.liveHeads.at(i % fi.liveHeads.size()));
                else if (!fi.live)
                    ray.color = paint(palette[i]);
                addLamp(lights, ray);
            }
        }
        else if ((fi.live && !fi.liveHeads.isEmpty()) || (!fi.live && leds && cells > 1))
        {
            const int count = fi.live ? int(fi.liveHeads.size()) : cells;
            int cols = qMax(1, fi.ledCols), rows = qMax(1, fi.ledRows);
            if (cols * rows != count)
            {
                if (cols > 1 && cols <= count)
                    rows = qMax(1, (count + cols - 1) / cols);
                else if (rows > 1 && rows <= count)
                    cols = qMax(1, (count + rows - 1) / rows);
                else
                {
                    cols = count;
                    rows = 1;
                }
            }
            // Neighbours with the same light become one longer lamp: a bar looks
            // the same and costs a quarter.
            const int together = count > 4 ? 4 : 1;
            const double cell = qMin(double(size.x()) / cols, double(size.z()) / rows);
            LedGroup group;
            auto finish = [&]()
            {
                if (group.count > 0)
                {
                    Lamp led = lamp;
                    led.origin = group.sum / float(group.count);
                    led.color = group.color;
                    led.intensity = group.intensity * power;
                    led.beamDeg = fi.hasWhiteBar ? qMin(fi.beamDeg, 22.0) : fi.beamDeg;
                    led.lens = 0.4 * cell + 0.35 * double((group.last - group.first).length());
                    addLamp(lights, led);
                }
                group = LedGroup();
            };
            for (int i = 0; i < count; ++i)
            {
                const double level = !fi.live ? 1.0
                        : qBound(0.0, i < fi.liveHeadIntensity.size() ? fi.liveHeadIntensity.at(i) : fi.liveIntensity, 1.0);
                const QVector3D color = paint(fi.live ? fi.liveHeads.at(i) : fi.color);
                const int col = i % cols;
                // the first row of a strobe panel is on top
                const int row = fi.model == FixtureModel::Strobe
                        ? qMax(0, rows - 1 - i / cols) : qMin(rows - 1, i / cols);
                if (level <= 0.005 || color.lengthSquared() <= 1e-10f)
                {
                    finish();
                    continue;
                }
                const QVector3D at = lamp.origin + rot.rotatedVector(
                            QVector3D(cols > 1 ? float(size.x() * ((col + 0.5) / cols - 0.5)) : 0.0f, 0.0f,
                                      rows > 1 ? float(size.z() * ((row + 0.5) / rows - 0.5)) : 0.0f));
                const bool same = group.count > 0 && group.count < together && col > 0 &&
                        (color - group.color).length() < 0.05f &&
                        qAbs(level - group.intensity / group.count) < 0.06;
                if (!same)
                    finish();
                if (group.count == 0)
                {
                    group.first = at;
                    group.color = color;
                }
                group.last = at;
                group.sum += at;
                group.intensity += level;
                ++group.count;
            }
            finish();
        }
        else if (fi.live && fi.livePrismFaces > 1 && fi.livePrismSpread > 0.0)
        {
            // a prism makes a fan of weaker beams
            const int faces = qMin(fi.livePrismFaces, 8);
            const QVector3D up = QVector3D::crossProduct(forward, lamp.side).normalized();
            const QVector3D side = QVector3D::crossProduct(up, forward).normalized();
            const double spread = qDegreesToRadians(fi.livePrismSpread);
            for (int i = 0; i < faces; ++i)
            {
                const double a = fi.livePrismRotation + 2.0 * M_PI * i / faces;
                Lamp beam = lamp;
                beam.forward = forward * float(qCos(spread)) +
                        (side * float(qCos(a)) + up * float(qSin(a))) * float(qSin(spread));
                beam.intensity = lamp.intensity / qPow(double(faces), 0.8);
                addLamp(lights, beam);
            }
        }
        else
            addLamp(lights, lamp);

        if (lights.size() > from)
            ranges.push_back(std::make_pair(from, lights.size()));
    }
    if (lights.size() <= size_t(ScenePasses::MaxLights))
        return lights;
    // More than the shaders take: every fixture keeps some of its lamps, a big
    // LED wall must not switch off the rest of the show.
    std::vector<SceneLight> fair;
    for (size_t offset = 0; fair.size() < size_t(ScenePasses::MaxLights); ++offset)
        for (const auto &range : ranges)
            if (range.first + offset < range.second && fair.size() < size_t(ScenePasses::MaxLights))
                fair.push_back(lights[range.first + offset]);
    return fair;
}

} // namespace SceneGeometry
