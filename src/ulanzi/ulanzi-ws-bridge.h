#pragma once

#include <QList>
#include <QMap>
#include <QObject>
#include <QString>
#include <QTcpServer>
#include <QTcpSocket>

namespace DualProgram {

class UlanziWsBridge : public QObject {
    Q_OBJECT

public:
    explicit UlanziWsBridge(QObject *parent = nullptr);
    ~UlanziWsBridge() override;

    bool start(quint16 port = 4456);
    void stop();

    bool isListening() const;
    quint16 port() const { return m_port; }
    int connectedClients() const { return m_wsClients.size(); }

    void broadcastStateJson(const QString &jsonState);
    void setLatestStateJson(const QString &jsonState) { m_latestStateJson = jsonState; }

signals:
    void commandReceived(const QString &jsonCommand);
    void clientCountChanged(int count);

private slots:
    void onNewConnection();
    void onSocketReadyRead();
    void onSocketDisconnected();

private:
    void handleHttpOrHandshake(QTcpSocket *sock, const QByteArray &raw);
    void handleWebSocketFrames(QTcpSocket *sock);
    void sendWebSocketText(QTcpSocket *sock, const QString &text);
    void sendHttpJson(QTcpSocket *sock, int statusCode, const QByteArray &jsonBody);

    QTcpServer *m_server = nullptr;
    quint16 m_port = 4456;
    QList<QTcpSocket *> m_wsClients;
    QMap<QTcpSocket *, QByteArray> m_buffers;
    QString m_latestStateJson = QStringLiteral("{}");
};

} // namespace DualProgram
