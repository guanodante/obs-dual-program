#include "ulanzi-d200-hid.h"
#include "zip-mini.h"

#include <QBuffer>
#include <QFont>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPen>

#ifdef _WIN32
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>
#endif

#include <algorithm>
#include <vector>

namespace DualProgram {

namespace {
constexpr uint16_t kCmdSetButtons = 0x0001;
constexpr uint16_t kCmdSetBrightness = 0x000A;
constexpr size_t kPacketSize = 1024;
} // namespace

UlanziD200Hid::UlanziD200Hid(QObject *parent)
    : QObject(parent)
{
}

UlanziD200Hid::~UlanziD200Hid()
{
    stop();
}

void UlanziD200Hid::start()
{
    if (m_running.exchange(true)) {
        return;
    }

    m_workerThread = QThread::create([this]() { workerLoop(); });
    m_workerThread->setObjectName(QStringLiteral("UlanziD200HidThread"));
    m_workerThread->start();
}

void UlanziD200Hid::stop()
{
    if (!m_running.exchange(false)) {
        return;
    }
    closeDevice();
    if (m_workerThread) {
        m_workerThread->wait(1500);
        delete m_workerThread;
        m_workerThread = nullptr;
    }
}

QString UlanziD200Hid::statusText() const
{
    std::lock_guard<std::mutex> lock(m_ioMutex);
    return m_statusText;
}

void UlanziD200Hid::workerLoop()
{
#ifdef _WIN32
    std::vector<uint8_t> readBuf(kPacketSize + 1, 0);

    while (m_running.load()) {
        if (!m_connected.load()) {
            if (tryOpenDevice()) {
                m_connected.store(true);
                {
                    std::lock_guard<std::mutex> lock(m_ioMutex);
                    m_statusText = QStringLiteral("Ulanzi D200 conectado (USB HID)");
                }
                emit connectionChanged(true, statusText());
                setBrightness(m_brightness);
            } else {
                QThread::msleep(1500);
                continue;
            }
        }

        HANDLE h = static_cast<HANDLE>(m_handle);
        if (!h || h == INVALID_HANDLE_VALUE) {
            m_connected.store(false);
            continue;
        }

        DWORD bytesRead = 0;
        OVERLAPPED ov = {};
        ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        BOOL ok = ReadFile(h, readBuf.data(), static_cast<DWORD>(readBuf.size()), &bytesRead, &ov);
        if (!ok && GetLastError() == ERROR_IO_PENDING) {
            DWORD wait = WaitForSingleObject(ov.hEvent, 250);
            if (wait == WAIT_OBJECT_0) {
                ok = GetOverlappedResult(h, &ov, &bytesRead, FALSE);
            } else {
                CancelIo(h);
                CloseHandle(ov.hEvent);
                continue;
            }
        }
        CloseHandle(ov.hEvent);

        if (!ok) {
            closeDevice();
            m_connected.store(false);
            {
                std::lock_guard<std::mutex> lock(m_ioMutex);
                m_statusText = QStringLiteral("Ulanzi D200 desconectado");
            }
            emit connectionChanged(false, statusText());
            QThread::msleep(800);
            continue;
        }

        if (bytesRead > 0) {
            handleInputReport(readBuf.data(), static_cast<size_t>(bytesRead));
        }
    }
#else
    while (m_running.load()) {
        QThread::msleep(1000);
    }
#endif
}

bool UlanziD200Hid::tryOpenDevice()
{
#ifdef _WIN32
    GUID hidGuid;
    HidD_GetHidGuid(&hidGuid);

    HDEVINFO devInfo = SetupDiGetClassDevsW(&hidGuid, nullptr, nullptr,
                                            DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devInfo == INVALID_HANDLE_VALUE) {
        return false;
    }

    SP_DEVICE_INTERFACE_DATA ifaceData = {};
    ifaceData.cbSize = sizeof(ifaceData);

    bool opened = false;
    for (DWORD idx = 0; SetupDiEnumDeviceInterfaces(devInfo, nullptr, &hidGuid, idx, &ifaceData); ++idx) {
        DWORD requiredSize = 0;
        SetupDiGetDeviceInterfaceDetailW(devInfo, &ifaceData, nullptr, 0, &requiredSize, nullptr);
        if (requiredSize == 0) {
            continue;
        }

        std::vector<uint8_t> detailBuf(requiredSize, 0);
        auto *detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W *>(detailBuf.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);

        if (!SetupDiGetDeviceInterfaceDetailW(devInfo, &ifaceData, detail, requiredSize, nullptr, nullptr)) {
            continue;
        }

        HANDLE h = CreateFileW(detail->DevicePath,
                               GENERIC_READ | GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr,
                               OPEN_EXISTING,
                               FILE_FLAG_OVERLAPPED,
                               nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            continue;
        }

        HIDD_ATTRIBUTES attrs = {};
        attrs.Size = sizeof(attrs);
        if (HidD_GetAttributes(h, &attrs) &&
            attrs.VendorID == kVendorId &&
            attrs.ProductID == kProductId) {
            PHIDP_PREPARSED_DATA preparsed = nullptr;
            HIDP_CAPS caps = {};
            if (HidD_GetPreparsedData(h, &preparsed)) {
                if (HidP_GetCaps(preparsed, &caps) == HIDP_STATUS_SUCCESS) {
                    // Select the vendor HID interface carrying 1024-byte reports (not keyboard/mouse)
                    if (caps.UsagePage >= 0xFF00 || caps.OutputReportByteLength >= 1024) {
                        std::lock_guard<std::mutex> lock(m_ioMutex);
                        m_handle = h;
                        opened = true;
                        HidD_FreePreparsedData(preparsed);
                        break;
                    }
                }
                HidD_FreePreparsedData(preparsed);
            }
        }
        CloseHandle(h);
    }

    SetupDiDestroyDeviceInfoList(devInfo);
    if (!opened) {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        m_statusText = QStringLiteral("Buscando Ulanzi D200 (USB HID) — Puente WS activo");
    }
    return opened;
#else
    return false;
#endif
}

void UlanziD200Hid::closeDevice()
{
#ifdef _WIN32
    std::lock_guard<std::mutex> lock(m_ioMutex);
    if (m_handle && m_handle != INVALID_HANDLE_VALUE) {
        CloseHandle(static_cast<HANDLE>(m_handle));
        m_handle = nullptr;
    }
#endif
}

bool UlanziD200Hid::sendPacket(uint16_t command, const QByteArray &payload)
{
#ifdef _WIN32
    std::lock_guard<std::mutex> lock(m_ioMutex);
    HANDLE h = static_cast<HANDLE>(m_handle);
    if (!h || h == INVALID_HANDLE_VALUE || !m_connected.load()) {
        return false;
    }

    // Build header + payload stream:
    // [0x7C, 0x7C, cmd_lo, cmd_hi, len_0, len_1, len_2, len_3] + payload
    QByteArray stream;
    stream.reserve(8 + payload.size());
    stream.append(static_cast<char>(0x7C));
    stream.append(static_cast<char>(0x7C));
    stream.append(static_cast<char>(command & 0xFF));
    stream.append(static_cast<char>((command >> 8) & 0xFF));
    const uint32_t len = static_cast<uint32_t>(payload.size());
    stream.append(static_cast<char>(len & 0xFF));
    stream.append(static_cast<char>((len >> 8) & 0xFF));
    stream.append(static_cast<char>((len >> 16) & 0xFF));
    stream.append(static_cast<char>((len >> 24) & 0xFF));
    stream.append(payload);

    int offset = 0;
    while (offset < stream.size()) {
        // Windows HID WriteFile expects Report ID byte (0x00) + 1024-byte report
        std::vector<uint8_t> report(kPacketSize + 1, 0);
        report[0] = 0x00;
        const int chunk = std::min<int>(static_cast<int>(kPacketSize), stream.size() - offset);
        memcpy(report.data() + 1, stream.constData() + offset, static_cast<size_t>(chunk));

        DWORD written = 0;
        OVERLAPPED ov = {};
        ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        BOOL ok = WriteFile(h, report.data(), static_cast<DWORD>(report.size()), &written, &ov);
        if (!ok && GetLastError() == ERROR_IO_PENDING) {
            if (WaitForSingleObject(ov.hEvent, 500) == WAIT_OBJECT_0) {
                ok = GetOverlappedResult(h, &ov, &written, FALSE);
            } else {
                CancelIo(h);
                ok = FALSE;
            }
        }
        CloseHandle(ov.hEvent);
        if (!ok) {
            return false;
        }
        offset += chunk;
    }
    return true;
#else
    Q_UNUSED(command);
    Q_UNUSED(payload);
    return false;
#endif
}

void UlanziD200Hid::handleInputReport(const uint8_t *data, size_t len)
{
    if (!data || len < 10) {
        return;
    }
    // Strip optional Report ID 0x00 at byte 0
    size_t off = (data[0] == 0x00 && len > 10 && data[1] == 0x7C && data[2] == 0x7C) ? 1 : 0;
    if (len < off + 10) {
        return;
    }
    if (data[off] == 0x7C && data[off + 1] == 0x7C) {
        const uint16_t cmd = static_cast<uint16_t>(data[off + 2]) |
                             (static_cast<uint16_t>(data[off + 3]) << 8);
        // Key event report (cmd == 0x0001): payload bytes contain pressed/key index
        if (cmd == 0x0001 && len >= off + 12) {
            const uint8_t keyIdx = data[off + 8];
            const bool pressed = (data[off + 9] != 0) || (data[off + 11] != 0);
            if (keyIdx < kKeyCount) {
                emit keyPressed(static_cast<int>(keyIdx), pressed);
            }
        }
    }
}

void UlanziD200Hid::setBrightness(int percent)
{
    m_brightness = std::clamp(percent, 0, 100);
    if (!m_connected.load()) {
        return;
    }
    const QByteArray payload = QByteArray::number(m_brightness);
    sendPacket(kCmdSetBrightness, payload);
}

QString UlanziD200Hid::gridCoordForKey(int keyIndex) const
{
    // D200 hardware grid: 5 columns x 3 rows (indices 0..13; slot 13 is bottom-right status/key)
    const int col = keyIndex % 5;
    const int row = keyIndex / 5;
    return QStringLiteral("%1_%2").arg(col).arg(row);
}

QImage UlanziD200Hid::renderKeyImage(const UlanziKeyVisual &visual, int sizePx)
{
    QImage img(sizePx, sizePx, QImage::Format_RGBA8888);
    img.fill(Qt::transparent);

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    const QRectF rect(4, 4, sizePx - 8, sizePx - 8);
    p.setBrush(visual.fillColor);
    p.setPen(QPen(visual.borderColor, visual.active ? 8.0 : 3.5));
    p.drawRoundedRect(rect, 18, 18);

    // Subtle top bar indicator
    if (visual.active) {
        p.setBrush(visual.borderColor);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(20, 14, sizePx - 40, 10), 5, 5);
    }

    p.setPen(QColor(242, 244, 248));
    QFont titleFont(QStringLiteral("Segoe UI"), 17, QFont::Bold);
    p.setFont(titleFont);
    p.drawText(QRectF(14, 34, sizePx - 28, sizePx - 80),
               Qt::AlignCenter | Qt::TextWordWrap,
               visual.title);

    if (!visual.subtitle.isEmpty()) {
        p.setPen(QColor(180, 190, 205));
        QFont subFont(QStringLiteral("Segoe UI"), 12, QFont::Normal);
        p.setFont(subFont);
        p.drawText(QRectF(14, sizePx - 46, sizePx - 28, 30),
                   Qt::AlignCenter,
                   visual.subtitle);
    }

    p.end();
    return img;
}

void UlanziD200Hid::updateKeyVisuals(const QList<UlanziKeyVisual> &keys)
{
    if (!m_connected.load()) {
        return;
    }

    QList<ZipEntry> entries;
    QJsonObject manifest;

    for (const auto &k : keys) {
        if (k.keyIndex < 0 || k.keyIndex >= kKeyCount) {
            continue;
        }
        const QString coord = gridCoordForKey(k.keyIndex);
        const QString iconName = QStringLiteral("key_%1.png").arg(k.keyIndex);

        QImage img = renderKeyImage(k, 196);
        QByteArray pngBytes;
        QBuffer buf(&pngBytes);
        buf.open(QIODevice::WriteOnly);
        img.save(&buf, "PNG");

        entries.append({iconName, pngBytes});

        QJsonObject viewParam;
        viewParam[QStringLiteral("Icon")] = iconName;
        viewParam[QStringLiteral("Text")] = k.title;
        QJsonObject cellObj;
        cellObj[QStringLiteral("ViewParam")] = QJsonArray{viewParam};
        manifest[coord] = cellObj;
    }

    const QByteArray manifestBytes = QJsonDocument(manifest).toJson(QJsonDocument::Compact);
    entries.prepend({QStringLiteral("manifest.json"), manifestBytes});

    const QByteArray zipBytes = buildUlanziD200SafeZip(entries);
    sendPacket(kCmdSetButtons, zipBytes);
}

} // namespace DualProgram
