#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <cstdint>

namespace DualProgram {

struct ZipEntry {
    QString filename;
    QByteArray data;
};

namespace detail {

inline uint32_t crc32(const QByteArray &bytes)
{
    uint32_t crc = 0xFFFFFFFFu;
    const auto *ptr = reinterpret_cast<const uint8_t *>(bytes.constData());
    for (int i = 0; i < bytes.size(); ++i) {
        crc ^= ptr[i];
        for (int b = 0; b < 8; ++b) {
            const uint32_t mask = -(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

inline void appendU16(QByteArray &out, uint16_t v)
{
    out.append(static_cast<char>(v & 0xFF));
    out.append(static_cast<char>((v >> 8) & 0xFF));
}

inline void appendU32(QByteArray &out, uint32_t v)
{
    out.append(static_cast<char>(v & 0xFF));
    out.append(static_cast<char>((v >> 8) & 0xFF));
    out.append(static_cast<char>((v >> 16) & 0xFF));
    out.append(static_cast<char>((v >> 24) & 0xFF));
}

} // namespace detail

inline QByteArray buildUncompressedZip(const QList<ZipEntry> &entries)
{
    QByteArray body;
    QByteArray centralDir;

    struct Meta {
        QByteArray nameBytes;
        uint32_t crc;
        uint32_t size;
        uint32_t offset;
    };
    QList<Meta> metas;
    metas.reserve(entries.size());

    for (const auto &e : entries) {
        const QByteArray nameBytes = e.filename.toUtf8();
        const uint32_t crc = detail::crc32(e.data);
        const uint32_t size = static_cast<uint32_t>(e.data.size());
        const uint32_t offset = static_cast<uint32_t>(body.size());

        // Local file header
        detail::appendU32(body, 0x04034B50u);
        detail::appendU16(body, 20); // version needed
        detail::appendU16(body, 0x0800); // UTF-8
        detail::appendU16(body, 0); // compression: STORE
        detail::appendU16(body, 0); // mod time
        detail::appendU16(body, 0); // mod date
        detail::appendU32(body, crc);
        detail::appendU32(body, size);
        detail::appendU32(body, size);
        detail::appendU16(body, static_cast<uint16_t>(nameBytes.size()));
        detail::appendU16(body, 0); // extra len
        body.append(nameBytes);
        body.append(e.data);

        metas.push_back({nameBytes, crc, size, offset});
    }

    const uint32_t cdOffset = static_cast<uint32_t>(body.size());
    for (const auto &m : metas) {
        detail::appendU32(centralDir, 0x02014B50u);
        detail::appendU16(centralDir, 20); // version made by
        detail::appendU16(centralDir, 20); // version needed
        detail::appendU16(centralDir, 0x0800); // UTF-8
        detail::appendU16(centralDir, 0); // STORE
        detail::appendU16(centralDir, 0);
        detail::appendU16(centralDir, 0);
        detail::appendU32(centralDir, m.crc);
        detail::appendU32(centralDir, m.size);
        detail::appendU32(centralDir, m.size);
        detail::appendU16(centralDir, static_cast<uint16_t>(m.nameBytes.size()));
        detail::appendU16(centralDir, 0);
        detail::appendU16(centralDir, 0);
        detail::appendU16(centralDir, 0);
        detail::appendU16(centralDir, 0);
        detail::appendU32(centralDir, 0);
        detail::appendU32(centralDir, m.offset);
        centralDir.append(m.nameBytes);
    }

    const uint32_t cdSize = static_cast<uint32_t>(centralDir.size());
    body.append(centralDir);

    // End of central directory
    detail::appendU32(body, 0x06054B50u);
    detail::appendU16(body, 0);
    detail::appendU16(body, 0);
    detail::appendU16(body, static_cast<uint16_t>(metas.size()));
    detail::appendU16(body, static_cast<uint16_t>(metas.size()));
    detail::appendU32(body, cdSize);
    detail::appendU32(body, cdOffset);
    detail::appendU16(body, 0);

    return body;
}

// Ulanzi D200 firmware boundary bug mitigation:
// Ensure no byte at payload offset (1016 + 1024 * N) is 0x00 or 0x7C.
inline QByteArray buildUlanziD200SafeZip(const QList<ZipEntry> &entries)
{
    for (int padLen = 1; padLen <= 32; ++padLen) {
        QList<ZipEntry> candidate = entries;
        candidate.prepend({QStringLiteral("dummy.txt"), QByteArray(padLen, 'A')});
        QByteArray zip = buildUncompressedZip(candidate);

        bool collision = false;
        for (int pos = 1016; pos < zip.size(); pos += 1024) {
            const uint8_t b = static_cast<uint8_t>(zip.at(pos));
            if (b == 0x00 || b == 0x7C) {
                collision = true;
                break;
            }
        }
        if (!collision) {
            return zip;
        }
    }
    return buildUncompressedZip(entries);
}

} // namespace DualProgram
