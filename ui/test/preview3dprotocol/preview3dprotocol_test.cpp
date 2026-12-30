/*
  Q Light Controller Plus
  preview3dprotocol_test.cpp
*/

#include <QtTest>
#include <QColor>
#include <QQuaternion>
#include <QRandomGenerator>
#include <QVector3D>

#include "preview3dprotocol_test.h"
#include "protocol/vrprotocol.h"
#include "protocol/snapshotcodec.h"

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
static const QDataStream::Version kTestStreamVersion = QDataStream::Qt_6_0;
#else
static const QDataStream::Version kTestStreamVersion = QDataStream::Qt_5_15;
#endif

using namespace preview3d;
using namespace preview3d::vr;

void Preview3DProtocol_Test::typeNamesAndDirection()
{
    MessageType type = MessageType::Pong;
    for (MessageType candidate : {
             MessageType::Welcome, MessageType::SceneSnapshot, MessageType::LiveState,
             MessageType::EditResult, MessageType::Settings, MessageType::Pong,
             MessageType::Stop, MessageType::Hello, MessageType::Ready,
             MessageType::State, MessageType::EditRequest, MessageType::Selection,
             MessageType::UiEvent, MessageType::Heartbeat, MessageType::Diagnostics,
             MessageType::Fatal, MessageType::Bye })
    {
        QVERIFY(messageTypeFromName(QString::fromLatin1(messageTypeName(candidate)), type));
        QCOMPARE(type, candidate);
        QVERIFY(isMainToHost(candidate) != isHostToMain(candidate));
    }
    QVERIFY(!messageTypeFromName("nonsense", type));
    QVERIFY(isLatestWins(MessageType::SceneSnapshot));
    QVERIFY(isLatestWins(MessageType::LiveState));
    QVERIFY(!isLatestWins(MessageType::EditRequest));
    QVERIFY(!isLatestWins(MessageType::EditResult));
}

void Preview3DProtocol_Test::variantMapRoundTrip()
{
    QVariantMap nested;
    nested["color"] = QColor(12, 34, 56, 200);
    nested["pos"] = QVector3D(1.5f, -2.25f, 3.0f);
    nested["rot"] = QQuaternion(0.7071068f, 0.0f, 0.0f, 0.7071068f);
    nested["list"] = QVariantList{ 1, 2.5, QString("three"), true };
    QVariantMap map;
    map["string"] = QString("hello");
    map["int"] = qint64(-42);
    map["double"] = 3.25;
    map["bool"] = true;
    map["bytes"] = QByteArray("\x00\x01\xff", 3);
    map["nested"] = nested;
    const QByteArray encoded = encodeVariantMap(map);
    QVERIFY(!encoded.isEmpty());
    QVariantMap decoded;
    QString error;
    QVERIFY2(decodeVariantMap(encoded, decoded, &error), qPrintable(error));
    QCOMPARE(decoded.value("string").toString(), QString("hello"));
    QCOMPARE(decoded.value("int").toLongLong(), qint64(-42));
    QCOMPARE(decoded.value("double").toDouble(), 3.25);
    QCOMPARE(decoded.value("bool").toBool(), true);
    QCOMPARE(decoded.value("bytes").toByteArray(), QByteArray("\x00\x01\xff", 3));
    const QVariantMap dn = decoded.value("nested").toMap();
    QCOMPARE(dn.value("color").value<QColor>(), QColor(12, 34, 56, 200));
    QVERIFY((dn.value("pos").value<QVector3D>() - QVector3D(1.5f, -2.25f, 3.0f)).length() < 1e-5f);
    QVERIFY(qAbs(dn.value("rot").value<QQuaternion>().scalar() - 0.7071068f) < 1e-5f);
    QCOMPARE(dn.value("list").toList().size(), 4);
}

void Preview3DProtocol_Test::frameRoundTripAndStreaming()
{
    Frame frame;
    frame.type = MessageType::EditRequest;
    frame.sequence = 987654321;
    frame.payload = encodeVariantMap(QVariantMap{{"ok", true}});
    QByteArray bytes;
    QString error;
    QVERIFY2(encodeFrame(frame, bytes, &error), qPrintable(error));
    Frame decoded;
    QVERIFY2(decodeFrame(bytes, decoded, &error), qPrintable(error));
    QCOMPARE(decoded.type, frame.type);
    QCOMPARE(decoded.sequence, frame.sequence);
    QCOMPARE(decoded.payload, frame.payload);

    QByteArray stream;
    for (int i = 0; i < 3; ++i)
    {
        Frame f = frame;
        f.sequence = quint64(i + 1);
        QByteArray encoded;
        QVERIFY(encodeFrame(f, encoded, &error));
        stream += encoded;
    }
    QByteArray partial = stream.left(10);
    Frame out;
    QCOMPARE(decodeFrameFromBuffer(partial, out, &error), FrameDecodeStatus::NeedMore);
    partial = stream.left(int(kMaxHeaderBytes) + 2);
    QCOMPARE(decodeFrameFromBuffer(partial, out, &error), FrameDecodeStatus::NeedMore);
    partial = stream;
    for (int i = 0; i < 3; ++i)
    {
        QCOMPARE(decodeFrameFromBuffer(partial, out, &error), FrameDecodeStatus::Ok);
        QCOMPARE(out.sequence, quint64(i + 1));
    }
    QVERIFY(partial.isEmpty());
}

void Preview3DProtocol_Test::frameRejectsMalformedEnvelopes()
{
    Frame frame;
    frame.type = MessageType::Pong;
    frame.sequence = 1;
    frame.payload = encodeVariantMap(QVariantMap{{"sequence", 1}});
    QByteArray bytes;
    QVERIFY(encodeFrame(frame, bytes));
    QString error;

    Frame out;
    QByteArray bad = bytes;
    bad[0] = 'X';
    QVERIFY(!decodeFrame(bad, out, &error));
    QVERIFY(error.contains("magic"));

    bad = bytes.left(bytes.size() - 1);
    QVERIFY(!decodeFrame(bad, out, &error));
    QVERIFY(error.contains("truncated"));

    bad = bytes + QByteArray(1, '\0');
    QVERIFY(!decodeFrame(bad, out, &error));
    QVERIFY(error.contains("trailing"));

    // Version mismatch
    bad = bytes;
    QDataStream s(&bad, QIODevice::ReadWrite);
    s.setVersion(kTestStreamVersion);
    s.skipRawData(4);
    s << quint16(99);
    QVERIFY(!decodeFrame(bad, out, &error));
    QVERIFY(error.contains("version"));

    // Unknown message type
    bad = bytes;
    QDataStream s2(&bad, QIODevice::ReadWrite);
    s2.setVersion(kTestStreamVersion);
    s2.skipRawData(6);
    s2 << quint16(65000);
    QVERIFY(!decodeFrame(bad, out, &error));
    QVERIFY(error.contains("unknown"));

    // Oversized payload declaration
    bad = bytes;
    QDataStream s3(&bad, QIODevice::ReadWrite);
    s3.setVersion(kTestStreamVersion);
    s3.skipRawData(16);
    s3 << quint32(kMaxMessageBytes + 1);
    QVERIFY(!decodeFrame(bad, out, &error));
    QVERIFY(error.contains("size"));

    // Control payload must be valid CBOR map bytes
    Frame invalid;
    invalid.type = MessageType::EditRequest;
    invalid.payload = QByteArray("not cbor");
    QVERIFY(encodeFrame(invalid, bytes));
    QVERIFY(!decodeFrame(bytes, out, &error));

    // Control payload limit: 4 MiB max
    Frame huge;
    huge.type = MessageType::Diagnostics;
    huge.payload = encodeVariantMap(QVariantMap{{"text", QString(5 * 1024 * 1024, 'a')},
                                                {"fields", QVariantMap()}});
    QVERIFY(encodeFrame(huge, bytes));
    QVERIFY(!decodeFrame(bytes, out, &error));
    QVERIFY(error.contains("size") || error.contains("limit"));
}

void Preview3DProtocol_Test::cborValidationLimits()
{
    QString error;
    // Deeply nested arrays beyond kMaxCborDepth
    QByteArray deep;
    {
        QCborStreamWriter w(&deep);
        for (int i = 0; i < kMaxCborDepth + 5; ++i)
            w.startArray(1);
        w.append(1);
        for (int i = 0; i < kMaxCborDepth + 5; ++i)
            w.endArray();
    }
    QVERIFY(!validateCborPayload(deep, &error));
    QVERIFY(error.contains("nesting") || error.contains("depth"));

    // Tagged values are rejected
    QByteArray tagged;
    {
        QCborStreamWriter w(&tagged);
        w.append(QCborTag(1));
        w.append(1);
    }
    QVERIFY(!validateCborPayload(tagged, &error));

    // Trailing bytes / empty
    QVERIFY(!validateCborPayload(QByteArray(), &error));
    QVERIFY(!validateCborPayload(QByteArray("\xa0\xa0", 2), &error));
    QVERIFY(validateCborPayload(QByteArray("\xa0", 1), &error));

    // Non-map payload rejected by variant map decoder
    QByteArray arr;
    {
        QCborStreamWriter w(&arr);
        w.startArray(1);
        w.append(1);
        w.endArray();
    }
    QVariantMap map;
    QVERIFY(!decodeVariantMap(arr, map, &error));
}

void Preview3DProtocol_Test::messagePayloadRoundTrips()
{
    QString error;
    {
        Welcome in;
        in.token = "tok";
        in.revision = 42;
        in.mode = 1;
        in.settings = QVariantMap{{"ambient", 0.35}, {"mode", "Design"}};
        in.cacheDir = "/tmp/cache";
        in.assetHashes = QStringList{ "sha256:a", "sha256:b" };
        in.animationEpochNs = 123456789;
        in.mainIdentity = "qlcplus-pid-1";
        Welcome out;
        QVERIFY2(decodeWelcome(encodeWelcome(in), out, &error), qPrintable(error));
        QCOMPARE(out.protocolVersion, kProtocolVersion);
        QCOMPARE(out.token, in.token);
        QCOMPARE(out.revision, in.revision);
        QCOMPARE(out.mode, in.mode);
        QCOMPARE(out.settings, in.settings);
        QCOMPARE(out.cacheDir, in.cacheDir);
        QCOMPARE(out.assetHashes, in.assetHashes);
        QCOMPARE(out.animationEpochNs, in.animationEpochNs);
        QCOMPARE(out.mainIdentity, in.mainIdentity);
    }
    {
        Hello in;
        in.token = "tok";
        in.hostBuild = "4.21";
        in.platform = "Linux";
        in.runtimeName = "WiVRn";
        in.runtimeVersion = "1.2.3";
        in.apiVersion = "1.1.0";
        in.extensions = QStringList{ "XR_KHR_vulkan_enable2", "XR_EXT_local_floor" };
        in.passthroughAlphaBlend = true;
        in.passthroughFbLayer = false;
        in.passthroughReason = "blendMode";
        in.handTracking = true;
        in.controllerTracking = true;
        in.tier = "RT-HW";
        in.gpu = "RTX 4090";
        in.hostPid = 1234;
        in.warnings = QStringList{ "floor fallback" };
        Hello out;
        QVERIFY2(decodeHello(encodeHello(in), out, &error), qPrintable(error));
        QCOMPARE(out.token, in.token);
        QCOMPARE(out.hostBuild, in.hostBuild);
        QCOMPARE(out.extensions, in.extensions);
        QCOMPARE(out.passthroughAlphaBlend, true);
        QCOMPARE(out.passthroughReason, in.passthroughReason);
        QCOMPARE(out.handTracking, true);
        QCOMPARE(out.controllerTracking, true);
        QCOMPARE(out.hostPid, in.hostPid);
        QCOMPARE(out.warnings, in.warnings);
    }
    {
        StateMessage in;
        in.state = "running";
        in.tier = "Raster";
        in.renderScale = 0.85;
        in.frameMs = 11.2;
        in.gpuMs = 5.4;
        in.tracking = "valid";
        in.warnings = QStringList{ "controller lost" };
        in.errors = QStringList{};
        StateMessage out;
        QVERIFY2(decodeState(encodeState(in), out, &error), qPrintable(error));
        QCOMPARE(out.state, in.state);
        QCOMPARE(out.tier, in.tier);
        QVERIFY(qAbs(out.renderScale - in.renderScale) < 1e-9);
        QCOMPARE(out.warnings, in.warnings);
    }
    {
        SceneSnapshotMessage in;
        in.revision = 77;
        in.sceneBytes = QByteArray("scene-bytes");
        SceneSnapshotMessage out;
        QVERIFY2(decodeSceneSnapshot(encodeSceneSnapshot(in), out, &error), qPrintable(error));
        QCOMPARE(out.revision, in.revision);
        QCOMPARE(out.sceneBytes, in.sceneBytes);
    }
    {
        LiveStateMessage in;
        in.sequence = 9;
        in.source = 2;
        in.liveBytes = QByteArray("live-bytes");
        LiveStateMessage out;
        QVERIFY2(decodeLiveState(encodeLiveState(in), out, &error), qPrintable(error));
        QCOMPARE(out.sequence, in.sequence);
        QCOMPARE(out.source, in.source);
        QCOMPARE(out.liveBytes, in.liveBytes);
    }
    {
        EditRequestMessage in;
        in.transactionId = 5;
        in.baseRevision = 12;
        in.commandType = "MoveTruss";
        in.params = QVariantMap{{"id", 3}, {"delta", QVector3D(1, 0, 0)}};
        EditRequestMessage out;
        QVERIFY2(decodeEditRequest(encodeEditRequest(in), out, &error), qPrintable(error));
        QCOMPARE(out.transactionId, in.transactionId);
        QCOMPARE(out.baseRevision, in.baseRevision);
        QCOMPARE(out.commandType, in.commandType);
        QCOMPARE(out.params.value("id").toInt(), 3);
        QVERIFY((out.params.value("delta").value<QVector3D>() - QVector3D(1, 0, 0)).length() < 1e-5f);
    }
    {
        EditResultMessage in;
        in.transactionId = 5;
        in.accepted = false;
        in.code = 3;
        in.reason = "stale revision";
        in.revision = 13;
        in.extra = QVariantMap{{"result", "unchanged"}};
        EditResultMessage out;
        QVERIFY2(decodeEditResult(encodeEditResult(in), out, &error), qPrintable(error));
        QCOMPARE(out.transactionId, in.transactionId);
        QCOMPARE(out.accepted, false);
        QCOMPARE(out.code, 3);
        QCOMPARE(out.reason, in.reason);
        QCOMPARE(out.extra, in.extra);
    }
    {
        SettingsMessage in;
        in.values = QVariantMap{{"passthrough", 0.5}, {"ambient", 0.2}};
        in.mode = 1;
        in.stop = false;
        in.pause = true;
        in.recenter = true;
        SettingsMessage out;
        QVERIFY2(decodeSettings(encodeSettings(in), out, &error), qPrintable(error));
        QCOMPARE(out.values, in.values);
        QCOMPARE(out.mode, 1);
        QCOMPARE(out.pause, true);
        QCOMPARE(out.recenter, true);
    }
    {
        SelectionMessage in;
        in.objectType = 3;
        in.id = 12;
        in.subPart = 1;
        SelectionMessage out;
        QVERIFY2(decodeSelection(encodeSelection(in), out, &error), qPrintable(error));
        QCOMPARE(out.objectType, 3);
        QCOMPARE(out.id, 12);
        QCOMPARE(out.subPart, 1);
    }
    {
        UiEventMessage in;
        in.name = "passthroughState";
        in.data = QVariantMap{{"enabled", false}, {"reason", "lost"}};
        UiEventMessage out;
        QVERIFY2(decodeUiEvent(encodeUiEvent(in), out, &error), qPrintable(error));
        QCOMPARE(out.name, in.name);
        QCOMPARE(out.data, in.data);
    }
    {
        HeartbeatMessage in;
        in.frameNumber = 123;
        in.frameMs = 12.5;
        in.gpuMs = 6.25;
        in.steadyNs = 999999;
        HeartbeatMessage out;
        QVERIFY2(decodeHeartbeat(encodeHeartbeat(in), out, &error), qPrintable(error));
        QCOMPARE(out.frameNumber, in.frameNumber);
        QVERIFY(qAbs(out.frameMs - in.frameMs) < 1e-9);
        QCOMPARE(out.steadyNs, in.steadyNs);
    }
    {
        DiagnosticsMessage in;
        in.text = "host diagnostics";
        in.fields = QVariantMap{{"tier", "RT-HW"}};
        DiagnosticsMessage out;
        QVERIFY2(decodeDiagnostics(encodeDiagnostics(in), out, &error), qPrintable(error));
        QCOMPARE(out.text, in.text);
        QCOMPARE(out.fields, in.fields);
    }
    {
        FatalMessage in;
        in.code = "runtimeUnavailable";
        in.message = "No OpenXR runtime";
        FatalMessage out;
        QVERIFY2(decodeFatal(encodeFatal(in), out, &error), qPrintable(error));
        QCOMPARE(out.code, in.code);
        QCOMPARE(out.message, in.message);
        ByeMessage byeIn;
        byeIn.reason = "normal";
        ByeMessage byeOut;
        QVERIFY2(decodeBye(encodeBye(byeIn), byeOut, &error), qPrintable(error));
        QCOMPARE(byeOut.reason, byeIn.reason);
    }
    {
        quint64 seq = 0;
        QVERIFY(decodePong(encodePong(1234), seq, &error));
        QCOMPARE(seq, quint64(1234));
    }
}

void Preview3DProtocol_Test::payloadRejectsInvalidShapes()
{
    QString error;
    Welcome w;
    QVERIFY(!decodeWelcome(encodeVariantMap(QVariantMap{{"protocolVersion", 1}}), w, &error));
    QVariantMap badMap = QVariantMap{{"protocolVersion", kProtocolVersion}, {"token", 42}};
    QVERIFY(!decodeWelcome(encodeVariantMap(badMap), w, &error));
    Hello h;
    QVariantMap helloMap{{"protocolVersion", 1}, {"token", "t"}, {"hostBuild", "b"},
                         {"platform", "p"}, {"passthroughAlphaBlend", "yes"}};
    QVERIFY(!decodeHello(encodeVariantMap(helloMap), h, &error));
    EditRequestMessage er;
    QVERIFY(!decodeEditRequest(encodeVariantMap(QVariantMap{{"transactionId", 0},
                                                           {"baseRevision", 0},
                                                           {"commandType", "x"},
                                                           {"params", QVariantMap()}}), er, &error));
    StateMessage st;
    QVariantMap stateMap = QVariantMap{{"state", "running"}, {"renderScale", 0.0},
                                       {"frameMs", 0.0}, {"gpuMs", 0.0}};
    QVERIFY(!decodeState(encodeVariantMap(stateMap), st, &error));
    FatalMessage f;
    QVERIFY(!decodeFatal(encodeVariantMap(QVariantMap{{"code", ""}, {"message", ""}}), f, &error));
}

void Preview3DProtocol_Test::handshakeValidation()
{
    QString code, message;
    QVERIFY(validateHandshake(1, "token", "token", 1, &code, &message));
    QVERIFY(code.isEmpty());
    QVERIFY(!validateHandshake(2, "token", "token", 1, &code, &message));
    QCOMPARE(code, QString("protocolVersionMismatch"));
    QVERIFY(!message.isEmpty());
    QVERIFY(!validateHandshake(1, "wrong", "token", 1, &code, &message));
    QCOMPARE(code, QString("tokenMismatch"));
    QVERIFY(!validateHandshake(1, "", "", 1, &code, &message));
}

void Preview3DProtocol_Test::boundedQueuePolicies()
{
    BoundedMessageQueue queue(4, 1024);
    Frame snapshot;
    snapshot.type = MessageType::SceneSnapshot;
    for (int i = 0; i < 5; ++i)
    {
        snapshot.sequence = quint64(i);
        snapshot.payload = QByteArray("scene");
        QVERIFY(queue.enqueue(snapshot));
    }
    QCOMPARE(queue.size(), 1);
    Frame out;
    QVERIFY(queue.dequeue(out));
    QCOMPARE(out.sequence, quint64(4));

    Frame live;
    live.type = MessageType::LiveState;
    for (int i = 0; i < 3; ++i)
    {
        live.sequence = quint64(i);
        live.payload = QByteArray("live");
        QVERIFY(queue.enqueue(live));
    }
    QCOMPARE(queue.size(), 1);
    QVERIFY(queue.dequeue(out));
    QCOMPARE(out.sequence, quint64(2));

    // Reliable messages are FIFO and never silently dropped.
    Frame edit;
    edit.type = MessageType::EditRequest;
    edit.payload = encodeVariantMap(QVariantMap{{"x", 1}});
    BoundedMessageQueue small(2, 4096);
    edit.sequence = 1; QVERIFY(small.enqueue(edit));
    edit.sequence = 2; QVERIFY(small.enqueue(edit));
    edit.sequence = 3; QVERIFY(!small.enqueue(edit));
    QVERIFY(small.dequeue(out));
    QCOMPARE(out.sequence, quint64(1));
    QVERIFY(small.dequeue(out));
    QCOMPARE(out.sequence, quint64(2));

    // Latest snapshot can evict older latest items to fit, but not reliable ones.
    BoundedMessageQueue mixed(2, 4096);
    snapshot.payload = QByteArray(2000, 's');
    live.payload = QByteArray(1000, 'l');
    QVERIFY(mixed.enqueue(snapshot));
    QVERIFY(mixed.enqueue(live));
    QVERIFY(mixed.enqueue(snapshot));
    QCOMPARE(mixed.size(), 2);
    QVERIFY(mixed.dequeue(out));
    QCOMPARE(out.type, MessageType::LiveState);
    QVERIFY(mixed.dequeue(out));
    QCOMPARE(out.type, MessageType::SceneSnapshot);
    QCOMPARE(out.sequence, snapshot.sequence);

    // Oversized frame rejected
    snapshot.payload = QByteArray(5000, 'x');
    QVERIFY(!mixed.enqueue(snapshot));
}

void Preview3DProtocol_Test::sharedTimeBase()
{
    QVERIFY(steadyNowNs() > 0);
    QCOMPARE(timeSecondsFromEpoch(1000, 1000), 0.0);
    QCOMPARE(timeSecondsFromEpoch(1000, 500), 0.0);
    QVERIFY(qAbs(timeSecondsFromEpoch(1000000000LL, 3500000000LL) - 2.5) < 1e-9);
}

void Preview3DProtocol_Test::decoderFuzzMutations()
{
    Frame frame;
    frame.type = MessageType::EditRequest;
    frame.sequence = 123;
    frame.payload = encodeEditRequest(EditRequestMessage{
        5, 12, "MoveTruss", QVariantMap{{"id", 3}, {"delta", QVector3D(1, 0, 0)}}});
    QByteArray valid;
    QVERIFY(encodeFrame(frame, valid));
    QByteArray validPayload = frame.payload;

    QRandomGenerator rng(0x9e3779b9u);
    for (int i = 0; i < 1500; ++i)
    {
        QByteArray mutant = (i % 3 == 0) ? validPayload : valid;
        switch (i % 4)
        {
        case 0:
            {
                const int at = rng.bounded(int(mutant.size()));
                mutant[at] = char(mutant.at(at) ^ char(1 << rng.bounded(8)));
            }
            break;
        case 1:
            mutant.truncate(rng.bounded(mutant.size()));
            break;
        case 2:
            mutant.append(char(rng.bounded(256)));
            break;
        default:
            for (int k = 0; k < 4; ++k)
                mutant[rng.bounded(mutant.size())] = char(rng.bounded(256));
            break;
        }
        QString error;
        if (i % 3 == 0)
        {
            EditRequestMessage out;
            if (decodeEditRequest(mutant, out, &error))
            {
                QVERIFY(!out.commandType.isEmpty());
            }
        }
        else
        {
            Frame out;
            decodeFrame(mutant, out, &error);
        }
    }
    // Random header bytes
    for (int i = 0; i < 500; ++i)
    {
        QByteArray randomData(rng.bounded(1, 128), Qt::Uninitialized);
        for (char &b : randomData)
            b = char(rng.bounded(256));
        Frame out;
        QString error;
        decodeFrame(randomData, out, &error);
    }
}
QTEST_MAIN(Preview3DProtocol_Test)
