#include "ulanzi-ws-bridge.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>

namespace DualProgram {

UlanziWsBridge::UlanziWsBridge(QObject *parent)
    : QObject(parent)
{
    m_server = new QTcpServer(this);
    connect(m_server, &QTcpServer::newConnection, this, &UlanziWsBridge::onNewConnection);
}

UlanziWsBridge::~UlanziWsBridge()
{
    stop();
}

bool UlanziWsBridge::start(quint16 port)
{
    stop();
    m_port = port;
    return m_server->listen(QHostAddress::LocalHost, m_port);
}

void UlanziWsBridge::stop()
{
    for (QTcpSocket *sock : m_wsClients) {
        sock->disconnectFromHost();
        sock->deleteLater();
    }
    m_wsClients.clear();
    m_buffers.clear();
    if (m_server->isListening()) {
        m_server->close();
    }
}

bool UlanziWsBridge::isListening() const
{
    return m_server && m_server->isListening();
}

void UlanziWsBridge::onNewConnection()
{
    while (m_server->hasPendingConnections()) {
        QTcpSocket *sock = m_server->nextPendingConnection();
        connect(sock, &QTcpSocket::readyRead, this, &UlanziWsBridge::onSocketReadyRead);
        connect(sock, &QTcpSocket::disconnected, this, &UlanziWsBridge::onSocketDisconnected);
        m_buffers.insert(sock, QByteArray());
    }
}

void UlanziWsBridge::onSocketDisconnected()
{
    auto *sock = qobject_cast<QTcpSocket *>(sender());
    if (!sock) {
        return;
    }
    const bool removed = m_wsClients.removeAll(sock) > 0;
    m_buffers.remove(sock);
    sock->deleteLater();
    if (removed) {
        emit clientCountChanged(m_wsClients.size());
    }
}

void UlanziWsBridge::onSocketReadyRead()
{
    auto *sock = qobject_cast<QTcpSocket *>(sender());
    if (!sock) {
        return;
    }

    if (m_wsClients.contains(sock)) {
        m_buffers[sock].append(sock->readAll());
        handleWebSocketFrames(sock);
        return;
    }

    m_buffers[sock].append(sock->readAll());
    const QByteArray &buf = m_buffers[sock];
    if (!buf.contains("\r\n\r\n")) {
        return;
    }
    handleHttpOrHandshake(sock, buf);
}

void UlanziWsBridge::handleHttpOrHandshake(QTcpSocket *sock, const QByteArray &raw)
{
    const int headerEnd = raw.indexOf("\r\n\r\n");
    const QByteArray headerBlock = raw.left(headerEnd);
    const QByteArray body = raw.mid(headerEnd + 4);
    const QList<QByteArray> lines = headerBlock.split('\n');
    if (lines.isEmpty()) {
        sock->disconnectFromHost();
        return;
    }

    const QByteArray requestLine = lines.first().trimmed();
    QByteArray wsKey;
    int contentLength = 0;

    for (int i = 1; i < lines.size(); ++i) {
        const QByteArray line = lines[i].trimmed();
        const int colon = line.indexOf(':');
        if (colon <= 0) {
            continue;
        }
        const QByteArray key = line.left(colon).trimmed().toLower();
        const QByteArray val = line.mid(colon + 1).trimmed();
        if (key == "sec-websocket-key") {
            wsKey = val;
        } else if (key == "content-length") {
            contentLength = val.toInt();
        }
    }

    if (!wsKey.isEmpty()) {
        const QByteArray acceptSrc = wsKey + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
        const QByteArray acceptHash = QCryptographicHash::hash(acceptSrc, QCryptographicHash::Sha1).toBase64();
        QByteArray resp;
        resp.append("HTTP/1.1 101 Switching Protocols\r\n");
        resp.append("Upgrade: websocket\r\n");
        resp.append("Connection: Upgrade\r\n");
        resp.append("Sec-WebSocket-Accept: " + acceptHash + "\r\n\r\n");
        sock->write(resp);
        sock->flush();

        m_buffers[sock] = body;
        m_wsClients.append(sock);
        emit clientCountChanged(m_wsClients.size());

        sendWebSocketText(sock, m_latestStateJson);
        return;
    }

    if (body.size() < contentLength) {
        return; // Wait for rest of HTTP POST body
    }
    m_buffers[sock].clear();

    if (requestLine.startsWith("GET /api/status")) {
        sendHttpJson(sock, 200, m_latestStateJson.toUtf8());
        return;
    }

    if (requestLine.startsWith("POST /api/command")) {
        const QString cmdText = QString::fromUtf8(body.left(contentLength));
        emit commandReceived(cmdText);
        sendHttpJson(sock, 200, QByteArray("{\"ok\":true}"));
        return;
    }

    sendHttpJson(sock, 200, QByteArray("{\"service\":\"obs-dual-program\",\"ws\":true}"));
}

void UlanziWsBridge::handleWebSocketFrames(QTcpSocket *sock)
{
    QByteArray &buf = m_buffers[sock];
    while (buf.size() >= 2) {
        const uint8_t b0 = static_cast<uint8_t>(buf[0]);
        const uint8_t b1 = static_cast<uint8_t>(buf[1]);
        const uint8_t opcode = b0 & 0x0F;
        const bool masked = (b1 & 0x80) != 0;
        uint64_t payloadLen = b1 & 0x7F;
        int offset = 2;

        if (payloadLen == 126) {
            if (buf.size() < 4) return;
            payloadLen = (static_cast<uint8_t>(buf[2]) << 8) | static_cast<uint8_t>(buf[3]);
            offset = 4;
        } else if (payloadLen == 127) {
            if (buf.size() < 10) return;
            payloadLen = 0;
            for (int i = 0; i < 8; ++i) {
                payloadLen = (payloadLen << 8) | static_cast<uint8_t>(buf[2 + i]);
            }
            offset = 10;
        }

        const int maskBytes = masked ? 4 : 0;
        if (static_cast<uint64_t>(buf.size()) < static_cast<uint64_t>(offset + maskBytes) + payloadLen) {
            return;
        }

        QByteArray payload = buf.mid(offset + maskBytes, static_cast<int>(payloadLen));
        if (masked) {
            const uint8_t *mask = reinterpret_cast<const uint8_t *>(buf.constData() + offset);
            for (int i = 0; i < payload.size(); ++i) {
                payload[i] = static_cast<char>(static_cast<uint8_t>(payload[i]) ^ mask[i % 4]);
            }
        }
        buf.remove(0, offset + maskBytes + static_cast<int>(payloadLen));

        if (opcode == 0x8) {
            sock->disconnectFromHost();
            return;
        }
        if (opcode == 0x9) {
            // Ping -> Pong
            QByteArray pong;
            pong.append(static_cast<char>(0x8A));
            pong.append(static_cast<char>(0x00));
            sock->write(pong);
            continue;
        }
        if (opcode == 0x1 && !payload.isEmpty()) {
            emit commandReceived(QString::fromUtf8(payload));
        }
    }
}

void UlanziWsBridge::sendWebSocketText(QTcpSocket *sock, const QString &text)
{
    if (!sock || sock->state() != QAbstractSocket::ConnectedState) {
        return;
    }
    const QByteArray payload = text.toUtf8();
    QByteArray frame;
    frame.append(static_cast<char>(0x81)); // FIN + Text
    if (payload.size() < 126) {
        frame.append(static_cast<char>(payload.size()));
    } else if (payload.size() < 65536) {
        frame.append(static_cast<char>(126));
        frame.append(static_cast<char>((payload.size() >> 8) & 0xFF));
        frame.append(static_cast<char>(payload.size() & 0xFF));
    } else {
        frame.append(static_cast<char>(127));
        const uint64_t sz = static_cast<uint64_t>(payload.size());
        for (int i = 7; i >= 0; --i) {
            frame.append(static_cast<char>((sz >> (i * 8)) & 0xFF));
        }
    }
    frame.append(payload);
    sock->write(frame);
}

void UlanziWsBridge::sendHttpJson(QTcpSocket *sock, int statusCode, const QByteArray &jsonBody)
{
    QByteArray resp;
    resp.append(QStringLiteral("HTTP/1.1 %1 OK\r\n").arg(statusCode).toUtf8());
    resp.append("Content-Type: application/json; charset=utf-8\r\n");
    resp.append("Access-Control-Allow-Origin: *\r\n");
    resp.append(QStringLiteral("Content-Length: %1\r\n").arg(jsonBody.size()).toUtf8());
    resp.append("Connection: close\r\n\r\n");
    resp.append(jsonBody);
    sock->write(resp);
    sock->disconnectFromHost();
}

void UlanziWsBridge::broadcastStateJson(const QString &jsonState)
{
    m_latestStateJson = jsonState;
    for (QTcpSocket *sock : m_wsClients) {
        sendWebSocketText(sock, jsonState);
    }
}

} // namespace DualProgram
