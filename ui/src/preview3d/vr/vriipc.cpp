/*
  Q Light Controller Plus
  vriipc.cpp
*/

#include <QFile>
#include <QLocalServer>
#include <QLocalSocket>

#include "vriipc.h"

namespace preview3d
{
namespace vr
{

VrIpcConnection::VrIpcConnection(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<preview3d::vr::Frame>("preview3d::vr::Frame");
}

VrIpcConnection::~VrIpcConnection()
{
    close();
}

bool VrIpcConnection::listen(const QString &endpoint, QString *error)
{
    close();
    if (endpoint.isEmpty())
    {
        if (error) *error = QStringLiteral("VR IPC endpoint name is empty");
        return false;
    }
    m_serverMode = true;
    m_endpoint = endpoint;
    m_server = new QLocalServer(this);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
#endif
    connect(m_server, &QLocalServer::newConnection,
            this, &VrIpcConnection::slotNewConnection);
    if (!m_server->listen(endpoint))
    {
        if (error) *error = QStringLiteral("Cannot listen on VR IPC endpoint %1: %2")
                .arg(endpoint, m_server->errorString());
        delete m_server;
        m_server = nullptr;
        return false;
    }
#ifndef Q_OS_WIN
    QFile::setPermissions(m_server->fullServerName(),
                          QFile::ReadOwner | QFile::WriteOwner);
#endif
    return true;
}

void VrIpcConnection::connectToServer(const QString &endpoint)
{
    close();
    m_serverMode = false;
    m_endpoint = endpoint;
    QLocalSocket *socket = new QLocalSocket(this);
    attachSocket(socket);
    socket->connectToServer(endpoint);
}

bool VrIpcConnection::waitForConnected(int timeoutMs)
{
    if (m_socket == nullptr)
        return false;
    if (m_socket->state() == QLocalSocket::ConnectedState)
        return true;
    return m_socket->waitForConnected(timeoutMs);
}

void VrIpcConnection::close()
{
    if (m_socket != nullptr)
    {
        QLocalSocket *socket = m_socket;
        m_socket = nullptr;
        socket->disconnect(this);
        if (socket->state() != QLocalSocket::UnconnectedState)
        {
            socket->abort();
        }
        socket->deleteLater();
    }
    if (m_server != nullptr)
    {
        QLocalServer *server = m_server;
        m_server = nullptr;
        server->disconnect(this);
        server->close();
        server->deleteLater();
    }
    m_incoming.clear();
    m_outbox.clear();
    m_serverMode = false;
}

QString VrIpcConnection::fullServerName() const
{
    return m_server != nullptr ? m_server->fullServerName() : QString();
}

bool VrIpcConnection::isListening() const
{
    return m_server != nullptr && m_server->isListening();
}

bool VrIpcConnection::isConnected() const
{
    return m_socket != nullptr && m_socket->state() == QLocalSocket::ConnectedState;
}

qint64 VrIpcConnection::bytesToWrite() const
{
    return m_socket != nullptr ? m_socket->bytesToWrite() : 0;
}

void VrIpcConnection::setMaxQueue(int maxMessages, qint64 maxBytes)
{
    m_outbox.setLimits(maxMessages, maxBytes);
}

bool VrIpcConnection::sendFrame(const Frame &frame)
{
    if (!m_outbox.enqueue(frame))
        return false;
    return flushOutbox();
}

bool VrIpcConnection::send(MessageType type, const QByteArray &payload)
{
    Frame frame;
    frame.type = type;
    frame.sequence = m_nextSequence++;
    frame.payload = payload;
    return sendFrame(frame);
}

void VrIpcConnection::slotNewConnection()
{
    if (m_server == nullptr)
        return;
    while (m_server->hasPendingConnections())
    {
        QLocalSocket *socket = m_server->nextPendingConnection();
        if (m_socket != nullptr)
        {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        attachSocket(socket);
        emit connected();
    }
}

void VrIpcConnection::attachSocket(QLocalSocket *socket)
{
    m_socket = socket;
    m_incoming.clear();
    connect(socket, &QLocalSocket::connected, this, &VrIpcConnection::slotConnected);
    connect(socket, &QLocalSocket::disconnected, this, &VrIpcConnection::slotDisconnected);
    connect(socket, &QLocalSocket::readyRead, this, &VrIpcConnection::slotReadyRead);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    connect(socket, &QLocalSocket::errorOccurred, this, &VrIpcConnection::slotSocketError);
#else
    connect(socket, QOverload<QLocalSocket::LocalSocketError>::of(&QLocalSocket::error),
            this, &VrIpcConnection::slotSocketError);
#endif
}

void VrIpcConnection::slotConnected()
{
    if (m_socket == nullptr)
        return;
    emit connected();
    flushOutbox();
    processIncoming();
}

void VrIpcConnection::slotDisconnected()
{
    if (m_socket == nullptr)
        return;
    if (!m_incoming.isEmpty())
    {
        /* A peer closing mid-frame is a protocol error but still disconnects. */
        emit protocolError(QStringLiteral("VR IPC peer disconnected with an incomplete frame"));
    }
    m_incoming.clear();
    emit disconnected();
}

void VrIpcConnection::slotReadyRead()
{
    if (m_socket == nullptr)
        return;
    m_incoming += m_socket->readAll();
    processIncoming();
}

void VrIpcConnection::slotSocketError()
{
    if (m_socket == nullptr)
        return;
    // no error of the protocol: disconnected() follows and tells about it
    if (m_socket->error() == QLocalSocket::PeerClosedError)
        return;
    emit protocolError(m_socket->errorString());
}

void VrIpcConnection::processIncoming()
{
    while (!m_incoming.isEmpty())
    {
        Frame frame;
        QString error;
        const FrameDecodeStatus status = decodeFrameFromBuffer(m_incoming, frame, &error);
        if (status == FrameDecodeStatus::NeedMore)
            return;
        if (status == FrameDecodeStatus::Error)
        {
            failProtocol(error.isEmpty() ? QStringLiteral("invalid VR IPC frame") : error);
            return;
        }
        emit frameReceived(frame);
        if (m_socket == nullptr)
            return;
    }
}

bool VrIpcConnection::flushOutbox()
{
    if (m_socket == nullptr || m_socket->state() != QLocalSocket::ConnectedState)
        return true;
    Frame frame;
    while (m_outbox.dequeue(frame))
    {
        QByteArray encoded;
        QString error;
        if (!encodeFrame(frame, encoded, &error))
        {
            emit protocolError(error);
            continue;
        }
        const qint64 written = m_socket->write(encoded);
        if (written != encoded.size())
        {
            /* Keep partial frames on the socket buffer; Qt handles the rest. */
        }
    }
    m_socket->flush();
    return true;
}

void VrIpcConnection::failProtocol(const QString &message)
{
    emit protocolError(message);
    if (m_socket != nullptr)
    {
        QLocalSocket *socket = m_socket;
        socket->abort();
        socket->deleteLater();
        m_socket = nullptr;
    }
    m_incoming.clear();
}

} // namespace vr
} // namespace preview3d
