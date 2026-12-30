/*
  Q Light Controller Plus
  vrprotocol.h

  Versioned local IPC protocol between the main QLC+ process and the isolated
  VR host: framing, message payload codecs, bounded queues and handshake
  validation. No QtNetwork or Widgets types are used here.
*/

#ifndef VRPROTOCOL_H
#define VRPROTOCOL_H

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QtGlobal>

namespace preview3d
{
namespace vr
{

const quint16 kProtocolVersion = 1;
const quint32 kMaxHeaderBytes = 20;
const quint32 kMaxMessageBytes = 80u * 1024u * 1024u;
const quint32 kMaxControlPayloadBytes = 4u * 1024u * 1024u;
const int kMaxCborDepth = 16;
const int kMaxCborItems = 200000;

enum class MessageType : quint16
{
    Welcome = 1,
    SceneSnapshot = 2,
    LiveState = 3,
    EditResult = 4,
    Settings = 5,
    Pong = 6,
    Stop = 7,
    Hello = 100,
    Ready = 101,
    State = 102,
    EditRequest = 103,
    Selection = 104,
    UiEvent = 105,
    Heartbeat = 106,
    Diagnostics = 107,
    Fatal = 108,
    Bye = 109
};

const char *messageTypeName(MessageType type);
bool messageTypeFromName(const QString &name, MessageType &type);
bool isMainToHost(MessageType type);
bool isHostToMain(MessageType type);
bool isLatestWins(MessageType type);

struct Frame
{
    MessageType type = MessageType::Pong;
    quint64 sequence = 0;
    QByteArray payload;
};

struct Welcome
{
    quint32 protocolVersion = kProtocolVersion;
    QString token;
    quint64 revision = 0;
    int mode = 0;
    QVariantMap settings;
    QString cacheDir;
    QStringList assetHashes;
    qint64 animationEpochNs = 0;
    QString mainIdentity;
};

struct Hello
{
    quint32 protocolVersion = kProtocolVersion;
    QString token;
    QString hostBuild;
    QString platform;
    QString runtimeName;
    QString runtimeVersion;
    QString apiVersion;
    QStringList extensions;
    bool passthroughAlphaBlend = false;
    bool passthroughFbLayer = false;
    QString passthroughReason;
    bool handTracking = false;
    bool controllerTracking = false;
    QString tier;
    QString gpu;
    int hostPid = 0;
    QStringList warnings;
};

struct StateMessage
{
    QString state;
    QString tier;
    double renderScale = 1.0;
    double frameMs = 0.0;
    double gpuMs = 0.0;
    QString tracking;
    QStringList warnings;
    QStringList errors;
};

struct SceneSnapshotMessage
{
    quint64 revision = 0;
    QByteArray sceneBytes;
};

struct LiveStateMessage
{
    quint64 sequence = 0;
    int source = 0;
    QByteArray liveBytes;
};

struct EditRequestMessage
{
    quint64 transactionId = 0;
    quint64 baseRevision = 0;
    QString commandType;
    QVariantMap params;
};

struct EditResultMessage
{
    quint64 transactionId = 0;
    bool accepted = false;
    int code = 0;
    QString reason;
    quint64 revision = 0;
    QVariantMap extra;
};

struct SettingsMessage
{
    QVariantMap values;
    int mode = -1;
    bool stop = false;
    bool pause = false;
    bool recenter = false;
};

struct SelectionMessage
{
    int objectType = 0;
    int id = 0;
    int subPart = 0;
};

struct UiEventMessage
{
    QString name;
    QVariantMap data;
};

struct HeartbeatMessage
{
    quint64 frameNumber = 0;
    double frameMs = 0.0;
    double gpuMs = 0.0;
    qint64 steadyNs = 0;
};

struct DiagnosticsMessage
{
    QString text;
    QVariantMap fields;
};

struct FatalMessage
{
    QString code;
    QString message;
};

struct ByeMessage
{
    QString reason;
};

QByteArray encodeVariantMap(const QVariantMap &map);
bool decodeVariantMap(const QByteArray &data, QVariantMap &map, QString *error = nullptr);
bool validateCborPayload(const QByteArray &data, QString *error = nullptr);

bool encodeFrame(const Frame &frame, QByteArray &out, QString *error = nullptr);
bool decodeFrame(const QByteArray &data, Frame &frame, QString *error = nullptr);

enum class FrameDecodeStatus
{
    Ok,
    NeedMore,
    Error
};
FrameDecodeStatus decodeFrameFromBuffer(QByteArray &buffer, Frame &frame,
                                        QString *error = nullptr);

QByteArray encodeWelcome(const Welcome &message);
bool decodeWelcome(const QByteArray &payload, Welcome &message, QString *error = nullptr);
QByteArray encodeHello(const Hello &message);
bool decodeHello(const QByteArray &payload, Hello &message, QString *error = nullptr);
QByteArray encodeState(const StateMessage &message);
bool decodeState(const QByteArray &payload, StateMessage &message, QString *error = nullptr);
QByteArray encodeSceneSnapshot(const SceneSnapshotMessage &message);
bool decodeSceneSnapshot(const QByteArray &payload, SceneSnapshotMessage &message,
                         QString *error = nullptr);
QByteArray encodeLiveState(const LiveStateMessage &message);
bool decodeLiveState(const QByteArray &payload, LiveStateMessage &message,
                     QString *error = nullptr);
QByteArray encodeEditRequest(const EditRequestMessage &message);
bool decodeEditRequest(const QByteArray &payload, EditRequestMessage &message,
                       QString *error = nullptr);
QByteArray encodeEditResult(const EditResultMessage &message);
bool decodeEditResult(const QByteArray &payload, EditResultMessage &message,
                      QString *error = nullptr);
QByteArray encodeSettings(const SettingsMessage &message);
bool decodeSettings(const QByteArray &payload, SettingsMessage &message,
                    QString *error = nullptr);
QByteArray encodeSelection(const SelectionMessage &message);
bool decodeSelection(const QByteArray &payload, SelectionMessage &message,
                     QString *error = nullptr);
QByteArray encodeUiEvent(const UiEventMessage &message);
bool decodeUiEvent(const QByteArray &payload, UiEventMessage &message,
                   QString *error = nullptr);
QByteArray encodeHeartbeat(const HeartbeatMessage &message);
bool decodeHeartbeat(const QByteArray &payload, HeartbeatMessage &message,
                     QString *error = nullptr);
QByteArray encodeDiagnostics(const DiagnosticsMessage &message);
bool decodeDiagnostics(const QByteArray &payload, DiagnosticsMessage &message,
                       QString *error = nullptr);
QByteArray encodeFatal(const FatalMessage &message);
bool decodeFatal(const QByteArray &payload, FatalMessage &message,
                 QString *error = nullptr);
QByteArray encodeBye(const ByeMessage &message);
bool decodeBye(const QByteArray &payload, ByeMessage &message,
               QString *error = nullptr);
QByteArray encodePong(quint64 sequence);
bool decodePong(const QByteArray &payload, quint64 &sequence, QString *error = nullptr);

bool validateHandshake(quint32 peerProtocolVersion, const QString &peerToken,
                       const QString &expectedToken, quint32 expectedProtocolVersion,
                       QString *errorCode = nullptr, QString *errorMessage = nullptr);

qint64 steadyNowNs();
double timeSecondsFromEpoch(qint64 animationEpochNs, qint64 nowNs);

class BoundedMessageQueue
{
public:
    explicit BoundedMessageQueue(int maxMessages = 128, qint64 maxBytes = kMaxMessageBytes);

    void setLimits(int maxMessages, qint64 maxBytes);
    bool enqueue(const Frame &frame);
    bool dequeue(Frame &frame);
    int size() const { return m_frames.size(); }
    qint64 byteSize() const;
    bool isEmpty() const { return m_frames.isEmpty(); }
    void clear();

private:
    QList<Frame> m_frames;
    int m_maxMessages = 128;
    qint64 m_maxBytes = kMaxMessageBytes;
};

} // namespace vr
} // namespace preview3d

#endif // VRPROTOCOL_H
