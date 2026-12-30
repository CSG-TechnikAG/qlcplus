/*
  Q Light Controller Plus
  vrprotocol.cpp
*/

#include <QColor>
#include <QIODevice>
#include <QCborArray>
#include <QCborMap>
#include <QCborStreamReader>
#include <QCborStreamWriter>
#include <QCborValue>
#include <QDataStream>
#include <QQuaternion>
#include <QVariantList>
#include <QVector3D>
#include <chrono>
#include <cstring>

#include "vrprotocol.h"
#include "snapshotcodec.h"

namespace preview3d
{
namespace vr
{

namespace
{

const char kFrameMagic[4] = { 'Q', 'L', 'C', 'V' };
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
constexpr QDataStream::Version kStreamVersion = QDataStream::Qt_6_0;
#else
constexpr QDataStream::Version kStreamVersion = QDataStream::Qt_5_15;
#endif

int variantTypeId(const QVariant &v)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return v.metaType().id();
#else
    return v.userType();
#endif
}

bool fail(QString *error, const QString &message)
{
    if (error) *error = message;
    return false;
}

void writeVariant(QCborStreamWriter &w, const QVariant &v)
{
    if (!v.isValid())
    {
        w.appendNull();
        return;
    }
    const int type = variantTypeId(v);
    if (type == QMetaType::Bool)
        w.append(v.toBool());
    else if (type == QMetaType::Int || type == QMetaType::UInt ||
             type == QMetaType::Long || type == QMetaType::ULong ||
             type == QMetaType::LongLong || type == QMetaType::ULongLong)
        w.append(qint64(v.toLongLong()));
    else if (type == QMetaType::Double || type == QMetaType::Float)
        w.append(v.toDouble());
    else if (type == QMetaType::QString)
        w.append(v.toString());
    else if (type == QMetaType::QByteArray)
        w.append(v.toByteArray());
    else if (type == QMetaType::QColor)
    {
        w.startMap(1);
        w.append(QStringLiteral("$color"));
        w.append(quint32(v.value<QColor>().rgba()));
        w.endMap();
    }
    else if (type == QMetaType::QVector3D)
    {
        const QVector3D vec = v.value<QVector3D>();
        w.startMap(1);
        w.append(QStringLiteral("$vec3"));
        w.startArray(3);
        w.append(double(vec.x())); w.append(double(vec.y())); w.append(double(vec.z()));
        w.endArray();
        w.endMap();
    }
    else if (type == QMetaType::QQuaternion)
    {
        const QQuaternion q = v.value<QQuaternion>();
        w.startMap(1);
        w.append(QStringLiteral("$quat"));
        w.startArray(4);
        w.append(double(q.scalar())); w.append(double(q.x()));
        w.append(double(q.y())); w.append(double(q.z()));
        w.endArray();
        w.endMap();
    }
    else if (type == QMetaType::QVariantList)
    {
        const QVariantList list = v.toList();
        w.startArray(quint64(list.size()));
        for (const QVariant &item : list)
            writeVariant(w, item);
        w.endArray();
    }
    else if (type == QMetaType::QVariantMap)
    {
        const QVariantMap map = v.toMap();
        w.startMap(quint64(map.size()));
        for (auto it = map.constBegin(); it != map.constEnd(); ++it)
        {
            w.append(it.key());
            writeVariant(w, it.value());
        }
        w.endMap();
    }
    else
        w.append(v.toString());
}

bool readFiniteNumber(const QCborValue &value, double &out)
{
    if (value.isDouble())
    {
        out = value.toDouble();
        return qIsFinite(out);
    }
    if (value.isInteger())
    {
        out = double(value.toInteger());
        return qIsFinite(out);
    }
    return false;
}

bool variantFromCbor(const QCborValue &value, QVariant &out, int depth, QString *error)
{
    if (depth > kMaxCborDepth)
        return fail(error, QStringLiteral("CBOR variant nesting exceeds limit"));
    if (value.isNull() || value.isUndefined())
    {
        out = QVariant();
        return true;
    }
    if (value.isBool()) { out = value.toBool(); return true; }
    if (value.isInteger())
    {
        out = qint64(value.toInteger());
        return true;
    }
    if (value.isDouble())
    {
        const double d = value.toDouble();
        if (!qIsFinite(d))
            return fail(error, QStringLiteral("non-finite CBOR number"));
        out = d;
        return true;
    }
    if (value.isString()) { out = value.toString(); return true; }
    if (value.isByteArray()) { out = value.toByteArray(); return true; }
    if (value.isArray())
    {
        const QCborArray array = value.toArray();
        if (array.size() > kMaxCborItems)
            return fail(error, QStringLiteral("CBOR array exceeds limit"));
        QVariantList list;
        for (const QCborValue &item : array)
        {
            QVariant v;
            if (!variantFromCbor(item, v, depth + 1, error))
                return false;
            list << v;
        }
        out = list;
        return true;
    }
    if (value.isMap())
    {
        const QCborMap map = value.toMap();
        if (map.size() > kMaxCborItems)
            return fail(error, QStringLiteral("CBOR map exceeds limit"));
        if (map.size() == 1 && map.contains(QStringLiteral("$color")))
        {
            const QCborValue color = map.value(QStringLiteral("$color"));
            if (!color.isInteger())
                return fail(error, QStringLiteral("invalid $color value"));
            out = QColor::fromRgba(quint32(color.toInteger()));
            return true;
        }
        if (map.size() == 1 && map.contains(QStringLiteral("$vec3")))
        {
            const QCborArray a = map.value(QStringLiteral("$vec3")).toArray();
            double v[3] = { 0, 0, 0 };
            if (a.size() == 3 &&
                readFiniteNumber(a.at(0), v[0]) && readFiniteNumber(a.at(1), v[1]) &&
                readFiniteNumber(a.at(2), v[2]))
            {
                out = QVector3D(float(v[0]), float(v[1]), float(v[2]));
                return true;
            }
            return fail(error, QStringLiteral("invalid $vec3 value"));
        }
        if (map.size() == 1 && map.contains(QStringLiteral("$quat")))
        {
            const QCborArray a = map.value(QStringLiteral("$quat")).toArray();
            double v[4] = { 1, 0, 0, 0 };
            if (a.size() == 4 &&
                readFiniteNumber(a.at(0), v[0]) && readFiniteNumber(a.at(1), v[1]) &&
                readFiniteNumber(a.at(2), v[2]) && readFiniteNumber(a.at(3), v[3]))
            {
                out = QQuaternion(float(v[0]), float(v[1]), float(v[2]), float(v[3]));
                return true;
            }
            return fail(error, QStringLiteral("invalid $quat value"));
        }
        QVariantMap result;
        for (auto it = map.begin(); it != map.end(); ++it)
        {
            if (!it.key().isString())
                return fail(error, QStringLiteral("CBOR map keys must be strings"));
            QVariant v;
            if (!variantFromCbor(it.value(), v, depth + 1, error))
                return false;
            result.insert(it.key().toString(), v);
        }
        out = result;
        return true;
    }
    return fail(error, QStringLiteral("unsupported CBOR value type"));
}

bool validateCborValue(const QCborValue &value, int depth, int &items, QString *error)
{
    if (depth > kMaxCborDepth)
        return fail(error, QStringLiteral("CBOR nesting exceeds limit"));
    if (++items > kMaxCborItems)
        return fail(error, QStringLiteral("CBOR item count exceeds limit"));
    if (value.isTag())
        return fail(error, QStringLiteral("CBOR tags are not allowed"));
    if (value.isArray())
    {
        const QCborArray array = value.toArray();
        if (array.size() > kMaxCborItems)
            return fail(error, QStringLiteral("CBOR array exceeds limit"));
        for (const QCborValue &item : array)
            if (!validateCborValue(item, depth + 1, items, error))
                return false;
        return true;
    }
    if (value.isMap())
    {
        const QCborMap map = value.toMap();
        if (map.size() > kMaxCborItems)
            return fail(error, QStringLiteral("CBOR map exceeds limit"));
        for (auto it = map.begin(); it != map.end(); ++it)
        {
            if (!it.key().isString())
                return fail(error, QStringLiteral("CBOR map keys must be strings"));
            if (it.key().toString().size() > 1024 * 1024)
                return fail(error, QStringLiteral("CBOR key exceeds limit"));
            if (!validateCborValue(it.value(), depth + 1, items, error))
                return false;
        }
        return true;
    }
    if (value.isString())
        return value.toString().size() <= 4 * 1024 * 1024
                ? true : fail(error, QStringLiteral("CBOR string exceeds limit"));
    if (value.isByteArray())
        return qint64(value.toByteArray().size()) <= qint64(kMaxMessageBytes)
                ? true : fail(error, QStringLiteral("CBOR byte string exceeds limit"));
    if (value.isDouble() && !qIsFinite(value.toDouble()))
        return fail(error, QStringLiteral("CBOR number is not finite"));
    return true;
}

bool decodeMap(const QByteArray &payload, QVariantMap &map, QString *error)
{
    if (!validateCborPayload(payload, error))
        return false;
    QCborParserError parseError{};
    const QCborValue value = QCborValue::fromCbor(payload, &parseError);
    if (parseError.error != QCborError::NoError || !value.isMap())
        return fail(error, QStringLiteral("payload is not a CBOR map"));
    QVariant v;
    if (!variantFromCbor(value, v, 0, error))
        return false;
    map = v.toMap();
    return true;
}

bool getString(const QVariantMap &m, const QString &key, QString &out, QString *error,
               bool required = true)
{
    if (!m.contains(key))
        return required ? fail(error, QStringLiteral("missing field %1").arg(key)) : true;
    if (variantTypeId(m.value(key)) != QMetaType::QString)
        return fail(error, QStringLiteral("field %1 must be a string").arg(key));
    out = m.value(key).toString();
    return true;
}

bool getStringList(const QVariantMap &m, const QString &key, QStringList &out,
                   QString *error, bool required = true)
{
    if (!m.contains(key))
        return required ? fail(error, QStringLiteral("missing field %1").arg(key)) : true;
    const QVariantList list = m.value(key).toList();
    if (variantTypeId(m.value(key)) != QMetaType::QVariantList ||
        list.size() > kMaxCborItems)
        return fail(error, QStringLiteral("field %1 must be a string list").arg(key));
    out.clear();
    for (const QVariant &item : list)
    {
        if (variantTypeId(item) != QMetaType::QString)
            return fail(error, QStringLiteral("field %1 must be a string list").arg(key));
        out << item.toString();
    }
    return true;
}

bool getBytes(const QVariantMap &m, const QString &key, QByteArray &out, QString *error,
              int maxBytes)
{
    if (!m.contains(key) || variantTypeId(m.value(key)) != QMetaType::QByteArray)
        return fail(error, QStringLiteral("field %1 must be a byte array").arg(key));
    out = m.value(key).toByteArray();
    if (out.size() > maxBytes)
        return fail(error, QStringLiteral("field %1 exceeds size limit").arg(key));
    return true;
}

bool getInteger(const QVariantMap &m, const QString &key, quint64 &out, QString *error,
                bool required = true)
{
    if (!m.contains(key))
        return required ? fail(error, QStringLiteral("missing field %1").arg(key)) : true;
    const int type = variantTypeId(m.value(key));
    if (type != QMetaType::LongLong && type != QMetaType::Int &&
        type != QMetaType::UInt && type != QMetaType::ULongLong &&
        type != QMetaType::ULong)
        return fail(error, QStringLiteral("field %1 must be an integer").arg(key));
    const qint64 value = m.value(key).toLongLong();
    if (value < 0)
        return fail(error, QStringLiteral("field %1 must be non-negative").arg(key));
    out = quint64(value);
    return true;
}

bool getSignedInteger(const QVariantMap &m, const QString &key, qint64 &out,
                      QString *error, bool required = true)
{
    if (!m.contains(key))
        return required ? fail(error, QStringLiteral("missing field %1").arg(key)) : true;
    const int type = variantTypeId(m.value(key));
    if (type != QMetaType::LongLong && type != QMetaType::Int &&
        type != QMetaType::UInt && type != QMetaType::ULongLong &&
        type != QMetaType::ULong)
        return fail(error, QStringLiteral("field %1 must be an integer").arg(key));
    out = m.value(key).toLongLong();
    return true;
}

bool getDouble(const QVariantMap &m, const QString &key, double &out, QString *error,
               bool required = true)
{
    if (!m.contains(key))
        return required ? fail(error, QStringLiteral("missing field %1").arg(key)) : true;
    const QVariant v = m.value(key);
    const int type = variantTypeId(v);
    if (type != QMetaType::Double && type != QMetaType::Float &&
        type != QMetaType::LongLong && type != QMetaType::Int &&
        type != QMetaType::ULongLong && type != QMetaType::UInt)
        return fail(error, QStringLiteral("field %1 must be a number").arg(key));
    out = v.toDouble();
    if (!qIsFinite(out))
        return fail(error, QStringLiteral("field %1 must be finite").arg(key));
    return true;
}

bool getBool(const QVariantMap &m, const QString &key, bool &out, QString *error,
             bool required = true)
{
    if (!m.contains(key))
        return required ? fail(error, QStringLiteral("missing field %1").arg(key)) : true;
    if (variantTypeId(m.value(key)) != QMetaType::Bool)
        return fail(error, QStringLiteral("field %1 must be a bool").arg(key));
    out = m.value(key).toBool();
    return true;
}

bool isKnownType(quint16 raw)
{
    switch (MessageType(raw))
    {
    case MessageType::Welcome: case MessageType::SceneSnapshot:
    case MessageType::LiveState: case MessageType::EditResult:
    case MessageType::Settings: case MessageType::Pong:
    case MessageType::Stop: case MessageType::Hello:
    case MessageType::Ready: case MessageType::State:
    case MessageType::EditRequest: case MessageType::Selection:
    case MessageType::UiEvent: case MessageType::Heartbeat:
    case MessageType::Diagnostics: case MessageType::Fatal:
    case MessageType::Bye:
        return true;
    }
    return false;
}

} // namespace

const char *messageTypeName(MessageType type)
{
    switch (type)
    {
    case MessageType::Welcome: return "welcome";
    case MessageType::SceneSnapshot: return "scene_snapshot";
    case MessageType::LiveState: return "live_state";
    case MessageType::EditResult: return "edit_result";
    case MessageType::Settings: return "settings";
    case MessageType::Pong: return "pong";
    case MessageType::Stop: return "stop";
    case MessageType::Hello: return "hello";
    case MessageType::Ready: return "ready";
    case MessageType::State: return "state";
    case MessageType::EditRequest: return "edit_request";
    case MessageType::Selection: return "selection";
    case MessageType::UiEvent: return "ui_event";
    case MessageType::Heartbeat: return "heartbeat";
    case MessageType::Diagnostics: return "diagnostics";
    case MessageType::Fatal: return "fatal";
    case MessageType::Bye: return "bye";
    }
    return "unknown";
}

bool messageTypeFromName(const QString &name, MessageType &type)
{
    static const QList<MessageType> all = {
        MessageType::Welcome, MessageType::SceneSnapshot, MessageType::LiveState,
        MessageType::EditResult, MessageType::Settings, MessageType::Pong,
        MessageType::Stop, MessageType::Hello, MessageType::Ready,
        MessageType::State, MessageType::EditRequest, MessageType::Selection,
        MessageType::UiEvent, MessageType::Heartbeat, MessageType::Diagnostics,
        MessageType::Fatal, MessageType::Bye
    };
    for (MessageType candidate : all)
    {
        if (name == QLatin1String(messageTypeName(candidate)))
        {
            type = candidate;
            return true;
        }
    }
    return false;
}

bool isMainToHost(MessageType type)
{
    switch (type)
    {
    case MessageType::Welcome: case MessageType::SceneSnapshot:
    case MessageType::LiveState: case MessageType::EditResult:
    case MessageType::Settings: case MessageType::Pong:
    case MessageType::Stop:
        return true;
    default:
        return false;
    }
}

bool isHostToMain(MessageType type)
{
    switch (type)
    {
    case MessageType::Hello: case MessageType::Ready:
    case MessageType::State: case MessageType::EditRequest:
    case MessageType::Selection: case MessageType::UiEvent:
    case MessageType::Heartbeat: case MessageType::Diagnostics:
    case MessageType::Fatal: case MessageType::Bye:
        return true;
    default:
        return false;
    }
}

bool isLatestWins(MessageType type)
{
    switch (type)
    {
    case MessageType::SceneSnapshot:
    case MessageType::LiveState:
    case MessageType::State:
    case MessageType::Heartbeat:
    case MessageType::Selection:
    case MessageType::Diagnostics:
        return true;
    default:
        return false;
    }
}

QByteArray encodeVariantMap(const QVariantMap &map)
{
    QByteArray out;
    QCborStreamWriter writer(&out);
    writeVariant(writer, map);
    return out;
}

bool decodeVariantMap(const QByteArray &data, QVariantMap &map, QString *error)
{
    if (qint64(data.size()) > qint64(kMaxMessageBytes))
        return fail(error, QStringLiteral("payload exceeds maximum size"));
    return decodeMap(data, map, error);
}

bool validateCborPayload(const QByteArray &data, QString *error)
{
    if (data.isEmpty())
        return fail(error, QStringLiteral("empty CBOR payload"));
    if (qint64(data.size()) > qint64(kMaxMessageBytes))
        return fail(error, QStringLiteral("CBOR payload exceeds maximum size"));
    QCborParserError parserError{};
    const QCborValue value = QCborValue::fromCbor(data, &parserError);
    if (parserError.error != QCborError::NoError || value.isInvalid())
        return fail(error, QStringLiteral("malformed CBOR payload"));
    if (parserError.offset != data.size())
        return fail(error, QStringLiteral("trailing bytes after CBOR payload"));
    int items = 0;
    return validateCborValue(value, 0, items, error);
}

bool encodeFrame(const Frame &frame, QByteArray &out, QString *error)
{
    if (!isKnownType(quint16(frame.type)))
        return fail(error, QStringLiteral("unknown VR message type"));
    if (frame.payload.size() > int(kMaxMessageBytes))
        return fail(error, QStringLiteral("VR message payload exceeds maximum size"));
    out.clear();
    QDataStream s(&out, QIODevice::WriteOnly);
    s.setVersion(kStreamVersion);
    s.writeRawData(kFrameMagic, 4);
    s << kProtocolVersion << quint16(frame.type) << frame.sequence
      << quint32(frame.payload.size());
    s.writeRawData(frame.payload.constData(), frame.payload.size());
    if (s.status() != QDataStream::Ok)
        return fail(error, QStringLiteral("failed to encode VR frame"));
    return true;
}

FrameDecodeStatus decodeFrameFromBuffer(QByteArray &buffer, Frame &frame, QString *error)
{
    if (buffer.size() < int(kMaxHeaderBytes))
        return FrameDecodeStatus::NeedMore;
    QByteArray header = buffer.left(int(kMaxHeaderBytes));
    QDataStream s(&header, QIODevice::ReadOnly);
    s.setVersion(kStreamVersion);
    char magic[4];
    if (s.readRawData(magic, 4) != 4 || std::memcmp(magic, kFrameMagic, 4) != 0)
    {
        fail(error, QStringLiteral("invalid VR frame magic"));
        return FrameDecodeStatus::Error;
    }
    quint16 version = 0, rawType = 0;
    quint64 sequence = 0;
    quint32 payloadSize = 0;
    s >> version >> rawType >> sequence >> payloadSize;
    if (s.status() != QDataStream::Ok)
    {
        fail(error, QStringLiteral("truncated VR frame header"));
        return FrameDecodeStatus::Error;
    }
    if (version != kProtocolVersion)
    {
        fail(error, QStringLiteral("VR protocol version mismatch (got %1, expected %2)")
             .arg(version).arg(kProtocolVersion));
        return FrameDecodeStatus::Error;
    }
    if (!isKnownType(rawType))
    {
        fail(error, QStringLiteral("unknown VR message type %1").arg(rawType));
        return FrameDecodeStatus::Error;
    }
    if (payloadSize > kMaxMessageBytes)
    {
        fail(error, QStringLiteral("VR frame payload size %1 exceeds limit").arg(payloadSize));
        return FrameDecodeStatus::Error;
    }
    const qint64 total = qint64(kMaxHeaderBytes) + qint64(payloadSize);
    if (buffer.size() < total)
        return FrameDecodeStatus::NeedMore;
    Frame out;
    out.type = MessageType(rawType);
    out.sequence = sequence;
    out.payload = buffer.mid(int(kMaxHeaderBytes), int(payloadSize));
    buffer.remove(0, int(total));
    if (out.type != MessageType::SceneSnapshot && out.type != MessageType::LiveState &&
        out.payload.size() > int(kMaxControlPayloadBytes))
    {
        fail(error, QStringLiteral("control payload exceeds size limit"));
        return FrameDecodeStatus::Error;
    }
    if (out.type == MessageType::SceneSnapshot)
    {
        if (out.payload.size() > int(kMaxMessageBytes))
            return FrameDecodeStatus::Error;
    }
    else if (out.type == MessageType::LiveState)
    {
        if (out.payload.size() > int(kMaxControlPayloadBytes))
        {
            fail(error, QStringLiteral("live state payload exceeds size limit"));
            return FrameDecodeStatus::Error;
        }
    }
    else if (out.payload.isEmpty() || !validateCborPayload(out.payload, error))
        return FrameDecodeStatus::Error;
    if (error) error->clear();
    frame = out;
    return FrameDecodeStatus::Ok;
}

bool decodeFrame(const QByteArray &data, Frame &frame, QString *error)
{
    QByteArray buffer = data;
    const FrameDecodeStatus status = decodeFrameFromBuffer(buffer, frame, error);
    if (status == FrameDecodeStatus::NeedMore)
        return fail(error, QStringLiteral("truncated VR frame"));
    if (status == FrameDecodeStatus::Error)
        return false;
    if (!buffer.isEmpty())
        return fail(error, QStringLiteral("trailing bytes after VR frame"));
    return true;
}

QByteArray encodeWelcome(const Welcome &message)
{
    QVariantMap map;
    map["protocolVersion"] = qint64(message.protocolVersion);
    map["token"] = message.token;
    map["revision"] = qint64(message.revision);
    map["mode"] = message.mode;
    map["settings"] = message.settings;
    map["cacheDir"] = message.cacheDir;
    map["assetHashes"] = QVariant::fromValue(QVariantList(message.assetHashes.begin(), message.assetHashes.end()));
    map["animationEpochNs"] = qint64(message.animationEpochNs);
    map["mainIdentity"] = message.mainIdentity;
    return encodeVariantMap(map);
}

bool decodeWelcome(const QByteArray &payload, Welcome &message, QString *error)
{
    QVariantMap m;
    if (!decodeMap(payload, m, error))
        return false;
    Welcome out;
    quint64 protocolVersion = 0, revision = 0;
    qint64 mode = 0, epoch = 0;
    if (!getInteger(m, "protocolVersion", protocolVersion, error) ||
        protocolVersion > 0xFFFF ||
        !getString(m, "token", out.token, error) ||
        !getInteger(m, "revision", revision, error) ||
        !getSignedInteger(m, "mode", mode, error) ||
        !getString(m, "cacheDir", out.cacheDir, error) ||
        !getSignedInteger(m, "animationEpochNs", epoch, error) ||
        !getString(m, "mainIdentity", out.mainIdentity, error))
        return false;
    out.animationEpochNs = epoch;
    out.protocolVersion = quint32(protocolVersion);
    out.revision = revision;
    if (mode < 0 || mode > 1)
        return fail(error, QStringLiteral("invalid mode in welcome"));
    out.mode = int(mode);
    if (!m.contains("settings") || variantTypeId(m.value("settings")) != QMetaType::QVariantMap)
        return fail(error, QStringLiteral("welcome settings must be a map"));
    out.settings = m.value("settings").toMap();
    if (!getStringList(m, "assetHashes", out.assetHashes, error))
        return false;
    message = out;
    return true;
}

QByteArray encodeHello(const Hello &message)
{
    QVariantMap map;
    map["protocolVersion"] = qint64(message.protocolVersion);
    map["token"] = message.token;
    map["hostBuild"] = message.hostBuild;
    map["platform"] = message.platform;
    map["runtimeName"] = message.runtimeName;
    map["runtimeVersion"] = message.runtimeVersion;
    map["apiVersion"] = message.apiVersion;
    map["extensions"] = QVariant::fromValue(QVariantList(message.extensions.begin(), message.extensions.end()));
    map["passthroughAlphaBlend"] = message.passthroughAlphaBlend;
    map["passthroughFbLayer"] = message.passthroughFbLayer;
    map["passthroughReason"] = message.passthroughReason;
    map["handTracking"] = message.handTracking;
    map["controllerTracking"] = message.controllerTracking;
    map["tier"] = message.tier;
    map["gpu"] = message.gpu;
    map["hostPid"] = message.hostPid;
    map["warnings"] = QVariant::fromValue(QVariantList(message.warnings.begin(), message.warnings.end()));
    return encodeVariantMap(map);
}

bool decodeHello(const QByteArray &payload, Hello &message, QString *error)
{
    QVariantMap m;
    if (!decodeMap(payload, m, error))
        return false;
    Hello out;
    quint64 protocolVersion = 0;
    qint64 pid = 0;
    if (!getInteger(m, "protocolVersion", protocolVersion, error) || protocolVersion > 0xFFFF ||
        !getString(m, "token", out.token, error) ||
        !getString(m, "hostBuild", out.hostBuild, error) ||
        !getString(m, "platform", out.platform, error) ||
        !getString(m, "runtimeName", out.runtimeName, error, false) ||
        !getString(m, "runtimeVersion", out.runtimeVersion, error, false) ||
        !getString(m, "apiVersion", out.apiVersion, error, false) ||
        !getStringList(m, "extensions", out.extensions, error, false) ||
        !getBool(m, "passthroughAlphaBlend", out.passthroughAlphaBlend, error) ||
        !getBool(m, "passthroughFbLayer", out.passthroughFbLayer, error) ||
        !getString(m, "passthroughReason", out.passthroughReason, error, false) ||
        !getBool(m, "handTracking", out.handTracking, error, false) ||
        !getBool(m, "controllerTracking", out.controllerTracking, error, false) ||
        !getString(m, "tier", out.tier, error, false) ||
        !getString(m, "gpu", out.gpu, error, false) ||
        !getSignedInteger(m, "hostPid", pid, error) ||
        !getStringList(m, "warnings", out.warnings, error, false))
        return false;
    if (pid < 0 || pid > 0x7FFFFFFF)
        return fail(error, QStringLiteral("invalid host pid"));
    out.protocolVersion = quint32(protocolVersion);
    out.hostPid = int(pid);
    message = out;
    return true;
}

QByteArray encodeState(const StateMessage &message)
{
    QVariantMap map;
    map["state"] = message.state;
    map["tier"] = message.tier;
    map["renderScale"] = message.renderScale;
    map["frameMs"] = message.frameMs;
    map["gpuMs"] = message.gpuMs;
    map["tracking"] = message.tracking;
    map["warnings"] = QVariant::fromValue(QVariantList(message.warnings.begin(), message.warnings.end()));
    map["errors"] = QVariant::fromValue(QVariantList(message.errors.begin(), message.errors.end()));
    return encodeVariantMap(map);
}

bool decodeState(const QByteArray &payload, StateMessage &message, QString *error)
{
    QVariantMap m;
    if (!decodeMap(payload, m, error))
        return false;
    StateMessage out;
    if (!getString(m, "state", out.state, error) ||
        !getString(m, "tier", out.tier, error, false) ||
        !getDouble(m, "renderScale", out.renderScale, error) ||
        !getDouble(m, "frameMs", out.frameMs, error) ||
        !getDouble(m, "gpuMs", out.gpuMs, error) ||
        !getString(m, "tracking", out.tracking, error, false) ||
        !getStringList(m, "warnings", out.warnings, error, false) ||
        !getStringList(m, "errors", out.errors, error, false))
        return false;
    if (out.renderScale <= 0.0 || out.renderScale > 4.0 || out.frameMs < 0.0 || out.gpuMs < 0.0)
        return fail(error, QStringLiteral("invalid state metrics"));
    message = out;
    return true;
}

QByteArray encodeSceneSnapshot(const SceneSnapshotMessage &message)
{
    QVariantMap map;
    map["revision"] = qint64(message.revision);
    map["scene"] = message.sceneBytes;
    return encodeVariantMap(map);
}

bool decodeSceneSnapshot(const QByteArray &payload, SceneSnapshotMessage &message,
                         QString *error)
{
    QVariantMap m;
    if (!decodeMap(payload, m, error))
        return false;
    SceneSnapshotMessage out;
    if (!getInteger(m, "revision", out.revision, error) ||
        !getBytes(m, "scene", out.sceneBytes, error, SceneSnapshotCodec::kMaxSnapshotBytes))
        return false;
    message = out;
    return true;
}

QByteArray encodeLiveState(const LiveStateMessage &message)
{
    QVariantMap map;
    map["sequence"] = qint64(message.sequence);
    map["source"] = message.source;
    map["live"] = message.liveBytes;
    return encodeVariantMap(map);
}

bool decodeLiveState(const QByteArray &payload, LiveStateMessage &message, QString *error)
{
    QVariantMap m;
    if (!decodeMap(payload, m, error))
        return false;
    LiveStateMessage out;
    qint64 source = 0;
    if (!getInteger(m, "sequence", out.sequence, error) ||
        !getSignedInteger(m, "source", source, error) ||
        !getBytes(m, "live", out.liveBytes, error, SceneSnapshotCodec::kMaxLiveStateBytes))
        return false;
    if (source < 0 || source > 2)
        return fail(error, QStringLiteral("invalid live state source"));
    out.source = int(source);
    message = out;
    return true;
}

QByteArray encodeEditRequest(const EditRequestMessage &message)
{
    QVariantMap map;
    map["transactionId"] = qint64(message.transactionId);
    map["baseRevision"] = qint64(message.baseRevision);
    map["commandType"] = message.commandType;
    map["params"] = message.params;
    return encodeVariantMap(map);
}

bool decodeEditRequest(const QByteArray &payload, EditRequestMessage &message, QString *error)
{
    QVariantMap m;
    if (!decodeMap(payload, m, error))
        return false;
    EditRequestMessage out;
    if (!getInteger(m, "transactionId", out.transactionId, error) ||
        !getInteger(m, "baseRevision", out.baseRevision, error) ||
        !getString(m, "commandType", out.commandType, error) ||
        !m.contains("params") || variantTypeId(m.value("params")) != QMetaType::QVariantMap)
        return fail(error, QStringLiteral("edit request params must be a map"));
    if (out.transactionId == 0 || out.commandType.isEmpty() ||
        out.commandType.size() > 256)
        return fail(error, QStringLiteral("invalid edit request identity"));
    out.params = m.value("params").toMap();
    message = out;
    return true;
}

QByteArray encodeEditResult(const EditResultMessage &message)
{
    QVariantMap map;
    map["transactionId"] = qint64(message.transactionId);
    map["accepted"] = message.accepted;
    map["code"] = message.code;
    map["reason"] = message.reason;
    map["revision"] = qint64(message.revision);
    map["extra"] = message.extra;
    return encodeVariantMap(map);
}

bool decodeEditResult(const QByteArray &payload, EditResultMessage &message, QString *error)
{
    QVariantMap m;
    if (!decodeMap(payload, m, error))
        return false;
    EditResultMessage out;
    qint64 code = 0;
    if (!getInteger(m, "transactionId", out.transactionId, error) ||
        !getBool(m, "accepted", out.accepted, error) ||
        !getSignedInteger(m, "code", code, error) ||
        !getString(m, "reason", out.reason, error, false) ||
        !getInteger(m, "revision", out.revision, error) ||
        !m.contains("extra") || variantTypeId(m.value("extra")) != QMetaType::QVariantMap)
        return fail(error, QStringLiteral("edit result extra must be a map"));
    if (code < -100000 || code > 100000)
        return fail(error, QStringLiteral("invalid edit result code"));
    out.code = int(code);
    out.extra = m.value("extra").toMap();
    message = out;
    return true;
}

QByteArray encodeSettings(const SettingsMessage &message)
{
    QVariantMap map;
    map["values"] = message.values;
    map["mode"] = message.mode;
    map["stop"] = message.stop;
    map["pause"] = message.pause;
    map["recenter"] = message.recenter;
    return encodeVariantMap(map);
}

bool decodeSettings(const QByteArray &payload, SettingsMessage &message, QString *error)
{
    QVariantMap m;
    if (!decodeMap(payload, m, error))
        return false;
    SettingsMessage out;
    qint64 mode = -1;
    if (!m.contains("values") || variantTypeId(m.value("values")) != QMetaType::QVariantMap ||
        !getSignedInteger(m, "mode", mode, error) ||
        !getBool(m, "stop", out.stop, error) ||
        !getBool(m, "pause", out.pause, error) ||
        !getBool(m, "recenter", out.recenter, error))
        return false;
    if (mode < -1 || mode > 1)
        return fail(error, QStringLiteral("invalid mode in settings"));
    out.values = m.value("values").toMap();
    out.mode = int(mode);
    message = out;
    return true;
}

QByteArray encodeSelection(const SelectionMessage &message)
{
    QVariantMap map;
    map["objectType"] = message.objectType;
    map["id"] = message.id;
    map["subPart"] = message.subPart;
    return encodeVariantMap(map);
}

bool decodeSelection(const QByteArray &payload, SelectionMessage &message, QString *error)
{
    QVariantMap m;
    if (!decodeMap(payload, m, error))
        return false;
    SelectionMessage out;
    qint64 type = 0, id = 0, sub = 0;
    if (!getSignedInteger(m, "objectType", type, error) ||
        !getSignedInteger(m, "id", id, error) ||
        !getSignedInteger(m, "subPart", sub, error))
        return false;
    if (type < 0 || id < 0 || sub < 0 || id > 0x7FFFFFFF)
        return fail(error, QStringLiteral("invalid selection values"));
    out.objectType = int(type);
    out.id = int(id);
    out.subPart = int(sub);
    message = out;
    return true;
}

QByteArray encodeUiEvent(const UiEventMessage &message)
{
    QVariantMap map;
    map["name"] = message.name;
    map["data"] = message.data;
    return encodeVariantMap(map);
}

bool decodeUiEvent(const QByteArray &payload, UiEventMessage &message, QString *error)
{
    QVariantMap m;
    if (!decodeMap(payload, m, error))
        return false;
    UiEventMessage out;
    if (!getString(m, "name", out.name, error) ||
        !m.contains("data") || variantTypeId(m.value("data")) != QMetaType::QVariantMap)
        return fail(error, QStringLiteral("ui event data must be a map"));
    if (out.name.isEmpty() || out.name.size() > 128)
        return fail(error, QStringLiteral("invalid ui event name"));
    out.data = m.value("data").toMap();
    message = out;
    return true;
}

QByteArray encodeHeartbeat(const HeartbeatMessage &message)
{
    QVariantMap map;
    map["frameNumber"] = qint64(message.frameNumber);
    map["frameMs"] = message.frameMs;
    map["gpuMs"] = message.gpuMs;
    map["steadyNs"] = qint64(message.steadyNs);
    return encodeVariantMap(map);
}

bool decodeHeartbeat(const QByteArray &payload, HeartbeatMessage &message, QString *error)
{
    QVariantMap m;
    if (!decodeMap(payload, m, error))
        return false;
    HeartbeatMessage out;
    if (!getInteger(m, "frameNumber", out.frameNumber, error) ||
        !getDouble(m, "frameMs", out.frameMs, error) ||
        !getDouble(m, "gpuMs", out.gpuMs, error))
        return false;
    qint64 steady = 0;
    if (!m.contains("steadyNs") || !m.value("steadyNs").canConvert<qint64>())
        return fail(error, QStringLiteral("missing steadyNs"));
    steady = m.value("steadyNs").toLongLong();
    out.steadyNs = steady;
    if (out.frameMs < 0.0 || out.gpuMs < 0.0)
        return fail(error, QStringLiteral("invalid heartbeat timing"));
    message = out;
    return true;
}

QByteArray encodeDiagnostics(const DiagnosticsMessage &message)
{
    QVariantMap map;
    map["text"] = message.text;
    map["fields"] = message.fields;
    return encodeVariantMap(map);
}

bool decodeDiagnostics(const QByteArray &payload, DiagnosticsMessage &message,
                       QString *error)
{
    QVariantMap m;
    if (!decodeMap(payload, m, error))
        return false;
    DiagnosticsMessage out;
    if (!getString(m, "text", out.text, error) ||
        !m.contains("fields") || variantTypeId(m.value("fields")) != QMetaType::QVariantMap)
        return fail(error, QStringLiteral("diagnostics fields must be a map"));
    if (out.text.size() > 1024 * 1024)
        return fail(error, QStringLiteral("diagnostics text exceeds limit"));
    out.fields = m.value("fields").toMap();
    message = out;
    return true;
}

QByteArray encodeFatal(const FatalMessage &message)
{
    QVariantMap map;
    map["code"] = message.code;
    map["message"] = message.message;
    return encodeVariantMap(map);
}

bool decodeFatal(const QByteArray &payload, FatalMessage &message, QString *error)
{
    QVariantMap m;
    if (!decodeMap(payload, m, error))
        return false;
    FatalMessage out;
    if (!getString(m, "code", out.code, error) ||
        !getString(m, "message", out.message, error) ||
        out.code.isEmpty() || out.code.size() > 128 ||
        out.message.size() > 64 * 1024)
        return fail(error, QStringLiteral("invalid fatal message"));
    message = out;
    return true;
}

QByteArray encodeBye(const ByeMessage &message)
{
    QVariantMap map;
    map["reason"] = message.reason;
    return encodeVariantMap(map);
}

bool decodeBye(const QByteArray &payload, ByeMessage &message, QString *error)
{
    QVariantMap m;
    if (!decodeMap(payload, m, error))
        return false;
    ByeMessage out;
    if (!getString(m, "reason", out.reason, error) || out.reason.size() > 64 * 1024)
        return fail(error, QStringLiteral("invalid bye message"));
    message = out;
    return true;
}

QByteArray encodePong(quint64 sequence)
{
    QVariantMap map;
    map["sequence"] = qint64(sequence);
    map["steadyNs"] = qint64(steadyNowNs());
    return encodeVariantMap(map);
}

bool decodePong(const QByteArray &payload, quint64 &sequence, QString *error)
{
    QVariantMap m;
    if (!decodeMap(payload, m, error))
        return false;
    if (!getInteger(m, "sequence", sequence, error))
        return false;
    return true;
}

bool validateHandshake(quint32 peerProtocolVersion, const QString &peerToken,
                       const QString &expectedToken, quint32 expectedProtocolVersion,
                       QString *errorCode, QString *errorMessage)
{
    if (peerProtocolVersion != expectedProtocolVersion)
    {
        if (errorCode) *errorCode = QStringLiteral("protocolVersionMismatch");
        if (errorMessage)
            *errorMessage = QStringLiteral("VR protocol version %1 does not match the main application version %2")
                    .arg(peerProtocolVersion).arg(expectedProtocolVersion);
        return false;
    }
    if (expectedToken.isEmpty() || peerToken != expectedToken)
    {
        if (errorCode) *errorCode = QStringLiteral("tokenMismatch");
        if (errorMessage)
            *errorMessage = QStringLiteral("VR session token was rejected");
        return false;
    }
    if (errorCode) errorCode->clear();
    if (errorMessage) errorMessage->clear();
    return true;
}

qint64 steadyNowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
}

double timeSecondsFromEpoch(qint64 animationEpochNs, qint64 nowNs)
{
    if (animationEpochNs <= 0 || nowNs <= animationEpochNs)
        return 0.0;
    return double(nowNs - animationEpochNs) / 1e9;
}

BoundedMessageQueue::BoundedMessageQueue(int maxMessages, qint64 maxBytes)
    : m_maxMessages(qMax(1, maxMessages))
    , m_maxBytes(qMax<qint64>(1024, maxBytes))
{
}

void BoundedMessageQueue::setLimits(int maxMessages, qint64 maxBytes)
{
    m_maxMessages = qMax(1, maxMessages);
    m_maxBytes = qMax<qint64>(1024, maxBytes);
    while (m_frames.size() > m_maxMessages ||
           (byteSize() > m_maxBytes && !m_frames.isEmpty()))
    {
        int removeIndex = -1;
        for (int i = 0; i < m_frames.size(); ++i)
            if (!isLatestWins(m_frames.at(i).type)) { removeIndex = i; break; }
        if (removeIndex < 0)
            removeIndex = 0;
        m_frames.removeAt(removeIndex);
    }
}

qint64 BoundedMessageQueue::byteSize() const
{
    qint64 total = kMaxHeaderBytes;
    for (const Frame &f : m_frames)
        total += f.payload.size();
    return total;
}

bool BoundedMessageQueue::enqueue(const Frame &frame)
{
    const qint64 frameBytes = qint64(kMaxHeaderBytes) + frame.payload.size();
    if (frameBytes > m_maxBytes)
        return false;
    if (isLatestWins(frame.type))
    {
        for (int i = m_frames.size() - 1; i >= 0; --i)
            if (m_frames.at(i).type == frame.type)
                m_frames.removeAt(i);
        while (!m_frames.isEmpty() &&
               (m_frames.size() >= m_maxMessages || byteSize() + frameBytes > m_maxBytes))
        {
            int candidate = -1;
            for (int i = 0; i < m_frames.size(); ++i)
                if (isLatestWins(m_frames.at(i).type)) { candidate = i; break; }
            if (candidate < 0)
                return false;
            m_frames.removeAt(candidate);
        }
        m_frames.append(frame);
        return true;
    }
    if (m_frames.size() + 1 > m_maxMessages ||
        byteSize() + frameBytes > m_maxBytes)
        return false;
    m_frames.append(frame);
    return true;
}

bool BoundedMessageQueue::dequeue(Frame &frame)
{
    if (m_frames.isEmpty())
        return false;
    frame = m_frames.takeFirst();
    return true;
}

void BoundedMessageQueue::clear()
{
    m_frames.clear();
}

} // namespace vr
} // namespace preview3d
