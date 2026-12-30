/*
  Q Light Controller Plus
  hostscene.cpp
*/

#include <QMatrix4x4>
#include <QRandomGenerator>
#include <QtMath>

#include "hostscene.h"
#include "protocol/snapshotcodec.h"
#include "lighting/fixturedescriptor.h"
#include "scene/trussgeometry.h"
#include "scene/molleton.h"

namespace preview3d
{
namespace vr
{

namespace
{

QColor srgbFromLinear(const QVector3D &c)
{
    auto conv = [](float v) {
        v = qBound(0.0f, v, 1.0f);
        return (v <= 0.0031308f) ? (12.92f * v)
                                 : (1.055f * qPow(v, 1.0f / 2.4f) - 0.055f);
    };
    return QColor::fromRgbF(conv(c.x()), conv(c.y()), conv(c.z()));
}

FixtureModel modelForVisual(FixtureVisualType type)
{
    switch (type)
    {
    case FixtureVisualType::Dimmer: return FixtureModel::Dimmer;
    case FixtureVisualType::Lamp: return FixtureModel::Lamp;
    case FixtureVisualType::Par: return FixtureModel::Par;
    case FixtureVisualType::Bar: return FixtureModel::Bar;
    case FixtureVisualType::Derby: return FixtureModel::Derby;
    case FixtureVisualType::MovingHead: return FixtureModel::MovingHead;
    case FixtureVisualType::Scanner: return FixtureModel::Scanner;
    case FixtureVisualType::Strobe: return FixtureModel::Strobe;
    case FixtureVisualType::Laser: return FixtureModel::Laser;
    case FixtureVisualType::Smoke: return FixtureModel::Smoke;
    }
    return FixtureModel::Par;
}

} // namespace

HostSceneTranslator::HostSceneTranslator()
{
}

void HostSceneTranslator::clear()
{
    m_scene = Preview3DScene();
    m_descriptors.clear();
    m_environmentAsset.clear();
    m_live = SceneLiveState();
    m_lastLiveTime = 0.0;
    m_smoke.clear();
    m_smokeTime = 0.0;
    m_smokeLastTime.clear();
    m_collision.clear();
    m_molletonSurfaces.clear();
    m_collisionValid = false;
    m_warnings.clear();
    m_stats = HostSceneStats();
}

bool HostSceneTranslator::updateSnapshot(const QByteArray &sceneBytes, QString *error)
{
    Preview3DScene scene;
    if (!SceneSnapshotCodec::decode(sceneBytes, scene, error))
        return false;
    if (scene.room.minX > scene.room.maxX || scene.room.minY > scene.room.maxY ||
        scene.room.minZ > scene.room.maxZ)
    {
        if (error) *error = QStringLiteral("invalid room bounds in scene snapshot");
        return false;
    }
    m_scene = scene;
    m_descriptors.clear();
    for (const FixtureDescriptor &d : scene.descriptors)
        m_descriptors.insert(d.fixtureId, d);
    m_environmentAsset.clear();
    if (scene.environment.mode == EnvironmentMode::Imported)
    {
        if (scene.environment.sourceHash.isEmpty())
        {
            m_warnings << QStringLiteral("Environment asset hash is empty; using the room cuboid.");
        }
        else
        {
            QString assetError;
            m_environmentAsset = EnvironmentAsset::fromStore(scene.environment.sourceHash, &assetError);
            if (m_environmentAsset.isNull())
                m_warnings << QStringLiteral("Environment asset %1 unavailable (%2); using cuboid.")
                              .arg(scene.environment.sourceHash, assetError);
            else if (!scene.environment.embedded && !scene.environment.linkedHash.isEmpty())
            {
                /* Linked source hashes are verified by the main app; host uses the
                   normalized cache asset identified by the snapshot hash. */
            }
        }
    }
    m_live = SceneLiveState();
    m_molletonSurfaces.clear();
    for (const MolletonSurface &surface : detectMolletonSurfaces(m_scene))
    {
        Preview3DMolletonSurfaceSnapshot snap;
        snap.side = surface.side;
        snap.center = surface.center;
        snap.normal = surface.normal;
        snap.tangent = surface.tangent;
        snap.width = surface.width;
        snap.height = surface.height;
        snap.topZ = surface.topZ;
        snap.bottomZ = surface.bottomZ;
        snap.enabled = molletonSideEnabled(m_scene.molletonSides, int(surface.side));
        m_molletonSurfaces << snap;
    }
    m_collisionValid = false;
    rebuildCollisionWorld();
    return true;
}

bool HostSceneTranslator::updateLiveState(const QByteArray &liveBytes, QString *error)
{
    SceneLiveState live;
    if (!SceneSnapshotCodec::decodeLiveState(liveBytes, live, error))
        return false;
    if (live.source == LiveSource::None)
    {
        m_live = SceneLiveState();
        m_live.source = LiveSource::None;
        return true;
    }
    m_live = live;
    m_lastLiveTime = live.timeSeconds;
    return true;
}

void HostSceneTranslator::rebuildCollisionWorld()
{
    m_collision.clear();
    const RoomBounds &bounds = m_scene.room;
    const bool imported = (m_scene.environment.mode == EnvironmentMode::Imported &&
                           !m_environmentAsset.isNull() && m_environmentAsset->isValid());
    if (imported)
    {
        m_collision.addStage(bounds);
        if (m_scene.environment.collision)
            m_collision.addEnvironment(m_scene.environment, bounds, m_environmentAsset->model);
    }
    else
    {
        m_collision.addRoomStage(bounds);
    }
    for (const TrussPiece &truss : m_scene.trusses)
    {
        if (truss.visible)
            m_collision.addTruss(truss);
    }
    for (const FixturePlacement &placement : m_scene.placements)
    {
        if (!placement.placed || !placement.visible)
            continue;
        auto it = m_descriptors.constFind(placement.key.fixtureId);
        if (it != m_descriptors.constEnd())
            m_collision.addFixture(it.value(), placement);
    }
    for (const Preview3DMolletonSurfaceSnapshot &surface : m_molletonSurfaces)
    {
        if (!surface.enabled)
            continue;
        const QVector3D halfT = surface.tangent * float(surface.width * 0.5);
        const QVector3D c0 = QVector3D(surface.center.x(), surface.center.y(),
                                       float(surface.bottomZ)) - halfT;
        const QVector3D c1 = QVector3D(surface.center.x(), surface.center.y(),
                                       float(surface.bottomZ)) + halfT;
        const QVector3D c2 = QVector3D(surface.center.x(), surface.center.y(),
                                       float(surface.topZ)) + halfT;
        const QVector3D c3 = QVector3D(surface.center.x(), surface.center.y(),
                                       float(surface.topZ)) - halfT;
        CollisionMesh mesh;
        mesh.name = QStringLiteral("molleton:%1").arg(int(surface.side));
        CollisionTriangle t1;
        t1.a = c0; t1.b = c1; t1.c = c2;
        t1.doubleSided = true;
        t1.material = CollisionMaterial::Opaque;
        CollisionTriangle t2;
        t2.a = c0; t2.b = c2; t2.c = c3;
        t2.doubleSided = true;
        t2.material = CollisionMaterial::Opaque;
        mesh.triangles << t1 << t2;
        mesh.bounds = computeMeshBounds(mesh.triangles);
        const QString key = QStringLiteral("molleton:%1:%2:%3:%4")
                .arg(int(surface.side))
                .arg(double(surface.width), 0, 'f', 3)
                .arg(double(surface.height), 0, 'f', 3)
                .arg(double(surface.center.x() + surface.center.y()), 0, 'f', 3);
        if (!m_collision.hasPrototype(key))
            m_collision.addPrototype(key, mesh);
        m_collision.addInstance(CollisionObjectKey{
                                    CollisionObjectType::Molleton,
                                    int(surface.side), 0 },
                                key, QQuaternion(), QVector3D());
    }
    m_collisionValid = true;
}

double HostSceneTranslator::beamLength(const QVector3D &origin, const QVector3D &direction,
                                       quint32 fixtureId) const
{
    if (!m_collisionValid)
        return 4.0;
    CollisionQuery query;
    query.includeEmissive = false;
    query.ignoreFixtureId = int(fixtureId);
    query.maxDistance = 60.0;
    const CollisionHit hit = m_collision.closestHit(origin, direction, query);
    if (hit.hit)
        return qMax(0.1, hit.t);
    return 30.0;
}

void HostSceneTranslator::updateSmokeForFrame(double timeSeconds)
{
    const double dt = qBound(0.0, timeSeconds - m_smokeTime, 0.1);
    m_smokeTime = qMax(m_smokeTime, timeSeconds);
    const LiveSource source = m_live.source;
    QList<quint32> ids;
    for (const FixturePlacement &p : m_scene.placements)
    {
        if (!p.placed || !p.visible)
            continue;
        auto descIt = m_descriptors.constFind(p.key.fixtureId);
        if (descIt == m_descriptors.constEnd() || !descIt.value().isSmoke)
            continue;
        const FixtureDescriptor &desc = descIt.value();
        FixtureLiveState ls;
        auto liveIt = m_live.fixtures.constFind(p.key.fixtureId);
        if (liveIt != m_live.fixtures.constEnd())
            ls = liveIt.value();
        const double smokeOut = (source != LiveSource::None)
                ? SmokeSimulator::smokeOutputFor(desc, ls) : 0.0;
        m_smoke.setBounds(m_scene.room);
        m_smoke.setEmission(p.key.fixtureId, desc.isHazer, smokeOut, p, desc);
        ids << p.key.fixtureId;
        Q_UNUSED(dt);
    }
    m_smoke.retainFixtures(ids);
    if (dt > 0.0)
        m_smoke.advance(dt);
}

bool HostSceneTranslator::raycastEnvironment(const QVector3D &origin,
                                             const QVector3D &direction,
                                             QVector3D &worldHit) const
{
    if (!m_collisionValid)
        return false;
    CollisionQuery query;
    query.includeEmissive = false;
    query.maxDistance = 100.0;
    const CollisionHit hit = m_collision.closestHit(origin, direction, query);
    if (!hit.hit || hit.object.type != CollisionObjectType::Environment)
        return false;
    worldHit = hit.point;
    return true;
}

bool HostSceneTranslator::raycastScene(const QVector3D &origin,
                                       const QVector3D &direction,
                                       CollisionHit &hit, double maxDistance) const
{
    hit = CollisionHit();
    if (!m_collisionValid || maxDistance <= 0.0)
        return false;
    CollisionQuery query;
    query.maxDistance = maxDistance;
    hit = m_collision.closestHit(origin, direction, query);
    return hit.hit;
}

bool HostSceneTranslator::raycastMolleton(const QVector3D &origin,
                                          const QVector3D &direction,
                                          int &side, double &t) const
{
    QList<MolletonSurface> surfaces;
    surfaces.reserve(m_molletonSurfaces.size());
    for (const Preview3DMolletonSurfaceSnapshot &cached : m_molletonSurfaces)
    {
        MolletonSurface surface;
        surface.side = cached.side;
        surface.center = cached.center;
        surface.normal = cached.normal;
        surface.tangent = cached.tangent;
        surface.width = cached.width;
        surface.height = cached.height;
        surface.topZ = cached.topZ;
        surface.bottomZ = cached.bottomZ;
        surface.valid = true;
        surfaces << surface;
    }
    return molletonSurfaceHit(surfaces, origin, direction, side, t);
}

void HostSceneTranslator::setFrameView(
        Preview3DSceneFrame &frame, const QVector3D &eye, const QVector3D &target,
        const QVector3D &up, double fovY, const QSize &viewport,
        double devicePixelRatio, double resolutionScale) const
{
    frame.viewport = viewport;
    frame.devicePixelRatio = devicePixelRatio;
    frame.resolutionScale = resolutionScale;
    const QVector3D viewEye = eye;
    QVector3D viewUp = up.normalized();
    if (viewUp.lengthSquared() < 1e-6f)
        viewUp = QVector3D(0, 0, 1);
    QVector3D fwd = (target - viewEye).normalized();
    if (fwd.lengthSquared() < 1e-6f)
        fwd = QVector3D(0, 1, 0);
    QVector3D right = QVector3D::crossProduct(fwd, viewUp).normalized();
    if (right.lengthSquared() < 1e-6f)
        right = QVector3D(1, 0, 0);
    const QVector3D trueUp = QVector3D::crossProduct(right, fwd).normalized();
    frame.eye = viewEye;
    frame.target = target;
    frame.up = trueUp;
    frame.right = right;
    frame.forward = fwd;
    frame.fovY = fovY;
    frame.nearPlane = 0.05;
    frame.asymmetricFov = false;
    frame.fovLeft = -0.5;
    frame.fovRight = 0.5;
    frame.fovUp = 0.5;
    frame.fovDown = -0.5;
}

Preview3DSceneFrame HostSceneTranslator::buildFrame(
        const QVector3D &eye, const QVector3D &target, const QVector3D &up,
        double fovY, const QSize &viewport, double devicePixelRatio,
        const VrSettings &settings, double timeSeconds, const QVector3D &eyeOffset)
{
    Preview3DSceneFrame frame;
    setFrameView(frame, eye + eyeOffset, target, up, fovY, viewport,
                 devicePixelRatio, settings.renderScale);
    frame.roomX0 = m_scene.room.minX;
    frame.roomX1 = m_scene.room.maxX;
    frame.roomY0 = m_scene.room.minY;
    frame.roomY1 = m_scene.room.maxY;
    frame.zFloor = m_scene.room.minZ;
    frame.zTop = m_scene.room.maxZ;
    frame.stageX = m_scene.room.stageX;
    frame.stageY = m_scene.room.stageY;
    frame.showGrid = m_scene.gridVisible;
    frame.beamPreview = m_scene.beamPreview;
    frame.showBeams = settings.showBeams;
    frame.ambient = m_scene.lighting.ambientLevel;
    frame.live = m_live.source != LiveSource::None;
    frame.environment = m_scene.environment;
    frame.environmentAsset = m_environmentAsset;
    frame.environmentLod = (settings.qualityTier == QStringLiteral("raster") &&
                            !m_environmentAsset.isNull()) ? 1 : 0;
    frame.hazeColor = QColor(0, 0, 0);

    const QImage screenPicture = m_scene.screenPicture.isNull()
            ? QImage() : m_scene.screenPicture.convertToFormat(QImage::Format_RGB32);
    frame.screenPicture = screenPicture;
    for (const ScreenDesc &screen : m_scene.screens)
    {
        if (!screen.placed || screen.width <= 0.0 || screen.height <= 0.0)
            continue;
        const QQuaternion rot = screen.rotation();
        auto addProp = [&](double x, double y, double z,
                           double w, double d, double h, const QColor &color) {
            Preview3DPropSnapshot prop;
            prop.pos = screen.pos + rot.rotatedVector(QVector3D(float(x), float(y), float(z)));
            prop.rotation = rot;
            prop.size = QVector3D(float(w), float(d), float(h));
            prop.color = color;
            frame.props << prop;
        };
        // Frame behind/around the display and a dark panel when no picture is shown.
        addProp(0.0, -0.03, 0.0, screen.width + 0.06, 0.05, screen.height + 0.06,
                QColor(44, 48, 56));
        if (screenPicture.isNull() || !screen.enabled)
            addProp(0.0, 0.0, 0.0, screen.width, 0.02, screen.height,
                    QColor(16, 18, 24));
        if (screenPicture.isNull() || !screen.enabled)
            continue;
        Preview3DScreenSnapshot snap;
        // The screen faces local +Y; seen from the front +X is on the left.
        for (int i = 0; i < 4; ++i)
        {
            snap.corners[i] = screen.pos + rot.rotatedVector(
                        QVector3D(float((i == 0 || i == 3 ? 0.5 : -0.5) * screen.width),
                                  0.012f,
                                  float((i < 2 ? 0.5 : -0.5) * screen.height)));
        }
        const double shape = screen.width / screen.height *
                double(screenPicture.height()) / double(screenPicture.width());
        if (shape > 1.0)
            snap.part = QRectF(0.0, 0.5 - 0.5 / shape, 1.0, 1.0 / shape);
        else
            snap.part = QRectF(0.5 - 0.5 * shape, 0.0, shape, 1.0);
        frame.screens << snap;
    }

    frame.molletonSurfaces = m_molletonSurfaces;
    for (Preview3DMolletonSurfaceSnapshot &snap : frame.molletonSurfaces)
        snap.enabled = molletonSideEnabled(m_scene.molletonSides, int(snap.side));

    m_stats = HostSceneStats();
    m_stats.triangles = 0;

    QHash<int, QSet<int> > linkedPortsByTruss;
    for (const TrussLinkData &link : m_scene.links)
    {
        linkedPortsByTruss[link.a].insert(link.aPort);
        linkedPortsByTruss[link.b].insert(link.bPort);
    }
    for (const TrussPiece &t : m_scene.trusses)
    {
        if (!t.visible)
            continue;
        const QList<TrussSegmentData> segs = trussSegments(
                    t.type, t.profile, t.length, t.width, t.height, t.bayLength,
                    t.rot, t.pos, linkedPortsByTruss.value(t.id), true);
        for (const TrussSegmentData &s : segs)
        {
            Preview3DTrussSegmentSnapshot snap;
            snap.a = s.a;
            snap.b = s.b;
            snap.radius = s.chord ? 0.030 : 0.018;
            snap.color = s.chord ? t.color : t.color.darker(125);
            snap.chord = s.chord;
            frame.trussSegments << snap;
        }
        ++m_stats.trusses;
    }

    for (const TrussLinkData &link : m_scene.links)
    {
        const TrussPiece *a = nullptr;
        const TrussPiece *b = nullptr;
        for (const TrussPiece &t : m_scene.trusses)
        {
            if (t.id == link.a) a = &t;
            if (t.id == link.b) b = &t;
        }
        const TrussPiece *source = nullptr;
        int sourcePort = -1;
        if (a != nullptr && a->visible)
        {
            source = a;
            sourcePort = link.aPort;
        }
        else if (b != nullptr && b->visible)
        {
            source = b;
            sourcePort = link.bPort;
        }
        if (source == nullptr)
            continue;
        TrussJointData joint;
        if (!trussJointData(source->type, source->length, source->width, source->height,
                            source->rot, source->pos, sourcePort,
                            a != nullptr ? a->width : source->width,
                            a != nullptr ? a->height : source->height, joint))
            continue;
        Preview3DTrussConnectorSnapshot connector;
        connector.pos = joint.position;
        connector.direction = joint.direction;
        connector.rotation = joint.rotation;
        connector.radius = joint.radius;
        connector.length = joint.length;
        connector.width = joint.width;
        connector.height = joint.height;
        connector.color = source->color.darker(120);
        frame.trussConnectors << connector;
    }

    QHash<quint32, QList<LightEmitter>> fixtureEmitters;
    for (const FixturePlacement &placement : m_scene.placements)
    {
        if (!placement.placed || !placement.visible)
            continue;
        auto descIt = m_descriptors.constFind(placement.key.fixtureId);
        FixtureDescriptor desc;
        if (descIt != m_descriptors.constEnd())
            desc = descIt.value();
        else
        {
            desc.fixtureId = placement.key.fixtureId;
            desc.name = placement.name;
            desc.typeName = placement.typeName;
            desc.model = placement.modelName;
            desc.visualType = placement.visualType;
            desc.size = placement.size;
            desc.lensMaxDeg = placement.beamDeg;
            desc.hasLight = placement.hasLight;
        }
        FixtureInstance fi;
        fi.id = placement.key.fixtureId;
        fi.headIndex = placement.key.headIndex;
        fi.linkedIndex = placement.key.linkedIndex;
        fi.name = placement.name;
        fi.pos = placement.pos;
        fi.yaw = placement.yaw;
        fi.pitch = placement.pitch;
        fi.placed = placement.placed;
        fi.visible = placement.visible;
        fi.color = placement.gelColor;
        fi.size = desc.size;
        fi.beamDeg = qMax(1.0, desc.lensMaxDeg > 0.0 ? desc.lensMaxDeg : placement.beamDeg);
        fi.model = modelForVisual(desc.visualType);
        fi.ledCols = qMax(1, desc.ledCols);
        fi.ledRows = qMax(1, desc.ledRows);
        fi.hasWhiteBar = preview3d::fixtureHasWhiteBar(desc);
        fi.lightPowerScale = preview3d::fixturePowerScale(desc);
        fi.hazer = desc.isHazer;
        fi.hasLight = desc.hasLight;
        fi.smokeIntensity = placement.smokeIntensity;

        FixtureLiveState live;
        auto liveIt = m_live.fixtures.constFind(fi.id);
        if (liveIt != m_live.fixtures.constEnd())
            live = liveIt.value();
        static FixtureLiveState defaultLive;
        const FixtureLiveState &effectiveLive = (m_live.source != LiveSource::None)
                ? (liveIt != m_live.fixtures.constEnd() ? live : defaultLive) : defaultLive;
        const QList<LightEmitter> emitters = m_solver.solve(desc, placement, effectiveLive,
                                                            timeSeconds);
        fixtureEmitters.insert(fi.id, emitters);

        if (m_live.source != LiveSource::None)
        {
            fi.live = true;
            // Dark unless the solver produces an active emitter for this
            // fixture/head (prevents default liveColor/liveIntensity=1 from
            // lighting fixtures that have zero DMX values).
            fi.liveColor = fi.color;
            fi.liveIntensity = 0.0;
            fi.lightColor = fi.color;
            fi.lightIntensity = 0.0;
            fi.whiteBarColor = QColor(255, 255, 255);
            fi.whiteBarIntensity = 0.0;
            if (desc.isSmoke)
                fi.smokeIntensity = SmokeSimulator::smokeOutputFor(desc, effectiveLive);
            const LightEmitter *base = nullptr;
            for (const LightEmitter &em : emitters)
            {
                if (em.headIndex == 0 && em.prismFaceIndex == 0)
                { base = &em; break; }
            }
            if (base == nullptr && !emitters.isEmpty())
                base = &emitters.first();
            if (base != nullptr)
            {
                fi.liveColor = srgbFromLinear(base->linearColor);
                fi.liveIntensity = qBound(0.0, base->intensity, 1.0);
                for (const QVector3D &wc : base->wheelColors)
                    fi.liveBeamColors << srgbFromLinear(wc);
                fi.liveColorWheelPhase = base->wheelPhase;
                fi.liveGobo = base->goboPath;
                fi.liveGoboRotation = base->goboRotationRad;
                fi.livePrismFaces = base->prismFaces;
                fi.livePrismRotation = base->prismRotationRad;
                fi.livePrismSpread = base->prismSpreadDeg;
                if (desc.visualType == FixtureVisualType::MovingHead ||
                    desc.visualType == FixtureVisualType::Scanner)
                {
                    fi.liveDir = base->forward;
                    fi.liveDirValid = true;
                }
                if (desc.isSmoke)
                {
                    fi.lightColor = fi.liveColor;
                    fi.lightIntensity = fi.liveIntensity;
                }
            }
            else if (desc.isSmoke)
            {
                fi.liveIntensity = 0.0;
                fi.lightIntensity = 0.0;
            }
            if (desc.headCount > 1 || fi.hasWhiteBar)
            {
                for (int h = 0; h < desc.headCount; ++h)
                {
                    const LightEmitter *hb = nullptr;
                    for (const LightEmitter &em : emitters)
                        if (em.headIndex == h && em.prismFaceIndex == 0)
                        { hb = &em; break; }
                    if (hb == nullptr)
                        for (const LightEmitter &em : emitters)
                            if (em.headIndex == h) { hb = &em; break; }
                    if (hb != nullptr)
                    {
                        fi.liveHeads << srgbFromLinear(hb->linearColor);
                        fi.liveHeadIntensity << qBound(0.0, hb->intensity, 1.0);
                    }
                    else
                    {
                        fi.liveHeads << fi.color;
                        fi.liveHeadIntensity << 0.0;
                    }
                }
            }
            for (const LightEmitter &em : emitters)
            {
                if (em.headIndex < 0)
                {
                    fi.whiteBarColor = srgbFromLinear(em.linearColor);
                    fi.whiteBarIntensity = qBound(0.0, em.intensity, 1.0);
                }
            }
        }
        frame.fixtures << fi;
        ++m_stats.fixtures;
    }

    if (settings.showBeams &&
        (m_live.source != LiveSource::None || m_scene.beamPreview))
    {
        for (const FixtureInstance &fi : frame.fixtures)
        {
            if (!fi.visible)
                continue;
            const QList<LightEmitter> &emitters = fixtureEmitters.value(fi.id);
            for (const LightEmitter &em : emitters)
            {
                if (!em.visible || em.intensity <= 0.005)
                    continue;
                const QVector3D dir = em.forward.normalized();
                if (dir.lengthSquared() < 1e-6f)
                    continue;
                const double length = beamLength(em.origin, dir, fi.id);
                Preview3DBeamSnapshot beam;
                beam.origin = em.origin;
                beam.rotation = QQuaternion::rotationTo(QVector3D(0, 1, 0), dir);
                const QVector3D linear = em.linearColor * float(qMax(0.0, em.intensity));
                QColor color = srgbFromLinear(linear);
                color.setAlpha(255);
                beam.color = color;
                beam.alpha = qBound(0, int(85.0 * qMin(1.0, em.intensity)), 90);
                beam.length = qMax(0.1, length);
                if (em.kind == EmitterKind::Rectangular && em.rectWidth > 0.001 &&
                    em.rectHeight > 0.001)
                {
                    beam.rectangular = true;
                    beam.halfWidth = em.rectWidth * 0.5;
                    beam.halfHeight = em.rectHeight * 0.5;
                    beam.spread = qTan(qDegreesToRadians(qBound(1.0, em.outerConeDeg, 120.0) * 0.5))
                            * beam.length;
                }
                else
                {
                    beam.beamDeg = qBound(1.0, em.outerConeDeg, 160.0);
                }
                if (!em.goboPath.isEmpty())
                {
                    beam.gobo = em.goboPath;
                    beam.goboRotation = em.goboRotationRad;
                }
                frame.beams << beam;
                ++m_stats.beams;
            }
        }
    }

    updateSmokeForFrame(timeSeconds);
    frame.smokeHaze = m_smoke.hazeLevel();
    frame.smokeFog = m_smoke.fogLevel();
    if (frame.smokeHaze > 0.01 || frame.smokeFog > 0.01)
    {
        frame.haze = true;
        frame.hazeDensity = 0.018 + frame.smokeHaze * 0.06 + frame.smokeFog * 0.012;
    }
    for (const FixturePlacement &p : m_scene.placements)
    {
        const QList<SmokeParticle> &particles = m_smoke.particles(p.key.fixtureId);
        for (const SmokeParticle &particle : particles)
        {
            if (particle.alpha <= 0.003)
                continue;
            Preview3DSmokeSnapshot smoke;
            smoke.pos = particle.pos;
            smoke.size = particle.size;
            smoke.alpha = particle.haze ? particle.alpha * 0.35 : particle.alpha;
            smoke.haze = particle.haze;
            smoke.color = particle.color;
            frame.smoke << smoke;
            ++m_stats.smokeParticles;
        }
    }
    return frame;
}

} // namespace vr
} // namespace preview3d
