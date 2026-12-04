#pragma once

#include <QColor>
#include <QImage>
#include <QList>
#include <QObject>
#include <QString>
#include <QThread>
#include <atomic>
#include <mutex>

namespace DualProgram {

struct UlanziKeyVisual {
    int keyIndex = 0;         // 0..13 (D200 14-key grid)
    QString title;
    QString subtitle;
    QColor borderColor = QColor(70, 75, 85);
    QColor fillColor = QColor(34, 37, 44);
    bool active = false;
};

class UlanziD200Hid : public QObject {
    Q_OBJECT

public:
    static constexpr uint16_t kVendorId = 0x2207;
    static constexpr uint16_t kProductId = 0x0019;
    static constexpr int kKeyCount = 14;

    explicit UlanziD200Hid(QObject *parent = nullptr);
    ~UlanziD200Hid() override;

    void start();
    void stop();

    bool isConnected() const { return m_connected.load(); }
    QString statusText() const;

    void setBrightness(int percent); // 0..100
    void updateKeyVisuals(const QList<UlanziKeyVisual> &keys);

    static QImage renderKeyImage(const UlanziKeyVisual &visual, int sizePx = 196);

signals:
    void connectionChanged(bool connected, const QString &status);
    void keyPressed(int keyIndex, bool pressed);

private:
    void workerLoop();
    bool tryOpenDevice();
    void closeDevice();
    bool sendPacket(uint16_t command, const QByteArray &payload);
    void handleInputReport(const uint8_t *data, size_t len);
    QString gridCoordForKey(int keyIndex) const;

    std::atomic<bool> m_running{false};
    std::atomic<bool> m_connected{false};
    void *m_handle = nullptr; // HANDLE on Windows
    QThread *m_workerThread = nullptr;
    mutable std::mutex m_ioMutex;
    QString m_statusText = QStringLiteral("Desconectado");
    int m_brightness = 85;
};

} // namespace DualProgram
