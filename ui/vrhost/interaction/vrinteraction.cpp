/*
  Q Light Controller Plus
  vrinteraction.cpp
*/

#include <QColor>
#include <QCoreApplication>
#include <QQueue>
#include <QSet>
#include <QtMath>
#include <limits>

#include "vrinteraction.h"
#include "commands/editcontroller.h"
#include "scene/trussgeometry.h"
#include "scene/molleton.h"

namespace preview3d
{
namespace vr
{

namespace
{

QString tr(const char *text)
{
    return QCoreApplication::translate("VrInteraction", text);
}

const double kEps = 1e-6;

double raySegmentDistance(const QVector3D &origin, const QVector3D &dir,
                          const QVector3D &a, const QVector3D &b,
                          double &tRay, int *segmentIndexOut = nullptr)
{
    const QVector3D u = dir.normalized();
    const QVector3D v = b - a;
    const QVector3D w0 = origin - a;
    const double aa = QVector3D::dotProduct(u, u);
    const double bb = QVector3D::dotProduct(u, v);
    const double cc = QVector3D::dotProduct(v, v);
    const double dd = QVector3D::dotProduct(u, w0);
    const double ee = QVector3D::dotProduct(v, w0);
    const double denom = aa * cc - bb * bb;
    double sRay = 0.0, tSeg = 0.0;
    if (qAbs(denom) < kEps)
    {
        sRay = 0.0;
        tSeg = qBound(0.0, ee / qMax(kEps, cc), 1.0);
    }
    else
    {
        sRay = (bb * ee - cc * dd) / denom;
        tSeg = (ee + bb * sRay) / qMax(kEps, cc);
        if (tSeg < 0.0)
        {
            tSeg = 0.0;
            sRay = -dd / qMax(kEps, aa);
        }
        else if (tSeg > 1.0)
        {
            tSeg = 1.0;
            sRay = (bb - dd) / qMax(kEps, aa);
        }
    }
    if (sRay < 0.0)
    {
        sRay = 0.0;
        tSeg = qBound(0.0, ee / qMax(kEps, cc), 1.0);
    }
    tRay = sRay;
    if (segmentIndexOut) *segmentIndexOut = 0;
    const QVector3D pRay = origin + u * float(sRay);
    const QVector3D pSeg = a + v * float(tSeg);
    return (pRay - pSeg).length();
}

bool raySphere(const QVector3D &origin, const QVector3D &dir, const QVector3D &center,
               float radius, double &tHit)
{
    const QVector3D u = dir.normalized();
    const QVector3D oc = origin - center;
    const double b = QVector3D::dotProduct(oc, u);
    const double c = QVector3D::dotProduct(oc, oc) - radius * radius;
    const double disc = b * b - c;
    if (disc < 0.0)
        return false;
    const double sq = qSqrt(disc);
    double t = -b - sq;
    if (t < 0.0)
        t = -b + sq;
    if (t < 0.0)
        return false;
    tHit = t;
    return true;
}

bool rayPlane(const QVector3D &origin, const QVector3D &dir, const QVector3D &planePoint,
              const QVector3D &normal, double &tHit, QVector3D &hit)
{
    const double denom = QVector3D::dotProduct(dir, normal);
    if (qAbs(denom) < 1e-6f)
        return false;
    const double t = QVector3D::dotProduct(planePoint - origin, normal) / denom;
    if (t < 0.0)
        return false;
    tHit = t;
    hit = origin + dir.normalized() * float(t);
    return true;
}

QVector3D rayPointOnAxis(const QVector3D &origin, const QVector3D &dir,
                         const QVector3D &axisOrigin, const QVector3D &axisDir,
                         bool &ok)
{
    const QVector3D u = dir.normalized();
    const QVector3D v = axisDir.normalized();
    const QVector3D w0 = origin - axisOrigin;
    const double b = QVector3D::dotProduct(u, v);
    const double d = QVector3D::dotProduct(u, w0);
    const double e = QVector3D::dotProduct(v, w0);
    const double denom = 1.0 - b * b;
    ok = qAbs(denom) > 1e-5;
    if (!ok)
        return axisOrigin;
    const double s = qBound(0.0, (b * e - d) / (1.0 - b * b), 2.0);
    return axisOrigin + v * float(s);
}

QVector3D axisDirection(VrDragKind kind)
{
    if (kind == VrDragKind::AxisX) return QVector3D(1, 0, 0);
    if (kind == VrDragKind::AxisY) return QVector3D(0, 1, 0);
    if (kind == VrDragKind::AxisZ) return QVector3D(0, 0, 1);
    return QVector3D(0, 0, 0);
}

QList<int> trussComponent(const Preview3DScene &scene, int rootId)
{
    QList<int> out;
    QSet<int> visited;
    QQueue<int> queue;
    visited.insert(rootId);
    queue.enqueue(rootId);
    while (!queue.isEmpty())
    {
        const int cur = queue.dequeue();
        out << cur;
        for (const TrussLinkData &l : scene.links)
        {
            int other = -1;
            if (l.a == cur) other = l.b;
            else if (l.b == cur) other = l.a;
            if (other > 0 && !visited.contains(other))
            {
                visited.insert(other);
                queue.enqueue(other);
            }
        }
    }
    return out;
}

bool placeTrussOnPort(const TrussPiece &piece, const TrussPiece &host, int portIndex,
                      QVector3D &outPos, QQuaternion &outRot)
{
    const QList<TrussPortData> aPorts = trussLocalPorts(
                host.type, host.length, host.width, host.height);
    const QList<TrussPortData> bPorts = trussLocalPorts(
                piece.type, piece.length, piece.width, piece.height);
    if (portIndex < 0 || portIndex >= aPorts.size() || bPorts.isEmpty())
        return false;
    const TrussXformData ma{ host.rot, host.pos };
    const QVector3D pWorld = ma.apply(aPorts.at(portIndex).localPos);
    const QVector3D dWorld = host.rot.rotatedVector(aPorts.at(portIndex).localDir).normalized();
    const QVector3D qDir = bPorts.at(0).localDir.normalized();
    outRot = QQuaternion::rotationTo(qDir, -dWorld).normalized();
    outPos = pWorld - outRot.rotatedVector(bPorts.at(0).localPos);
    return true;
}

double trussYawFromQuat(const QQuaternion &rot)
{
    const QVector3D fwd = rot.rotatedVector(QVector3D(0, 1, 0));
    return qRadiansToDegrees(qAtan2(-double(fwd.x()), double(fwd.y())));
}

QVector3D snapCardinalAxis(const QVector3D &raw)
{
    const float ax = qAbs(raw.x());
    const float ay = qAbs(raw.y());
    const float az = qAbs(raw.z());
    if (az >= ax && az >= ay)
        return QVector3D(0, 0, raw.z() >= 0.0f ? 1.0f : -1.0f);
    if (ay >= ax)
        return QVector3D(0, raw.y() >= 0.0f ? 1.0f : -1.0f, 0);
    return QVector3D(raw.x() >= 0.0f ? 1.0f : -1.0f, 0, 0);
}

QQuaternion trussRotationForAxis(const QVector3D &axis)
{
    const QVector3D snapped = snapCardinalAxis(axis);
    if (qAbs(snapped.z()) > 0.5f)
        return QQuaternion::rotationTo(QVector3D(1, 0, 0), snapped);
    const double yaw = qRadiansToDegrees(qAtan2(double(snapped.y()), double(snapped.x())));
    return QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(yaw));
}

double closestPointOnAxisParameter(const QVector3D &origin, const QVector3D &dir,
                                   const QVector3D &axisOrigin, const QVector3D &axisDir)
{
    const QVector3D u = dir.normalized();
    const QVector3D v = axisDir.normalized();
    const QVector3D w = origin - axisOrigin;
    const double b = QVector3D::dotProduct(u, v);
    const double d = QVector3D::dotProduct(u, w);
    const double e = QVector3D::dotProduct(v, w);
    const double denom = 1.0 - b * b;
    if (qAbs(denom) > 1e-4)
        return (e - b * d) / denom;
    return e;
}

double normalizeDeg(double degrees)
{
    while (degrees > 180.0) degrees -= 360.0;
    while (degrees <= -180.0) degrees += 360.0;
    return degrees;
}

double aimAngleDegrees(const QVector3D &origin, const QVector3D &direction,
                       const QVector3D &center)
{
    const QVector3D dir = direction.normalized();
    const double horizontal = qSqrt(double(dir.x()) * dir.x() +
                                    double(dir.y()) * dir.y());
    if (horizontal > 0.15)
        return qRadiansToDegrees(qAtan2(double(dir.y()), double(dir.x())));
    if (qAbs(double(dir.z())) > 1e-4)
    {
        const double t = (double(center.z()) - double(origin.z())) / double(dir.z());
        if (t > 0.01)
        {
            const QVector3D hit = origin + dir * float(t);
            const QVector3D rel = hit - center;
            if (rel.x() * rel.x() + rel.y() * rel.y() > 0.0025f)
                return qRadiansToDegrees(qAtan2(double(rel.y()), double(rel.x())));
        }
    }
    const QVector3D rel = origin - center;
    if (rel.x() * rel.x() + rel.y() * rel.y() > 0.0025f)
        return qRadiansToDegrees(qAtan2(double(rel.y()), double(rel.x())));
    return 0.0;
}

double objectYawDegrees(const VrSelection &selection, const TrussPiece *truss,
                        const FixturePlacement *fixture, const ScreenDesc *screen)
{
    if ((selection.type == VrObjectType::Truss ||
         selection.type == VrObjectType::TrussPort) && truss != nullptr)
        return trussYawFromQuat(truss->rot);
    if (selection.type == VrObjectType::Fixture && fixture != nullptr)
        return fixture->yaw;
    if (selection.type == VrObjectType::Screen && screen != nullptr)
        return screen->yaw;
    return 0.0;
}

} // namespace

VrInteraction::VrInteraction()
{
    m_trussPrototype.type = TrussType::Box;
    m_trussPrototype.profile = TrussType::Box;
    m_trussPrototype.length = 2.0;
    m_trussPrototype.width = 0.3;
    m_trussPrototype.height = 0.3;
    m_trussPrototype.bayLength = 0.5;
    m_trussPrototype.visible = true;
    m_trussPrototype.color = QColor(168, 178, 190);
    m_screenPrototype = ScreenDesc();
    m_screenPrototype.name = QStringLiteral("Screen");
    m_screenPrototype.enabled = true;
    m_screenPrototype.placed = true;
}

void VrInteraction::reset()
{
    m_scene = Preview3DScene();
    m_descriptors.clear();
    m_selected = VrSelection();
    m_hover = VrSelection();
    m_hoverMolleton = -1;
    m_drag = VrDragKind::None;
    m_ghost = VrGhostPreview();
    m_ghostForDrag = false;
    m_grabWithTrigger = false;
    m_dragHand = 0;
    m_dragAimValid = false;
    m_dragAimLastOrigin = QVector3D();
    m_dragAimLastDir = QVector3D(0, 1, 0);
    m_gripRotateMode = false;
    m_gripAimValid = false;
    m_lastAimValid = false;
    m_createDrawing = false;
    m_createDrawMoved = false;
    m_rotateRayValid = false;
    m_requests.clear();
    m_pending.clear();
    m_dragTransaction = 0;
    m_hasLinkSource = false;
    m_linkSource = VrSelection();
    m_notice.clear();
    m_noticeError = false;
    m_lastResultValid = false;
    m_lastResultAccepted = false;
    m_tool = VrTool::Select;
    m_placeFixtureId = 0;
    m_trackingValid = true;
    cancelEnvironmentAlignment();
    cancelEnvironmentDrag();
}

void VrInteraction::setScene(const Preview3DScene &scene,
                             const QHash<quint32, FixtureDescriptor> &descriptors)
{
    m_scene = scene;
    m_descriptors = descriptors;
    m_hoverMolleton = -1;
    if (m_hasLinkSource && portIsLinked(m_linkSource))
    {
        m_hasLinkSource = false;
        m_linkSource = VrSelection();
    }
    if (m_envPreviewActive && !m_envDragging)
    {
        const EnvironmentDesc &cur = scene.environment;
        if (cur.mode == m_envPreview.mode &&
            qAbs(cur.offset.x() - m_envPreview.offset.x()) < 1e-3f &&
            qAbs(cur.offset.y() - m_envPreview.offset.y()) < 1e-3f &&
            qAbs(cur.offset.z() - m_envPreview.offset.z()) < 1e-3f &&
            qAbs(cur.yaw - m_envPreview.yaw) < 1e-3)
        {
            m_envPreviewActive = false;
            m_envTransaction = 0;
        }
    }
    if (m_selected.isValid())
    {
        bool stillThere = false;
        if (m_selected.type == VrObjectType::Truss || m_selected.type == VrObjectType::TrussPort)
            stillThere = findTruss(m_selected.id) != nullptr;
        else if (m_selected.type == VrObjectType::Fixture)
            stillThere = findPlacement(FixturePlacementKey{ quint32(m_selected.id),
                                                            m_selected.subPart & 0xffff,
                                                            (m_selected.subPart >> 16) & 0xffff }) != nullptr ||
                         findFixture(quint32(m_selected.id)) != nullptr;
        else if (m_selected.type == VrObjectType::Screen)
            stillThere = findScreen(m_selected.id) != nullptr;
        if (!stillThere)
            m_selected = VrSelection();
    }
    if (!m_pending.isEmpty())
    {
        /* Authoritative snapshot arrived while an edit is still outstanding. */
    }
}

void VrInteraction::setOperateMode(bool on)
{
    if (m_operateMode == on)
        return;
    m_operateMode = on;
    if (on)
    {
        if (m_drag != VrDragKind::None)
            cancelDrag(tr("Operate mode - editing is disabled; switch to Design to edit."));
        cancelEnvironmentDrag();
        cancelEnvironmentAlignment();
        cancelCreateDraw();
        m_tool = VrTool::Select;
        m_ghost = VrGhostPreview();
        m_hasLinkSource = false;
        m_hoverMolleton = -1;
        setNotice(QStringLiteral("Operate mode - editing is disabled; switch to Design to edit."),
                  false);
    }
}

void VrInteraction::setTool(VrTool tool)
{
    if (m_operateMode && tool != VrTool::Select)
    {
        setNotice(tr("Operate mode - editing is disabled; switch to Design to edit."), true);
        return;
    }
    if (m_tool == VrTool::AlignEnvironment && tool != VrTool::AlignEnvironment)
        cancelEnvironmentAlignment();
    cancelCreateDraw();
    m_tool = tool;
    m_ghost = VrGhostPreview();
    m_hasLinkSource = false;
    m_hoverMolleton = -1;
    if (tool == VrTool::CreateTruss)
        setNotice(tr("Create truss: trigger on the floor/stage or a free port and drag to set the length."), false);
    else if (tool == VrTool::Link)
        setNotice(tr("Link trusses: pick a free port on truss A, then a free port on truss B."), false);
    else if (tool == VrTool::PlaceFixture)
        setNotice(tr("Place fixture: point at a surface and pull the trigger."), false);
    else if (tool == VrTool::Molleton)
    {
        if (detectMolletonSurfaces(m_scene).isEmpty())
            setNotice(tr("Molleton: no stage surface detected from the truss structure."), true);
        else
            setNotice(tr("Molleton: trigger a highlighted wall to show or hide its curtain."), false);
    }
    else if (tool == VrTool::Screen)
        setNotice(tr("Screens: point at a surface and pull the trigger to add a screen."), false);
    else if (tool == VrTool::AlignEnvironment)
    {
        cancelEnvironmentAlignment();
        setNotice(tr("Align environment: trigger dominant on a model floor corner, "
                     "secondary on the matching real corner; repeat for a second corner."), false);
    }
    else
        setNotice(QString(), false);
}

void VrInteraction::setSnap(double gridSize, int angleDegrees)
{
    m_config.gridSnap = qMax(0.0, gridSize);
    m_config.angleSnap = qMax(0, angleDegrees);
}

void VrInteraction::clearSelection()
{
    m_selected = VrSelection();
    if (m_drag != VrDragKind::None)
        cancelDrag();
}

bool VrInteraction::select(const VrSelection &selection)
{
    if (selection.isValid())
    {
        bool found = false;
        if (selection.type == VrObjectType::Truss ||
            selection.type == VrObjectType::TrussPort)
        {
            found = findTruss(selection.id) != nullptr;
        }
        else if (selection.type == VrObjectType::Fixture)
        {
            /* Fixture selection uses the linked fixture id or its placement key. */
            const int linked = (selection.subPart >> 16) & 0xffff;
            const int head = selection.subPart & 0xffff;
            for (const FixturePlacement &p : m_scene.placements)
                if (int(p.key.fixtureId) == selection.id && p.key.headIndex == head &&
                    p.key.linkedIndex == linked)
                    found = true;
            if (!found)
                found = findFixture(quint32(selection.id)) != nullptr;
        }
        else if (selection.type == VrObjectType::Screen)
        {
            found = findScreen(selection.id) != nullptr;
        }
        if (!found)
            return false;
    }
    if (m_drag != VrDragKind::None && m_dragSelection != selection)
        cancelDrag();
    m_selected = selection;
    return true;
}

const TrussPiece *VrInteraction::findTruss(int id) const
{
    for (const TrussPiece &t : m_scene.trusses)
        if (t.id == id)
            return &t;
    return nullptr;
}

const FixturePlacement *VrInteraction::findPlacement(const FixturePlacementKey &key) const
{
    for (const FixturePlacement &p : m_scene.placements)
        if (p.key == key)
            return &p;
    return nullptr;
}

const FixturePlacement *VrInteraction::findFixture(quint32 fixtureId) const
{
    for (const FixturePlacement &p : m_scene.placements)
        if (p.key.fixtureId == fixtureId)
            return &p;
    return nullptr;
}

const ScreenDesc *VrInteraction::findScreen(int id) const
{
    for (const ScreenDesc &s : m_scene.screens)
        if (s.id == id)
            return &s;
    return nullptr;
}

QVector3D VrInteraction::snapPosition(const QVector3D &position) const
{
    if (m_config.gridSnap <= 0.0001)
        return position;
    const float g = float(m_config.gridSnap);
    return QVector3D(qRound(position.x() / g) * g,
                     qRound(position.y() / g) * g,
                     qRound(position.z() / g) * g);
}

double VrInteraction::snapAngleDeg(double degrees) const
{
    if (m_config.angleSnap <= 0)
        return degrees;
    const double step = double(m_config.angleSnap);
    double snapped = qRound(degrees / step) * step;
    while (snapped > 180.0) snapped -= 360.0;
    while (snapped <= -180.0) snapped += 360.0;
    return snapped;
}

double VrInteraction::snapTrussAngleDeg(double degrees) const
{
    double snapped = qRound(degrees / 90.0) * 90.0;
    while (snapped > 180.0) snapped -= 360.0;
    while (snapped <= -180.0) snapped += 360.0;
    return snapped;
}

bool VrInteraction::pickPort(const QVector3D &origin, const QVector3D &direction,
                             VrSelection &out, double &bestScore,
                             bool includeLinked) const
{
    bool found = false;
    double best = std::numeric_limits<double>::max();
    for (const TrussPiece &t : m_scene.trusses)
    {
        if (!t.visible)
            continue;
        const QList<TrussPortData> ports = trussLocalPorts(t.type, t.length, t.width, t.height);
        const TrussXformData xf{ t.rot, t.pos };
        for (int i = 0; i < ports.size(); ++i)
        {
            bool linked = false;
            for (const TrussLinkData &l : m_scene.links)
                if ((l.a == t.id && l.aPort == i) || (l.b == t.id && l.bPort == i))
                    linked = true;
            if (linked && !includeLinked && m_tool != VrTool::Select)
                continue;
            const QVector3D world = xf.apply(ports.at(i).localPos);
            double tHit = 0.0;
            const float pickRadius = (m_tool == VrTool::Link) ? 0.17f : 0.12f;
            if (!raySphere(origin, direction, world, pickRadius, tHit))
                continue;
            if (tHit < best)
            {
                const QVector3D dir = direction.normalized();
                const QVector3D closest = origin + dir * float(tHit);
                const double off = (closest - world).length();
                const double score = tHit + off * 2.0;
                if (score < best)
                {
                    best = score;
                    bestScore = score;
                    out.type = VrObjectType::TrussPort;
                    out.id = t.id;
                    out.subPart = i;
                    found = true;
                }
            }
        }
    }
    return found;
}

bool VrInteraction::portIsLinked(const VrSelection &selection) const
{
    if (selection.type != VrObjectType::TrussPort)
        return false;
    for (const TrussLinkData &l : m_scene.links)
        if ((l.a == selection.id && l.aPort == selection.subPart) ||
            (l.b == selection.id && l.bPort == selection.subPart))
            return true;
    return false;
}

bool VrInteraction::pickTruss(const QVector3D &origin, const QVector3D &direction,
                              VrSelection &out, double &bestScore) const
{
    bool found = false;
    double best = std::numeric_limits<double>::max();
    for (const TrussPiece &t : m_scene.trusses)
    {
        if (!t.visible)
            continue;
        const QList<TrussSegmentData> segs = trussSegments(
                    t.type, t.profile, t.length, t.width, t.height, t.bayLength,
                    t.rot, t.pos);
        // Body centerline gives a stable pick target across the truss volume;
        // chords/braces keep the thin members selectable as well.
        const QVector3D axis = t.rot.rotatedVector(QVector3D(1, 0, 0)).normalized();
        const QVector3D half = axis * float(qMax(0.5, t.length) * 0.5);
        double tRay = 0.0;
        const double bodyRadius = qMax(0.07, qMin(t.width, t.height) * 0.5);
        const double bodyDist = raySegmentDistance(origin, direction,
                                                   t.pos - half, t.pos + half, tRay);
        if (tRay > 0.0 && bodyDist <= bodyRadius)
        {
            best = tRay + bodyDist * 2.0;
            bestScore = best;
            out.type = VrObjectType::Truss;
            out.id = t.id;
            out.subPart = 0;
            found = true;
        }
        for (const TrussSegmentData &seg : segs)
        {
            double segT = 0.0;
            const double dist = raySegmentDistance(origin, direction, seg.a, seg.b, segT);
            const double radius = seg.chord ? 0.055 : 0.035;
            if (dist > radius || segT < 0.0)
                continue;
            const double score = segT + dist * 4.0;
            if (score < best)
            {
                best = score;
                bestScore = score;
                out.type = VrObjectType::Truss;
                out.id = t.id;
                out.subPart = 0;
                found = true;
            }
        }
    }
    return found;
}

bool VrInteraction::pickFixture(const QVector3D &origin, const QVector3D &direction,
                                VrSelection &out, double &bestScore) const
{
    bool found = false;
    double best = std::numeric_limits<double>::max();
    for (const FixturePlacement &p : m_scene.placements)
    {
        if (!p.placed || !p.visible)
            continue;
        const float radius = qMax(0.12f, qMax(p.size.x(), qMax(p.size.y(), p.size.z())) * 0.65f);
        double tHit = 0.0;
        if (!raySphere(origin, direction, p.pos, radius, tHit))
            continue;
        if (tHit < best)
        {
            best = tHit;
            bestScore = tHit;
            out.type = VrObjectType::Fixture;
            out.id = int(p.key.fixtureId);
            out.subPart = (p.key.linkedIndex << 16) | (p.key.headIndex & 0xffff);
            found = true;
        }
    }
    return found;
}

bool VrInteraction::pickScreen(const QVector3D &origin, const QVector3D &direction,
                               VrSelection &out, double &bestScore) const
{
    bool found = false;
    double best = std::numeric_limits<double>::max();
    const QVector3D dir = direction.normalized();
    for (const ScreenDesc &screen : m_scene.screens)
    {
        if (!screen.placed || screen.width <= 0.0 || screen.height <= 0.0)
            continue;
        const QQuaternion rot = screen.rotation();
        const QVector3D normal = rot.rotatedVector(QVector3D(0, 1, 0)).normalized();
        const double denom = QVector3D::dotProduct(dir, normal);
        if (qAbs(denom) < 1e-6)
            continue;
        const double t = QVector3D::dotProduct(screen.pos - origin, normal) / denom;
        if (t <= 0.01 || t >= best)
            continue;
        const QVector3D hit = origin + dir * float(t);
        const QVector3D local = rot.conjugated().rotatedVector(hit - screen.pos);
        if (qAbs(double(local.x())) > screen.width * 0.5 ||
            qAbs(double(local.z())) > screen.height * 0.5)
            continue;
        best = t;
        bestScore = t;
        out.type = VrObjectType::Screen;
        out.id = screen.id;
        out.subPart = 0;
        found = true;
    }
    return found;
}

bool VrInteraction::pick(const QVector3D &origin, const QVector3D &direction,
                         VrSelection &selection, bool includePorts) const
{
    selection = VrSelection();
    double bestScore = std::numeric_limits<double>::max();
    VrSelection candidate;
    double score = 0.0;
    bool found = false;
    if (includePorts && pickPort(origin, direction, candidate, score))
    {
        bestScore = score;
        selection = candidate;
        found = true;
    }
    if (pickTruss(origin, direction, candidate, score) && (!found || score < bestScore))
    {
        bestScore = score;
        selection = candidate;
        found = true;
    }
    if (pickFixture(origin, direction, candidate, score) && (!found || score < bestScore))
    {
        bestScore = score;
        selection = candidate;
        found = true;
    }
    if (pickScreen(origin, direction, candidate, score) && (!found || score < bestScore))
    {
        bestScore = score;
        selection = candidate;
        found = true;
    }
    return found;
}

QVector3D VrInteraction::selectionCenter(const VrSelection &selection) const
{
    if (selection.type == VrObjectType::Truss || selection.type == VrObjectType::TrussPort)
    {
        if (const TrussPiece *t = findTruss(selection.id))
            return t->pos;
    }
    else if (selection.type == VrObjectType::Fixture)
    {
        const int linked = (selection.subPart >> 16) & 0xffff;
        const int head = selection.subPart & 0xffff;
        const FixturePlacement *p = findPlacement(FixturePlacementKey{
                quint32(selection.id), head, linked });
        if (p == nullptr)
            p = findFixture(quint32(selection.id));
        if (p != nullptr)
            return p->pos;
    }
    else if (selection.type == VrObjectType::Screen)
    {
        if (const ScreenDesc *screen = findScreen(selection.id))
            return screen->pos;
    }
    return QVector3D();
}

void VrInteraction::selectionOutline(const VrSelection &selection, QVector3D &center,
                                     QVector3D &halfExtents, QQuaternion &orientation) const
{
    center = selectionCenter(selection);
    halfExtents = QVector3D(0.25f, 0.25f, 0.25f);
    orientation = QQuaternion();
    if (selection.type == VrObjectType::Truss ||
        selection.type == VrObjectType::TrussPort)
    {
        const TrussPiece *root = findTruss(selection.id);
        if (root == nullptr)
            return;
        orientation = root->rot.normalized();
        const TrussXformData rootXf{ orientation, root->pos };
        const TrussXformData invRoot = rootXf.inverse();
        QVector3D lo(std::numeric_limits<float>::max(),
                     std::numeric_limits<float>::max(),
                     std::numeric_limits<float>::max());
        QVector3D hi(std::numeric_limits<float>::lowest(),
                     std::numeric_limits<float>::lowest(),
                     std::numeric_limits<float>::lowest());
        bool any = false;
        for (int id : trussComponent(m_scene, selection.id))
        {
            const TrussPiece *t = findTruss(id);
            if (t == nullptr)
                continue;
            const QList<TrussSegmentData> segs = trussSegments(
                        t->type, t->profile, t->length, t->width, t->height,
                        t->bayLength, t->rot, t->pos);
            for (const TrussSegmentData &seg : segs)
            {
                const QVector3D pts[2] = { seg.a, seg.b };
                for (const QVector3D &pt : pts)
                {
                    const QVector3D local = invRoot.apply(pt);
                    lo.setX(qMin(lo.x(), local.x()));
                    lo.setY(qMin(lo.y(), local.y()));
                    lo.setZ(qMin(lo.z(), local.z()));
                    hi.setX(qMax(hi.x(), local.x()));
                    hi.setY(qMax(hi.y(), local.y()));
                    hi.setZ(qMax(hi.z(), local.z()));
                    any = true;
                }
            }
        }
        if (any)
        {
            const QVector3D localCenter = (lo + hi) * 0.5f;
            center = rootXf.apply(localCenter);
            halfExtents = (hi - lo) * 0.5f;
            halfExtents.setX(qMax(halfExtents.x(), 0.1f));
            halfExtents.setY(qMax(halfExtents.y(), 0.05f));
            halfExtents.setZ(qMax(halfExtents.z(), 0.05f));
        }
    }
    else if (selection.type == VrObjectType::Fixture)
    {
        const int linked = (selection.subPart >> 16) & 0xffff;
        const int head = selection.subPart & 0xffff;
        const FixturePlacement *p = findPlacement(FixturePlacementKey{
                quint32(selection.id), head, linked });
        if (p == nullptr)
            p = findFixture(quint32(selection.id));
        if (p != nullptr)
            halfExtents = p->size * 0.5f;
    }
    else if (selection.type == VrObjectType::Screen)
    {
        const ScreenDesc *screen = findScreen(selection.id);
        if (screen != nullptr)
        {
            center = screen->pos;
            orientation = screen->rotation();
            halfExtents = QVector3D(float(screen->width * 0.5),
                                    0.04f, float(screen->height * 0.5));
        }
    }
}

VrDragKind VrInteraction::gizmoHit(const VrSelection &selection, const QVector3D &center,
                                   const QVector3D &origin, const QVector3D &direction) const
{
    if (!selection.isValid())
        return VrDragKind::None;
    const float axisLen = 0.6f;
    const VrDragKind axes[3] = { VrDragKind::AxisX, VrDragKind::AxisY, VrDragKind::AxisZ };
    const QVector3D dirs[3] = { QVector3D(1, 0, 0), QVector3D(0, 1, 0), QVector3D(0, 0, 1) };
    double bestScore = 1e9;
    VrDragKind best = VrDragKind::None;
    for (int i = 0; i < 3; ++i)
    {
        double tRay = 0.0;
        const QVector3D end = center + dirs[i] * axisLen;
        const double dist = raySegmentDistance(origin, direction, center, end, tRay);
        if (tRay > 0.0 && dist < 0.07 && tRay < bestScore)
        {
            bestScore = tRay;
            best = axes[i];
        }
    }
    double tPlane = 0.0;
    QVector3D hit;
    if (rayPlane(origin, direction, center, QVector3D(0, 0, 1), tPlane, hit))
    {
        const double r = (hit - center).length();
        if (qAbs(r - 0.45) < 0.09 && tPlane < bestScore + 0.5)
            best = VrDragKind::RotateZ;
    }
    return best;
}

bool VrInteraction::pickGizmo(const QVector3D &origin, const QVector3D &direction,
                              VrDragKind &kind) const
{
    if (!m_selected.isValid())
        return false;
    kind = gizmoHit(m_selected, selectionCenter(m_selected), origin, direction);
    return kind != VrDragKind::None;
}

int VrInteraction::pickMolleton(const QVector3D &origin,
                                const QVector3D &direction) const
{
    const QList<MolletonSurface> surfaces = detectMolletonSurfaces(m_scene);
    int side = -1;
    double t = 0.0;
    if (!molletonSurfaceHit(surfaces, origin, direction, side, t))
        return -1;
    return side;
}

bool VrInteraction::raySurfaceHit(const QVector3D &origin, const QVector3D &direction,
                                  QVector3D &hit, QVector3D &normal, bool *hitTruss) const
{
    const QVector3D dir = direction.normalized();
    double bestT = std::numeric_limits<double>::max();
    bool found = false;
    bool bestIsTruss = false;
    QVector3D bestHit;
    QVector3D bestNormal(0, 0, 1);
    if (qAbs(dir.z()) > 1e-6f)
    {
        const double tFloor = (m_scene.room.minZ - origin.z()) / dir.z();
        if (tFloor > 0.0 && tFloor < bestT)
        {
            bestT = tFloor;
            bestHit = origin + dir * float(tFloor);
            bestNormal = QVector3D(0, 0, 1);
            found = true;
        }
        if (m_scene.room.stageX > 0.0 && m_scene.room.stageY > 0.0)
        {
            const double tStage = (0.0 - origin.z()) / dir.z();
            if (tStage > 0.0 && tStage < bestT)
            {
                const QVector3D p = origin + dir * float(tStage);
                if (p.x() >= 0.0 && p.x() <= m_scene.room.stageX &&
                    p.y() >= 0.0 && p.y() <= m_scene.room.stageY)
                {
                    bestT = tStage;
                    bestHit = p;
                    bestNormal = QVector3D(0, 0, 1);
                    found = true;
                }
            }
        }
    }
    // Trusses: hanging/surface snapping for fixtures and ghost placement.
    for (const TrussPiece &t : m_scene.trusses)
    {
        if (!t.visible)
            continue;
        const QList<TrussSegmentData> segs = trussSegments(
                    t.type, t.profile, t.length, t.width, t.height, t.bayLength, t.rot, t.pos);
        for (const TrussSegmentData &seg : segs)
        {
            double tRay = 0.0;
            const double dist = raySegmentDistance(origin, direction, seg.a, seg.b, tRay);
            if (tRay > 0.0 && tRay < bestT && dist < 0.075)
            {
                bestT = tRay;
                bestHit = origin + dir * float(tRay);
                bestNormal = QVector3D(0, 0, 1);
                found = true;
                bestIsTruss = true;
            }
        }
    }
    if (!found)
        return false;
    hit = bestHit;
    normal = bestNormal;
    if (hitTruss) *hitTruss = bestIsTruss;
    return true;
}

void VrInteraction::setNotice(const QString &text, bool error)
{
    m_notice = text;
    m_noticeError = error;
}

quint64 VrInteraction::sendRequest(const QString &commandType, const QVariantMap &params)
{
    EditRequestMessage request;
    request.transactionId = ++m_nextTransactionId;
    request.baseRevision = m_scene.revision;
    request.commandType = commandType;
    request.params = params;
    m_requests << request;
    m_pending.insert(request.transactionId);
    return request.transactionId;
}

bool VrInteraction::takeRequest(EditRequestMessage &request)
{
    if (m_requests.isEmpty())
        return false;
    request = m_requests.takeFirst();
    return true;
}

void VrInteraction::deliverEditResult(const EditResultMessage &result)
{
    m_pending.remove(result.transactionId);
    m_lastResultValid = true;
    m_lastResultAccepted = result.accepted;
    m_lastResultTx = result.transactionId;
    m_lastResultReason = result.reason;
    if (m_dragTransaction == result.transactionId)
        m_dragTransaction = 0;
    if (m_envTransaction == result.transactionId)
    {
        if (!result.accepted)
        {
            m_envPreviewActive = false;
            m_envTransaction = 0;
        }
    }
    if (result.accepted)
    {
        if (m_ghostForDrag && m_drag == VrDragKind::None)
        {
            m_ghost = VrGhostPreview();
            m_ghostForDrag = false;
        }
        setNotice(QString(), false);
    }
    else
    {
        if (m_drag != VrDragKind::None)
            cancelDrag();
        else
            m_ghost = VrGhostPreview();
        m_ghostForDrag = false;
        setNotice(tr("Edit rejected: %1").arg(result.reason.isEmpty()
                                             ? tr("conflict or invalid state")
                                             : result.reason), true);
    }
}

void VrInteraction::handleRequestTimeout(quint64 transactionId, const QString &reason)
{
    if (!m_pending.contains(transactionId))
        return;
    m_pending.remove(transactionId);
    if (m_dragTransaction == transactionId)
        m_dragTransaction = 0;
    if (m_envTransaction == transactionId)
    {
        m_envPreviewActive = false;
        m_envTransaction = 0;
    }
    m_lastResultValid = true;
    m_lastResultAccepted = false;
    m_lastResultTx = transactionId;
    m_lastResultReason = reason;
    if (m_drag != VrDragKind::None)
        cancelDrag();
    else
        m_ghost = VrGhostPreview();
    m_ghostForDrag = false;
    setNotice(tr("Edit request timed out: %1").arg(reason), true);
}

void VrInteraction::beginGrab()
{
    if (!m_selected.isValid() || m_operateMode || !m_trackingValid)
        return;
    const FixturePlacement *fixture = nullptr;
    const ScreenDesc *screen = nullptr;
    const TrussPiece *truss = nullptr;
    if (m_selected.type == VrObjectType::Fixture)
    {
        const int linked = (m_selected.subPart >> 16) & 0xffff;
        const int head = m_selected.subPart & 0xffff;
        fixture = findPlacement(FixturePlacementKey{ quint32(m_selected.id), head, linked });
        if (fixture == nullptr)
            fixture = findFixture(quint32(m_selected.id));
        if (fixture == nullptr || !fixture->placed)
            return;
    }
    else if (m_selected.type == VrObjectType::Screen)
    {
        screen = findScreen(m_selected.id);
        if (screen == nullptr)
            return;
    }
    else if (m_selected.type == VrObjectType::Truss ||
             m_selected.type == VrObjectType::TrussPort)
    {
        truss = findTruss(m_selected.id);
        if (truss == nullptr)
            return;
    }
    m_grabWithTrigger = false;
    m_dragHand = 0;
    m_drag = VrDragKind::Grab;
    m_dragSelection = m_selected;
    m_dragStartPos = selectionCenter(m_selected);
    m_dragPos = m_dragStartPos;
    m_dragRot = QQuaternion();
    m_dragGripStart = m_lastGripValid ? m_lastGripPos : m_dragStartPos;
    m_dragOffset = m_dragStartPos - m_dragGripStart;
    m_dragTransaction = 0;
    m_gripRotateMode = false;
    m_dragStartAngle = objectYawDegrees(m_selected, truss, fixture, screen);
    m_gripStartYaw = m_dragStartAngle;
    m_gripAimValid = m_lastAimValid;
    if (m_lastAimValid)
    {
        m_gripAimStartAngle = aimAngleDegrees(m_lastAimOrigin, m_lastAimDir,
                                              m_dragStartPos);
        m_gripAimLastOrigin = m_lastAimOrigin;
        m_gripAimLastDir = m_lastAimDir;
    }
    m_ghostForDrag = true;
    m_ghost = VrGhostPreview();
    m_ghost.active = true;
    m_ghost.isTruss = (m_selected.type == VrObjectType::Truss ||
                       m_selected.type == VrObjectType::TrussPort);
    m_ghost.isScreen = (m_selected.type == VrObjectType::Screen);
    m_ghost.trussId = m_ghost.isTruss ? m_selected.id : 0;
    if (truss != nullptr)
    {
        m_ghost.length = truss->length;
        m_ghost.color = truss->color;
        m_ghost.rot = truss->rot;
        m_ghost.yaw = m_dragStartAngle;
    }
    else if (fixture != nullptr)
    {
        m_ghost.fixtureKey = fixture->key;
        m_ghost.size = fixture->size;
        m_ghost.yaw = fixture->yaw;
        m_ghost.pitch = fixture->pitch;
        m_ghost.rot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(fixture->yaw))
                * QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), float(fixture->pitch));
    }
    else if (screen != nullptr)
    {
        m_ghost.screenId = screen->id;
        m_ghost.size = QVector3D(float(screen->width), 0.05f, float(screen->height));
        m_ghost.yaw = screen->yaw;
        m_ghost.pitch = screen->pitch;
        m_ghost.rot = screen->rotation();
        m_ghost.color = QColor(120, 220, 255);
    }
    m_ghost.pos = m_dragPos;
    setNotice(QString(), false);
}

void VrInteraction::beginGrabWithTrigger()
{
    if (m_selected.type != VrObjectType::Truss &&
        m_selected.type != VrObjectType::TrussPort &&
        m_selected.type != VrObjectType::Fixture &&
        m_selected.type != VrObjectType::Screen)
        return;
    beginGrab();
    if (m_drag == VrDragKind::Grab)
    {
        m_grabWithTrigger = true;
        m_dragAimValid = m_lastAimValid;
        m_dragAimMoved = false;
        if (m_dragAimValid)
        {
            m_dragAimOriginStart = m_lastAimOrigin;
            m_dragAimDirStart = m_lastAimDir.normalized();
            m_dragAimLastOrigin = m_lastAimOrigin;
            m_dragAimLastDir = m_lastAimDir;
            double t = 0.0;
            QVector3D hit;
            if (rayPlane(m_lastAimOrigin, m_dragAimDirStart, m_dragStartPos,
                         m_dragAimDirStart, t, hit))
                m_dragAimOffset = m_dragStartPos - hit;
            else
                m_dragAimOffset = QVector3D();
            m_dragAimDistance = qMax(0.1f, QVector3D::dotProduct(
                                         m_dragStartPos - m_lastAimOrigin,
                                         m_dragAimDirStart));
        }
    }
}

void VrInteraction::beginGizmoDrag(VrDragKind kind)
{
    if (kind == VrDragKind::None || !m_selected.isValid() ||
        m_operateMode || !m_trackingValid)
        return;
    beginGrab();
    if (m_drag == VrDragKind::None)
        return;
    m_drag = kind;
    m_rotateRayValid = false;
    if (kind == VrDragKind::RotateZ)
    {
        double yaw = 0.0;
        if (m_selected.type == VrObjectType::Truss ||
            m_selected.type == VrObjectType::TrussPort)
        {
            if (const TrussPiece *t = findTruss(m_selected.id))
            {
                const QVector3D fwd = t->rot.rotatedVector(QVector3D(0, 1, 0));
                yaw = qRadiansToDegrees(qAtan2(-double(fwd.x()), double(fwd.y())));
            }
        }
        else if (m_selected.type == VrObjectType::Screen)
        {
            if (const ScreenDesc *screen = findScreen(m_selected.id))
                yaw = screen->yaw;
        }
        else
        {
            if (const FixturePlacement *p = findFixture(quint32(m_selected.id)))
                yaw = p->yaw;
        }
        m_dragStartAngle = yaw;
        m_dragRot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(yaw));
    }
}

void VrInteraction::updateDragGrip(const QVector3D &gripWorldPos)
{
    if (m_drag == VrDragKind::None)
        return;
    m_lastGripPos = gripWorldPos;
    m_lastGripValid = true;
    if (m_drag == VrDragKind::Grab)
    {
        m_dragPos = snapPosition(gripWorldPos + m_dragOffset);
        m_ghost.pos = m_dragPos;
        return;
    }
}

void VrInteraction::updateDragAim(const QVector3D &origin, const QVector3D &direction)
{
    if (m_drag != VrDragKind::Grab)
        return;
    const QVector3D dir = direction.normalized();
    if (!m_dragAimValid)
    {
        m_dragAimValid = true;
        m_dragAimMoved = false;
        m_dragAimOriginStart = origin;
        m_dragAimDirStart = dir;
        m_dragAimOffset = QVector3D();
        m_dragAimDistance = qMax(0.1f, QVector3D::dotProduct(
                                     m_dragStartPos - origin, dir));
    }
    m_dragAimLastOrigin = origin;
    m_dragAimLastDir = dir;
    // Whoever only selects something trembles a little. That must not already
    // move it onto the next point of the grid.
    if (!m_dragAimMoved)
    {
        const double turned = qRadiansToDegrees(qAcos(qBound(
                -1.0, double(QVector3D::dotProduct(dir, m_dragAimDirStart)), 1.0)));
        if (turned < 1.1 && (origin - m_dragAimOriginStart).length() < 0.02f)
            return;
        m_dragAimMoved = true;
    }
    double t = 0.0;
    QVector3D hit;
    QVector3D target;
    if (rayPlane(origin, dir, m_dragStartPos, m_dragAimDirStart, t, hit))
        target = hit + m_dragAimOffset;
    else
        target = origin + dir * m_dragAimDistance + m_dragAimOffset;
    m_dragPos = snapPosition(target);
    m_ghost.pos = m_dragPos;
}

void VrInteraction::updateGripAimRotation(const QVector3D &origin,
                                          const QVector3D &direction)
{
    if (m_drag != VrDragKind::Grab)
        return;
    if (!m_gripAimValid)
    {
        m_gripAimValid = true;
        m_gripAimStartAngle = aimAngleDegrees(origin, direction, m_dragStartPos);
        m_gripAimLastOrigin = origin;
        m_gripAimLastDir = direction;
        return;
    }
    m_gripAimLastOrigin = origin;
    m_gripAimLastDir = direction;
    const double angle = aimAngleDegrees(origin, direction, m_dragStartPos);
    const double delta = normalizeDeg(angle - m_gripAimStartAngle);
    const double target = m_gripStartYaw + delta;
    const bool trussSelection = (m_dragSelection.type == VrObjectType::Truss ||
                                 m_dragSelection.type == VrObjectType::TrussPort);
    const double yaw = trussSelection ? snapTrussAngleDeg(target)
                                      : snapAngleDeg(target);
    m_ghost.rot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(yaw));
    m_ghost.yaw = yaw;
}

void VrInteraction::updateDragRay(const QVector3D &origin, const QVector3D &direction)
{
    if (m_drag == VrDragKind::None || m_drag == VrDragKind::Grab)
        return;
    const QVector3D dir = direction.normalized();
    if (m_drag == VrDragKind::AxisX || m_drag == VrDragKind::AxisY ||
        m_drag == VrDragKind::AxisZ)
    {
        const QVector3D axis = axisDirection(m_drag);
        bool ok = false;
        const QVector3D point = rayPointOnAxis(origin, dir, m_dragStartPos, axis, ok);
        if (!ok)
            return;
        const int axisIndex = (m_drag == VrDragKind::AxisX) ? 0 :
                              (m_drag == VrDragKind::AxisY ? 1 : 2);
        QVector3D next = m_dragStartPos;
        next[axisIndex] = point[axisIndex];
        if (m_config.gridSnap > 0.0001)
            next[axisIndex] = snapPosition(next)[axisIndex];
        m_dragPos = next;
        m_ghost.pos = m_dragPos;
    }
    else if (m_drag == VrDragKind::PlaneXY)
    {
        double t = 0.0;
        QVector3D hit;
        if (!rayPlane(origin, dir, m_dragStartPos, QVector3D(0, 0, 1), t, hit))
            return;
        const QVector3D delta = hit - m_dragStartPos;
        QVector3D next(m_dragStartPos.x() + delta.x(), m_dragStartPos.y() + delta.y(),
                       m_dragStartPos.z());
        if (m_config.gridSnap > 0.0001)
        {
            const QVector3D snapped = snapPosition(next);
            next.setX(snapped.x());
            next.setY(snapped.y());
        }
        m_dragPos = next;
        m_ghost.pos = m_dragPos;
    }
    else if (m_drag == VrDragKind::RotateZ)
    {
        double t = 0.0;
        QVector3D hit;
        if (!rayPlane(origin, dir, m_dragStartPos, QVector3D(0, 0, 1), t, hit))
            return;
        const QVector3D local = hit - m_dragStartPos;
        const double rawAngle = qRadiansToDegrees(qAtan2(double(local.y()), double(local.x())));
        if (!m_rotateRayValid)
        {
            m_rotateRayStartAngle = rawAngle;
            m_rotateRayValid = true;
        }
        double delta = rawAngle - m_rotateRayStartAngle;
        while (delta > 180.0) delta -= 360.0;
        while (delta <= -180.0) delta += 360.0;
        const bool trussSelection = (m_dragSelection.type == VrObjectType::Truss ||
                                     m_dragSelection.type == VrObjectType::TrussPort);
        const double target = m_dragStartAngle + delta;
        const double yaw = trussSelection ? snapTrussAngleDeg(target)
                                          : snapAngleDeg(target);
        m_ghost.rot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(yaw));
        m_ghost.yaw = yaw;
    }
}

void VrInteraction::commitDrag()
{
    if (m_drag == VrDragKind::None)
        return;
    if (m_operateMode || !m_trackingValid)
    {
        cancelDrag();
        return;
    }
    const VrDragKind kind = m_drag;
    const VrSelection selection = m_dragSelection;
    const bool gripRotated = m_gripRotateMode;
    const bool rotated = (kind == VrDragKind::RotateZ) || gripRotated;
    m_drag = VrDragKind::None;
    m_grabWithTrigger = false;
    m_dragHand = 0;
    m_gripRotateMode = false;
    m_dragAimValid = false;
    m_gripAimValid = false;
    if (!rotated && kind == VrDragKind::Grab &&
        (m_dragPos - m_dragStartPos).lengthSquared() < 1e-8f)
    {
        m_ghost = VrGhostPreview();
        m_ghostForDrag = false;
        return;
    }
    if (selection.type == VrObjectType::Truss || selection.type == VrObjectType::TrussPort)
    {
        if (rotated)
        {
            double yaw = m_ghost.yaw;
            if (const TrussPiece *t = findTruss(selection.id))
            {
                if (!gripRotated)
                    yaw = trussYawFromQuat(m_ghost.rot);
                Q_UNUSED(t);
            }
            m_dragTransaction = sendRequest(QStringLiteral("RotateTruss"),
                    QVariantMap{{"id", selection.id}, {"yawDeg", snapTrussAngleDeg(yaw)}});
        }
        else
        {
            m_dragTransaction = sendRequest(QStringLiteral("MoveTruss"),
                    QVariantMap{{"id", selection.id}, {"pos", m_dragPos}});
        }
        m_ghost.pos = m_dragPos;
        m_ghostForDrag = true;
    }
    else if (selection.type == VrObjectType::Fixture)
    {
        const int linked = (selection.subPart >> 16) & 0xffff;
        const int head = selection.subPart & 0xffff;
        const FixturePlacement *p = findPlacement(FixturePlacementKey{
                quint32(selection.id), head, linked });
        if (p == nullptr)
            p = findFixture(quint32(selection.id));
        if (p == nullptr)
        {
            cancelDrag();
            return;
        }
        if (rotated)
        {
            const double yaw = snapAngleDeg(m_ghost.yaw);
            m_dragTransaction = sendRequest(QStringLiteral("SetFixture3DProperties"),
                    QVariantMap{{"key", CommandCodec::keyToVariant(p->key)},
                                {"properties", QVariantMap{{"yaw", yaw}}}});
        }
        else
        {
            m_dragTransaction = sendRequest(QStringLiteral("MoveFixture"),
                    QVariantMap{{"key", CommandCodec::keyToVariant(p->key)},
                                {"pos", m_dragPos}});
        }
        m_ghost.pos = m_dragPos;
        m_ghostForDrag = true;
    }
    else if (selection.type == VrObjectType::Screen)
    {
        if (findScreen(selection.id) == nullptr)
        {
            cancelDrag();
            return;
        }
        if (rotated)
        {
            const double yaw = snapAngleDeg(m_ghost.yaw);
            m_dragTransaction = sendRequest(QStringLiteral("RotateScreen"),
                    QVariantMap{{"id", selection.id}, {"yawDeg", yaw}});
        }
        else
        {
            m_dragTransaction = sendRequest(QStringLiteral("MoveScreen"),
                    QVariantMap{{"id", selection.id}, {"pos", m_dragPos}});
        }
        m_ghost.pos = m_dragPos;
        m_ghostForDrag = true;
    }
    else
    {
        m_ghost = VrGhostPreview();
        m_ghostForDrag = false;
    }
}

void VrInteraction::cancelDrag(const QString &reason)
{
    m_drag = VrDragKind::None;
    m_grabWithTrigger = false;
    m_dragHand = 0;
    m_dragTransaction = 0;
    m_dragAimValid = false;
    m_gripRotateMode = false;
    m_gripAimValid = false;
    m_ghost = VrGhostPreview();
    m_ghostForDrag = false;
    if (!reason.isEmpty())
        setNotice(reason, false);
}

void VrInteraction::updateCreateGhost(const VrInputFrame &frame)
{
    if (m_operateMode || m_tool != VrTool::CreateTruss)
        return;
    VrSelection port;
    double score = 0.0;
    if (pickPort(frame.dominant.aimOrigin, frame.dominant.aimDirection, port, score))
    {
        const TrussPiece *host = findTruss(port.id);
        if (host != nullptr)
        {
            const QList<TrussPortData> ports = trussLocalPorts(host->type, host->length,
                                                               host->width, host->height);
            if (port.subPart >= 0 && port.subPart < ports.size())
            {
                const QVector3D rawDir =
                        host->rot.rotatedVector(ports.at(port.subPart).localDir).normalized();
                const QVector3D axis = snapCardinalAxis(rawDir);
                const TrussXformData xf{ host->rot, host->pos };
                const QVector3D portWorld = xf.apply(ports.at(port.subPart).localPos);
                const double length = qMax(0.1, m_trussPrototype.length);
                m_ghost.active = true;
                m_ghost.isTruss = true;
                m_ghost.pos = portWorld + axis * float(length * 0.5);
                m_ghost.rot = trussRotationForAxis(axis);
                m_ghost.length = length;
                m_ghost.color = QColor(120, 220, 255);
                m_ghost.trussId = -port.id; // negative encodes port snap host
                m_ghost.fixtureKey = FixturePlacementKey{ quint32(port.subPart), 0, 0 };
                return;
            }
        }
    }
    QVector3D hit, normal;
    if (!raySurfaceHit(frame.dominant.aimOrigin, frame.dominant.aimDirection, hit, normal))
    {
        m_ghost.active = false;
        return;
    }
    m_ghost.active = true;
    m_ghost.isTruss = true;
    m_ghost.trussId = 0;
    m_ghost.pos = snapPosition(hit);
    m_ghost.rot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), 0.0f);
    m_ghost.length = m_trussPrototype.length;
    m_ghost.color = QColor(120, 220, 255);
}

void VrInteraction::cancelCreateDraw()
{
    if (m_createDrawing)
        m_ghost = VrGhostPreview();
    m_createDrawing = false;
    m_createDrawMoved = false;
    m_createInitialGhost = VrGhostPreview();
    m_createDrawHost = 0;
    m_createDrawPort = -1;
    m_createDrawProjectionRef = 0.0;
}

void VrInteraction::updateCreateDraw(const VrInputFrame &frame)
{
    if (!m_createDrawing || m_operateMode || m_tool != VrTool::CreateTruss)
        return;
    const VrControllerFrame &ctrl = frame.dominant;
    if (!ctrl.valid)
        return;
    if (m_createDrawHost > 0 && m_createDrawPort >= 0)
    {
        const TrussPiece *host = findTruss(m_createDrawHost);
        if (host == nullptr)
        {
            cancelCreateDraw();
            return;
        }
        const QVector3D axis = snapCardinalAxis(m_createDrawPortDir);
        const double s = closestPointOnAxisParameter(
                    ctrl.aimOrigin, ctrl.aimDirection,
                    m_createDrawPortOrigin, axis);
        if (qAbs(s - m_createDrawProjectionRef) >= 0.15)
            m_createDrawMoved = true;
        if (!m_createDrawMoved)
            return;
        const double length = qBound(0.5, qMax(0.0, s), 50.0);
        m_ghost.active = true;
        m_ghost.isTruss = true;
        m_ghost.trussId = -m_createDrawHost;
        m_ghost.fixtureKey = FixturePlacementKey{ quint32(m_createDrawPort), 0, 0 };
        m_ghost.pos = m_createDrawPortOrigin + axis * float(length * 0.5);
        m_ghost.rot = trussRotationForAxis(axis);
        m_ghost.length = length;
        m_ghost.color = QColor(120, 220, 255);
        return;
    }
    QVector3D axis;
    double length = 0.0;
    bool vertical = false;
    const QVector3D aimDir = ctrl.aimDirection.normalized();
    if (aimDir.z() > 0.35f)
    {
        const double s = closestPointOnAxisParameter(
                    ctrl.aimOrigin, ctrl.aimDirection,
                    m_createDrawStart, QVector3D(0, 0, 1));
        if (s >= 0.2)
        {
            axis = QVector3D(0, 0, 1);
            length = s;
            vertical = true;
        }
    }
    if (!vertical)
    {
        double t = 0.0;
        QVector3D hit;
        if (!rayPlane(ctrl.aimOrigin, ctrl.aimDirection, m_createDrawStart,
                      QVector3D(0, 0, 1), t, hit))
            return;
        QVector3D end = snapPosition(hit);
        end.setZ(m_createDrawStart.z());
        const QVector3D delta = end - m_createDrawStart;
        const double absX = qAbs(double(delta.x()));
        const double absY = qAbs(double(delta.y()));
        if (qMax(absX, absY) < 0.2)
            return;
        if (absX >= absY)
        {
            axis = QVector3D(delta.x() >= 0.0f ? 1.0f : -1.0f, 0, 0);
            length = absX;
        }
        else
        {
            axis = QVector3D(0, delta.y() >= 0.0f ? 1.0f : -1.0f, 0);
            length = absY;
        }
    }
    m_createDrawMoved = true;
    length = qBound(0.5, length, 50.0);
    m_ghost.active = true;
    m_ghost.isTruss = true;
    m_ghost.trussId = 0;
    m_ghost.pos = m_createDrawStart + axis * float(length * 0.5);
    m_ghost.rot = trussRotationForAxis(axis);
    m_ghost.length = length;
    m_ghost.color = QColor(120, 220, 255);
}

void VrInteraction::updatePlaceGhost(const VrInputFrame &frame)
{
    if (m_operateMode || m_tool != VrTool::PlaceFixture)
        return;
    const FixturePlacement *placement = findFixture(m_placeFixtureId);
    if (placement == nullptr || placement->placed)
    {
        m_ghost.active = false;
        return;
    }
    QVector3D hit, normal;
    bool onTruss = false;
    if (!raySurfaceHit(frame.dominant.aimOrigin, frame.dominant.aimDirection, hit, normal, &onTruss))
    {
        m_ghost.active = false;
        return;
    }
    const double yaw = 0.0;
    const double pitch = onTruss ? -90.0 : 0.0;
    m_ghost.active = true;
    m_ghost.isTruss = false;
    m_ghost.fixtureKey = placement->key;
    m_ghost.size = placement->size;
    if (onTruss)
        m_ghost.pos = snapPosition(hit - QVector3D(0, 0, placement->size.z() * 0.5f + 0.05f));
    else
        m_ghost.pos = snapPosition(hit + QVector3D(0, 0, placement->size.z() * 0.5f));
    m_ghost.yaw = yaw;
    m_ghost.pitch = pitch;
    m_ghost.rot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(yaw));
    m_ghost.color = QColor(120, 255, 180);
}

void VrInteraction::updateScreenGhost(const VrInputFrame &frame)
{
    if (m_operateMode || m_tool != VrTool::Screen)
        return;
    const VrControllerFrame &ctrl = frame.dominant;
    if (!ctrl.valid)
    {
        m_ghost.active = false;
        return;
    }
    QVector3D hit, normal;
    if (!raySurfaceHit(ctrl.aimOrigin, ctrl.aimDirection, hit, normal))
    {
        m_ghost.active = false;
        return;
    }
    QVector3D facing = ctrl.aimOrigin - hit;
    facing.setZ(0.0f);
    if (facing.lengthSquared() < 1e-5f)
    {
        facing = -ctrl.aimDirection;
        facing.setZ(0.0f);
    }
    if (facing.lengthSquared() < 1e-5f)
        facing = QVector3D(0, -1, 0);
    facing.normalize();
    const double yaw = qRadiansToDegrees(qAtan2(-double(facing.x()), double(facing.y())));
    m_ghost.active = true;
    m_ghost.isTruss = false;
    m_ghost.isScreen = true;
    m_ghost.screenId = 0;
    m_ghost.size = QVector3D(float(m_screenPrototype.width), 0.05f,
                             float(m_screenPrototype.height));
    m_ghost.yaw = yaw;
    m_ghost.pitch = 0.0;
    m_ghost.rot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(yaw));
    m_ghost.pos = hit;
    if (normal.z() > 0.5f)
        m_ghost.pos.setZ(float(hit.z() + m_screenPrototype.height * 0.5));
    m_ghost.color = QColor(120, 255, 220);
}

void VrInteraction::processInput(const VrInputFrame &frame)
{
    m_trackingValid = frame.trackingValid;
    if (frame.dominant.valid)
    {
        m_lastAimOrigin = frame.dominant.aimOrigin;
        m_lastAimDir = frame.dominant.aimDirection.normalized();
        m_lastAimValid = true;
    }
    else
    {
        m_lastAimValid = false;
    }
    if (frame.dominant.gripValid && frame.dominant.valid)
    {
        m_lastGripPos = frame.dominant.gripPos;
        m_lastGripValid = true;
    }
    else if (frame.dominant.valid)
    {
        m_lastGripPos = frame.dominant.aimOrigin;
        m_lastGripValid = true;
    }
    else
    {
        m_lastGripValid = false;
    }
    if (!frame.trackingValid)
    {
        m_everTracked = m_everTracked || m_drag != VrDragKind::None || m_envDragging;
        if (m_drag != VrDragKind::None)
            cancelDrag(tr("Tracking lost - edit cancelled."));
        if (m_envDragging)
            cancelEnvironmentDrag(tr("Tracking lost - environment alignment cancelled."));
        cancelCreateDraw();
        m_hover = VrSelection();
        m_hoverMolleton = -1;
        // Nobody misses a hand that was never there.
        if (m_everTracked)
        {
            m_trackingNotice = tr("Tracking lost - interaction paused.");
            setNotice(m_trackingNotice, true);
        }
        return;
    }
    m_everTracked = true;
    if (!m_trackingNotice.isEmpty())
    {
        // everything is back: so is the message
        if (m_notice == m_trackingNotice)
            setNotice(QString(), false);
        m_trackingNotice.clear();
    }
    if (m_operateMode)
    {
        if (m_drag != VrDragKind::None)
            cancelDrag(tr("Operate mode - editing is disabled; switch to Design to edit."));
        if (m_envDragging)
            cancelEnvironmentDrag();
        cancelCreateDraw();
        setNotice(tr("Operate mode - editing is disabled; switch to Design to edit."), false);
        m_hover = VrSelection();
        m_hoverMolleton = -1;
        if (!frame.uiRayConsumed && frame.dominant.valid && frame.dominant.triggerPressed)
            pick(frame.dominant.aimOrigin, frame.dominant.aimDirection, m_hover, false);
        return;
    }
    if (frame.uiRayConsumed)
    {
        if (m_drag != VrDragKind::None)
            cancelDrag();
        if (m_envDragging)
            cancelEnvironmentDrag();
        cancelCreateDraw();
        m_hover = VrSelection();
        m_hoverMolleton = -1;
        return;
    }
    const VrControllerFrame &ctrl = frame.dominant;
    if (m_drag != VrDragKind::None)
    {
        const VrControllerFrame &dragCtrl = (m_dragHand == 1) ? frame.secondary : ctrl;
        if (ctrl.cancelPressed || dragCtrl.cancelPressed)
        {
            cancelDrag(tr("Edit cancelled."));
            return;
        }
        if (m_drag == VrDragKind::Grab)
        {
            if (m_grabWithTrigger)
            {
                if (dragCtrl.valid || dragCtrl.gripValid)
                {
                    bool aimChanged = false;
                    if (dragCtrl.valid && m_dragAimValid)
                    {
                        const QVector3D dir = dragCtrl.aimDirection.normalized();
                        aimChanged = (dragCtrl.aimOrigin - m_dragAimLastOrigin).lengthSquared() > 1e-8f ||
                                (dir - m_dragAimLastDir).lengthSquared() > 1e-8f;
                    }
                    if (dragCtrl.valid && (aimChanged || !dragCtrl.gripValid || !m_dragAimValid))
                        updateDragAim(dragCtrl.aimOrigin, dragCtrl.aimDirection);
                    else if (!m_dragAimMoved)
                    {
                        // Only the hand moves, the pointer keeps its direction. A
                        // hand that is just still for a moment changes nothing.
                        const QVector3D grip = dragCtrl.gripValid ? dragCtrl.gripPos : dragCtrl.aimOrigin;
                        if (!dragCtrl.valid || (grip - m_dragGripStart).length() > 0.02f)
                            updateDragGrip(grip);
                    }
                    if (dragCtrl.triggerReleased || !dragCtrl.triggerDown)
                    {
                        commitDrag();
                        return;
                    }
                }
                return;
            }
            bool aimChanged = false;
            if (dragCtrl.valid && m_gripAimValid)
            {
                const QVector3D dir = dragCtrl.aimDirection.normalized();
                aimChanged = (dragCtrl.aimOrigin - m_gripAimLastOrigin).lengthSquared() > 1e-8f ||
                        (dir - m_gripAimLastDir).lengthSquared() > 1e-8f;
            }
            if (dragCtrl.valid && (aimChanged || m_gripRotateMode))
            {
                if (!m_gripRotateMode && !m_gripAimValid)
                    m_gripRotateMode = false;
                else
                    m_gripRotateMode = true;
                updateGripAimRotation(dragCtrl.aimOrigin, dragCtrl.aimDirection);
            }
            else if (dragCtrl.gripValid)
                updateDragGrip(dragCtrl.gripPos);
            else if (dragCtrl.valid)
                updateDragGrip(dragCtrl.aimOrigin);
            if (dragCtrl.gripReleased || (!dragCtrl.gripDown && !m_pending.contains(m_dragTransaction)))
            {
                commitDrag();
                return;
            }
            if (dragCtrl.triggerPressed || dragCtrl.gripPressed)
            {
                // Keep dragging while the grab gesture is held.
            }
        }
        else
        {
            updateDragRay(dragCtrl.aimOrigin, dragCtrl.aimDirection);
            if (dragCtrl.triggerReleased || !dragCtrl.triggerDown)
            {
                commitDrag();
                return;
            }
        }
        return;
    }
    // Selection and tools.
    if (m_tool == VrTool::Molleton)
    {
        m_hover = VrSelection();
        if (!ctrl.valid)
        {
            m_hoverMolleton = -1;
            return;
        }
        m_hoverMolleton = pickMolleton(ctrl.aimOrigin, ctrl.aimDirection);
        if (ctrl.cancelPressed)
        {
            m_hoverMolleton = -1;
            setTool(VrTool::Select);
            return;
        }
        if (ctrl.triggerPressed && m_hoverMolleton >= 0 && m_pending.isEmpty())
        {
            const bool enabled = molletonSideEnabled(m_scene.molletonSides,
                                                     m_hoverMolleton);
            requestSetMolleton(m_hoverMolleton, !enabled);
        }
        return;
    }
    m_hoverMolleton = -1;
    if (m_tool == VrTool::Select)
    {
        const bool primaryValid = ctrl.valid;
        const bool secondaryValid = frame.secondary.valid;
        if (!primaryValid && !secondaryValid)
        {
            m_hover = VrSelection();
            return;
        }
        const VrControllerFrame &aimCtrl = primaryValid ? ctrl : frame.secondary;
        VrSelection hit;
        if (!pick(aimCtrl.aimOrigin, aimCtrl.aimDirection, hit, false))
            hit = VrSelection();
        if (!hit.isValid() && primaryValid && secondaryValid)
            pick(frame.secondary.aimOrigin, frame.secondary.aimDirection, hit, false);
        m_hover = hit;
        if (secondaryValid && frame.secondary.triggerPressed)
        {
            VrSelection secondaryHit;
            if (pick(frame.secondary.aimOrigin, frame.secondary.aimDirection,
                     secondaryHit, false))
            {
                select(secondaryHit);
                if (secondaryHit.type != VrObjectType::None &&
                    m_pending.isEmpty() && !m_operateMode)
                {
                    m_lastGripPos = frame.secondary.gripValid
                            ? frame.secondary.gripPos : frame.secondary.aimOrigin;
                    m_lastGripValid = true;
                    if (frame.secondary.valid)
                    {
                        m_lastAimOrigin = frame.secondary.aimOrigin;
                        m_lastAimDir = frame.secondary.aimDirection.normalized();
                        m_lastAimValid = true;
                    }
                    beginGrabWithTrigger();
                    if (m_drag == VrDragKind::Grab)
                        m_dragHand = 1;
                }
                return;
            }
        }
        if (primaryValid && ctrl.triggerPressed && m_pending.isEmpty() &&
            m_hover.isValid() && m_hover.type != VrObjectType::None)
        {
            select(m_hover);
            beginGrabWithTrigger();
            return;
        }
        if (m_selected.isValid() && primaryValid)
        {
            VrDragKind gizmo = VrDragKind::None;
            if (pickGizmo(ctrl.aimOrigin, ctrl.aimDirection, gizmo))
            {
                if (ctrl.triggerPressed && m_pending.isEmpty())
                {
                    beginGizmoDrag(gizmo);
                    return;
                }
            }
        }
        if (primaryValid && ctrl.triggerPressed)
        {
            if (m_hover.isValid())
                select(m_hover);
            else
                m_selected = VrSelection();
            return;
        }
        if (primaryValid && ctrl.gripPressed && m_selected.isValid() && m_pending.isEmpty())
        {
            beginGrab();
            return;
        }
        if (primaryValid && ctrl.cancelPressed && m_selected.isValid())
        {
            m_selected = VrSelection();
            setNotice(QString(), false);
        }
        return;
    }
    if (m_tool == VrTool::CreateTruss)
    {
        if (!ctrl.valid)
        {
            if (m_createDrawing)
            {
                cancelCreateDraw();
                m_ghost = VrGhostPreview();
            }
            return;
        }
        if (m_createDrawing)
        {
            if (ctrl.cancelPressed)
            {
                cancelCreateDraw();
                setTool(VrTool::Select);
                return;
            }
            if (ctrl.triggerReleased || !ctrl.triggerDown)
            {
                const bool moved = m_createDrawMoved;
                const VrGhostPreview initial = m_createInitialGhost;
                const int portHost = m_createDrawHost;
                const int portIndex = m_createDrawPort;
                const VrGhostPreview drawn = m_ghost;
                m_createDrawing = false;
                m_createDrawMoved = false;
                m_createDrawHost = 0;
                m_createDrawPort = -1;
                m_createInitialGhost = VrGhostPreview();
                const TrussPiece prototype = m_trussPrototype;
                if (moved && drawn.active)
                {
                    if (portHost > 0 && portIndex >= 0)
                    {
                        TrussPiece piece = prototype;
                        piece.length = drawn.length;
                        requestCreateTrussLinked(piece, drawn.pos, drawn.rot,
                                                 portHost, portIndex);
                    }
                    else
                    {
                        TrussPiece piece = prototype;
                        piece.length = drawn.length;
                        requestCreateTrussOriented(piece, drawn.pos, drawn.rot);
                    }
                }
                else if (initial.active)
                {
                    if (initial.trussId < 0 && qAbs(double(initial.trussId)) >= 1)
                    {
                        requestCreateTrussLinked(prototype, initial.pos, initial.rot,
                                                 -initial.trussId,
                                                 int(initial.fixtureKey.fixtureId));
                    }
                    else
                    {
                        requestCreateTruss(prototype, initial.pos,
                                           trussYawFromQuat(initial.rot));
                    }
                }
                m_ghost = VrGhostPreview();
                return;
            }
            updateCreateDraw(frame);
            return;
        }
        updateCreateGhost(frame);
        if (ctrl.cancelPressed)
        {
            setTool(VrTool::Select);
            return;
        }
        if (ctrl.triggerPressed && m_ghost.active && m_pending.isEmpty())
        {
            m_createDrawing = true;
            m_createDrawMoved = false;
            m_createInitialGhost = m_ghost;
            m_createDrawHost = 0;
            m_createDrawPort = -1;
            m_createDrawProjectionRef = 0.0;
            if (m_ghost.trussId < 0 && qAbs(double(m_ghost.trussId)) >= 1)
            {
                m_createDrawHost = -m_ghost.trussId;
                m_createDrawPort = int(m_ghost.fixtureKey.fixtureId);
                const TrussPiece *host = findTruss(m_createDrawHost);
                if (host != nullptr)
                {
                    const QList<TrussPortData> ports = trussLocalPorts(
                                host->type, host->length, host->width, host->height);
                    if (m_createDrawPort >= 0 && m_createDrawPort < ports.size())
                    {
                        const TrussXformData xf{ host->rot, host->pos };
                        m_createDrawPortOrigin = xf.apply(ports.at(m_createDrawPort).localPos);
                        const QVector3D rawPortDir =
                                host->rot.rotatedVector(
                                    ports.at(m_createDrawPort).localDir).normalized();
                        m_createDrawPortDir = snapCardinalAxis(rawPortDir);
                        m_createDrawProjectionRef = closestPointOnAxisParameter(
                                    ctrl.aimOrigin, ctrl.aimDirection,
                                    m_createDrawPortOrigin, m_createDrawPortDir);
                    }
                    else
                    {
                        m_createDrawHost = 0;
                        m_createDrawPort = -1;
                    }
                }
                else
                {
                    m_createDrawHost = 0;
                    m_createDrawPort = -1;
                }
            }
            if (m_createDrawPort < 0)
            {
                QVector3D hit, normal;
                if (raySurfaceHit(ctrl.aimOrigin, ctrl.aimDirection, hit, normal))
                    m_createDrawStart = snapPosition(hit);
                else
                    m_createDrawStart = m_ghost.pos;
            }
        }
        return;
    }
    if (m_tool == VrTool::Link)
    {
        if (!ctrl.valid)
        {
            m_hover = VrSelection();
            return;
        }
        VrSelection port;
        double score = 0.0;
        if (pickPort(ctrl.aimOrigin, ctrl.aimDirection, port, score, true))
            m_hover = port;
        else
            m_hover = VrSelection();
        if (ctrl.cancelPressed)
        {
            m_hasLinkSource = false;
            m_linkSource = VrSelection();
            setNotice(QString(), false);
            return;
        }
        if (ctrl.triggerPressed)
        {
            if (m_hover.type != VrObjectType::TrussPort)
                return;
            if (portIsLinked(m_hover))
            {
                setNotice(tr("Link trusses: that port is already linked."), true);
                return;
            }
            if (!m_hasLinkSource)
            {
                m_hasLinkSource = true;
                m_linkSource = m_hover;
                setNotice(tr("Link trusses: first port selected; pick the second free port (B cancels)."),
                          false);
            }
            else if (m_linkSource == m_hover)
            {
                m_hasLinkSource = false;
                m_linkSource = VrSelection();
                setNotice(tr("Link cancelled."), false);
            }
            else
            {
                requestLinkPorts(m_linkSource.id, m_linkSource.subPart,
                                 m_hover.id, m_hover.subPart);
                m_hasLinkSource = false;
                m_linkSource = VrSelection();
                m_ghost = VrGhostPreview();
                setNotice(tr("Link trusses: connecting ports."), false);
            }
        }
        return;
    }
    if (m_tool == VrTool::PlaceFixture)
    {
        if (!ctrl.valid)
            return;
        updatePlaceGhost(frame);
        if (ctrl.cancelPressed)
        {
            setTool(VrTool::Select);
            return;
        }
        if (ctrl.triggerPressed && m_ghost.active && m_pending.isEmpty())
        {
            requestPlaceFixture(m_placeFixtureId, m_ghost.pos, m_ghost.yaw, m_ghost.pitch);
            m_ghost.active = false;
            setTool(VrTool::Select);
        }
        return;
    }
    if (m_tool == VrTool::Screen)
    {
        if (!ctrl.valid)
        {
            m_ghost.active = false;
            return;
        }
        updateScreenGhost(frame);
        if (ctrl.cancelPressed)
        {
            m_ghost.active = false;
            setTool(VrTool::Select);
            return;
        }
        if (ctrl.triggerPressed && m_ghost.active && m_pending.isEmpty())
        {
            ScreenDesc screen = m_screenPrototype;
            screen.id = 0;
            screen.pos = m_ghost.pos;
            screen.yaw = m_ghost.yaw;
            screen.pitch = m_ghost.pitch;
            screen.placed = true;
            if (requestAddScreen(screen))
                setNotice(tr("Screen added."), false);
        }
        return;
    }
    if (m_tool == VrTool::AlignEnvironment)
    {
        updateEnvironmentDrag(frame);
        if (m_envDragging)
            return;
        if (ctrl.cancelPressed || frame.secondary.cancelPressed)
        {
            cancelEnvironmentAlignment();
            setTool(VrTool::Select);
            return;
        }
        if (ctrl.triggerPressed && ctrl.valid && m_environmentRaycast)
        {
            QVector3D worldHit;
            QVector2D local;
            if (m_environmentRaycast(ctrl.aimOrigin, ctrl.aimDirection.normalized(),
                                     worldHit, local))
                setEnvironmentAlignModelPoint(local);
        }
        if (frame.secondary.triggerPressed && frame.secondary.valid)
        {
            const QVector2D realPoint(frame.secondary.aimOrigin.x() - float(m_scene.room.centerX()),
                                      frame.secondary.aimOrigin.y() - float(m_scene.room.centerY()));
            setEnvironmentAlignRealPoint(realPoint);
        }
        return;
    }
}

bool VrInteraction::requestUndo()
{
    if (m_operateMode)
        return false;
    sendRequest(QStringLiteral("Undo"), QVariantMap());
    return true;
}

bool VrInteraction::requestRedo()
{
    if (m_operateMode)
        return false;
    sendRequest(QStringLiteral("Redo"), QVariantMap());
    return true;
}

bool VrInteraction::requestDeleteSelection()
{
    if (m_operateMode || !m_selected.isValid())
        return false;
    if (m_selected.type == VrObjectType::Truss ||
        m_selected.type == VrObjectType::TrussPort)
    {
        sendRequest(QStringLiteral("RemoveTruss"), QVariantMap{{"id", m_selected.id}});
        m_selected = VrSelection();
        return true;
    }
    if (m_selected.type == VrObjectType::Fixture)
    {
        const int linked = (m_selected.subPart >> 16) & 0xffff;
        const int head = m_selected.subPart & 0xffff;
        const FixturePlacement *p = findPlacement(FixturePlacementKey{
                quint32(m_selected.id), head, linked });
        if (p == nullptr)
            p = findFixture(quint32(m_selected.id));
        if (p == nullptr)
            return false;
        sendRequest(QStringLiteral("RemoveFixture"),
                    QVariantMap{{"key", CommandCodec::keyToVariant(p->key)}});
        m_selected = VrSelection();
        return true;
    }
    if (m_selected.type == VrObjectType::Screen)
    {
        const int id = m_selected.id;
        if (findScreen(id) == nullptr)
            return false;
        sendRequest(QStringLiteral("RemoveScreen"), QVariantMap{{"id", id}});
        m_selected = VrSelection();
        return true;
    }
    return false;
}

bool VrInteraction::requestUnlinkTruss(int trussId, int port)
{
    if (m_operateMode)
        return false;
    for (const TrussLinkData &l : m_scene.links)
    {
        if ((l.a == trussId && l.aPort == port) || (l.b == trussId && l.bPort == port))
        {
            sendRequest(QStringLiteral("UnlinkTruss"),
                        QVariantMap{{"links", QVariantList{CommandCodec::linkToVariant(l)}}});
            return true;
        }
    }
    return false;
}

bool VrInteraction::requestPlaceOnFloor(int trussId)
{
    if (m_operateMode)
        return false;
    const TrussPiece *t = findTruss(trussId);
    if (t == nullptr)
        return false;
    double minZ = 1e18;
    const QList<TrussSegmentData> segs = trussSegments(
                t->type, t->profile, t->length, t->width, t->height, t->bayLength,
                t->rot, t->pos);
    for (const TrussSegmentData &s : segs)
        minZ = qMin(minZ, double(qMin(s.a.z(), s.b.z())));
    if (minZ > 1e17)
        return false;
    const double floorZ = m_scene.room.minZ;
    sendRequest(QStringLiteral("MoveTruss"),
                QVariantMap{{"id", trussId}, {"delta", QVector3D(0, 0, float(floorZ - minZ))}});
    return true;
}

bool VrInteraction::requestSetTrussProperties(int trussId, const QVariantMap &properties)
{
    if (m_operateMode || properties.isEmpty() || findTruss(trussId) == nullptr)
        return false;
    sendRequest(QStringLiteral("SetTrussProperties"),
                QVariantMap{{"id", trussId}, {"properties", properties}});
    return true;
}

bool VrInteraction::requestMoveTruss(int trussId, const QVector3D &pos)
{
    if (m_operateMode || findTruss(trussId) == nullptr)
        return false;
    sendRequest(QStringLiteral("MoveTruss"),
                QVariantMap{{"id", trussId}, {"pos", snapPosition(pos)}});
    return true;
}

bool VrInteraction::requestRotateTruss(int trussId, double yawDeg)
{
    if (m_operateMode || findTruss(trussId) == nullptr)
        return false;
    sendRequest(QStringLiteral("RotateTruss"),
                QVariantMap{{"id", trussId}, {"yawDeg", snapTrussAngleDeg(yawDeg)}});
    return true;
}

bool VrInteraction::requestPlaceFixture(quint32 fixtureId, const QVector3D &pos,
                                        double yaw, double pitch)
{
    if (m_operateMode)
        return false;
    const FixturePlacement *source = findFixture(fixtureId);
    if (source == nullptr || source->placed)
        return false;
    FixturePlacement placement = *source;
    placement.pos = snapPosition(pos);
    placement.yaw = yaw;
    placement.pitch = pitch;
    placement.placed = true;
    placement.visible = true;
    sendRequest(QStringLiteral("PlaceFixture"),
                QVariantMap{{"placement", CommandCodec::placementToVariant(placement)}});
    return true;
}

bool VrInteraction::requestSetFixtureProperties(const FixturePlacementKey &key,
                                                const QVariantMap &properties)
{
    if (m_operateMode || properties.isEmpty())
        return false;
    const FixturePlacement *p = findPlacement(key);
    if (p == nullptr || !p->placed)
        return false;
    sendRequest(QStringLiteral("SetFixture3DProperties"),
                QVariantMap{{"key", CommandCodec::keyToVariant(key)}, {"properties", properties}});
    return true;
}

bool VrInteraction::requestRemoveFixture(const FixturePlacementKey &key)
{
    if (m_operateMode)
        return false;
    const FixturePlacement *p = findPlacement(key);
    if (p == nullptr || !p->placed)
        return false;
    sendRequest(QStringLiteral("RemoveFixture"),
                QVariantMap{{"key", CommandCodec::keyToVariant(key)}});
    return true;
}

bool VrInteraction::requestMoveScreen(int screenId, const QVector3D &pos)
{
    if (m_operateMode || findScreen(screenId) == nullptr)
        return false;
    sendRequest(QStringLiteral("MoveScreen"),
                QVariantMap{{"id", screenId}, {"pos", snapPosition(pos)}});
    return true;
}

bool VrInteraction::requestRotateScreen(int screenId, double yawDeg, double pitchDeg)
{
    if (m_operateMode || findScreen(screenId) == nullptr)
        return false;
    QVariantMap params{{"id", screenId}};
    if (qIsFinite(yawDeg))
        params["yawDeg"] = snapAngleDeg(yawDeg);
    if (qIsFinite(pitchDeg))
        params["pitchDeg"] = qBound(-90.0, pitchDeg, 90.0);
    if (!params.contains("yawDeg") && !params.contains("pitchDeg"))
        return false;
    sendRequest(QStringLiteral("RotateScreen"), params);
    return true;
}

bool VrInteraction::requestSetScreenProperties(int screenId,
                                               const QVariantMap &properties)
{
    if (m_operateMode || properties.isEmpty() || findScreen(screenId) == nullptr)
        return false;
    sendRequest(QStringLiteral("SetScreenProperties"),
                QVariantMap{{"id", screenId}, {"properties", properties}});
    return true;
}

bool VrInteraction::requestAddScreen(const ScreenDesc &screen)
{
    if (m_operateMode)
        return false;
    ScreenDesc created = screen;
    created.id = 0;
    created.placed = true;
    sendRequest(QStringLiteral("AddScreen"),
                QVariantMap{{"screen", CommandCodec::screenToVariant(created)}});
    return true;
}

bool VrInteraction::requestRemoveScreen(int screenId)
{
    if (m_operateMode || findScreen(screenId) == nullptr)
        return false;
    sendRequest(QStringLiteral("RemoveScreen"), QVariantMap{{"id", screenId}});
    return true;
}

bool VrInteraction::requestSetScreensEnabled(bool enabled)
{
    if (m_operateMode)
        return false;
    sendRequest(QStringLiteral("SetScreensEnabled"),
                QVariantMap{{"enabled", enabled}});
    return true;
}

bool VrInteraction::requestCreateTruss(const TrussPiece &prototype, const QVector3D &pos,
                                       double yaw, int snapTrussId, int snapPort,
                                       bool snapToGrid)
{
    if (m_operateMode)
        return false;
    TrussPiece truss = prototype;
    QVariantMap params;
    if (snapTrussId > 0 && snapPort >= 0)
    {
        const TrussPiece *host = findTruss(snapTrussId);
        if (host != nullptr)
        {
            QVector3D snappedPos;
            QQuaternion snappedRot;
            if (placeTrussOnPort(truss, *host, snapPort, snappedPos, snappedRot))
            {
                int nextId = 1;
                for (const TrussPiece &t : m_scene.trusses)
                    nextId = qMax(nextId, t.id + 1);
                truss.id = nextId;
                truss.rot = snappedRot;
                truss.pos = snappedPos;
                TrussLinkData link;
                link.a = snapTrussId;
                link.aPort = snapPort;
                link.b = nextId;
                link.bPort = 0;
                const TrussXformData ma{ host->rot, host->pos };
                TrussXformData mb{ snappedRot, snappedPos };
                const TrussXformData rel = ma.inverse().compose(mb);
                link.relRot = rel.rot.normalized();
                link.relT = rel.t;
                params["truss"] = CommandCodec::trussToVariant(truss);
                params["links"] = QVariantList{ CommandCodec::linkToVariant(link) };
                sendRequest(QStringLiteral("AddTruss"), params);
                return true;
            }
        }
    }
    truss.id = 0;
    truss.pos = snapToGrid ? snapPosition(pos) : pos;
    truss.rot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(yaw));
    params["truss"] = CommandCodec::trussToVariant(truss);
    sendRequest(QStringLiteral("AddTruss"), params);
    return true;
}

bool VrInteraction::requestCreateTrussOriented(const TrussPiece &prototype,
                                               const QVector3D &pos,
                                               const QQuaternion &rotation)
{
    if (m_operateMode)
        return false;
    TrussPiece truss = prototype;
    truss.id = 0;
    truss.pos = pos;
    truss.rot = rotation.normalized();
    sendRequest(QStringLiteral("AddTruss"),
                QVariantMap{{"truss", CommandCodec::trussToVariant(truss)}});
    return true;
}

bool VrInteraction::requestCreateTrussLinked(const TrussPiece &prototype,
                                             const QVector3D &pos,
                                             const QQuaternion &rotation,
                                             int hostId, int hostPort)
{
    if (m_operateMode)
        return false;
    const TrussPiece *host = findTruss(hostId);
    if (host == nullptr || hostPort < 0)
        return false;
    int nextId = 1;
    for (const TrussPiece &t : m_scene.trusses)
        nextId = qMax(nextId, t.id + 1);
    TrussPiece truss = prototype;
    truss.id = nextId;
    truss.pos = pos;
    truss.rot = rotation.normalized();
    TrussLinkData link;
    link.a = hostId;
    link.aPort = hostPort;
    link.b = nextId;
    link.bPort = 0;
    const TrussXformData ma{ host->rot, host->pos };
    const TrussXformData mb{ truss.rot, truss.pos };
    const TrussXformData rel = ma.inverse().compose(mb);
    link.relRot = rel.rot.normalized();
    link.relT = rel.t;
    sendRequest(QStringLiteral("AddTruss"),
                QVariantMap{{"truss", CommandCodec::trussToVariant(truss)},
                            {"links", QVariantList{ CommandCodec::linkToVariant(link) }}});
    return true;
}

bool VrInteraction::requestLinkPorts(int aId, int aPort, int bId, int bPort)
{
    if (m_operateMode)
        return false;
    if (findTruss(aId) == nullptr || findTruss(bId) == nullptr)
        return false;
    sendRequest(QStringLiteral("LinkTrussPorts"),
                QVariantMap{{"a", aId}, {"aPort", aPort}, {"b", bId}, {"bPort", bPort}});
    return true;
}

bool VrInteraction::requestSetEnvironment(const EnvironmentDesc &environment)
{
    if (m_operateMode)
        return false;
    m_envTransaction = sendRequest(
                QStringLiteral("SetEnvironment"),
                QVariantMap{{"environment", CommandCodec::environmentToVariant(environment)}});
    return true;
}

bool VrInteraction::requestSetMolleton(int side, bool enabled)
{
    if (m_operateMode || side < 0 || side >= kMolletonSideCount)
        return false;
    bool exists = false;
    for (const MolletonSurface &surface : detectMolletonSurfaces(m_scene))
        if (int(surface.side) == side)
            exists = true;
    if (!exists)
        return false;
    sendRequest(QStringLiteral("SetMolleton"),
                QVariantMap{{"side", side}, {"enabled", enabled}});
    return true;
}

void VrInteraction::updateEnvironmentDrag(const VrInputFrame &frame)
{
    const VrControllerFrame &ctrl = frame.dominant;
    if (!m_envDragging)
    {
        if (m_operateMode || !ctrl.gripPressed || !ctrl.valid)
            return;
        const float floorZ = float(m_scene.room.minZ +
                                   (m_envPreviewActive ? m_envPreview.offset.z()
                                                       : m_scene.environment.offset.z()));
        double t = 0.0;
        QVector3D hit;
        if (!rayPlane(ctrl.aimOrigin, ctrl.aimDirection,
                      QVector3D(0, 0, floorZ), QVector3D(0, 0, 1), t, hit))
            return;
        m_envDragging = true;
        m_envDragStartHit = hit;
        m_envDragStartOffset = m_envPreviewActive ? m_envPreview.offset
                                                  : m_scene.environment.offset;
        m_envPreview = m_scene.environment;
        m_envPreview.offset = m_envDragStartOffset;
        m_envPreviewActive = true;
        setNotice(tr("Align environment: drag on the floor (height and yaw locked), "
                     "or use trigger on two model/real corner pairs."), false);
        return;
    }
    if (ctrl.cancelPressed)
    {
        cancelEnvironmentDrag(tr("Environment alignment cancelled."));
        return;
    }
    const float floorZ = float(m_scene.room.minZ + m_envDragStartOffset.z());
    double t = 0.0;
    QVector3D hit;
    const bool ok = rayPlane(ctrl.aimOrigin, ctrl.aimDirection,
                             QVector3D(0, 0, floorZ), QVector3D(0, 0, 1), t, hit);
    if (ok)
    {
        QVector3D offset = m_envDragStartOffset;
        offset.setX(m_envDragStartOffset.x() + (hit.x() - m_envDragStartHit.x()));
        offset.setY(m_envDragStartOffset.y() + (hit.y() - m_envDragStartHit.y()));
        if (m_config.gridSnap > 0.0001)
        {
            offset.setX(float(qRound(offset.x() / m_config.gridSnap) * m_config.gridSnap));
            offset.setY(float(qRound(offset.y() / m_config.gridSnap) * m_config.gridSnap));
        }
        m_envPreview.offset = offset;
    }
    if (ctrl.gripReleased || !ctrl.gripDown)
    {
        const bool changed = (m_envPreview.offset - m_envDragStartOffset).lengthSquared() > 1e-6f;
        m_envDragging = false;
        if (changed)
        {
            if (requestSetEnvironment(m_envPreview))
                setNotice(tr("Environment alignment committed."), false);
            else
                cancelEnvironmentDrag(tr("Operate mode - editing is disabled; switch to Design to edit."));
        }
        else
            cancelEnvironmentDrag();
    }
}

void VrInteraction::cancelEnvironmentDrag(const QString &reason)
{
    m_envDragging = false;
    m_envPreviewActive = false;
    m_envPreview = EnvironmentDesc();
    m_envTransaction = 0;
    if (!reason.isEmpty())
        setNotice(reason, false);
}

bool VrInteraction::solveEnvironmentAlignment(
        const QVector2D &modelA, const QVector2D &modelB,
        const QVector2D &realA, const QVector2D &realB,
        double &yawDeg, QVector2D &offset)
{
    const QVector2D vm = modelB - modelA;
    const QVector2D vr = realB - realA;
    if (vm.lengthSquared() < 1e-8f || vr.lengthSquared() < 1e-8f)
        return false;
    const double angleModel = qAtan2(double(vm.y()), double(vm.x()));
    const double angleReal = qAtan2(double(vr.y()), double(vr.x()));
    yawDeg = qRadiansToDegrees(angleReal - angleModel);
    while (yawDeg > 180.0) yawDeg -= 360.0;
    while (yawDeg <= -180.0) yawDeg += 360.0;
    const float rad = float(qDegreesToRadians(yawDeg));
    const float c = qCos(rad), s = qSin(rad);
    const QVector2D rotatedA(float(c * modelA.x() - s * modelA.y()),
                             float(s * modelA.x() + c * modelA.y()));
    offset = realA - rotatedA;
    return qIsFinite(yawDeg) && qIsFinite(offset.x()) && qIsFinite(offset.y());
}

void VrInteraction::setEnvironmentAlignModelPoint(const QVector2D &modelLocalPoint)
{
    if (m_tool != VrTool::AlignEnvironment || m_operateMode || m_alignCount >= 2)
        return;
    m_alignModel[m_alignCount] = modelLocalPoint;
    if (m_alignHasReal)
    {
        m_alignHasReal = false;
        ++m_alignCount;
        if (m_alignCount == 2)
        {
            double yaw = 0.0;
            QVector2D offset;
            if (!solveEnvironmentAlignment(m_alignModel[0], m_alignModel[1],
                                           m_alignReal[0], m_alignReal[1], yaw, offset))
            {
                cancelEnvironmentAlignment();
                setNotice(tr("Environment alignment failed: corners are too close together."), true);
                return;
            }
            EnvironmentDesc desc = m_scene.environment;
            desc.yaw = yaw;
            desc.offset.setX(offset.x());
            desc.offset.setY(offset.y());
            requestSetEnvironment(desc);
            m_alignCount = 0;
            setNotice(tr("Environment alignment committed."), false);
        }
        else
        {
            setNotice(tr("First corner aligned; mark the second model/real corner pair."), false);
        }
        return;
    }
    m_alignHasModel = true;
    setNotice(tr("Model corner marked; now select the matching real corner with the secondary controller."),
              false);
}

void VrInteraction::setEnvironmentAlignRealPoint(const QVector2D &roomCenterRelativePoint)
{
    if (m_tool != VrTool::AlignEnvironment || m_operateMode || m_alignCount >= 2)
        return;
    m_alignReal[m_alignCount] = roomCenterRelativePoint;
    if (!m_alignHasModel)
    {
        m_alignHasReal = true;
        setNotice(tr("Real corner marked; now select the matching model corner with the dominant controller."),
                  false);
        return;
    }
    m_alignHasModel = false;
    ++m_alignCount;
    if (m_alignCount < 2)
    {
        setNotice(tr("First corner aligned; mark the second model/real corner pair."), false);
        return;
    }
    double yaw = 0.0;
    QVector2D offset;
    if (!solveEnvironmentAlignment(m_alignModel[0], m_alignModel[1],
                                   m_alignReal[0], m_alignReal[1], yaw, offset))
    {
        cancelEnvironmentAlignment();
        setNotice(tr("Environment alignment failed: corners are too close together."), true);
        return;
    }
    EnvironmentDesc desc = m_scene.environment;
    desc.yaw = yaw;
    desc.offset.setX(offset.x());
    desc.offset.setY(offset.y());
    requestSetEnvironment(desc);
    m_alignCount = 0;
    setNotice(tr("Environment alignment committed."), false);
}

void VrInteraction::cancelEnvironmentAlignment()
{
    m_alignCount = 0;
    m_alignHasModel = false;
    m_alignHasReal = false;
}

VrInteractionPreview VrInteraction::preview() const
{
    VrInteractionPreview p;
    p.selected = m_selected;
    p.hover = m_hover;
    p.tool = m_tool;
    p.drag = (m_drag == VrDragKind::Grab && m_gripRotateMode) ? VrDragKind::RotateZ : m_drag;
    p.dragging = m_drag != VrDragKind::None;
    p.waiting = !m_pending.isEmpty();
    p.operateMode = m_operateMode;
    p.trackingValid = m_trackingValid;
    p.hasNotice = !m_notice.isEmpty();
    p.noticeIsError = m_noticeError;
    p.notice = m_notice;
    p.lastResultValid = m_lastResultValid;
    p.lastResultAccepted = m_lastResultAccepted;
    p.lastResultTransaction = m_lastResultTx;
    p.lastResultReason = m_lastResultReason;
    p.ghost = m_ghost;
    p.hasEnvironmentPreview = m_envPreviewActive;
    p.environmentPreview = m_envPreview;
    p.hoverMolleton = (m_tool == VrTool::Molleton) ? m_hoverMolleton : -1;
    if (m_tool == VrTool::Link)
    {
        for (const TrussPiece &truss : m_scene.trusses)
        {
            if (!truss.visible)
                continue;
            const QList<TrussPortData> ports = trussLocalPorts(
                        truss.type, truss.length, truss.width, truss.height);
            const TrussXformData xf{ truss.rot, truss.pos };
            for (int i = 0; i < ports.size(); ++i)
            {
                VrLinkPortPreview marker;
                marker.pos = xf.apply(ports.at(i).localPos);
                marker.direction = truss.rot.rotatedVector(
                            ports.at(i).localDir).normalized();
                const VrSelection sel{ VrObjectType::TrussPort, truss.id, i };
                marker.linked = portIsLinked(sel);
                marker.hovered = (m_hover.type == VrObjectType::TrussPort &&
                                  m_hover.id == truss.id && m_hover.subPart == i);
                marker.source = (m_hasLinkSource && m_linkSource.type == VrObjectType::TrussPort &&
                                 m_linkSource.id == truss.id && m_linkSource.subPart == i);
                p.linkPorts << marker;
            }
        }
    }
    return p;
}

} // namespace vr
} // namespace preview3d
