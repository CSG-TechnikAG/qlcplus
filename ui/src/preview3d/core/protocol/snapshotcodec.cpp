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


int variantTypeId(const QVariant &v)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return v.metaType().id();
#else
    return v.userType();
#endif
}

void writeVariant(QDataStream &s, const QVariant &v)
{
    if (!v.isValid())
    { s << quint8(0); return; }
    const int type = variantTypeId(v);
    if (type == QMetaType::Bool)
    { s << quint8(1) << v.toBool(); }
    else if (type == QMetaType::Int || type == QMetaType::LongLong ||
             type == QMetaType::UInt)
    { s << quint8(2) << qint64(v.toLongLong()); }
    else if (type == QMetaType::Double || type == QMetaType::Float)
    { s << quint8(3) << v.toDouble(); }
    else if (type == QMetaType::QString)
    { s << quint8(4) << v.toString(); }
    else if (type == QMetaType::QByteArray)
    { s << quint8(5) << v.toByteArray(); }
    else if (type == QMetaType::QColor)
    { s << quint8(6) << v.value<QColor>(); }
    else if (type == QMetaType::QVariantList)
    {
        const QVariantList list = v.toList();
        s << quint8(7) << quint32(list.size());
        for (const QVariant &item : list)
            writeVariant(s, item);
    }
    else if (type == QMetaType::QVariantMap)
    {
        const QVariantMap map = v.toMap();
        s << quint8(8) << quint32(map.size());
        for (auto it = map.constBegin(); it != map.constEnd(); ++it)
        {
            s << it.key();
            writeVariant(s, it.value());
        }
    }
    else
        s << quint8(4) << v.toString();
}

bool readVariant(QDataStream &s, QVariant &v, int depth, QString *error)
{
    if (depth > 8)
    {
        if (error) *error = QStringLiteral("variant nesting too deep");
        return false;
    }
    quint8 type = 0;
    s >> type;
    if (s.status() != QDataStream::Ok)
        return false;
    switch (type)
    {
    case 0: v = QVariant(); return true;
    case 1: { bool b = false; s >> b; v = b; return s.status() == QDataStream::Ok; }
    case 2: { qint64 i = 0; s >> i; v = i; return s.status() == QDataStream::Ok; }
    case 3: { double d = 0.0; s >> d; if (!qIsFinite(d)) return false; v = d; return true; }
    case 4: { QString str; s >> str; if (s.status() != QDataStream::Ok ||
              str.toUtf8().size() > SceneSnapshotCodec::kMaxStringBytes) return false;
              v = str; return true; }
    case 5: { QByteArray data; s >> data; if (s.status() != QDataStream::Ok ||
              data.size() > SceneSnapshotCodec::kMaxStringBytes) return false;
              v = data; return true; }
    case 6: { QColor c; s >> c; if (s.status() != QDataStream::Ok) return false; v = c; return true; }
    case 7:
    {
        quint32 count = 0;
        s >> count;
        if (s.status() != QDataStream::Ok || count > 10000)
            return false;
        QVariantList list;
        for (quint32 i = 0; i < count; ++i)
        {
            QVariant item;
            if (!readVariant(s, item, depth + 1, error))
                return false;
            list << item;
        }
        v = list;
        return true;
    }
    case 8:
    {
        quint32 count = 0;
        s >> count;
        if (s.status() != QDataStream::Ok || count > 10000)
            return false;
        QVariantMap map;
        for (quint32 i = 0; i < count; ++i)
        {
            QString key;
            s >> key;
            if (s.status() != QDataStream::Ok ||
                key.toUtf8().size() > SceneSnapshotCodec::kMaxStringBytes)
                return false;
            QVariant item;
            if (!readVariant(s, item, depth + 1, error))
                return false;
            map.insert(key, item);
        }
        v = map;
        return true;
    }
    default:
        if (error) *error = QStringLiteral("invalid variant tag");
        return false;
    }
}

void writeIntVector(QDataStream &s, const QVector<int> &list)
{
    s << quint32(list.size());
    for (int v : list)
        s << qint32(v);
}

bool readIntVector(QDataStream &s, QVector<int> &list, int maxCount, QString *error)
{
    quint32 count = 0;
    s >> count;
    if (s.status() != QDataStream::Ok || count > quint32(maxCount))
    {
        if (error) *error = QStringLiteral("invalid int vector count");
        return false;
    }
    list.resize(int(count));
    for (quint32 i = 0; i < count; ++i)
    {
        qint32 value = 0;
        s >> value;
        if (s.status() != QDataStream::Ok)
            return false;
        list[int(i)] = int(value);
    }
    return true;
}

void writeIntList(QDataStream &s, const QList<int> &list)
{
    s << quint32(list.size());
    for (int v : list)
        s << qint32(v);
}

bool readIntList(QDataStream &s, QList<int> &list, int maxCount, QString *error)
{
    quint32 count = 0;
    s >> count;
    if (s.status() != QDataStream::Ok || count > quint32(maxCount))
    {
        if (error) *error = QStringLiteral("invalid int list count");
        return false;
    }
    list.clear();
    for (quint32 i = 0; i < count; ++i)
    {
        qint32 value = 0;
        s >> value;
        if (s.status() != QDataStream::Ok)
            return false;
        list << int(value);
    }
    return true;
}

void writeDescriptor(QDataStream &s, const FixtureDescriptor &d)
{
    s << quint32(d.fixtureId);
    writeString(s, d.name); writeString(s, d.manufacturer); writeString(s, d.model);
    writeString(s, d.modeName); writeString(s, d.typeName);
    s << quint8(d.fixtureType) << quint8(d.visualType);
    writeVec3(s, d.size);
    s << d.hasPhysical << qint32(d.ledCols) << qint32(d.ledRows)
      << d.lensMinDeg << d.lensMaxDeg << d.hasLight << d.isSmoke << d.isHazer
      << qint32(d.headCount) << quint32(d.heads.size());
    for (const FixtureHeadDescriptor &h : d.heads)
    {
        s << qint32(h.index);
        writeIntList(s, h.channels);
        s << qint32(h.intensityMsb) << qint32(h.intensityLsb)
          << qint32(h.panMsb) << qint32(h.panLsb)
          << qint32(h.tiltMsb) << qint32(h.tiltLsb);
        writeIntVector(s, h.rgb); writeIntVector(s, h.cmy);
        s << qint32(h.white) << qint32(h.amber) << qint32(h.uv)
          << qint32(h.lime) << qint32(h.indigo);
        writeIntVector(s, h.colorWheels); writeIntVector(s, h.shutters);
    }
    writeIntList(s, d.globalChannels);
    s << quint32(d.channels.size());
    for (const ChannelDescriptor &c : d.channels)
    {
        writeString(s, c.name);
        s << quint8(c.group) << quint32(c.colour) << qint32(c.controlByte)
          << quint16(c.preset) << quint32(c.capabilities.size());
        for (const CapabilityDescriptor &cap : c.capabilities)
        {
            s << quint8(cap.min) << quint8(cap.max);
            writeString(s, cap.name);
            s << quint16(cap.preset) << quint8(cap.type);
            s << quint32(cap.resources.size());
            for (const QVariant &res : cap.resources)
                writeVariant(s, res);
        }
    }
    s << qint32(d.masterMsb) << qint32(d.masterLsb)
      << d.panMaxDeg << d.tiltMaxDeg << d.panInvert << d.tiltInvert
      << d.panSwap << d.tiltSwap << d.powerWatts;
    writeIntVector(s, d.smokeOutputChannels);
    s << d.calibration.valid << d.calibration.panK << d.calibration.panT
      << d.calibration.tiltK << d.calibration.tiltT
      << qint32(d.calibration.panChannel) << qint32(d.calibration.tiltChannel)
      << qint32(d.calibration.dimmerChannel);
    writeVec3(s, d.calibration.position);
}

bool readDescriptor(QDataStream &s, FixtureDescriptor &d, QString *error)
{
    auto fail = [error](const QString &text) {
        if (error) *error = text;
        return false;
    };
    FixtureDescriptor out;
    quint32 fixtureId = 0;
    s >> fixtureId;
    out.fixtureId = fixtureId;
    if (!readString(s, out.name, error) || !readString(s, out.manufacturer, error) ||
        !readString(s, out.model, error) || !readString(s, out.modeName, error) ||
        !readString(s, out.typeName, error))
        return false;
    quint8 fixtureType = 0, visualType = 0;
    s >> fixtureType >> visualType;
    if (fixtureType > quint8(FixtureType::Strobe) || visualType > quint8(FixtureVisualType::Smoke))
        return fail(QStringLiteral("invalid fixture descriptor enums"));
    out.fixtureType = FixtureType(fixtureType);
    out.visualType = FixtureVisualType(visualType);
    if (!readVec3(s, out.size))
        return fail(QStringLiteral("invalid fixture descriptor size"));
    s >> out.hasPhysical;
    qint32 ledCols = 1, ledRows = 1;
    s >> ledCols >> ledRows >> out.lensMinDeg >> out.lensMaxDeg
      >> out.hasLight >> out.isSmoke >> out.isHazer;
    out.ledCols = qBound(0, int(ledCols), 4096);
    out.ledRows = qBound(0, int(ledRows), 4096);
    qint32 headCount = 1;
    quint32 headsCount = 0;
    s >> headCount >> headsCount;
    if (s.status() != QDataStream::Ok || headsCount > 1024)
        return fail(QStringLiteral("invalid fixture head count"));
    out.headCount = int(headCount);
    for (quint32 i = 0; i < headsCount; ++i)
    {
        FixtureHeadDescriptor h;
        qint32 index = 0;
        s >> index;
        h.index = int(index);
        if (!readIntList(s, h.channels, SceneSnapshotCodec::kMaxChannelsPerFixture, error))
            return false;
        s >> h.intensityMsb >> h.intensityLsb >> h.panMsb >> h.panLsb
          >> h.tiltMsb >> h.tiltLsb;
        if (s.status() != QDataStream::Ok ||
            !readIntVector(s, h.rgb, 64, error) ||
            !readIntVector(s, h.cmy, 64, error))
            return false;
        s >> h.white >> h.amber >> h.uv >> h.lime >> h.indigo;
        if (s.status() != QDataStream::Ok ||
            !readIntVector(s, h.colorWheels, 64, error) ||
            !readIntVector(s, h.shutters, 64, error))
            return false;
        out.heads << h;
    }
    if (!readIntList(s, out.globalChannels, SceneSnapshotCodec::kMaxChannelsPerFixture, error))
        return false;
    quint32 channelCount = 0;
    s >> channelCount;
    if (s.status() != QDataStream::Ok ||
        channelCount > quint32(SceneSnapshotCodec::kMaxChannelsPerFixture))
        return fail(QStringLiteral("invalid descriptor channel count"));
    for (quint32 i = 0; i < channelCount; ++i)
    {
        ChannelDescriptor c;
        if (!readString(s, c.name, error))
            return false;
        quint8 group = 0, capType = 0;
        quint32 colour = 0, capCount = 0;
        quint16 preset = 0, capPreset = 0;
        s >> group >> colour >> c.controlByte >> preset >> capCount;
        if (s.status() != QDataStream::Ok || group > quint8(ChannelGroup::Nothing) ||
            preset > quint16(ChannelPreset::LastPreset) || capCount > 4096)
            return fail(QStringLiteral("invalid channel descriptor"));
        c.group = ChannelGroup(group);
        c.colour = ChannelColour(colour);
        c.preset = ChannelPreset(preset);
        for (quint32 ci = 0; ci < capCount; ++ci)
        {
            CapabilityDescriptor cap;
            s >> cap.min >> cap.max;
            if (!readString(s, cap.name, error))
                return false;
            quint32 resCount = 0;
            s >> capPreset >> capType >> resCount;
            if (s.status() != QDataStream::Ok ||
                capPreset > quint16(CapabilityPreset::LastPreset) || capType > 16 ||
                resCount > 256)
                return fail(QStringLiteral("invalid capability descriptor"));
            cap.preset = CapabilityPreset(capPreset);
            cap.type = CapabilityType(capType);
            for (quint32 ri = 0; ri < resCount; ++ri)
            {
                QVariant res;
                if (!readVariant(s, res, 0, error))
                    return false;
                cap.resources << res;
            }
            c.capabilities << cap;
        }
        out.channels << c;
    }
    qint32 masterMsb = -1, masterLsb = -1;
    s >> masterMsb >> masterLsb >> out.panMaxDeg >> out.tiltMaxDeg
      >> out.panInvert >> out.tiltInvert >> out.panSwap >> out.tiltSwap;
    out.masterMsb = int(masterMsb);
    out.masterLsb = int(masterLsb);
    if (!readDouble(s, out.powerWatts, error))
        return false;
    if (out.powerWatts < 0.0 || out.powerWatts > 100000.0)
        return fail(QStringLiteral("invalid fixture power"));
    if (s.status() != QDataStream::Ok ||
        !readIntVector(s, out.smokeOutputChannels, 64, error))
        return fail(QStringLiteral("truncated fixture descriptor"));
    s >> out.calibration.valid >> out.calibration.panK >> out.calibration.panT
      >> out.calibration.tiltK >> out.calibration.tiltT
      >> out.calibration.panChannel >> out.calibration.tiltChannel
      >> out.calibration.dimmerChannel;
    if (s.status() != QDataStream::Ok ||
        !qIsFinite(out.calibration.panK) || !qIsFinite(out.calibration.panT) ||
        !qIsFinite(out.calibration.tiltK) || !qIsFinite(out.calibration.tiltT) ||
        !readVec3(s, out.calibration.position))
        return fail(QStringLiteral("invalid fixture descriptor calibration"));
    d = out;
    return true;
}


void writeScreen(QDataStream &s, const ScreenDesc &screen)
{
    s << qint32(screen.id);
    s << qint32(screen.type) << qint32(screen.role);
    writeString(s, screen.name);
    s << screen.enabled << screen.placed;
    writeVec3(s, screen.pos);
    s << screen.width << screen.height << screen.yaw << screen.pitch;
    s << screen.minDistance << screen.maxDistance << screen.pixelPitch;
    s << screen.peakBrightness << screen.blackLevel << screen.ambientLight;
    s << screen.latencyMs << screen.maxOutput;
}

bool readScreen(QDataStream &s, ScreenDesc &screen, QString *error)
{
    auto fail = [error](const QString &text) {
        if (error) *error = text;
        return false;
    };
    ScreenDesc out;
    qint32 id = 0, type = 0, role = 0;
    s >> id >> type >> role;
    if (s.status() != QDataStream::Ok || type < 0 || type > 4 || role < 0 || role > 4)
        return fail(QStringLiteral("invalid screen header"));
    out.id = int(id);
    out.type = int(type);
    out.role = int(role);
    if (!readString(s, out.name, error))
        return false;
    s >> out.enabled >> out.placed;
    if (!readVec3(s, out.pos) ||
        !readDouble(s, out.width, error) || !readDouble(s, out.height, error) ||
        !readDouble(s, out.yaw, error) || !readDouble(s, out.pitch, error) ||
        !readDouble(s, out.minDistance, error) || !readDouble(s, out.maxDistance, error) ||
        !readDouble(s, out.pixelPitch, error) ||
        !readDouble(s, out.peakBrightness, error) ||
        !readDouble(s, out.blackLevel, error) ||
        !readDouble(s, out.ambientLight, error) ||
        !readDouble(s, out.latencyMs, error) || !readDouble(s, out.maxOutput, error))
        return fail(QStringLiteral("truncated screen"));
    if (out.width <= 0.0 || out.width > 1000.0 || out.height <= 0.0 || out.height > 1000.0 ||
        out.pitch < -180.0 || out.pitch > 180.0 ||
        out.maxDistance <= 0.0 || out.latencyMs < 0.0 ||
        out.maxOutput < 0.0 || out.maxOutput > 1.0 ||
        s.status() != QDataStream::Ok)
        return fail(QStringLiteral("invalid screen values"));
    screen = out;
    return true;
}

void writePicture(QDataStream &s, const QImage &image)
{
    if (image.isNull())
    {
        s << false;
        return;
    }
    QImage rgb = image.format() == QImage::Format_RGB32
            ? image : image.convertToFormat(QImage::Format_RGB32);
    if (rgb.isNull())
    {
        s << false;
        return;
    }
    const qint32 width = rgb.width();
    const qint32 height = rgb.height();
    const qint32 stride = rgb.bytesPerLine();
    QByteArray raw;
    raw.resize(stride * height);
    for (int y = 0; y < height; ++y)
        std::memcpy(raw.data() + y * stride, rgb.constScanLine(y), size_t(stride));
    const QByteArray packed = qCompress(raw, 6);
    s << true << width << height << stride << packed;
}

bool readPicture(QDataStream &s, QImage &image, QString *error)
{
    auto fail = [error](const QString &text) {
        if (error) *error = text;
        return false;
    };
    bool present = false;
    s >> present;
    if (s.status() != QDataStream::Ok)
        return fail(QStringLiteral("truncated screen picture flag"));
    if (!present)
    {
        image = QImage();
        return true;
    }
    qint32 width = 0, height = 0, stride = 0;
    QByteArray packed;
    s >> width >> height >> stride >> packed;
    if (s.status() != QDataStream::Ok || width <= 0 || height <= 0 ||
        width > 8192 || height > 8192 || stride < width * 4 ||
        stride > width * 4 + 64 || packed.size() > SceneSnapshotCodec::kMaxSnapshotBytes)
        return fail(QStringLiteral("invalid screen picture header"));
    const QByteArray raw = qUncompress(packed);
    if (raw.size() != stride * height)
        return fail(QStringLiteral("invalid screen picture data"));
    QImage out(width, height, QImage::Format_RGB32);
    if (out.isNull())
        return fail(QStringLiteral("cannot allocate screen picture"));
    for (int y = 0; y < height; ++y)
        std::memcpy(out.scanLine(y), raw.constData() + y * stride, size_t(width * 4));
    image = out;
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
    s << quint8(scene.molletonSides & 0x0Fu);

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

    s << quint32(scene.descriptors.size());
    for (const FixtureDescriptor &d : scene.descriptors)
        writeDescriptor(s, d);

    s << quint32(scene.assetHashes.size());
    for (const QString &hash : scene.assetHashes)
        writeString(s, hash);

    s << scene.screensEnabled;
    s << quint32(scene.screens.size());
    for (const ScreenDesc &screen : scene.screens)
        writeScreen(s, screen);
    writePicture(s, scene.screenPicture);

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
    if (version != kFormatVersion && version != 3)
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
    quint8 molletonSides = 0;
    s >> molletonSides;
    out.molletonSides = quint8(molletonSides & 0x0Fu);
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
    out.descriptors.reserve(int(count));
    for (quint32 i = 0; i < count; ++i)
    {
        FixtureDescriptor d;
        if (!readDescriptor(s, d, error))
        {
            if (error && error->isEmpty())
                *error = QStringLiteral("invalid fixture descriptor");
            return false;
        }
        out.descriptors << d;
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

    if (version >= 4)
    {
        s >> out.screensEnabled;
        if (s.status() != QDataStream::Ok ||
            !readCount(s, count, kMaxItems, error))
            return false;
        out.screens.reserve(int(count));
        for (quint32 i = 0; i < count; ++i)
        {
            ScreenDesc screen;
            if (!readScreen(s, screen, error))
                return false;
            out.screens << screen;
        }
        if (!readPicture(s, out.screenPicture, error))
            return false;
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
    if (version != kFormatVersion && version != 3)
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
