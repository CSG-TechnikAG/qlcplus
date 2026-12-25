/*
  Q Light Controller Plus
  vriipc.h

  QLocalSocket/QLocalServer transport with framing, bounded queues and
  role-aware message validation.
*/

#ifndef VRIIPC_H
#define VRIIPC_H

#include <QObject>
#include <QString>

#include "protocol/vrprotocol.h"

class QLocalServer;
class QLocalSocket;

namespace preview3d
{
namespace vr
{

class VrIpcConnection final : public QObject
{
    Q_OBJECT

public:
    explicit VrIpcConnection(QObject *parent = nullptr);
    ~VrIpcConnection() override;

    bool listen(const QString &endpoint, QString *error = nullptr);
    void connectToServer(const QString &endpoint);
    bool waitForConnected(int timeoutMs = 3000);
    void close();

    bool isListening() const;
    bool isConnected() const;
    QString endpoint() const { return m_endpoint; }
    QString fullServerName() const;
    qint64 bytesToWrite() const;

    bool sendFrame(const Frame &frame);
    bool send(MessageType type, const QByteArray &payload);
    void setMaxQueue(int maxMessages, qint64 maxBytes);

signals:
    void connected();
    void disconnected();
    void frameReceived(const preview3d::vr::Frame &frame);
    void protocolError(const QString &message);

private slots:
    void slotNewConnection();
    void slotConnected();
    void slotDisconnected();
    void slotReadyRead();
    void slotSocketError();

private:
    void attachSocket(QLocalSocket *socket);
    void processIncoming();
    bool flushOutbox();
    void failProtocol(const QString &message);

    bool m_serverMode = false;
    QLocalServer *m_server = nullptr;
    QLocalSocket *m_socket = nullptr;
    QString m_endpoint;
    QByteArray m_incoming;
    BoundedMessageQueue m_outbox;
    quint64 m_nextSequence = 1;
};

} // namespace vr
} // namespace preview3d

#endif // VRIIPC_H
