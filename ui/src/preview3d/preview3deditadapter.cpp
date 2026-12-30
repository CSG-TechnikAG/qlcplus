/*
  Q Light Controller Plus
  preview3deditadapter.cpp
*/

#include <QColor>
#include <QQueue>
#include <QSet>
#include <algorithm>
#include <QtMath>

#include "preview3deditadapter.h"
#include "scene/molleton.h"
#include "doc.h"
#include "fixturescene.h"
#include "trussscene.h"
#include "monitorproperties.h"
#include "stagegeometry.h"
#include "visuals/screenscene.h"

using namespace preview3d;

static_assert(int(Truss::Box) == int(TrussType::Box) &&
              int(Truss::Triangle) == int(TrussType::Triangle) &&
              int(Truss::Cross6) == int(TrussType::Cross6),
              "Truss::Type and preview3d::TrussType must stay aligned");

namespace
{

PreviewItem previewItemFromVariant(const QVariantMap &m)
{
    PreviewItem item;
    item.m_position = m.value("position").value<QVector3D>();
    item.m_rotation = m.value("rotation").value<QVector3D>();
    item.m_scale = m.contains("scale") ? m.value("scale").value<QVector3D>() : QVector3D(1, 1, 1);
    item.m_name = m.value("name").toString();
    item.m_resource = m.value("resource").toString();
    item.m_color = m.value("color").value<QColor>();
    item.m_zoom = m.value("zoom").toInt();
    item.m_flags = m.value("flags").toUInt();
    return item;
}

QVariantMap previewItemToVariant(const PreviewItem &item)
{
    QVariantMap m;
    m["position"] = item.m_position;
    m["rotation"] = item.m_rotation;
    m["scale"] = item.m_scale;
    m["name"] = item.m_name;
    m["resource"] = item.m_resource;
    m["color"] = item.m_color;
    m["zoom"] = item.m_zoom;
    m["flags"] = item.m_flags;
    return m;
}

QVariantMap fixturePreviewItemToVariant(const FixturePreviewItem &item)
{
    QVariantMap m;
    m["base"] = previewItemToVariant(item.m_baseItem);
    QVariantMap subs;
    for (auto it = item.m_subItems.constBegin(); it != item.m_subItems.constEnd(); ++it)
        subs[QString::number(it.key())] = previewItemToVariant(it.value());
    m["subItems"] = subs;
    return m;
}

bool fixturePreviewItemFromVariant(const QVariantMap &m, FixturePreviewItem &item)
{
    if (!m.contains("base"))
        return false;
    item.m_baseItem = previewItemFromVariant(m.value("base").toMap());
    item.m_subItems.clear();
    const QVariantMap subs = m.value("subItems").toMap();
    for (auto it = subs.constBegin(); it != subs.constEnd(); ++it)
    {
        bool ok = false;
        const quint32 subId = it.key().toUInt(&ok);
        if (ok)
            item.m_subItems.insert(subId, previewItemFromVariant(it.value().toMap()));
    }
    return true;
}

TrussPiece toCoreTruss(const Truss &t)
{
    TrussPiece piece;
    piece.id = t.id;
    piece.type = static_cast<TrussType>(int(t.type));
    piece.profile = static_cast<TrussType>(int(t.profile));
    piece.length = t.length;
    piece.width = t.width;
    piece.height = t.height;
    piece.bayLength = t.bayLength;
    piece.pos = t.pos;
    piece.rot = t.rot;
    piece.visible = t.visible;
    piece.color = t.color;
    return piece;
}

Truss toUiTruss(const TrussPiece &p)
{
    Truss t;
    t.id = p.id;
    t.type = static_cast<Truss::Type>(int(p.type));
    t.profile = static_cast<Truss::Type>(int(p.profile));
    t.length = p.length;
    t.width = p.width;
    t.height = p.height;
    t.bayLength = p.bayLength;
    t.pos = p.pos;
    t.rot = p.rot;
    t.visible = p.visible;
    t.color = p.color;
    return t;
}

TrussLink toUiLink(const TrussLinkData &l)
{
    TrussLink out;
    out.a = l.a;
    out.aPort = l.aPort;
    out.b = l.b;
    out.bPort = l.bPort;
    out.relRot = l.relRot;
    out.relT = l.relT;
    return out;
}

bool sameTruss(const TrussPiece &a, const TrussPiece &b)
{
    return a.id == b.id && a.type == b.type && a.profile == b.profile &&
           qFuzzyCompare(a.length + 1.0, b.length + 1.0) &&
           qFuzzyCompare(a.width + 1.0, b.width + 1.0) &&
           qFuzzyCompare(a.height + 1.0, b.height + 1.0) &&
           qFuzzyCompare(a.bayLength + 1.0, b.bayLength + 1.0) &&
           a.pos == b.pos && a.rot == b.rot && a.visible == b.visible &&
           a.color == b.color;
}

bool sameLink(const TrussLinkData &a, const TrussLinkData &b)
{
    return a.a == b.a && a.aPort == b.aPort && a.b == b.b && a.bPort == b.bPort &&
           a.relRot == b.relRot && a.relT == b.relT;
}

bool trussesDiffer(const Preview3DScene &a, const Preview3DScene &b)
{
    if (a.trusses.size() != b.trusses.size() || a.links.size() != b.links.size())
        return true;
    for (int i = 0; i < a.trusses.size(); ++i)
        if (!sameTruss(a.trusses.at(i), b.trusses.at(i)))
            return true;
    for (int i = 0; i < a.links.size(); ++i)
        if (!sameLink(a.links.at(i), b.links.at(i)))
            return true;
    return false;
}

bool samePlacement(const FixturePlacement &a, const FixturePlacement &b)
{
    return a.key == b.key && a.name == b.name && a.pos == b.pos &&
           qFuzzyCompare(a.yaw + 1.0, b.yaw + 1.0) &&
           qFuzzyCompare(a.pitch + 1.0, b.pitch + 1.0) &&
           a.placed == b.placed && a.visible == b.visible &&
           a.gelColor == b.gelColor && a.size == b.size &&
           qFuzzyCompare(a.beamDeg + 1.0, b.beamDeg + 1.0) &&
           a.visualType == b.visualType && a.ledCols == b.ledCols &&
           a.ledRows == b.ledRows && a.hazer == b.hazer &&
           a.hasLight == b.hasLight;
}

const FixturePlacement *findPlacementIn(const Preview3DScene &scene,
                                        const FixturePlacementKey &key)
{
    for (const FixturePlacement &p : scene.placements)
        if (p.key == key)
            return &p;
    return nullptr;
}

ScreenDesc screenDescFromSurface(const ScreenSurface &s)
{
    ScreenDesc d;
    d.id = s.id;
    d.name = s.name;
    d.type = s.type;
    d.role = s.role;
    d.enabled = s.enabled;
    d.placed = s.placed;
    d.pos = s.pos;
    d.width = s.width;
    d.height = s.height;
    d.yaw = s.yaw;
    d.pitch = s.pitch;
    d.minDistance = s.minDistance;
    d.maxDistance = s.maxDistance;
    d.pixelPitch = s.pixelPitch;
    d.peakBrightness = s.peakBrightness;
    d.blackLevel = s.blackLevel;
    d.ambientLight = s.ambientLight;
    d.latencyMs = s.latencyMs;
    d.maxOutput = s.maxOutput;
    return d;
}

ScreenSurface screenSurfaceFromDesc(const ScreenDesc &d, ScreenSurface base = ScreenSurface())
{
    base.id = d.id;
    base.name = d.name;
    base.type = d.type;
    base.role = d.role;
    base.enabled = d.enabled;
    base.placed = d.placed;
    base.pos = d.pos;
    base.width = d.width;
    base.height = d.height;
    base.yaw = d.yaw;
    base.pitch = d.pitch;
    base.minDistance = d.minDistance;
    base.maxDistance = d.maxDistance;
    base.pixelPitch = d.pixelPitch;
    base.peakBrightness = d.peakBrightness;
    base.blackLevel = d.blackLevel;
    base.ambientLight = d.ambientLight;
    base.latencyMs = d.latencyMs;
    base.maxOutput = d.maxOutput;
    return base;
}

const ScreenDesc *findScreenIn(const Preview3DScene &scene, int id)
{
    for (const ScreenDesc &s : scene.screens)
        if (s.id == id)
            return &s;
    return nullptr;
}

bool screensDiffer(const Preview3DScene &a, const Preview3DScene &b)
{
    if (a.screensEnabled != b.screensEnabled || a.screens.size() != b.screens.size())
        return true;
    for (int i = 0; i < a.screens.size(); ++i)
        if (a.screens.at(i) != b.screens.at(i))
            return true;
    return false;
}

} // namespace

Preview3DCommands::Preview3DCommands(Doc *doc, TrussScene *trussScene,
                                     FixtureScene *fixtureScene, QObject *parent)
    : QObject(parent)
    , m_doc(doc)
    , m_trussScene(trussScene)
    , m_fixtureScene(fixtureScene)
{
    m_controller.setBackend(this);
    rebuildSceneFromUi(true);
    updateOperateMode();
    connect(&m_controller, &Preview3DEditController::historyChanged,
            this, &Preview3DCommands::historyStateChanged);
}

Preview3DCommands::Preview3DCommands(Doc *doc, TrussScene *trussScene,
                                     FixtureScene *fixtureScene,
                                     ScreenScene *screenScene, QObject *parent)
    : Preview3DCommands(doc, trussScene, fixtureScene, parent)
{
    setScreenScene(screenScene);
}

void Preview3DCommands::setScreenScene(ScreenScene *screenScene)
{
    m_screenScene = screenScene;
    rebuildSceneFromUi(true);
    updateOperateMode();
}

void Preview3DCommands::setScreenPicture(const QImage &picture)
{
    if (m_applying > 0)
        return;
    const QImage normalized = picture.isNull()
            ? QImage() : picture.convertToFormat(QImage::Format_RGB32);
    Preview3DScene scene = m_controller.scene();
    if (scene.screenPicture.cacheKey() == normalized.cacheKey() &&
        scene.screenPicture.size() == normalized.size())
        return;
    scene.screenPicture = normalized;
    m_controller.setScene(scene);
}

void Preview3DCommands::updateOperateMode()
{
    m_controller.setOperateMode(m_doc != NULL && m_doc->mode() == Doc::Operate);
}

void Preview3DCommands::loadSceneExtensions(const LightingSettings &lighting,
                                             const EnvironmentDesc &environment,
                                             quint8 molletonSides)
{
    Preview3DScene scene = m_controller.scene();
    scene.lighting = lighting;
    scene.environment = environment;
    scene.molletonSides = quint8(molletonSides & kMolletonAllSides);
    scene.assetHashes.clear();
    if (environment.mode == EnvironmentMode::Imported &&
        !environment.sourceHash.isEmpty())
        scene.assetHashes << environment.sourceHash;
    scene.revision = m_controller.scene().revision;
    ++m_applying;
    m_controller.setScene(scene);
    --m_applying;
    emit environmentOrLightingChanged();
}

void Preview3DCommands::markModified()
{
    if (m_doc != NULL)
        m_doc->setModified();
}

bool Preview3DCommands::applyResult(const EditResult &result)
{
    if (!result.accepted)
    {
        m_lastError = result.reason;
        return false;
    }
    m_lastError.clear();
    markModified();
    emit historyStateChanged();
    return true;
}

Preview3DScene Preview3DCommands::sceneFromUi() const
{
    Preview3DScene scene = m_controller.scene();
    if (m_doc != NULL && StageGeometry::instance() != NULL)
    {
        const StageGeom::Room room = StageGeometry::instance()->room();
        const StageGeom::Stage stage = StageGeometry::instance()->stage();
        scene.room.minX = room.minX();
        scene.room.maxX = room.maxX();
        scene.room.minY = room.minY();
        scene.room.maxY = room.maxY();
        scene.room.minZ = room.minZ();
        scene.room.maxZ = room.maxZ();
        scene.room.stageX = stage.sx();
        scene.room.stageY = stage.sy();
    }
    scene.trusses.clear();
    scene.links.clear();
    if (m_trussScene != NULL)
    {
        for (const Truss &t : m_trussScene->trusses())
            scene.trusses << toCoreTruss(t);
        for (const TrussLink &l : m_trussScene->links())
        {
            TrussLinkData ld;
            ld.a = l.a; ld.aPort = l.aPort;
            ld.b = l.b; ld.bPort = l.bPort;
            ld.relRot = l.relRot;
            ld.relT = l.relT;
            scene.links << ld;
        }
    }
    scene.placements.clear();
    scene.descriptors.clear();
    if (m_fixtureScene != NULL)
    {
        scene.placements = m_fixtureScene->placements();
        QList<FixtureDescriptor> descriptors = m_fixtureScene->descriptors().values();
        std::sort(descriptors.begin(), descriptors.end(),
                  [](const FixtureDescriptor &a, const FixtureDescriptor &b) {
            return a.fixtureId < b.fixtureId;
        });
        scene.descriptors = descriptors;
    }
    if (m_screenScene != NULL)
    {
        scene.screens.clear();
        for (const ScreenSurface &s : m_screenScene->screens())
            scene.screens << screenDescFromSurface(s);
        scene.screensEnabled = m_screenScene->isEnabled();
    }
    scene.assetHashes.clear();
    if (scene.environment.mode == EnvironmentMode::Imported &&
        !scene.environment.sourceHash.isEmpty())
        scene.assetHashes << scene.environment.sourceHash;
    return scene;
}

void Preview3DCommands::rebuildSceneFromUi(bool clearHistory)
{
    Preview3DScene scene = sceneFromUi();
    scene.revision = m_controller.scene().revision;
    ++m_applying;
    m_controller.setScene(scene);
    if (clearHistory)
        m_controller.clearHistory();
    --m_applying;
    emit historyStateChanged();
}

void Preview3DCommands::notifyExternalFromUi(bool clearAll, bool fixturesChanged)
{
    if (m_applying > 0)
        return;
    const Preview3DScene oldScene = m_controller.scene();
    Preview3DScene scene = sceneFromUi();
    scene.revision = oldScene.revision;

    QSet<quint32> fixtureIds;
    QSet<int> trussIds;
    if (oldScene.trusses.size() != scene.trusses.size() ||
        oldScene.links.size() != scene.links.size())
    {
        for (const TrussPiece &t : oldScene.trusses)
            trussIds.insert(t.id);
        for (const TrussPiece &t : scene.trusses)
            trussIds.insert(t.id);
    }
    else
    {
        for (int i = 0; i < scene.trusses.size(); ++i)
            if (!sameTruss(oldScene.trusses.at(i), scene.trusses.at(i)))
                trussIds.insert(scene.trusses.at(i).id);
        for (int i = 0; i < scene.links.size(); ++i)
        {
            if (!sameLink(oldScene.links.at(i), scene.links.at(i)))
            {
                trussIds.insert(oldScene.links.at(i).a);
                trussIds.insert(oldScene.links.at(i).b);
                trussIds.insert(scene.links.at(i).a);
                trussIds.insert(scene.links.at(i).b);
            }
        }
    }
    QSet<FixturePlacementKey> oldKeys, newKeys;
    for (const FixturePlacement &p : oldScene.placements)
        oldKeys.insert(p.key);
    for (const FixturePlacement &p : scene.placements)
        newKeys.insert(p.key);
    for (const FixturePlacement &p : oldScene.placements)
    {
        const FixturePlacement *np = findPlacementIn(scene, p.key);
        if (np == nullptr || !samePlacement(p, *np))
            fixtureIds.insert(p.key.fixtureId);
    }
    for (const FixturePlacement &p : scene.placements)
        if (!oldKeys.contains(p.key))
            fixtureIds.insert(p.key.fixtureId);

    if (fixturesChanged && fixtureIds.isEmpty() && !clearAll)
    {
        for (const FixturePlacement &p : scene.placements)
            fixtureIds.insert(p.key.fixtureId);
    }
    QSet<int> screenIds;
    if (oldScene.screensEnabled != scene.screensEnabled)
        screenIds.insert(-1);
    for (const ScreenDesc &s : oldScene.screens)
    {
        const ScreenDesc *ns = findScreenIn(scene, s.id);
        if (ns == nullptr || *ns != s)
            screenIds.insert(s.id);
    }
    for (const ScreenDesc &s : scene.screens)
    {
        if (findScreenIn(oldScene, s.id) == nullptr)
            screenIds.insert(s.id);
    }
    m_controller.notifyExternalChange(scene, fixtureIds, trussIds, clearAll, screenIds);
    emit historyStateChanged();
}

int Preview3DCommands::addTruss(const Truss &t)
{
    int nextId = 1;
    for (const TrussPiece &p : m_controller.scene().trusses)
        nextId = qMax(nextId, p.id + 1);
    Truss copy = t;
    copy.id = nextId;
    EditCommand cmd;
    cmd.type = CommandType::AddTruss;
    cmd.params["truss"] = CommandCodec::trussToVariant(toCoreTruss(copy));
    if (!applyResult(m_controller.apply(cmd)))
        return 0;
    return nextId;
}

bool Preview3DCommands::replaceTruss(const Truss &t)
{
    const Preview3DScene &scene = m_controller.scene();
    const TrussPiece *oldPtr = nullptr;
    for (const TrussPiece &p : scene.trusses)
        if (p.id == t.id)
        {
            oldPtr = &p;
            break;
        }
    if (oldPtr == nullptr)
        return false;
    const TrussPiece old = *oldPtr;
    const TrussPiece neu = toCoreTruss(t);
    bool any = false;

    QVariantMap props;
    if (old.type != neu.type) props["type"] = int(neu.type);
    if (old.profile != neu.profile) props["profile"] = int(neu.profile);
    if (!qFuzzyCompare(old.length + 1.0, neu.length + 1.0)) props["length"] = neu.length;
    if (!qFuzzyCompare(old.width + 1.0, neu.width + 1.0)) props["width"] = neu.width;
    if (!qFuzzyCompare(old.height + 1.0, neu.height + 1.0)) props["height"] = neu.height;
    if (!qFuzzyCompare(old.bayLength + 1.0, neu.bayLength + 1.0)) props["bayLength"] = neu.bayLength;
    if (old.visible != neu.visible) props["visible"] = neu.visible;
    if (old.color != neu.color) props["color"] = neu.color;
    if (!props.isEmpty())
    {
        if (!setTrussProperties(t.id, props))
            return false;
        any = true;
    }
    if (old.pos != neu.pos)
    {
        EditCommand cmd;
        cmd.type = CommandType::MoveTruss;
        cmd.params["id"] = t.id;
        cmd.params["pos"] = neu.pos;
        if (!applyResult(m_controller.apply(cmd)))
            return false;
        any = true;
    }
    const QQuaternion r0 = old.rot.normalized();
    const QQuaternion r1 = neu.rot.normalized();
    if (qAbs(QQuaternion::dotProduct(r0, r1)) < 0.999999)
    {
        EditCommand cmd;
        cmd.type = CommandType::RotateTruss;
        cmd.params["id"] = t.id;
        cmd.params["rot"] = r1;
        if (!applyResult(m_controller.apply(cmd)))
            return false;
        any = true;
    }
    Q_UNUSED(any);
    return true;
}

bool Preview3DCommands::setTrussProperties(int id, const QVariantMap &properties)
{
    EditCommand cmd;
    cmd.type = CommandType::SetTrussProperties;
    cmd.params["id"] = id;
    cmd.params["properties"] = properties;
    return applyResult(m_controller.apply(cmd));
}

bool Preview3DCommands::removeTruss(int id)
{
    EditCommand cmd;
    cmd.type = CommandType::RemoveTruss;
    cmd.params["id"] = id;
    return applyResult(m_controller.apply(cmd));
}

bool Preview3DCommands::unlinkTruss(int id)
{
    EditCommand cmd;
    cmd.type = CommandType::UnlinkTruss;
    cmd.params["id"] = id;
    return applyResult(m_controller.apply(cmd));
}

bool Preview3DCommands::linkTrusses(int aId, int aPort, int bId, int bPort)
{
    EditCommand cmd;
    cmd.type = CommandType::LinkTrussPorts;
    cmd.params["a"] = aId;
    cmd.params["aPort"] = aPort;
    cmd.params["b"] = bId;
    cmd.params["bPort"] = bPort;
    return applyResult(m_controller.apply(cmd));
}

bool Preview3DCommands::placeTrussOnFloor(int id, double floorZ)
{
    const Preview3DScene &scene = m_controller.scene();
    QSet<int> group;
    group.insert(id);
    QQueue<int> queue;
    queue.enqueue(id);
    while (!queue.isEmpty())
    {
        const int cur = queue.dequeue();
        for (const TrussLinkData &l : scene.links)
        {
            const int other = (l.a == cur) ? l.b : (l.b == cur ? l.a : -1);
            if (other >= 0 && !group.contains(other))
            {
                group.insert(other);
                queue.enqueue(other);
            }
        }
    }
    double minZ = 1e18;
    for (const TrussPiece &p : scene.trusses)
    {
        if (!group.contains(p.id))
            continue;
        const QList<TrussSegmentData> segs =
                trussSegments(p.type, p.profile, p.length, p.width, p.height,
                              p.bayLength, p.rot, p.pos);
        for (const TrussSegmentData &s : segs)
            minZ = qMin(minZ, double(qMin(s.a.z(), s.b.z())));
    }
    if (minZ > 1e17 || qAbs(minZ - floorZ) < 1e-6)
        return true;
    EditCommand cmd;
    cmd.type = CommandType::MoveTruss;
    cmd.params["id"] = id;
    cmd.params["delta"] = QVector3D(0.0f, 0.0f, float(floorZ - minZ));
    return applyResult(m_controller.apply(cmd));
}

bool Preview3DCommands::beginTrussDrag(int id)
{
    const Preview3DScene &scene = m_controller.scene();
    const TrussPiece *truss = nullptr;
    for (const TrussPiece &p : scene.trusses)
        if (p.id == id)
        {
            truss = &p;
            break;
        }
    if (truss == nullptr)
        return false;
    EditResult r = m_controller.beginGesture(CommandType::MoveTruss);
    if (!r.accepted)
    {
        m_lastError = r.reason;
        return false;
    }
    m_dragTrussId = id;
    m_dragTrussStartPos = truss->pos;
    m_dragTrussDelta = QVector3D();
    return true;
}

bool Preview3DCommands::dragTruss(int id, const QVector3D &delta)
{
    if (m_dragTrussId != id || !m_controller.isGestureActive())
        return false;
    m_dragTrussDelta += delta;
    EditCommand cmd;
    cmd.type = CommandType::MoveTruss;
    cmd.params["id"] = id;
    cmd.params["pos"] = m_dragTrussStartPos + m_dragTrussDelta;
    const EditResult r = m_controller.updateGesture(cmd);
    if (!r.accepted)
        m_lastError = r.reason;
    return r.accepted;
}

bool Preview3DCommands::endTrussDrag()
{
    if (m_dragTrussId == 0)
        return false;
    const EditResult r = m_controller.endGesture();
    m_dragTrussId = 0;
    return applyResult(r);
}

void Preview3DCommands::cancelTrussDrag()
{
    if (m_dragTrussId == 0)
        return;
    m_controller.cancelGesture();
    m_dragTrussId = 0;
}

bool Preview3DCommands::setFixtureFields(quint32 id, double x, double y, double z,
                                         double yaw, double pitch, bool visible)
{
    const FixturePlacement *p = findPlacementIn(m_controller.scene(),
                                               FixturePlacementKey{ id, 0, 0 });
    if (p == nullptr)
        return false;
    if (!p->placed)
    {
        if (!visible)
            return true; // unplaced fixtures are already hidden
        // Toggling Visible on a patched-but-unplaced fixture (e.g. a newly
        // patched smoke machine) places it in the Monitor and 3D scene.
        FixturePlacement placement = *p;
        placement.pos = QVector3D(float(x), float(y), float(z));
        placement.yaw = yaw;
        placement.pitch = pitch;
        placement.placed = true;
        placement.visible = true;
        EditCommand cmd;
        cmd.type = CommandType::PlaceFixture;
        cmd.params["placement"] = CommandCodec::placementToVariant(placement);
        return applyResult(m_controller.apply(cmd));
    }
    QVariantMap props;
    const QVector3D pos{ float(x), float(y), float(z) };
    if ((p->pos - pos).length() > 1e-4f)
        props["pos"] = pos;
    if (!qFuzzyCompare(p->yaw + 1.0, yaw + 1.0))
        props["yaw"] = yaw;
    if (!qFuzzyCompare(p->pitch + 1.0, pitch + 1.0))
        props["pitch"] = pitch;
    if (p->visible != visible)
        props["visible"] = visible;
    if (props.isEmpty())
        return true;
    EditCommand cmd;
    cmd.type = CommandType::SetFixture3DProperties;
    cmd.params["key"] = CommandCodec::keyToVariant(FixturePlacementKey{ id, 0, 0 });
    cmd.params["properties"] = props;
    return applyResult(m_controller.apply(cmd));
}

bool Preview3DCommands::moveFixture(quint32 id, const QVector3D &pos)
{
    EditCommand cmd;
    cmd.type = CommandType::MoveFixture;
    cmd.params["key"] = CommandCodec::keyToVariant(FixturePlacementKey{ id, 0, 0 });
    cmd.params["pos"] = pos;
    return applyResult(m_controller.apply(cmd));
}

bool Preview3DCommands::beginFixtureDrag(quint32 id)
{
    const EditResult r = m_controller.beginGesture(CommandType::MoveFixture);
    if (!r.accepted)
    {
        m_lastError = r.reason;
        return false;
    }
    m_dragFixtureId = id;
    m_draggingFixture = true;
    return true;
}

bool Preview3DCommands::dragFixture(quint32 id, const QVector3D &pos)
{
    if (!m_draggingFixture || m_dragFixtureId != id || !m_controller.isGestureActive())
        return false;
    EditCommand cmd;
    cmd.type = CommandType::MoveFixture;
    cmd.params["key"] = CommandCodec::keyToVariant(FixturePlacementKey{ id, 0, 0 });
    cmd.params["pos"] = pos;
    const EditResult r = m_controller.updateGesture(cmd);
    if (!r.accepted)
        m_lastError = r.reason;
    return r.accepted;
}

bool Preview3DCommands::endFixtureDrag()
{
    if (!m_draggingFixture)
        return false;
    const EditResult r = m_controller.endGesture();
    m_draggingFixture = false;
    return applyResult(r);
}

void Preview3DCommands::cancelFixtureDrag()
{
    if (!m_draggingFixture)
        return;
    m_controller.cancelGesture();
    m_draggingFixture = false;
}

bool Preview3DCommands::placeFixture(quint32 id, const QVector3D &pos, double yaw, double pitch)
{
    FixturePlacement placement;
    const FixturePlacement *existing = findPlacementIn(m_controller.scene(),
                                                      FixturePlacementKey{ id, 0, 0 });
    if (existing != nullptr)
        placement = *existing;
    else
    {
        placement.key.fixtureId = id;
        placement.key.headIndex = 0;
        placement.key.linkedIndex = 0;
    }
    placement.pos = pos;
    placement.yaw = yaw;
    placement.pitch = pitch;
    placement.placed = true;
    placement.visible = true;
    EditCommand cmd;
    cmd.type = CommandType::PlaceFixture;
    cmd.params["placement"] = CommandCodec::placementToVariant(placement);
    return applyResult(m_controller.apply(cmd));
}

bool Preview3DCommands::removeFixture(quint32 id)
{
    EditCommand cmd;
    cmd.type = CommandType::RemoveFixture;
    cmd.params["key"] = CommandCodec::keyToVariant(FixturePlacementKey{ id, 0, 0 });
    return applyResult(m_controller.apply(cmd));
}

int Preview3DCommands::addScreen(const ScreenDesc &screen)
{
    EditCommand cmd;
    cmd.type = CommandType::AddScreen;
    cmd.params["screen"] = CommandCodec::screenToVariant(screen);
    const EditResult result = m_controller.apply(cmd);
    if (!applyResult(result))
        return 0;
    const QList<ScreenDesc> &screens = m_controller.scene().screens;
    return screens.isEmpty() ? 0 : screens.last().id;
}

bool Preview3DCommands::moveScreen(int id, const QVector3D &pos)
{
    EditCommand cmd;
    cmd.type = CommandType::MoveScreen;
    cmd.params["id"] = id;
    cmd.params["pos"] = pos;
    return applyResult(m_controller.apply(cmd));
}

bool Preview3DCommands::rotateScreen(int id, double yawDeg)
{
    EditCommand cmd;
    cmd.type = CommandType::RotateScreen;
    cmd.params["id"] = id;
    cmd.params["yawDeg"] = yawDeg;
    return applyResult(m_controller.apply(cmd));
}

bool Preview3DCommands::setScreenProperties(int id, const QVariantMap &properties)
{
    EditCommand cmd;
    cmd.type = CommandType::SetScreenProperties;
    cmd.params["id"] = id;
    cmd.params["properties"] = properties;
    return applyResult(m_controller.apply(cmd));
}

bool Preview3DCommands::setScreensEnabled(bool enabled)
{
    EditCommand cmd;
    cmd.type = CommandType::SetScreensEnabled;
    cmd.params["enabled"] = enabled;
    return applyResult(m_controller.apply(cmd));
}

bool Preview3DCommands::removeScreen(int id)
{
    EditCommand cmd;
    cmd.type = CommandType::RemoveScreen;
    cmd.params["id"] = id;
    return applyResult(m_controller.apply(cmd));
}

bool Preview3DCommands::setAmbientLevel(double level)
{
    EditCommand cmd;
    cmd.type = CommandType::SetLighting;
    cmd.params["ambientLevel"] = level;
    const bool ok = applyResult(m_controller.apply(cmd));
    if (ok)
        emit environmentOrLightingChanged();
    return ok;
}

bool Preview3DCommands::setEnvironment(const EnvironmentDesc &environment)
{
    EditCommand cmd;
    cmd.type = CommandType::SetEnvironment;
    cmd.params["environment"] = CommandCodec::environmentToVariant(environment);
    const bool ok = applyResult(m_controller.apply(cmd));
    if (ok)
        emit environmentOrLightingChanged();
    return ok;
}

bool Preview3DCommands::setMolleton(int side, bool enabled)
{
    EditCommand cmd;
    cmd.type = CommandType::SetMolleton;
    cmd.params["side"] = side;
    cmd.params["enabled"] = enabled;
    const bool ok = applyResult(m_controller.apply(cmd));
    if (ok)
        emit environmentOrLightingChanged();
    return ok;
}

bool Preview3DCommands::undo()
{
    const bool ok = applyResult(m_controller.undo());
    if (ok)
        emit environmentOrLightingChanged();
    return ok;
}

bool Preview3DCommands::redo()
{
    const bool ok = applyResult(m_controller.redo());
    if (ok)
        emit environmentOrLightingChanged();
    return ok;
}

bool Preview3DCommands::captureExtraState(const EditCommand &command,
                                          const Preview3DScene &before,
                                          QVariantMap &extra, QString *reason)
{
    Q_UNUSED(reason);
    if (command.type != CommandType::RemoveFixture)
        return true;
    QSet<quint32> fixtureIds;
    const QVariantMap &p = command.params;
    auto addKey = [&](const QVariantMap &map) {
        FixturePlacementKey key;
        if (CommandCodec::keyFromVariant(map, key))
            fixtureIds.insert(key.fixtureId);
    };
    if (p.contains("key"))
        addKey(p.value("key").toMap());
    for (const QVariant &v : p.value("keys").toList())
        addKey(v.toMap());

    MonitorProperties *mp = (m_doc != NULL) ? m_doc->monitorProperties() : NULL;
    if (mp == NULL)
        return true;
    QVariantMap states;
    for (quint32 fid : fixtureIds)
    {
        if (mp->containsFixture(fid))
            states[QString::number(fid)] = fixturePreviewItemToVariant(mp->fixtureProperties(fid));
    }
    if (!states.isEmpty())
        extra["monitorStates"] = states;
    Q_UNUSED(before);
    return true;
}

bool Preview3DCommands::applyCommand(const EditCommand &command,
                                     const Preview3DScene &before,
                                     const Preview3DScene &after,
                                     QString *reason)
{
    Q_UNUSED(reason);
    ++m_applying;

    MonitorProperties *mp = (m_doc != NULL) ? m_doc->monitorProperties() : NULL;
    const QVariantMap monitorStates =
            command.params.value("extra").toMap().value("monitorStates").toMap();
    if (mp != NULL)
    {
        for (auto it = monitorStates.constBegin(); it != monitorStates.constEnd(); ++it)
        {
            bool ok = false;
            const quint32 fid = it.key().toUInt(&ok);
            if (!ok)
                continue;
            FixturePreviewItem item;
            if (fixturePreviewItemFromVariant(it.value().toMap(), item))
                mp->setFixtureProperties(fid, item);
        }
    }

    if (m_trussScene != NULL && trussesDiffer(before, after))
    {
        QList<Truss> trusses;
        for (const TrussPiece &p : after.trusses)
            trusses << toUiTruss(p);
        QList<TrussLink> links;
        for (const TrussLinkData &l : after.links)
            links << toUiLink(l);
        m_trussScene->setState(trusses, links);
    }

    if (m_fixtureScene != NULL)
    {
        const QVariantMap props = command.params.value("properties").toMap();
        const bool identityChange = (command.type == CommandType::PlaceFixture &&
                                     monitorStates.isEmpty()) ||
                                    (command.type == CommandType::SetFixture3DProperties &&
                                     (props.contains("name") || props.contains("gelColor")));
        QSet<FixturePlacementKey> afterKeys;
        for (const FixturePlacement &p : after.placements)
        {
            afterKeys.insert(p.key);
            const FixturePlacement *old = findPlacementIn(before, p.key);
            const bool restored = monitorStates.contains(QString::number(p.key.fixtureId)) &&
                                  command.type == CommandType::PlaceFixture;
            if (old == nullptr || !samePlacement(*old, p) || restored)
                m_fixtureScene->applyCorePlacement(p, identityChange && !restored);
        }
        for (const FixturePlacement &p : before.placements)
        {
            if (afterKeys.contains(p.key))
                continue;
            FixturePlacement removed = p;
            removed.placed = false;
            removed.visible = false;
            m_fixtureScene->applyCorePlacement(removed, false);
        }
    }

    if (m_screenScene != NULL && screensDiffer(before, after))
    {
        if (before.screensEnabled != after.screensEnabled &&
            m_screenScene->isEnabled() != after.screensEnabled)
            m_screenScene->setEnabled(after.screensEnabled);
        for (const ScreenDesc &oldScreen : before.screens)
        {
            if (findScreenIn(after, oldScreen.id) != nullptr)
                continue;
            if (m_screenScene->screen(oldScreen.id) != NULL)
                m_screenScene->remove(oldScreen.id);
        }
        for (const ScreenDesc &screen : after.screens)
        {
            const ScreenDesc *oldScreen = findScreenIn(before, screen.id);
            if (oldScreen == nullptr)
            {
                ScreenSurface created = screenSurfaceFromDesc(screen);
                created.id = screen.id;
                m_screenScene->add(created);
            }
            else if (*oldScreen != screen)
            {
                const ScreenSurface *current = m_screenScene->screen(screen.id);
                if (current == NULL)
                {
                    ScreenSurface created = screenSurfaceFromDesc(screen);
                    created.id = screen.id;
                    m_screenScene->add(created);
                }
                else
                {
                    m_screenScene->replace(screenSurfaceFromDesc(screen, *current));
                }
            }
        }
    }

    if (command.type == CommandType::SetMolleton && m_doc != NULL)
        m_doc->setModified();
    --m_applying;
    return true;
}
