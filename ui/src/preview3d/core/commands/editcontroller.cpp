/*
  Q Light Controller Plus
  editcontroller.cpp
*/

#include <QColor>
#include <QQueue>
#include <QSet>
#include <QVariantList>
#include <QtMath>
#include <algorithm>
#include <limits>

#include "editcontroller.h"
#include "scene/molleton.h"

namespace preview3d
{

QString commandTypeName(CommandType type)
{
    switch (type)
    {
    case CommandType::MoveTruss: return QStringLiteral("MoveTruss");
    case CommandType::RotateTruss: return QStringLiteral("RotateTruss");
    case CommandType::SetTrussProperties: return QStringLiteral("SetTrussProperties");
    case CommandType::AddTruss: return QStringLiteral("AddTruss");
    case CommandType::RemoveTruss: return QStringLiteral("RemoveTruss");
    case CommandType::LinkTrussPorts: return QStringLiteral("LinkTrussPorts");
    case CommandType::UnlinkTruss: return QStringLiteral("UnlinkTruss");
    case CommandType::MoveFixture: return QStringLiteral("MoveFixture");
    case CommandType::SetFixture3DProperties: return QStringLiteral("SetFixture3DProperties");
    case CommandType::PlaceFixture: return QStringLiteral("PlaceFixture");
    case CommandType::RemoveFixture: return QStringLiteral("RemoveFixture");
    case CommandType::SetEnvironment: return QStringLiteral("SetEnvironment");
    case CommandType::SetLighting: return QStringLiteral("SetLighting");
    case CommandType::SetMolleton: return QStringLiteral("SetMolleton");
    case CommandType::AddScreen: return QStringLiteral("AddScreen");
    case CommandType::RemoveScreen: return QStringLiteral("RemoveScreen");
    case CommandType::MoveScreen: return QStringLiteral("MoveScreen");
    case CommandType::RotateScreen: return QStringLiteral("RotateScreen");
    case CommandType::SetScreenProperties: return QStringLiteral("SetScreenProperties");
    case CommandType::SetScreensEnabled: return QStringLiteral("SetScreensEnabled");
    }
    return QStringLiteral("Unknown");
}

bool commandTypeFromName(const QString &name, CommandType &type)
{
    for (int i = int(CommandType::MoveTruss); i <= int(CommandType::SetScreensEnabled); ++i)
    {
        const CommandType candidate = CommandType(i);
        if (commandTypeName(candidate) == name)
        {
            type = candidate;
            return true;
        }
    }
    return false;
}

namespace CommandCodec
{

QVariantMap trussToVariant(const TrussPiece &t)
{
    QVariantMap m;
    m["id"] = t.id;
    m["type"] = int(t.type);
    m["profile"] = int(t.profile);
    m["length"] = t.length;
    m["width"] = t.width;
    m["height"] = t.height;
    m["bayLength"] = t.bayLength;
    m["pos"] = t.pos;
    m["rot"] = t.rot;
    m["visible"] = t.visible;
    m["color"] = t.color;
    return m;
}

bool trussFromVariant(const QVariantMap &m, TrussPiece &t, QString *error)
{
    auto fail = [error](const QString &text) {
        if (error) *error = text;
        return false;
    };
    TrussPiece out = t;
    out.id = m.value("id", out.id).toInt();
    const int type = m.value("type", int(out.type)).toInt();
    const int profile = m.value("profile", int(out.profile)).toInt();
    if (type < 0 || type > int(TrussType::Cross6) ||
        profile < 0 || profile > int(TrussType::Cross6))
        return fail(QStringLiteral("invalid truss type/profile"));
    out.type = TrussType(type);
    out.profile = TrussType(profile);
    out.length = m.value("length", out.length).toDouble();
    out.width = m.value("width", out.width).toDouble();
    out.height = m.value("height", out.height).toDouble();
    out.bayLength = m.value("bayLength", out.bayLength).toDouble();
    if (!qIsFinite(out.length) || !qIsFinite(out.width) || !qIsFinite(out.height) ||
        !qIsFinite(out.bayLength) || out.length < 0.1 || out.length > 1000.0 ||
        out.width < 0.02 || out.width > 100.0 || out.height < 0.02 ||
        out.height > 100.0 || out.bayLength < 0.05 || out.bayLength > 100.0)
        return fail(QStringLiteral("invalid truss dimensions"));
    if (m.contains("pos"))
    {
        out.pos = m.value("pos").value<QVector3D>();
        if (!qIsFinite(out.pos.x()) || !qIsFinite(out.pos.y()) || !qIsFinite(out.pos.z()))
            return fail(QStringLiteral("invalid truss position"));
    }
    if (m.contains("rot"))
    {
        out.rot = m.value("rot").value<QQuaternion>().normalized();
        if (!qIsFinite(out.rot.scalar()) || !qIsFinite(out.rot.x()) ||
            !qIsFinite(out.rot.y()) || !qIsFinite(out.rot.z()) ||
            out.rot.length() < 0.1f)
            return fail(QStringLiteral("invalid truss rotation"));
    }
    out.visible = m.value("visible", out.visible).toBool();
    if (m.contains("color"))
    {
        out.color = m.value("color").value<QColor>();
        if (!out.color.isValid())
            return fail(QStringLiteral("invalid truss color"));
    }
    t = out;
    return true;
}

QVariantMap linkToVariant(const TrussLinkData &l)
{
    QVariantMap m;
    m["a"] = l.a;
    m["aPort"] = l.aPort;
    m["b"] = l.b;
    m["bPort"] = l.bPort;
    m["relRot"] = l.relRot;
    m["relT"] = l.relT;
    return m;
}

bool linkFromVariant(const QVariantMap &m, TrussLinkData &l, QString *error)
{
    auto fail = [error](const QString &text) {
        if (error) *error = text;
        return false;
    };
    TrussLinkData out;
    out.a = m.value("a", 0).toInt();
    out.aPort = m.value("aPort", 0).toInt();
    out.b = m.value("b", 0).toInt();
    out.bPort = m.value("bPort", 0).toInt();
    if (out.a == 0 || out.b == 0 || out.a == out.b || out.aPort < 0 ||
        out.bPort < 0)
        return fail(QStringLiteral("invalid truss link endpoints"));
    out.relRot = m.value("relRot").value<QQuaternion>().normalized();
    out.relT = m.value("relT").value<QVector3D>();
    if (!qIsFinite(out.relRot.scalar()) || out.relRot.length() < 0.1f ||
        !qIsFinite(out.relT.x()) || !qIsFinite(out.relT.y()) ||
        !qIsFinite(out.relT.z()))
        return fail(QStringLiteral("invalid truss link transform"));
    l = out;
    return true;
}

QVariantMap keyToVariant(const FixturePlacementKey &k)
{
    QVariantMap m;
    m["fixtureId"] = k.fixtureId;
    m["headIndex"] = k.headIndex;
    m["linkedIndex"] = k.linkedIndex;
    return m;
}

bool keyFromVariant(const QVariantMap &m, FixturePlacementKey &k, QString *error)
{
    FixturePlacementKey out;
    out.fixtureId = m.value("fixtureId", 0).toUInt();
    out.headIndex = m.value("headIndex", 0).toInt();
    out.linkedIndex = m.value("linkedIndex", 0).toInt();
    if (out.headIndex < 0 || out.linkedIndex < 0)
    {
        if (error) *error = QStringLiteral("invalid fixture placement key");
        return false;
    }
    k = out;
    return true;
}

QVariantMap placementToVariant(const FixturePlacement &p)
{
    QVariantMap m;
    m["key"] = keyToVariant(p.key);
    m["name"] = p.name;
    m["typeName"] = p.typeName;
    m["modelName"] = p.modelName;
    m["pos"] = p.pos;
    m["yaw"] = p.yaw;
    m["pitch"] = p.pitch;
    m["placed"] = p.placed;
    m["visible"] = p.visible;
    m["gelColor"] = p.gelColor;
    m["size"] = p.size;
    m["beamDeg"] = p.beamDeg;
    m["visualType"] = int(p.visualType);
    m["ledCols"] = p.ledCols;
    m["ledRows"] = p.ledRows;
    m["hazer"] = p.hazer;
    m["hasLight"] = p.hasLight;
    m["smokeIntensity"] = p.smokeIntensity;
    m["calibrationValid"] = p.calibration.valid;
    m["panK"] = p.calibration.panK;
    m["panT"] = p.calibration.panT;
    m["tiltK"] = p.calibration.tiltK;
    m["tiltT"] = p.calibration.tiltT;
    m["panChannel"] = p.calibration.panChannel;
    m["tiltChannel"] = p.calibration.tiltChannel;
    m["dimmerChannel"] = p.calibration.dimmerChannel;
    m["calibrationPosition"] = p.calibration.position;
    return m;
}

bool placementFromVariant(const QVariantMap &m, FixturePlacement &p, QString *error)
{
    auto fail = [error](const QString &text) {
        if (error) *error = text;
        return false;
    };
    FixturePlacement out;
    if (!keyFromVariant(m.value("key").toMap(), out.key, error))
        return false;
    out.name = m.value("name", out.name).toString();
    out.typeName = m.value("typeName", out.typeName).toString();
    out.modelName = m.value("modelName", out.modelName).toString();
    if (!m.contains("pos"))
        return fail(QStringLiteral("fixture placement has no position"));
    out.pos = m.value("pos").value<QVector3D>();
    out.yaw = m.value("yaw", out.yaw).toDouble();
    out.pitch = m.value("pitch", out.pitch).toDouble();
    out.placed = m.value("placed", out.placed).toBool();
    out.visible = m.value("visible", out.visible).toBool();
    out.gelColor = m.value("gelColor", out.gelColor).value<QColor>();
    out.size = m.value("size", out.size).value<QVector3D>();
    out.beamDeg = m.value("beamDeg", out.beamDeg).toDouble();
    const int visual = m.value("visualType", int(out.visualType)).toInt();
    if (visual < 0 || visual > int(FixtureVisualType::Smoke))
        return fail(QStringLiteral("invalid fixture visual type"));
    out.visualType = FixtureVisualType(visual);
    out.ledCols = m.value("ledCols", out.ledCols).toInt();
    out.ledRows = m.value("ledRows", out.ledRows).toInt();
    out.hazer = m.value("hazer", out.hazer).toBool();
    out.hasLight = m.value("hasLight", out.hasLight).toBool();
    out.smokeIntensity = m.value("smokeIntensity", out.smokeIntensity).toDouble();
    if (!qIsFinite(out.pos.x()) || !qIsFinite(out.pos.y()) || !qIsFinite(out.pos.z()) ||
        !qIsFinite(out.yaw) || !qIsFinite(out.pitch) ||
        !qIsFinite(out.size.x()) || !qIsFinite(out.size.y()) || !qIsFinite(out.size.z()) ||
        out.size.x() <= 0.0f || out.size.y() <= 0.0f || out.size.z() <= 0.0f ||
        !qIsFinite(out.beamDeg) || out.beamDeg <= 0.0 || out.beamDeg > 180.0 ||
        !qIsFinite(out.smokeIntensity) || out.smokeIntensity < 0.0 ||
        !out.gelColor.isValid() || out.ledCols < 1 || out.ledRows < 1)
        return fail(QStringLiteral("invalid fixture placement values"));
    out.calibration.valid = m.value("calibrationValid", false).toBool();
    out.calibration.panK = m.value("panK", 1.0).toDouble();
    out.calibration.panT = m.value("panT", 0.0).toDouble();
    out.calibration.tiltK = m.value("tiltK", 1.0).toDouble();
    out.calibration.tiltT = m.value("tiltT", 0.0).toDouble();
    out.calibration.panChannel = m.value("panChannel", -1).toInt();
    out.calibration.tiltChannel = m.value("tiltChannel", -1).toInt();
    out.calibration.dimmerChannel = m.value("dimmerChannel", -1).toInt();
    out.calibration.position = m.value("calibrationPosition").value<QVector3D>();
    if (!qIsFinite(out.calibration.panK) || !qIsFinite(out.calibration.panT) ||
        !qIsFinite(out.calibration.tiltK) || !qIsFinite(out.calibration.tiltT))
        return fail(QStringLiteral("invalid fixture calibration"));
    p = out;
    return true;
}

QVariantMap environmentToVariant(const EnvironmentDesc &e)
{
    QVariantMap m;
    m["mode"] = int(e.mode);
    m["name"] = e.name;
    m["sourceHash"] = e.sourceHash;
    m["linkedPath"] = e.linkedPath;
    m["linkedHash"] = e.linkedHash;
    m["embedded"] = e.embedded;
    m["collision"] = e.collision;
    m["dimensions"] = e.dimensions;
    m["offset"] = e.offset;
    m["yaw"] = e.yaw;
    return m;
}

bool environmentFromVariant(const QVariantMap &m, EnvironmentDesc &e, QString *error)
{
    EnvironmentDesc out;
    const int mode = m.value("mode", int(out.mode)).toInt();
    if (mode != int(EnvironmentMode::Cuboid) && mode != int(EnvironmentMode::Imported))
    {
        if (error) *error = QStringLiteral("invalid environment mode");
        return false;
    }
    out.mode = EnvironmentMode(mode);
    out.name = m.value("name", out.name).toString();
    out.sourceHash = m.value("sourceHash", out.sourceHash).toString();
    out.linkedPath = m.value("linkedPath", out.linkedPath).toString();
    out.linkedHash = m.value("linkedHash", out.linkedHash).toString();
    out.embedded = m.value("embedded", out.embedded).toBool();
    out.collision = m.value("collision", out.collision).toBool();
    out.dimensions = m.value("dimensions", out.dimensions).value<QVector3D>();
    out.offset = m.value("offset", out.offset).value<QVector3D>();
    out.yaw = m.value("yaw", out.yaw).toDouble();
    if (!qIsFinite(out.dimensions.x()) || !qIsFinite(out.dimensions.y()) ||
        !qIsFinite(out.dimensions.z()) || out.dimensions.x() < 0.0f ||
        out.dimensions.y() < 0.0f || out.dimensions.z() < 0.0f ||
        !qIsFinite(out.offset.x()) || !qIsFinite(out.offset.y()) ||
        !qIsFinite(out.offset.z()) || !qIsFinite(out.yaw))
    {
        if (error) *error = QStringLiteral("invalid environment values");
        return false;
    }
    e = out;
    return true;
}

QVariantMap screenToVariant(const ScreenDesc &s)
{
    QVariantMap m;
    m["id"] = s.id;
    m["name"] = s.name;
    m["type"] = s.type;
    m["role"] = s.role;
    m["enabled"] = s.enabled;
    m["placed"] = s.placed;
    m["pos"] = s.pos;
    m["width"] = s.width;
    m["height"] = s.height;
    m["yaw"] = s.yaw;
    m["pitch"] = s.pitch;
    m["minDistance"] = s.minDistance;
    m["maxDistance"] = s.maxDistance;
    m["pixelPitch"] = s.pixelPitch;
    m["peakBrightness"] = s.peakBrightness;
    m["blackLevel"] = s.blackLevel;
    m["ambientLight"] = s.ambientLight;
    m["latencyMs"] = s.latencyMs;
    m["maxOutput"] = s.maxOutput;
    return m;
}

bool screenFromVariant(const QVariantMap &m, ScreenDesc &screen, QString *error)
{
    auto fail = [error](const QString &text) {
        if (error) *error = text;
        return false;
    };
    ScreenDesc out;
    out.id = m.value("id", 0).toInt();
    out.name = m.value("name", out.name).toString();
    out.type = m.value("type", out.type).toInt();
    out.role = m.value("role", out.role).toInt();
    out.enabled = m.value("enabled", out.enabled).toBool();
    out.placed = m.value("placed", out.placed).toBool();
    out.pos = m.value("pos", out.pos).value<QVector3D>();
    out.width = m.value("width", out.width).toDouble();
    out.height = m.value("height", out.height).toDouble();
    out.yaw = m.value("yaw", out.yaw).toDouble();
    out.pitch = m.value("pitch", out.pitch).toDouble();
    out.minDistance = m.value("minDistance", out.minDistance).toDouble();
    out.maxDistance = m.value("maxDistance", out.maxDistance).toDouble();
    out.pixelPitch = m.value("pixelPitch", out.pixelPitch).toDouble();
    out.peakBrightness = m.value("peakBrightness", out.peakBrightness).toDouble();
    out.blackLevel = m.value("blackLevel", out.blackLevel).toDouble();
    out.ambientLight = m.value("ambientLight", out.ambientLight).toDouble();
    out.latencyMs = m.value("latencyMs", out.latencyMs).toDouble();
    out.maxOutput = m.value("maxOutput", out.maxOutput).toDouble();
    if (out.id < 0 || out.type < 0 || out.type > 4 || out.role < 0 || out.role > 4 ||
        !qIsFinite(out.pos.x()) || !qIsFinite(out.pos.y()) || !qIsFinite(out.pos.z()) ||
        !qIsFinite(out.width) || out.width < 0.05 || out.width > 100.0 ||
        !qIsFinite(out.height) || out.height < 0.05 || out.height > 100.0 ||
        !qIsFinite(out.yaw) || out.yaw < -360.0 || out.yaw > 360.0 ||
        !qIsFinite(out.pitch) || out.pitch < -90.0 || out.pitch > 90.0 ||
        !qIsFinite(out.minDistance) || out.minDistance < 0.0 || out.minDistance > 500.0 ||
        !qIsFinite(out.maxDistance) || out.maxDistance < 0.5 || out.maxDistance > 500.0 ||
        !qIsFinite(out.pixelPitch) || out.pixelPitch < 0.0 || out.pixelPitch > 100.0 ||
        !qIsFinite(out.peakBrightness) || out.peakBrightness < 0.0 || out.peakBrightness > 1.0 ||
        !qIsFinite(out.blackLevel) || out.blackLevel < 0.0 || out.blackLevel > 1.0 ||
        !qIsFinite(out.ambientLight) || out.ambientLight < 0.0 || out.ambientLight > 1.0 ||
        !qIsFinite(out.latencyMs) || out.latencyMs < 0.0 || out.latencyMs > 500.0 ||
        !qIsFinite(out.maxOutput) || out.maxOutput < 0.0 || out.maxOutput > 1.0)
        return fail(QStringLiteral("invalid screen values"));
    screen = out;
    return true;
}

} // namespace CommandCodec

namespace
{

bool finiteVec3(const QVector3D &v)
{
    return qIsFinite(v.x()) && qIsFinite(v.y()) && qIsFinite(v.z());
}

bool finiteQuat(const QQuaternion &q)
{
    return qIsFinite(q.scalar()) && qIsFinite(q.x()) && qIsFinite(q.y()) &&
           qIsFinite(q.z()) && q.length() > 0.1f;
}

int findTruss(const Preview3DScene &scene, int id)
{
    for (int i = 0; i < scene.trusses.size(); ++i)
        if (scene.trusses.at(i).id == id)
            return i;
    return -1;
}

int findPlacement(const Preview3DScene &scene, const FixturePlacementKey &key)
{
    for (int i = 0; i < scene.placements.size(); ++i)
        if (scene.placements.at(i).key == key)
            return i;
    return -1;
}

int findScreen(const Preview3DScene &scene, int id)
{
    for (int i = 0; i < scene.screens.size(); ++i)
        if (scene.screens.at(i).id == id)
            return i;
    return -1;
}

bool applyScreenProps(ScreenDesc &s, const QVariantMap &props, QString &reason)
{
    static const QStringList allowed = {
        "name", "type", "role", "enabled", "placed", "pos", "width", "height",
        "yaw", "pitch", "minDistance", "maxDistance", "pixelPitch",
        "peakBrightness", "blackLevel", "ambientLight", "latencyMs", "maxOutput"
    };
    for (auto it = props.constBegin(); it != props.constEnd(); ++it)
    {
        if (!allowed.contains(it.key()))
        {
            reason = QStringLiteral("unknown screen property %1").arg(it.key());
            return false;
        }
        if (it.key() == "name")
            s.name = it.value().toString();
        else if (it.key() == "type")
        {
            const int v = it.value().toInt();
            if (v < 0 || v > 4) { reason = QStringLiteral("invalid screen type"); return false; }
            s.type = v;
        }
        else if (it.key() == "role")
        {
            const int v = it.value().toInt();
            if (v < 0 || v > 4) { reason = QStringLiteral("invalid screen role"); return false; }
            s.role = v;
        }
        else if (it.key() == "enabled")
            s.enabled = it.value().toBool();
        else if (it.key() == "placed")
            s.placed = it.value().toBool();
        else if (it.key() == "pos")
        {
            const QVector3D v = it.value().value<QVector3D>();
            if (!finiteVec3(v)) { reason = QStringLiteral("invalid screen position"); return false; }
            s.pos = v;
        }
        else if (it.key() == "width" || it.key() == "height")
        {
            const double v = it.value().toDouble();
            if (!qIsFinite(v) || v < 0.05 || v > 100.0)
            {
                reason = QStringLiteral("invalid screen size");
                return false;
            }
            if (it.key() == "width") s.width = v; else s.height = v;
        }
        else if (it.key() == "yaw")
        {
            const double v = it.value().toDouble();
            if (!qIsFinite(v) || v < -360.0 || v > 360.0)
            {
                reason = QStringLiteral("invalid screen yaw");
                return false;
            }
            s.yaw = v;
        }
        else if (it.key() == "pitch")
        {
            const double v = it.value().toDouble();
            if (!qIsFinite(v) || v < -90.0 || v > 90.0)
            {
                reason = QStringLiteral("invalid screen pitch");
                return false;
            }
            s.pitch = v;
        }
        else if (it.key() == "minDistance")
        {
            const double v = it.value().toDouble();
            if (!qIsFinite(v) || v < 0.0 || v > 500.0)
            { reason = QStringLiteral("invalid screen min distance"); return false; }
            s.minDistance = v;
        }
        else if (it.key() == "maxDistance")
        {
            const double v = it.value().toDouble();
            if (!qIsFinite(v) || v < 0.5 || v > 500.0)
            { reason = QStringLiteral("invalid screen max distance"); return false; }
            s.maxDistance = v;
        }
        else if (it.key() == "pixelPitch")
        {
            const double v = it.value().toDouble();
            if (!qIsFinite(v) || v < 0.0 || v > 100.0)
            { reason = QStringLiteral("invalid screen pixel pitch"); return false; }
            s.pixelPitch = v;
        }
        else if (it.key() == "peakBrightness" || it.key() == "blackLevel" ||
                 it.key() == "ambientLight" || it.key() == "maxOutput")
        {
            const double v = it.value().toDouble();
            if (!qIsFinite(v) || v < 0.0 || v > 1.0)
            { reason = QStringLiteral("invalid screen level"); return false; }
            if (it.key() == "peakBrightness") s.peakBrightness = v;
            else if (it.key() == "blackLevel") s.blackLevel = v;
            else if (it.key() == "ambientLight") s.ambientLight = v;
            else s.maxOutput = v;
        }
        else if (it.key() == "latencyMs")
        {
            const double v = it.value().toDouble();
            if (!qIsFinite(v) || v < 0.0 || v > 500.0)
            { reason = QStringLiteral("invalid screen latency"); return false; }
            s.latencyMs = v;
        }
    }
    return true;
}

QVariantMap captureScreenProps(const ScreenDesc &s, const QVariantMap &requested)
{
    QVariantMap old;
    for (auto it = requested.constBegin(); it != requested.constEnd(); ++it)
    {
        if (it.key() == "name") old["name"] = s.name;
        else if (it.key() == "type") old["type"] = s.type;
        else if (it.key() == "role") old["role"] = s.role;
        else if (it.key() == "enabled") old["enabled"] = s.enabled;
        else if (it.key() == "placed") old["placed"] = s.placed;
        else if (it.key() == "pos") old["pos"] = s.pos;
        else if (it.key() == "width") old["width"] = s.width;
        else if (it.key() == "height") old["height"] = s.height;
        else if (it.key() == "yaw") old["yaw"] = s.yaw;
        else if (it.key() == "pitch") old["pitch"] = s.pitch;
        else if (it.key() == "minDistance") old["minDistance"] = s.minDistance;
        else if (it.key() == "maxDistance") old["maxDistance"] = s.maxDistance;
        else if (it.key() == "pixelPitch") old["pixelPitch"] = s.pixelPitch;
        else if (it.key() == "peakBrightness") old["peakBrightness"] = s.peakBrightness;
        else if (it.key() == "blackLevel") old["blackLevel"] = s.blackLevel;
        else if (it.key() == "ambientLight") old["ambientLight"] = s.ambientLight;
        else if (it.key() == "latencyMs") old["latencyMs"] = s.latencyMs;
        else if (it.key() == "maxOutput") old["maxOutput"] = s.maxOutput;
    }
    return old;
}

QList<int> connectedGroup(const Preview3DScene &scene, int rootId)
{
    QList<int> result;
    QSet<int> visited;
    QQueue<int> queue;
    visited.insert(rootId);
    queue.enqueue(rootId);
    while (!queue.isEmpty())
    {
        const int cur = queue.dequeue();
        result << cur;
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
    return result;
}

bool sceneConnected(const Preview3DScene &scene, int a, int b)
{
    return connectedGroup(scene, a).contains(b);
}

bool portLinked(const Preview3DScene &scene, int id, int port)
{
    for (const TrussLinkData &l : scene.links)
        if ((l.a == id && l.aPort == port) || (l.b == id && l.bPort == port))
            return true;
    return false;
}

bool validPort(const TrussPiece &t, int port)
{
    if (port < 0)
        return false;
    const QList<TrussPortData> ports =
            trussLocalPorts(t.type, t.length, t.width, t.height);
    return port < ports.size();
}

QVariantList transformsToVariant(const Preview3DScene &scene, const QList<int> &ids)
{
    QVariantList list;
    for (int id : ids)
    {
        const int idx = findTruss(scene, id);
        if (idx < 0)
            continue;
        const TrussPiece &t = scene.trusses.at(idx);
        QVariantMap m;
        m["id"] = t.id;
        m["pos"] = t.pos;
        m["rot"] = t.rot;
        list << m;
    }
    return list;
}

bool applyTransforms(Preview3DScene &scene, const QVariantList &list, QString &reason)
{
    for (const QVariant &v : list)
    {
        const QVariantMap m = v.toMap();
        const int id = m.value("id").toInt();
        const int idx = findTruss(scene, id);
        if (idx < 0)
        {
            reason = QStringLiteral("transform refers to unknown truss %1").arg(id);
            return false;
        }
        const QVector3D pos = m.value("pos", scene.trusses.at(idx).pos).value<QVector3D>();
        const QQuaternion rot = m.value("rot", scene.trusses.at(idx).rot).value<QQuaternion>().normalized();
        if (!finiteVec3(pos) || !finiteQuat(rot))
        {
            reason = QStringLiteral("invalid truss transform");
            return false;
        }
        scene.trusses[idx].pos = pos;
        scene.trusses[idx].rot = rot;
    }
    return true;
}

QList<int> transformIds(const QVariantList &list)
{
    QList<int> ids;
    for (const QVariant &v : list)
        ids << v.toMap().value("id").toInt();
    return ids;
}

void propagateFrom(Preview3DScene &scene, int id)
{
    const int rootIndex = findTruss(scene, id);
    if (rootIndex < 0)
        return;
    QSet<int> visited;
    visited.insert(id);
    QQueue<int> queue;
    queue.enqueue(id);
    while (!queue.isEmpty())
    {
        const int cur = queue.dequeue();
        const int curIndex = findTruss(scene, cur);
        TrussXformData mc;
        mc.rot = scene.trusses.at(curIndex).rot;
        mc.t = scene.trusses.at(curIndex).pos;
        for (const TrussLinkData &l : scene.links)
        {
            int other = -1;
            bool curIsA = false;
            if (l.a == cur) { other = l.b; curIsA = true; }
            else if (l.b == cur) { other = l.a; curIsA = false; }
            else continue;
            if (visited.contains(other))
                continue;
            TrussXformData rel;
            rel.rot = l.relRot;
            rel.t = l.relT;
            const TrussXformData mo = curIsA ? mc.compose(rel) : mc.compose(rel.inverse());
            const int otherIndex = findTruss(scene, other);
            if (otherIndex >= 0)
            {
                scene.trusses[otherIndex].rot = mo.rot.normalized();
                scene.trusses[otherIndex].pos = mo.t;
            }
            visited.insert(other);
            queue.enqueue(other);
        }
    }
}

bool applyTrussProps(TrussPiece &t, const QVariantMap &props, QString &reason)
{
    static const QStringList allowed = {
        "type", "profile", "length", "width", "height", "bayLength", "visible", "color"
    };
    for (auto it = props.constBegin(); it != props.constEnd(); ++it)
    {
        if (!allowed.contains(it.key()))
        {
            reason = QStringLiteral("unknown truss property %1").arg(it.key());
            return false;
        }
        if (it.key() == "type")
        {
            const int v = it.value().toInt();
            if (v < 0 || v > int(TrussType::Cross6))
            {
                reason = QStringLiteral("invalid truss type");
                return false;
            }
            t.type = TrussType(v);
        }
        else if (it.key() == "profile")
        {
            const int v = it.value().toInt();
            if (v < 0 || v > int(TrussType::Cross6))
            {
                reason = QStringLiteral("invalid truss profile");
                return false;
            }
            t.profile = TrussType(v);
        }
        else if (it.key() == "length")
        {
            const double v = it.value().toDouble();
            if (!qIsFinite(v) || v < 0.1 || v > 1000.0)
            {
                reason = QStringLiteral("invalid truss length");
                return false;
            }
            t.length = v;
        }
        else if (it.key() == "width" || it.key() == "height")
        {
            const double v = it.value().toDouble();
            if (!qIsFinite(v) || v < 0.02 || v > 100.0)
            {
                reason = QStringLiteral("invalid truss cross-section");
                return false;
            }
            if (it.key() == "width") t.width = v; else t.height = v;
        }
        else if (it.key() == "bayLength")
        {
            const double v = it.value().toDouble();
            if (!qIsFinite(v) || v < 0.05 || v > 100.0)
            {
                reason = QStringLiteral("invalid truss bay length");
                return false;
            }
            t.bayLength = v;
        }
        else if (it.key() == "visible")
        {
            t.visible = it.value().toBool();
        }
        else if (it.key() == "color")
        {
            const QColor c = it.value().value<QColor>();
            if (!c.isValid())
            {
                reason = QStringLiteral("invalid truss color");
                return false;
            }
            t.color = c;
        }
    }
    return true;
}

QVariantMap captureTrussProps(const TrussPiece &t, const QVariantMap &requested)
{
    QVariantMap old;
    for (auto it = requested.constBegin(); it != requested.constEnd(); ++it)
    {
        if (it.key() == "type") old["type"] = int(t.type);
        else if (it.key() == "profile") old["profile"] = int(t.profile);
        else if (it.key() == "length") old["length"] = t.length;
        else if (it.key() == "width") old["width"] = t.width;
        else if (it.key() == "height") old["height"] = t.height;
        else if (it.key() == "bayLength") old["bayLength"] = t.bayLength;
        else if (it.key() == "visible") old["visible"] = t.visible;
        else if (it.key() == "color") old["color"] = t.color;
    }
    return old;
}

} // namespace

Preview3DEditController::Preview3DEditController(QObject *parent)
    : QObject(parent)
{
}

void Preview3DEditController::setBackend(Preview3DEditBackend *backend)
{
    m_backend = backend;
}

void Preview3DEditController::setScene(const Preview3DScene &scene)
{
    m_scene = scene;
    m_gestureActive = false;
    m_gestureHasUpdate = false;
    emit sceneChanged();
}

void Preview3DEditController::clearHistory()
{
    m_undo.clear();
    m_redo.clear();
    emit historyChanged();
}

void Preview3DEditController::setOperateMode(bool on)
{
    if (m_operateMode == on)
        return;
    m_operateMode = on;
    if (on && m_gestureActive)
        cancelGesture();
    emit operateModeChanged(on);
}

void Preview3DEditController::setUndoLimit(int limit)
{
    m_undoLimit = qMax(1, limit);
    while (m_undo.size() > m_undoLimit)
        m_undo.removeFirst();
    emit historyChanged();
}

bool Preview3DEditController::touchesFixture(const EditCommand &command, quint32 fixtureId)
{
    const QVariantMap &p = command.params;
    if (p.contains("key"))
    {
        FixturePlacementKey key;
        if (CommandCodec::keyFromVariant(p.value("key").toMap(), key) && key.fixtureId == fixtureId)
            return true;
    }
    if (p.contains("keys"))
    {
        for (const QVariant &v : p.value("keys").toList())
        {
            FixturePlacementKey key;
            if (CommandCodec::keyFromVariant(v.toMap(), key) && key.fixtureId == fixtureId)
                return true;
        }
    }
    if (p.contains("placement"))
    {
        FixturePlacement pl;
        if (CommandCodec::placementFromVariant(p.value("placement").toMap(), pl) &&
            pl.key.fixtureId == fixtureId)
            return true;
    }
    if (p.contains("placements"))
    {
        for (const QVariant &v : p.value("placements").toList())
        {
            FixturePlacement pl;
            if (CommandCodec::placementFromVariant(v.toMap(), pl) &&
                pl.key.fixtureId == fixtureId)
                return true;
        }
    }
    return false;
}

bool Preview3DEditController::touchesTruss(const EditCommand &command, int trussId)
{
    const QVariantMap &p = command.params;
    if (p.contains("id") &&
        (command.type == CommandType::MoveTruss ||
         command.type == CommandType::RotateTruss ||
         command.type == CommandType::SetTrussProperties ||
         command.type == CommandType::RemoveTruss ||
         command.type == CommandType::UnlinkTruss))
        return p.value("id").toInt() == trussId;
    if (p.contains("truss"))
    {
        TrussPiece t;
        if (CommandCodec::trussFromVariant(p.value("truss").toMap(), t) && t.id == trussId)
            return true;
    }
    if (p.contains("a") && p.value("a").toInt() == trussId)
        return true;
    if (p.contains("b") && p.value("b").toInt() == trussId)
        return true;
    if (p.contains("links"))
    {
        for (const QVariant &v : p.value("links").toList())
        {
            TrussLinkData l;
            if (CommandCodec::linkFromVariant(v.toMap(), l) && (l.a == trussId || l.b == trussId))
                return true;
        }
    }
    if (p.contains("transforms"))
    {
        for (const QVariant &v : p.value("transforms").toList())
            if (v.toMap().value("id").toInt() == trussId)
                return true;
    }
    return false;
}

bool Preview3DEditController::touchesEnvironment(const EditCommand &command)
{
    return command.type == CommandType::SetEnvironment;
}

bool Preview3DEditController::touchesLighting(const EditCommand &command)
{
    return command.type == CommandType::SetLighting;
}

bool Preview3DEditController::touchesScreen(const EditCommand &command, int screenId)
{
    if (command.type == CommandType::SetScreensEnabled)
        return true;
    const QVariantMap &p = command.params;
    if (p.contains("id") &&
        (command.type == CommandType::MoveScreen ||
         command.type == CommandType::RotateScreen ||
         command.type == CommandType::SetScreenProperties ||
         command.type == CommandType::RemoveScreen))
        return p.value("id").toInt() == screenId;
    if (p.contains("screen"))
    {
        ScreenDesc s;
        if (CommandCodec::screenFromVariant(p.value("screen").toMap(), s) && s.id == screenId)
            return true;
    }
    return false;
}

bool Preview3DEditController::applyToScene(const EditCommand &command,
                                           const Preview3DScene &before,
                                           Preview3DScene &after,
                                           EditCommand &inverse,
                                           QString &reason)
{
    after = before;
    inverse = EditCommand();
    inverse.params.clear();
    reason.clear();

    switch (command.type)
    {
    case CommandType::AddTruss:
    {
        if (!command.params.contains("truss"))
        {
            reason = QStringLiteral("AddTruss requires a truss");
            return false;
        }
        TrussPiece truss;
        if (!CommandCodec::trussFromVariant(command.params.value("truss").toMap(), truss, &reason))
            return false;
        if (truss.id == 0)
        {
            int nextId = 1;
            for (const TrussPiece &t : after.trusses)
                nextId = qMax(nextId, t.id + 1);
            truss.id = nextId;
        }
        if (findTruss(after, truss.id) >= 0)
        {
            reason = QStringLiteral("truss id %1 already exists").arg(truss.id);
            return false;
        }
        QList<TrussLinkData> links;
        if (command.params.contains("links"))
        {
            for (const QVariant &v : command.params.value("links").toList())
            {
                TrussLinkData l;
                if (!CommandCodec::linkFromVariant(v.toMap(), l, &reason))
                    return false;
                links << l;
            }
        }
        const int insertIndex = command.params.value("insertIndex", -1).toInt();
        if (insertIndex >= 0 && insertIndex <= after.trusses.size())
            after.trusses.insert(insertIndex, truss);
        else
            after.trusses << truss;
        for (const TrussLinkData &l : links)
        {
            const int ai = findTruss(after, l.a);
            const int bi = findTruss(after, l.b);
            if (ai < 0 || bi < 0 || l.a == l.b ||
                !validPort(after.trusses.at(ai), l.aPort) ||
                !validPort(after.trusses.at(bi), l.bPort) ||
                portLinked(after, l.a, l.aPort) || portLinked(after, l.b, l.bPort))
            {
                reason = QStringLiteral("invalid linked truss port");
                return false;
            }
            after.links << l;
        }
        inverse.type = CommandType::RemoveTruss;
        inverse.params["id"] = truss.id;
        return true;
    }
    case CommandType::RemoveTruss:
    {
        const int id = command.params.value("id", 0).toInt();
        const int idx = findTruss(after, id);
        if (idx < 0)
        {
            reason = QStringLiteral("truss %1 not found").arg(id);
            return false;
        }
        const TrussPiece removed = after.trusses.takeAt(idx);
        QVariantList links;
        for (int i = after.links.size() - 1; i >= 0; --i)
        {
            if (after.links.at(i).a == id || after.links.at(i).b == id)
            {
                links.prepend(CommandCodec::linkToVariant(after.links.at(i)));
                after.links.removeAt(i);
            }
        }
        inverse.type = CommandType::AddTruss;
        inverse.params["truss"] = CommandCodec::trussToVariant(removed);
        inverse.params["insertIndex"] = idx;
        if (!links.isEmpty())
            inverse.params["links"] = links;
        return true;
    }
    case CommandType::MoveTruss:
    {
        if (command.params.contains("transforms"))
        {
            const QVariantList transforms = command.params.value("transforms").toList();
            const QVariantList old = transformsToVariant(after, transformIds(transforms));
            if (!applyTransforms(after, transforms, reason))
                return false;
            inverse.type = CommandType::MoveTruss;
            inverse.params["transforms"] = old;
            return true;
        }
        const int id = command.params.value("id", 0).toInt();
        if (findTruss(after, id) < 0)
        {
            reason = QStringLiteral("truss %1 not found").arg(id);
            return false;
        }
        const QList<int> group = connectedGroup(after, id);
        const QVariantList old = transformsToVariant(after, group);
        if (command.params.contains("delta"))
        {
            const QVector3D delta = command.params.value("delta").value<QVector3D>();
            if (!finiteVec3(delta))
            {
                reason = QStringLiteral("invalid truss move delta");
                return false;
            }
            for (int member : group)
            {
                const int idx = findTruss(after, member);
                after.trusses[idx].pos += delta;
            }
        }
        else if (command.params.contains("pos"))
        {
            const QVector3D pos = command.params.value("pos").value<QVector3D>();
            if (!finiteVec3(pos))
            {
                reason = QStringLiteral("invalid truss position");
                return false;
            }
            const int idx = findTruss(after, id);
            const QVector3D delta = pos - after.trusses.at(idx).pos;
            for (int member : group)
            {
                const int mi = findTruss(after, member);
                after.trusses[mi].pos += delta;
            }
        }
        else
        {
            reason = QStringLiteral("MoveTruss requires delta, pos or transforms");
            return false;
        }
        inverse.type = CommandType::MoveTruss;
        inverse.params["transforms"] = old;
        return true;
    }
    case CommandType::RotateTruss:
    {
        if (command.params.contains("transforms"))
        {
            const QVariantList transforms = command.params.value("transforms").toList();
            const QVariantList old = transformsToVariant(after, transformIds(transforms));
            if (!applyTransforms(after, transforms, reason))
                return false;
            inverse.type = CommandType::RotateTruss;
            inverse.params["transforms"] = old;
            return true;
        }
        const int id = command.params.value("id", 0).toInt();
        const int idx = findTruss(after, id);
        if (idx < 0)
        {
            reason = QStringLiteral("truss %1 not found").arg(id);
            return false;
        }
        QQuaternion rot;
        if (command.params.contains("rot"))
        {
            rot = command.params.value("rot").value<QQuaternion>().normalized();
        }
        else if (command.params.contains("yawDeg"))
        {
            const double yaw = command.params.value("yawDeg").toDouble();
            if (!qIsFinite(yaw))
            {
                reason = QStringLiteral("invalid truss yaw");
                return false;
            }
            QQuaternion base;
            if (command.params.value("vertical").toBool())
                base = QQuaternion::fromAxisAndAngle(QVector3D(0, 1, 0), -90.0);
            rot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), yaw) * base;
        }
        else
        {
            reason = QStringLiteral("RotateTruss requires rot or yawDeg");
            return false;
        }
        if (!finiteQuat(rot))
        {
            reason = QStringLiteral("invalid truss rotation");
            return false;
        }
        const QList<int> group = connectedGroup(after, id);
        const QVariantList old = transformsToVariant(after, group);
        after.trusses[idx].rot = rot;
        propagateFrom(after, id);
        inverse.type = CommandType::RotateTruss;
        inverse.params["transforms"] = old;
        return true;
    }
    case CommandType::SetTrussProperties:
    {
        const int id = command.params.value("id", 0).toInt();
        const int idx = findTruss(after, id);
        if (idx < 0)
        {
            reason = QStringLiteral("truss %1 not found").arg(id);
            return false;
        }
        const QVariantMap props = command.params.value("properties").toMap();
        if (props.isEmpty())
        {
            reason = QStringLiteral("SetTrussProperties requires properties");
            return false;
        }
        const QVariantMap old = captureTrussProps(after.trusses.at(idx), props);
        if (!applyTrussProps(after.trusses[idx], props, reason))
            return false;
        inverse.type = CommandType::SetTrussProperties;
        inverse.params["id"] = id;
        inverse.params["properties"] = old;
        return true;
    }
    case CommandType::LinkTrussPorts:
    {
        QVariantList oldTransforms;
        bool haveTransforms = command.params.contains("transforms");
        if (haveTransforms)
        {
            const QVariantList transforms = command.params.value("transforms").toList();
            oldTransforms = transformsToVariant(after, transformIds(transforms));
        }
        QList<TrussLinkData> added;
        if (command.params.contains("links"))
        {
            for (const QVariant &v : command.params.value("links").toList())
            {
                TrussLinkData l;
                if (!CommandCodec::linkFromVariant(v.toMap(), l, &reason))
                    return false;
                const int ai = findTruss(after, l.a);
                const int bi = findTruss(after, l.b);
                if (ai < 0 || bi < 0 || l.a == l.b ||
                    !validPort(after.trusses.at(ai), l.aPort) ||
                    !validPort(after.trusses.at(bi), l.bPort) ||
                    portLinked(after, l.a, l.aPort) ||
                    portLinked(after, l.b, l.bPort))
                {
                    reason = QStringLiteral("truss ports cannot be linked");
                    return false;
                }
                after.links << l;
                added << l;
            }
        }
        else
        {
            const int aId = command.params.value("a", 0).toInt();
            const int bId = command.params.value("b", 0).toInt();
            const int aPort = command.params.value("aPort", -1).toInt();
            const int bPort = command.params.value("bPort", -1).toInt();
            const int ai = findTruss(after, aId);
            const int bi = findTruss(after, bId);
            if (ai < 0 || bi < 0 || aId == bId ||
                !validPort(after.trusses.at(ai), aPort) ||
                !validPort(after.trusses.at(bi), bPort) ||
                portLinked(after, aId, aPort) || portLinked(after, bId, bPort) ||
                sceneConnected(after, aId, bId))
            {
                reason = QStringLiteral("truss ports cannot be linked");
                return false;
            }
            const QList<int> group = connectedGroup(after, bId);
            oldTransforms = transformsToVariant(after, group);
            haveTransforms = true;

            const TrussPiece &a = after.trusses.at(ai);
            const TrussPiece &b = after.trusses.at(bi);
            const QList<TrussPortData> aPorts =
                    trussLocalPorts(a.type, a.length, a.width, a.height);
            const QList<TrussPortData> bPorts =
                    trussLocalPorts(b.type, b.length, b.width, b.height);
            const TrussXformData ma{ a.rot, a.pos };
            const QVector3D pWorld = ma.apply(aPorts.at(aPort).localPos);
            const QVector3D dWorld = ma.rot.rotatedVector(aPorts.at(aPort).localDir);
            const QVector3D qDir = bPorts.at(bPort).localDir.normalized();
            const QVector3D target = (-dWorld).normalized();
            TrussXformData mb;
            mb.rot = QQuaternion::rotationTo(qDir, target);
            mb.t = pWorld - mb.rot.rotatedVector(bPorts.at(bPort).localPos);
            after.trusses[bi].rot = mb.rot.normalized();
            after.trusses[bi].pos = mb.t;
            propagateFrom(after, bId);

            TrussLinkData l;
            l.a = aId; l.aPort = aPort; l.b = bId; l.bPort = bPort;
            const TrussXformData rel = ma.inverse().compose(mb);
            l.relRot = rel.rot.normalized();
            l.relT = rel.t;
            after.links << l;
            added << l;
        }
        if (haveTransforms)
        {
            const QVariantList transforms = command.params.value("transforms").toList();
            if (!applyTransforms(after, transforms, reason))
                return false;
        }
        inverse.type = CommandType::UnlinkTruss;
        QVariantList removed;
        for (const TrussLinkData &l : added)
            removed << CommandCodec::linkToVariant(l);
        inverse.params["links"] = removed;
        if (!oldTransforms.isEmpty())
            inverse.params["transforms"] = oldTransforms;
        return true;
    }
    case CommandType::UnlinkTruss:
    {
        QVariantList oldTransforms;
        if (command.params.contains("transforms"))
        {
            const QVariantList transforms = command.params.value("transforms").toList();
            oldTransforms = transformsToVariant(after, transformIds(transforms));
        }
        QVariantList removed;
        if (command.params.contains("links"))
        {
            for (const QVariant &v : command.params.value("links").toList())
            {
                TrussLinkData target;
                if (!CommandCodec::linkFromVariant(v.toMap(), target, &reason))
                    return false;
                bool found = false;
                for (int i = 0; i < after.links.size(); ++i)
                {
                    const TrussLinkData &l = after.links.at(i);
                    if (l.a == target.a && l.aPort == target.aPort &&
                        l.b == target.b && l.bPort == target.bPort)
                    {
                        removed << CommandCodec::linkToVariant(l);
                        after.links.removeAt(i);
                        found = true;
                        break;
                    }
                }
                if (!found)
                {
                    reason = QStringLiteral("truss link not found");
                    return false;
                }
            }
        }
        else
        {
            const int id = command.params.value("id", 0).toInt();
            if (findTruss(after, id) < 0)
            {
                reason = QStringLiteral("truss %1 not found").arg(id);
                return false;
            }
            for (int i = after.links.size() - 1; i >= 0; --i)
            {
                if (after.links.at(i).a == id || after.links.at(i).b == id)
                {
                    removed.prepend(CommandCodec::linkToVariant(after.links.at(i)));
                    after.links.removeAt(i);
                }
            }
        }
        if (command.params.contains("transforms"))
        {
            if (!applyTransforms(after, command.params.value("transforms").toList(), reason))
                return false;
        }
        inverse.type = CommandType::LinkTrussPorts;
        inverse.params["links"] = removed;
        if (!oldTransforms.isEmpty())
            inverse.params["transforms"] = oldTransforms;
        return true;
    }
    case CommandType::PlaceFixture:
    {
        QList<FixturePlacement> incoming;
        if (command.params.contains("placements"))
        {
            for (const QVariant &v : command.params.value("placements").toList())
            {
                FixturePlacement p;
                if (!CommandCodec::placementFromVariant(v.toMap(), p, &reason))
                    return false;
                incoming << p;
            }
        }
        else if (command.params.contains("placement"))
        {
            FixturePlacement p;
            if (!CommandCodec::placementFromVariant(
                        command.params.value("placement").toMap(), p, &reason))
                return false;
            incoming << p;
        }
        else
        {
            reason = QStringLiteral("PlaceFixture requires a placement");
            return false;
        }
        if (incoming.isEmpty())
        {
            reason = QStringLiteral("PlaceFixture requires at least one placement");
            return false;
        }

        QSet<quint32> seenFixture;
        for (const FixturePlacement &p : incoming)
            if (seenFixture.contains(p.key.fixtureId) && incoming.size() > 1)
            {
                // Multiple placements per fixture are allowed (linked/head
                // copies), only the exact key must be unique.
            }
        QVariantList keys;
        QVariantList restorePlacements;
        QVariantList removeKeys;
        for (FixturePlacement placement : incoming)
        {
            const int idx = findPlacement(after, placement.key);
            if (idx >= 0 && after.placements.at(idx).placed)
            {
                reason = QStringLiteral("fixture is already placed");
                return false;
            }
            const bool hadPrevious = (idx >= 0);
            FixturePlacement previous;
            if (hadPrevious)
                previous = after.placements.at(idx);
            placement.placed = true;
            if (idx >= 0)
                after.placements[idx] = placement;
            else
                after.placements << placement;
            keys << CommandCodec::keyToVariant(placement.key);
            if (hadPrevious)
                restorePlacements << CommandCodec::placementToVariant(previous);
            else
                removeKeys << CommandCodec::keyToVariant(placement.key);
        }

        inverse.type = CommandType::RemoveFixture;
        inverse.params["keys"] = keys;
        if (!restorePlacements.isEmpty())
            inverse.params["restorePlacements"] = restorePlacements;
        if (!removeKeys.isEmpty())
            inverse.params["removeKeys"] = removeKeys;
        return true;
    }
    case CommandType::RemoveFixture:
    {
        QList<FixturePlacementKey> keys;
        if (command.params.contains("keys"))
        {
            for (const QVariant &v : command.params.value("keys").toList())
            {
                FixturePlacementKey key;
                if (!CommandCodec::keyFromVariant(v.toMap(), key, &reason))
                    return false;
                keys << key;
            }
        }
        else if (command.params.contains("key"))
        {
            FixturePlacementKey key;
            if (!CommandCodec::keyFromVariant(command.params.value("key").toMap(), key, &reason))
                return false;
            if (key.headIndex == 0 && key.linkedIndex == 0)
            {
                // Removing the base fixture removes its monitor placement and
                // linked/head copies as one unit.
                for (const FixturePlacement &p : after.placements)
                    if (p.key.fixtureId == key.fixtureId)
                        keys << p.key;
            }
            else
            {
                keys << key;
            }
        }
        else
        {
            reason = QStringLiteral("RemoveFixture requires a key");
            return false;
        }
        if (keys.isEmpty())
        {
            reason = QStringLiteral("fixture placement not found");
            return false;
        }

        auto keyInList = [&](const FixturePlacementKey &key, const QVariantList &list) {
            for (const QVariant &v : list)
            {
                FixturePlacementKey other;
                if (CommandCodec::keyFromVariant(v.toMap(), other) && other == key)
                    return true;
            }
            return false;
        };
        const QVariantList removeKeys = command.params.value("removeKeys").toList();
        QVariantList restoreList = command.params.value("restorePlacements").toList();

        QVariantList originals;
        for (const FixturePlacementKey &key : keys)
        {
            int idx = findPlacement(after, key);
            if (idx < 0)
            {
                if (keyInList(key, removeKeys))
                    continue;
                reason = QStringLiteral("fixture placement not found");
                return false;
            }
            const FixturePlacement original = after.placements.at(idx);
            if (!original.placed && !keyInList(key, removeKeys))
            {
                reason = QStringLiteral("fixture is not placed");
                return false;
            }
            if (original.placed)
                originals << CommandCodec::placementToVariant(original);

            if (keyInList(key, removeKeys))
            {
                after.placements.removeAt(idx);
                continue;
            }
            FixturePlacement restored = original;
            restored.placed = false;
            restored.visible = false;
            for (const QVariant &rv : restoreList)
            {
                FixturePlacement candidate;
                if (CommandCodec::placementFromVariant(rv.toMap(), candidate) &&
                    candidate.key == key)
                {
                    restored = candidate;
                    break;
                }
            }
            after.placements[idx] = restored;
        }
        if (originals.isEmpty())
        {
            reason = QStringLiteral("fixture is not placed");
            return false;
        }
        inverse.type = CommandType::PlaceFixture;
        inverse.params["placements"] = originals;
        return true;
    }
    case CommandType::MoveFixture:
    {
        FixturePlacementKey key;
        if (!CommandCodec::keyFromVariant(command.params.value("key").toMap(), key, &reason))
            return false;
        const int idx = findPlacement(after, key);
        if (idx < 0 || !after.placements.at(idx).placed)
        {
            reason = QStringLiteral("placed fixture not found");
            return false;
        }
        const QVector3D pos = command.params.value("pos").value<QVector3D>();
        if (!command.params.contains("pos") || !finiteVec3(pos))
        {
            reason = QStringLiteral("invalid fixture position");
            return false;
        }
        inverse.type = CommandType::MoveFixture;
        inverse.params["key"] = CommandCodec::keyToVariant(key);
        inverse.params["pos"] = after.placements.at(idx).pos;
        after.placements[idx].pos = pos;
        return true;
    }
    case CommandType::SetFixture3DProperties:
    {
        FixturePlacementKey key;
        if (!CommandCodec::keyFromVariant(command.params.value("key").toMap(), key, &reason))
            return false;
        const int idx = findPlacement(after, key);
        if (idx < 0 || !after.placements.at(idx).placed)
        {
            reason = QStringLiteral("placed fixture not found");
            return false;
        }
        const QVariantMap props = command.params.value("properties").toMap();
        if (props.isEmpty())
        {
            reason = QStringLiteral("SetFixture3DProperties requires properties");
            return false;
        }
        static const QStringList allowed = {
            "pos", "yaw", "pitch", "visible", "name", "gelColor", "smokeIntensity"
        };
        QVariantMap old;
        FixturePlacement &p = after.placements[idx];
        for (auto it = props.constBegin(); it != props.constEnd(); ++it)
        {
            if (!allowed.contains(it.key()))
            {
                reason = QStringLiteral("unknown fixture property %1").arg(it.key());
                return false;
            }
            if (it.key() == "pos")
            {
                old["pos"] = p.pos;
                const QVector3D v = it.value().value<QVector3D>();
                if (!finiteVec3(v))
                {
                    reason = QStringLiteral("invalid fixture position");
                    return false;
                }
                p.pos = v;
            }
            else if (it.key() == "yaw")
            {
                old["yaw"] = p.yaw;
                const double v = it.value().toDouble();
                if (!qIsFinite(v))
                {
                    reason = QStringLiteral("invalid fixture yaw");
                    return false;
                }
                p.yaw = v;
            }
            else if (it.key() == "pitch")
            {
                old["pitch"] = p.pitch;
                const double v = it.value().toDouble();
                if (!qIsFinite(v))
                {
                    reason = QStringLiteral("invalid fixture pitch");
                    return false;
                }
                p.pitch = v;
            }
            else if (it.key() == "visible")
            {
                old["visible"] = p.visible;
                p.visible = it.value().toBool();
            }
            else if (it.key() == "name")
            {
                old["name"] = p.name;
                p.name = it.value().toString();
            }
            else if (it.key() == "gelColor")
            {
                old["gelColor"] = p.gelColor;
                const QColor c = it.value().value<QColor>();
                if (!c.isValid())
                {
                    reason = QStringLiteral("invalid fixture gel color");
                    return false;
                }
                p.gelColor = c;
            }
            else if (it.key() == "smokeIntensity")
            {
                old["smokeIntensity"] = p.smokeIntensity;
                const double v = it.value().toDouble();
                if (!qIsFinite(v) || v < 0.0 || v > 1.0)
                {
                    reason = QStringLiteral("invalid smoke intensity");
                    return false;
                }
                p.smokeIntensity = v;
            }
        }
        inverse.type = CommandType::SetFixture3DProperties;
        inverse.params["key"] = CommandCodec::keyToVariant(key);
        inverse.params["properties"] = old;
        return true;
    }
    case CommandType::SetMolleton:
    {
        if (!command.params.contains("side") || !command.params.contains("enabled"))
        {
            reason = QStringLiteral("SetMolleton requires side and enabled");
            return false;
        }
        const int side = command.params.value("side").toInt();
        if (side < 0 || side >= kMolletonSideCount)
        {
            reason = QStringLiteral("invalid molleton side");
            return false;
        }
        const bool enabled = command.params.value("enabled").toBool();
        inverse.type = CommandType::SetMolleton;
        inverse.params["side"] = side;
        inverse.params["enabled"] = molletonSideEnabled(after.molletonSides, side);
        if (enabled)
            after.molletonSides = quint8(after.molletonSides | molletonSideBit(side));
        else
            after.molletonSides = quint8(after.molletonSides & ~molletonSideBit(side));
        return true;
    }
    case CommandType::SetLighting:
    {
        const double ambient = command.params.value("ambientLevel").toDouble();
        if (!command.params.contains("ambientLevel") || !qIsFinite(ambient) ||
            ambient < 0.0 || ambient > 1.0)
        {
            reason = QStringLiteral("ambient level must be in [0,1]");
            return false;
        }
        inverse.type = CommandType::SetLighting;
        inverse.params["ambientLevel"] = after.lighting.ambientLevel;
        after.lighting.ambientLevel = ambient;
        return true;
    }
    case CommandType::SetEnvironment:
    {
        EnvironmentDesc env;
        if (!CommandCodec::environmentFromVariant(
                    command.params.value("environment").toMap(), env, &reason))
            return false;
        inverse.type = CommandType::SetEnvironment;
        inverse.params["environment"] = CommandCodec::environmentToVariant(after.environment);
        after.environment = env;
        after.assetHashes.clear();
        if (env.mode == EnvironmentMode::Imported && !env.sourceHash.isEmpty())
            after.assetHashes << env.sourceHash;
        return true;
    }
    case CommandType::AddScreen:
    {
        if (!command.params.contains("screen"))
        {
            reason = QStringLiteral("AddScreen requires a screen");
            return false;
        }
        ScreenDesc screen;
        if (!CommandCodec::screenFromVariant(command.params.value("screen").toMap(),
                                             screen, &reason))
            return false;
        if (screen.id == 0)
        {
            int nextId = 1;
            for (const ScreenDesc &s : after.screens)
                nextId = qMax(nextId, s.id + 1);
            screen.id = nextId;
        }
        if (findScreen(after, screen.id) >= 0)
        {
            reason = QStringLiteral("screen id %1 already exists").arg(screen.id);
            return false;
        }
        if (screen.name.trimmed().isEmpty())
            screen.name = QStringLiteral("Screen %1").arg(screen.id);
        const int insertIndex = command.params.value("insertIndex", -1).toInt();
        if (insertIndex >= 0 && insertIndex <= after.screens.size())
            after.screens.insert(insertIndex, screen);
        else
            after.screens << screen;
        inverse.type = CommandType::RemoveScreen;
        inverse.params["id"] = screen.id;
        return true;
    }
    case CommandType::RemoveScreen:
    {
        const int id = command.params.value("id", 0).toInt();
        const int idx = findScreen(after, id);
        if (idx < 0)
        {
            reason = QStringLiteral("screen %1 not found").arg(id);
            return false;
        }
        const ScreenDesc removed = after.screens.takeAt(idx);
        inverse.type = CommandType::AddScreen;
        inverse.params["screen"] = CommandCodec::screenToVariant(removed);
        inverse.params["insertIndex"] = idx;
        return true;
    }
    case CommandType::MoveScreen:
    {
        const int id = command.params.value("id", 0).toInt();
        const int idx = findScreen(after, id);
        if (idx < 0)
        {
            reason = QStringLiteral("screen %1 not found").arg(id);
            return false;
        }
        inverse.type = CommandType::MoveScreen;
        inverse.params["id"] = id;
        inverse.params["pos"] = after.screens.at(idx).pos;
        if (command.params.contains("pos"))
        {
            const QVector3D pos = command.params.value("pos").value<QVector3D>();
            if (!finiteVec3(pos))
            {
                reason = QStringLiteral("invalid screen position");
                return false;
            }
            after.screens[idx].pos = pos;
        }
        else if (command.params.contains("delta"))
        {
            const QVector3D delta = command.params.value("delta").value<QVector3D>();
            if (!finiteVec3(delta))
            {
                reason = QStringLiteral("invalid screen move delta");
                return false;
            }
            after.screens[idx].pos += delta;
        }
        else
        {
            reason = QStringLiteral("MoveScreen requires pos or delta");
            return false;
        }
        after.screens[idx].placed = true;
        return true;
    }
    case CommandType::RotateScreen:
    {
        const int id = command.params.value("id", 0).toInt();
        const int idx = findScreen(after, id);
        if (idx < 0)
        {
            reason = QStringLiteral("screen %1 not found").arg(id);
            return false;
        }
        if (!command.params.contains("yawDeg") && !command.params.contains("pitchDeg"))
        {
            reason = QStringLiteral("RotateScreen requires yawDeg or pitchDeg");
            return false;
        }
        QVariantMap old;
        if (command.params.contains("yawDeg"))
        {
            const double yaw = command.params.value("yawDeg").toDouble();
            if (!qIsFinite(yaw) || yaw < -360.0 || yaw > 360.0)
            {
                reason = QStringLiteral("invalid screen yaw");
                return false;
            }
            old["yaw"] = after.screens.at(idx).yaw;
            after.screens[idx].yaw = yaw;
        }
        if (command.params.contains("pitchDeg"))
        {
            const double pitch = command.params.value("pitchDeg").toDouble();
            if (!qIsFinite(pitch) || pitch < -90.0 || pitch > 90.0)
            {
                reason = QStringLiteral("invalid screen pitch");
                return false;
            }
            old["pitch"] = after.screens.at(idx).pitch;
            after.screens[idx].pitch = pitch;
        }
        inverse.type = CommandType::RotateScreen;
        inverse.params["id"] = id;
        if (old.contains("yaw")) inverse.params["yawDeg"] = old["yaw"];
        if (old.contains("pitch")) inverse.params["pitchDeg"] = old["pitch"];
        return true;
    }
    case CommandType::SetScreenProperties:
    {
        const int id = command.params.value("id", 0).toInt();
        const int idx = findScreen(after, id);
        if (idx < 0)
        {
            reason = QStringLiteral("screen %1 not found").arg(id);
            return false;
        }
        const QVariantMap props = command.params.value("properties").toMap();
        if (props.isEmpty())
        {
            reason = QStringLiteral("SetScreenProperties requires properties");
            return false;
        }
        const QVariantMap old = captureScreenProps(after.screens.at(idx), props);
        if (!applyScreenProps(after.screens[idx], props, reason))
            return false;
        inverse.type = CommandType::SetScreenProperties;
        inverse.params["id"] = id;
        inverse.params["properties"] = old;
        return true;
    }
    case CommandType::SetScreensEnabled:
    {
        if (!command.params.contains("enabled"))
        {
            reason = QStringLiteral("SetScreensEnabled requires enabled");
            return false;
        }
        inverse.type = CommandType::SetScreensEnabled;
        inverse.params["enabled"] = after.screensEnabled;
        after.screensEnabled = command.params.value("enabled").toBool();
        return true;
    }
    default:
        reason = QStringLiteral("unsupported command type");
        return false;
    }
}

bool Preview3DEditController::validateAndApply(const EditCommand &command,
                                               const Preview3DScene &before,
                                               Preview3DScene &after,
                                               EditCommand &inverse,
                                               QString &reason,
                                               EditResult::Code &code)
{
    code = EditResult::Ok;
    if (command.baseRevision != 0 && command.baseRevision != before.revision)
    {
        code = EditResult::StaleRevision;
        reason = QStringLiteral("stale scene revision");
        return false;
    }
    if (m_backend != nullptr &&
        !m_backend->validateCommand(command, before, &reason))
    {
        code = EditResult::RejectedByBackend;
        return false;
    }
    if (!applyToScene(command, before, after, inverse, reason))
    {
        code = EditResult::InvalidCommand;
        return false;
    }
    return true;
}

EditResult Preview3DEditController::applyInternal(const EditCommand &command,
                                                  bool recordHistory,
                                                  bool incrementRevision,
                                                  HistoryEntry *entryOut)
{
    EditResult result;
    if (m_operateMode)
    {
        result.code = EditResult::OperateMode;
        result.reason = QStringLiteral("editing is disabled in Operate mode");
        result.revision = m_scene.revision;
        return result;
    }

    Preview3DScene after;
    EditCommand inverse;
    QString reason;
    EditResult::Code code = EditResult::Ok;
    if (!validateAndApply(command, m_scene, after, inverse, reason, code))
    {
        result.code = code;
        result.reason = reason;
        result.revision = m_scene.revision;
        return result;
    }

    QVariantMap extra;
    if (m_backend != nullptr)
    {
        if (!m_backend->captureExtraState(command, m_scene, extra, &reason))
        {
            result.code = EditResult::RejectedByBackend;
            result.reason = reason;
            result.revision = m_scene.revision;
            return result;
        }
        if (!extra.isEmpty())
            inverse.params["extra"] = extra;
        if (!m_backend->applyCommand(command, m_scene, after, &reason))
        {
            result.code = EditResult::RejectedByBackend;
            result.reason = reason;
            result.revision = m_scene.revision;
            return result;
        }
    }

    EditCommand forward = command;
    if (forward.transactionId == 0)
        forward.transactionId = m_nextTransactionId++;
    if (incrementRevision)
        after.revision = m_scene.revision + 1;
    else
        after.revision = m_scene.revision;

    m_scene = after;
    HistoryEntry entry;
    entry.forward = forward;
    entry.inverse = inverse;
    entry.revision = m_scene.revision;
    if (entryOut)
        *entryOut = entry;
    if (recordHistory)
    {
        m_undo.append(entry);
        while (m_undo.size() > m_undoLimit)
            m_undo.removeFirst();
        m_redo.clear();
        emit historyChanged();
    }
    emit sceneChanged();

    result.accepted = true;
    result.code = EditResult::Ok;
    result.revision = m_scene.revision;
    return result;
}

EditResult Preview3DEditController::apply(const EditCommand &command)
{
    return applyInternal(command, true, true, nullptr);
}

EditResult Preview3DEditController::undo()
{
    EditResult result;
    if (m_operateMode)
    {
        result.code = EditResult::OperateMode;
        result.reason = QStringLiteral("editing is disabled in Operate mode");
        result.revision = m_scene.revision;
        return result;
    }
    if (m_undo.isEmpty())
    {
        result.code = EditResult::NotFound;
        result.reason = QStringLiteral("nothing to undo");
        result.revision = m_scene.revision;
        return result;
    }
    const HistoryEntry entry = m_undo.takeLast();
    HistoryEntry redone;
    result = applyInternal(entry.inverse, false, true, &redone);
    if (result.accepted)
    {
        m_redo.append(redone.inverse);
        emit historyChanged();
    }
    else
    {
        m_undo.append(entry);
    }
    return result;
}

EditResult Preview3DEditController::redo()
{
    EditResult result;
    if (m_operateMode)
    {
        result.code = EditResult::OperateMode;
        result.reason = QStringLiteral("editing is disabled in Operate mode");
        result.revision = m_scene.revision;
        return result;
    }
    if (m_redo.isEmpty())
    {
        result.code = EditResult::NotFound;
        result.reason = QStringLiteral("nothing to redo");
        result.revision = m_scene.revision;
        return result;
    }
    const EditCommand command = m_redo.takeLast();
    HistoryEntry applied;
    result = applyInternal(command, false, true, &applied);
    if (result.accepted)
    {
        m_undo.append(applied);
        while (m_undo.size() > m_undoLimit)
            m_undo.removeFirst();
        emit historyChanged();
    }
    else
    {
        m_redo.append(command);
    }
    return result;
}

EditResult Preview3DEditController::beginGesture(CommandType type,
                                                 const QVariantMap &initialParams)
{
    Q_UNUSED(type);
    Q_UNUSED(initialParams);
    EditResult result;
    if (m_operateMode)
    {
        result.code = EditResult::OperateMode;
        result.reason = QStringLiteral("editing is disabled in Operate mode");
        result.revision = m_scene.revision;
        return result;
    }
    if (m_gestureActive)
        cancelGesture();
    m_gestureActive = true;
    m_gestureHasUpdate = false;
    m_gestureBeforeScene = m_scene;
    m_gestureCurrentScene = m_scene;
    m_gestureForward = EditCommand();
    m_gestureInverse = EditCommand();
    result.accepted = true;
    result.revision = m_scene.revision;
    return result;
}

EditResult Preview3DEditController::updateGesture(const EditCommand &command)
{
    EditResult result;
    if (!m_gestureActive)
    {
        result.code = EditResult::InvalidCommand;
        result.reason = QStringLiteral("no active gesture");
        result.revision = m_scene.revision;
        return result;
    }
    if (m_operateMode)
    {
        result.code = EditResult::OperateMode;
        result.reason = QStringLiteral("editing is disabled in Operate mode");
        result.revision = m_scene.revision;
        return result;
    }
    Preview3DScene after;
    EditCommand inverse;
    QString reason;
    EditResult::Code code = EditResult::Ok;
    if (!validateAndApply(command, m_gestureBeforeScene, after, inverse, reason, code))
    {
        result.code = code;
        result.reason = reason;
        result.revision = m_scene.revision;
        return result;
    }
    QVariantMap extra;
    if (m_backend != nullptr)
    {
        if (!m_backend->captureExtraState(command, m_gestureBeforeScene, extra, &reason))
        {
            result.code = EditResult::RejectedByBackend;
            result.reason = reason;
            result.revision = m_scene.revision;
            return result;
        }
        if (!extra.isEmpty())
            inverse.params["extra"] = extra;
        if (!m_backend->applyCommand(command, m_gestureCurrentScene, after, &reason))
        {
            result.code = EditResult::RejectedByBackend;
            result.reason = reason;
            result.revision = m_scene.revision;
            return result;
        }
    }
    after.revision = m_gestureBeforeScene.revision;
    m_gestureCurrentScene = after;
    m_scene = after;
    m_gestureForward = command;
    if (m_gestureForward.transactionId == 0)
        m_gestureForward.transactionId = m_nextTransactionId++;
    m_gestureInverse = inverse;
    m_gestureHasUpdate = true;
    emit sceneChanged();
    result.accepted = true;
    result.revision = m_scene.revision;
    return result;
}

EditResult Preview3DEditController::endGesture()
{
    EditResult result;
    if (!m_gestureActive)
    {
        result.code = EditResult::InvalidCommand;
        result.reason = QStringLiteral("no active gesture");
        result.revision = m_scene.revision;
        return result;
    }
    if (m_gestureHasUpdate)
    {
        if (m_operateMode)
        {
            cancelGesture();
            result.code = EditResult::OperateMode;
            result.reason = QStringLiteral("editing is disabled in Operate mode");
            result.revision = m_scene.revision;
            return result;
        }
        m_scene.revision = m_gestureBeforeScene.revision + 1;
        HistoryEntry entry;
        entry.forward = m_gestureForward;
        entry.inverse = m_gestureInverse;
        entry.revision = m_scene.revision;
        m_undo.append(entry);
        while (m_undo.size() > m_undoLimit)
            m_undo.removeFirst();
        m_redo.clear();
        emit historyChanged();
    }
    m_gestureActive = false;
    m_gestureHasUpdate = false;
    result.accepted = true;
    result.revision = m_scene.revision;
    emit sceneChanged();
    return result;
}

void Preview3DEditController::cancelGesture()
{
    if (!m_gestureActive)
        return;
    if (m_gestureHasUpdate)
    {
        if (m_backend != nullptr)
        {
            QString reason;
            m_backend->applyCommand(m_gestureInverse, m_gestureCurrentScene,
                                    m_gestureBeforeScene, &reason);
        }
        m_scene = m_gestureBeforeScene;
        emit sceneChanged();
    }
    m_gestureActive = false;
    m_gestureHasUpdate = false;
}

void Preview3DEditController::notifyExternalChange(const Preview3DScene &scene,
                                                   const QSet<quint32> &fixtureIds,
                                                   const QSet<int> &trussIds,
                                                   bool clearAll,
                                                   const QSet<int> &screenIds)
{
    if (m_gestureActive)
    {
        m_gestureActive = false;
        m_gestureHasUpdate = false;
    }
    const SceneRevision previousRevision = m_scene.revision;
    m_scene = scene;
    m_scene.revision = previousRevision + 1;

    if (clearAll)
    {
        m_undo.clear();
        m_redo.clear();
    }
    else
    {
        for (int i = m_undo.size() - 1; i >= 0; --i)
        {
            const HistoryEntry &e = m_undo.at(i);
            bool drop = false;
            for (quint32 fid : fixtureIds)
                if (touchesFixture(e.forward, fid) || touchesFixture(e.inverse, fid))
                    drop = true;
            for (int tid : trussIds)
                if (touchesTruss(e.forward, tid) || touchesTruss(e.inverse, tid))
                    drop = true;
            for (int sid : screenIds)
                if (touchesScreen(e.forward, sid) || touchesScreen(e.inverse, sid))
                    drop = true;
            if (touchesEnvironment(e.forward) || touchesLighting(e.forward))
                drop = true;
            if (drop)
                m_undo.removeAt(i);
        }
        m_redo.clear();
    }
    emit historyChanged();
    emit sceneChanged();
}

} // namespace preview3d
