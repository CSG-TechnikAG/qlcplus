/*
  Q Light Controller Plus
  snapshotcodec.cpp
*/

#include <QDataStream>
#include <QHash>
#include <QIODevice>
#include <QtMath>
#include <cstring>

#include "snapshotcodec.h"

namespace preview3d
{

namespace
{

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
constexpr QDataStream::Version kStreamVersion = QDataStream::Qt_6_0;
#else
constexpr QDataStream::Version kStreamVersion = QDataStream::Qt_5_15;
#endif

const char kSceneMagic[4] = { 'P', '3', 'D', 'S' };
const char kLiveMagic[4] = { 'P', '3', 'D', 'L' };

void writeVec3(QDataStream &s, const QVector3D &v)
{
    s << float(v.x()) << float(v.y()) << float(v.z());
}

bool readVec3(QDataStream &s, QVector3D &v)
{
    float x, y, z;
    s >> x >> y >> z;
    if (s.status() != QDataStream::Ok || !qIsFinite(x) || !qIsFinite(y) || !qIsFinite(z))
        return false;
    v = QVector3D(x, y, z);
    return true;
}

void writeQuat(QDataStream &s, const QQuaternion &q)
{
    s << float(q.scalar()) << float(q.x()) << float(q.y()) << float(q.z());
}

bool readQuat(QDataStream &s, QQuaternion &q)
{
    float w, x, y, z;
    s >> w >> x >> y >> z;
    if (s.status() != QDataStream::Ok || !qIsFinite(w) || !qIsFinite(x) ||
        !qIsFinite(y) || !qIsFinite(z))
        return false;
    q = QQuaternion(w, x, y, z).normalized();
    return true;
}

void writeColor(QDataStream &s, const QColor &c)
{
    s << quint8(c.red()) << quint8(c.green()) << quint8(c.blue()) << quint8(c.alpha());
}

bool readColor(QDataStream &s, QColor &c)
{
    quint8 r, g, b, a;
    s >> r >> g >> b >> a;
    if (s.status() != QDataStream::Ok)
        return false;
    c = QColor(r, g, b, a);
    return true;
}

void writeString(QDataStream &s, const QString &value)
{
    s << value;
}

bool readString(QDataStream &s, QString &value, QString *error)
{
    s >> value;
    if (s.status() != QDataStream::Ok)
    {
        if (error) *error = QStringLiteral("truncated string");
        return false;
    }
    if (value.toUtf8().size() > SceneSnapshotCodec::kMaxStringBytes)
    {
        if (error) *error = QStringLiteral("string exceeds limit");
        return false;
    }
    return true;
}

bool readCount(QDataStream &s, quint32 &count, int maxCount, QString *error)
{
    s >> count;
    if (s.status() != QDataStream::Ok || count > quint32(maxCount))
    {
        if (error) *error = QStringLiteral("invalid item count");
        return false;
    }
    return true;
}

bool readDouble(QDataStream &s, double &value, QString *error)
{
    s >> value;
    if (s.status() != QDataStream::Ok || !qIsFinite(value))
    {
        if (error) *error = QStringLiteral("invalid floating point value");
        return false;
    }
    return true;
}

} // namespace

QByteArray SceneSnapshotCodec::encode(const Preview3DScene &scene)
{
    QByteArray data;
    QDataStream s(&data, QIODevice::WriteOnly);
    s.setVersion(kStreamVersion);
    s.writeRawData(kSceneMagic, 4);
    s << kFormatVersion;

    s << quint64(scene.revision);
    s << scene.room.minX << scene.room.maxX << scene.room.minY << scene.room.maxY
      << scene.room.minZ << scene.room.maxZ << scene.room.stageX << scene.room.stageY;

    s << quint8(scene.environment.mode);
    writeString(s, scene.environment.name);
    writeString(s, scene.environment.sourceHash);
    writeString(s, scene.environment.linkedPath);
    writeString(s, scene.environment.linkedHash);
    s << scene.environment.embedded << scene.environment.collision;
    writeVec3(s, scene.environment.dimensions);
    writeVec3(s, scene.environment.offset);
    s << scene.environment.yaw;

    s << scene.lighting.ambientLevel;
    s << scene.gridVisible << scene.beamPreview << scene.livePreview;

    s << quint32(scene.trusses.size());
    for (const TrussPiece &t : scene.trusses)
    {
        s << qint32(t.id) << quint8(t.type) << quint8(t.profile);
        s << t.length << t.width << t.height << t.bayLength;
        writeVec3(s, t.pos);
        writeQuat(s, t.rot);
        s << t.visible;
        writeColor(s, t.color);
    }

    s << quint32(scene.links.size());
    for (const TrussLinkData &l : scene.links)
    {
        s << qint32(l.a) << qint32(l.aPort) << qint32(l.b) << qint32(l.bPort);
        writeQuat(s, l.relRot);
        writeVec3(s, l.relT);
    }

    s << quint32(scene.placements.size());
    for (const FixturePlacement &p : scene.placements)
    {
        s << quint32(p.key.fixtureId) << qint32(p.key.headIndex)
          << qint32(p.key.linkedIndex);
        writeString(s, p.name);
        writeString(s, p.typeName);
        writeString(s, p.modelName);
        writeVec3(s, p.pos);
        s << p.yaw << p.pitch << p.placed << p.visible;
        writeColor(s, p.gelColor);
        writeVec3(s, p.size);
        s << p.beamDeg << quint8(p.visualType) << qint32(p.ledCols) << qint32(p.ledRows);
        s << p.hazer << p.hasLight << p.smokeIntensity;
        s << p.calibration.valid << p.calibration.panK << p.calibration.panT
          << p.calibration.tiltK << p.calibration.tiltT
          << qint32(p.calibration.panChannel) << qint32(p.calibration.tiltChannel)
          << qint32(p.calibration.dimmerChannel);
        writeVec3(s, p.calibration.position);
    }

    s << quint32(scene.assetHashes.size());
    for (const QString &hash : scene.assetHashes)
        writeString(s, hash);

    return data;
}

bool SceneSnapshotCodec::decode(const QByteArray &data, Preview3DScene &scene,
                                QString *error)
{
    auto fail = [error](const QString &text) {
        if (error) *error = text;
        return false;
    };

    if (data.size() > kMaxSnapshotBytes)
        return fail(QStringLiteral("snapshot exceeds size limit"));
    if (data.size() < 8)
        return fail(QStringLiteral("snapshot too short"));
    if (std::memcmp(data.constData(), kSceneMagic, 4) != 0)
        return fail(QStringLiteral("invalid snapshot magic"));

    QDataStream s(data.mid(4));
    s.setVersion(kStreamVersion);
    quint32 version = 0;
    s >> version;
    if (version != kFormatVersion)
        return fail(QStringLiteral("unsupported snapshot version %1").arg(version));

    Preview3DScene out;
    quint64 revision = 0;
    s >> revision;
    if (s.status() != QDataStream::Ok)
        return fail(QStringLiteral("truncated snapshot"));
    out.revision = SceneRevision(revision);
    if (!readDouble(s, out.room.minX, error) || !readDouble(s, out.room.maxX, error) ||
        !readDouble(s, out.room.minY, error) || !readDouble(s, out.room.maxY, error) ||
        !readDouble(s, out.room.minZ, error) || !readDouble(s, out.room.maxZ, error) ||
        !readDouble(s, out.room.stageX, error) || !readDouble(s, out.room.stageY, error))
        return false;
    if (out.room.minX > out.room.maxX || out.room.minY > out.room.maxY ||
        out.room.minZ > out.room.maxZ)
        return fail(QStringLiteral("invalid room bounds"));

    quint8 envMode = 0;
    s >> envMode;
    if (envMode > quint8(EnvironmentMode::Imported))
        return fail(QStringLiteral("invalid environment mode"));
    out.environment.mode = EnvironmentMode(envMode);
    if (!readString(s, out.environment.name, error) ||
        !readString(s, out.environment.sourceHash, error) ||
        !readString(s, out.environment.linkedPath, error) ||
        !readString(s, out.environment.linkedHash, error))
        return false;
    s >> out.environment.embedded >> out.environment.collision;
    if (!readVec3(s, out.environment.dimensions) ||
        !readVec3(s, out.environment.offset) ||
        !readDouble(s, out.environment.yaw, error))
        return fail(QStringLiteral("truncated environment"));
    if (!readDouble(s, out.lighting.ambientLevel, error))
        return false;
    out.lighting.ambientLevel = qBound(0.0, out.lighting.ambientLevel, 1.0);
    s >> out.gridVisible >> out.beamPreview >> out.livePreview;
    if (s.status() != QDataStream::Ok)
        return fail(QStringLiteral("truncated scene flags"));

    quint32 count = 0;
    if (!readCount(s, count, kMaxItems, error))
        return false;
    out.trusses.reserve(int(count));
    for (quint32 i = 0; i < count; ++i)
    {
        TrussPiece t;
        qint32 id;
        quint8 utype, uprofile;
        s >> id >> utype >> uprofile;
        if (utype > quint8(TrussType::Cross6) || uprofile > quint8(TrussType::Cross6))
            return fail(QStringLiteral("invalid truss type"));
        t.id = int(id);
        t.type = TrussType(utype);
        t.profile = TrussType(uprofile);
        if (!readDouble(s, t.length, error) || !readDouble(s, t.width, error) ||
            !readDouble(s, t.height, error) || !readDouble(s, t.bayLength, error) ||
            !readVec3(s, t.pos) || !readQuat(s, t.rot))
            return fail(QStringLiteral("truncated truss"));
        s >> t.visible;
        if (!readColor(s, t.color))
            return fail(QStringLiteral("truncated truss"));
        if (s.status() != QDataStream::Ok)
            return fail(QStringLiteral("truncated truss"));
        out.trusses << t;
    }

    if (!readCount(s, count, kMaxItems, error))
        return false;
    out.links.reserve(int(count));
    for (quint32 i = 0; i < count; ++i)
    {
        TrussLinkData l;
        qint32 a, ap, b, bp;
        s >> a >> ap >> b >> bp;
        if (!readQuat(s, l.relRot) || !readVec3(s, l.relT))
            return fail(QStringLiteral("truncated truss link"));
        l.a = int(a); l.aPort = int(ap); l.b = int(b); l.bPort = int(bp);
        out.links << l;
    }

    if (!readCount(s, count, kMaxItems, error))
        return false;
    out.placements.reserve(int(count));
    for (quint32 i = 0; i < count; ++i)
    {
        FixturePlacement p;
        quint32 fixtureId;
        qint32 headIndex, linkedIndex;
        s >> fixtureId >> headIndex >> linkedIndex;
        if (s.status() != QDataStream::Ok)
            return fail(QStringLiteral("truncated placement"));
        p.key.fixtureId = fixtureId;
        p.key.headIndex = int(headIndex);
        p.key.linkedIndex = int(linkedIndex);
        if (!readString(s, p.name, error) || !readString(s, p.typeName, error) ||
            !readString(s, p.modelName, error) || !readVec3(s, p.pos) ||
            !readDouble(s, p.yaw, error) || !readDouble(s, p.pitch, error))
            return fail(QStringLiteral("truncated fixture placement"));
        s >> p.placed >> p.visible;
        if (!readColor(s, p.gelColor) || !readVec3(s, p.size) ||
            !readDouble(s, p.beamDeg, error))
            return fail(QStringLiteral("truncated fixture placement"));
        quint8 visualType;
        qint32 ledCols, ledRows;
        s >> visualType >> ledCols >> ledRows;
        if (s.status() != QDataStream::Ok ||
            visualType > quint8(FixtureVisualType::Smoke))
            return fail(QStringLiteral("invalid fixture visual type"));
        p.visualType = FixtureVisualType(visualType);
        p.ledCols = int(ledCols);
        p.ledRows = int(ledRows);
        s >> p.hazer >> p.hasLight;
        if (!readDouble(s, p.smokeIntensity, error))
            return false;
        qint32 panCh, tiltCh, dimCh;
        s >> p.calibration.valid
          >> p.calibration.panK >> p.calibration.panT
          >> p.calibration.tiltK >> p.calibration.tiltT
          >> panCh >> tiltCh >> dimCh;
        p.calibration.panChannel = int(panCh);
        p.calibration.tiltChannel = int(tiltCh);
        p.calibration.dimmerChannel = int(dimCh);
        if (!qIsFinite(p.calibration.panK) || !qIsFinite(p.calibration.panT) ||
            !qIsFinite(p.calibration.tiltK) || !qIsFinite(p.calibration.tiltT) ||
            !readVec3(s, p.calibration.position))
            return fail(QStringLiteral("invalid fixture calibration"));
        if (s.status() != QDataStream::Ok)
            return fail(QStringLiteral("truncated fixture placement"));
        out.placements << p;
    }

    if (!readCount(s, count, kMaxItems, error))
        return false;
    for (quint32 i = 0; i < count; ++i)
    {
        QString hash;
        if (!readString(s, hash, error))
            return false;
        out.assetHashes << hash;
    }

    if (!s.atEnd())
        return fail(QStringLiteral("trailing data in snapshot"));

    scene = out;
    return true;
}

QByteArray SceneSnapshotCodec::encodeLiveState(const SceneLiveState &live)
{
    QByteArray data;
    QDataStream s(&data, QIODevice::WriteOnly);
    s.setVersion(kStreamVersion);
    s.writeRawData(kLiveMagic, 4);
    s << kFormatVersion;
    s << quint64(live.sequence) << quint8(live.source) << live.timeSeconds;
    s << quint32(live.fixtures.size());
    for (auto it = live.fixtures.constBegin(); it != live.fixtures.constEnd(); ++it)
    {
        const FixtureLiveState &f = it.value();
        s << quint32(it.key()) << f.values << quint64(f.sequence)
          << f.timestampSeconds << quint8(f.source);
    }
    return data;
}

bool SceneSnapshotCodec::decodeLiveState(const QByteArray &data, SceneLiveState &live,
                                         QString *error)
{
    auto fail = [error](const QString &text) {
        if (error) *error = text;
        return false;
    };

    if (data.size() > kMaxLiveStateBytes)
        return fail(QStringLiteral("live state exceeds size limit"));
    if (data.size() < 8 || std::memcmp(data.constData(), kLiveMagic, 4) != 0)
        return fail(QStringLiteral("invalid live state header"));

    QDataStream s(data.mid(4));
    s.setVersion(kStreamVersion);
    quint32 version = 0;
    s >> version;
    if (version != kFormatVersion)
        return fail(QStringLiteral("unsupported live state version %1").arg(version));

    SceneLiveState out;
    quint64 seq = 0;
    quint8 source = 0;
    s >> seq >> source >> out.timeSeconds;
    if (s.status() != QDataStream::Ok ||
        source > quint8(LiveSource::DesignLivePreview) ||
        !qIsFinite(out.timeSeconds))
        return fail(QStringLiteral("invalid live state header"));
    out.sequence = seq;
    out.source = LiveSource(source);

    quint32 count = 0;
    if (!readCount(s, count, kMaxItems, error))
        return false;
    for (quint32 i = 0; i < count; ++i)
    {
        quint32 fixtureId;
        quint64 fixtureSeq;
        quint8 fixtureSource;
        FixtureLiveState f;
        s >> fixtureId >> f.values >> fixtureSeq >> f.timestampSeconds >> fixtureSource;
        if (s.status() != QDataStream::Ok ||
            f.values.size() > kMaxChannelsPerFixture ||
            fixtureSource > quint8(LiveSource::DesignLivePreview) ||
            !qIsFinite(f.timestampSeconds))
            return fail(QStringLiteral("invalid live fixture state"));
        f.sequence = fixtureSeq;
        f.source = LiveSource(fixtureSource);
        out.fixtures[fixtureId] = f;
    }
    if (!s.atEnd())
        return fail(QStringLiteral("trailing data in live state"));

    live = out;
    return true;
}

} // namespace preview3d
