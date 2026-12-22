/*
  Q Light Controller Plus
  mmzip.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QFile>
#include <QSaveFile>

#include "mmzip.h"

namespace MusicMode
{

/*****************************************************************************
 * CRC-32
 *****************************************************************************/

static const quint32 *crcTable()
{
    static quint32 table[256];
    static bool ready = false;
    if (ready == false)
    {
        for (quint32 i = 0; i < 256; i++)
        {
            quint32 c = i;
            for (int k = 0; k < 8; k++)
                c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        ready = true;
    }
    return table;
}

quint32 crc32(const QByteArray &data, quint32 crc)
{
    const quint32 *t = crcTable();
    crc = ~crc;
    const uchar *p = reinterpret_cast<const uchar *>(data.constData());
    for (qsizetype i = 0; i < data.size(); i++)
        crc = t[(crc ^ p[i]) & 0xff] ^ (crc >> 8);
    return ~crc;
}

/*****************************************************************************
 * Inflate (RFC 1951), canonical Huffman decoding as in zlib's puff
 *****************************************************************************/

namespace
{

const int kMaxBits = 15;

struct Huffman
{
    quint16 count[kMaxBits + 1];
    quint16 symbol[288];
};

struct BitReader
{
    const uchar *p;
    const uchar *end;
    quint32 buf;
    int cnt;
    bool err;

    int bits(int n)
    {
        while (cnt < n)
        {
            if (p >= end)
            {
                err = true;
                return 0;
            }
            buf |= quint32(*p++) << cnt;
            cnt += 8;
        }
        const int v = int(buf & ((1u << n) - 1));
        buf >>= n;
        cnt -= n;
        return v;
    }
};

/** Build a decoding table; returns false if the code is over-subscribed. */
bool buildHuffman(Huffman &h, const quint8 *lengths, int n)
{
    for (int i = 0; i <= kMaxBits; i++)
        h.count[i] = 0;
    for (int i = 0; i < n; i++)
        h.count[lengths[i]]++;
    if (h.count[0] == n)
        return true;    // no codes: decoding will fail if used
    int left = 1;
    for (int len = 1; len <= kMaxBits; len++)
    {
        left <<= 1;
        left -= h.count[len];
        if (left < 0)
            return false;
    }
    quint16 offs[kMaxBits + 1];
    offs[1] = 0;
    for (int len = 1; len < kMaxBits; len++)
        offs[len + 1] = offs[len] + h.count[len];
    for (int i = 0; i < n; i++)
    {
        if (lengths[i] != 0)
            h.symbol[offs[lengths[i]]++] = quint16(i);
    }
    return true;
}

int decodeSymbol(BitReader &br, const Huffman &h)
{
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= kMaxBits; len++)
    {
        code |= br.bits(1);
        if (br.err)
            return -1;
        const int count = h.count[len];
        if (code < first + count)
            return h.symbol[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return -1;
}

const quint16 kLenBase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                               35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
const quint8 kLenExtra[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                               3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
const quint16 kDistBase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
                                257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
                                8193, 12289, 16385, 24577 };
const quint8 kDistExtra[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
                                7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

bool inflateCodes(BitReader &br, QByteArray &out, const Huffman &lencode, const Huffman &distcode)
{
    for (;;)
    {
        int sym = decodeSymbol(br, lencode);
        if (sym < 0)
            return false;
        if (sym < 256)
        {
            out.append(char(sym));
            continue;
        }
        if (sym == 256)
            return true;
        sym -= 257;
        if (sym >= 29)
            return false;
        const int len = kLenBase[sym] + br.bits(kLenExtra[sym]);
        const int dsym = decodeSymbol(br, distcode);
        if (dsym < 0 || dsym >= 30)
            return false;
        const int dist = kDistBase[dsym] + br.bits(kDistExtra[dsym]);
        if (br.err || dist > out.size())
            return false;
        qsizetype from = out.size() - dist;
        for (int i = 0; i < len; i++)
            out.append(out.at(from + i));
    }
}

} // namespace

bool inflateRaw(const QByteArray &input, QByteArray &output, qint64 expectedSize)
{
    output.clear();
    if (expectedSize > 0)
        output.reserve(qsizetype(expectedSize));
    BitReader br;
    br.p = reinterpret_cast<const uchar *>(input.constData());
    br.end = br.p + input.size();
    br.buf = 0;
    br.cnt = 0;
    br.err = false;

    int last = 0;
    do
    {
        last = br.bits(1);
        const int type = br.bits(2);
        if (br.err)
            return false;
        if (type == 0)
        {
            // stored block: skip to the byte boundary
            br.buf = 0;
            br.cnt = 0;
            if (br.end - br.p < 4)
                return false;
            const int len = br.p[0] | (br.p[1] << 8);
            const int nlen = br.p[2] | (br.p[3] << 8);
            br.p += 4;
            if (len != (~nlen & 0xffff) || br.end - br.p < len)
                return false;
            output.append(reinterpret_cast<const char *>(br.p), len);
            br.p += len;
        }
        else if (type == 1)
        {
            static Huffman fixedLen, fixedDist;
            static bool ready = false;
            if (ready == false)
            {
                quint8 lengths[288];
                int i = 0;
                for (; i < 144; i++) lengths[i] = 8;
                for (; i < 256; i++) lengths[i] = 9;
                for (; i < 280; i++) lengths[i] = 7;
                for (; i < 288; i++) lengths[i] = 8;
                buildHuffman(fixedLen, lengths, 288);
                for (i = 0; i < 30; i++) lengths[i] = 5;
                buildHuffman(fixedDist, lengths, 30);
                ready = true;
            }
            if (inflateCodes(br, output, fixedLen, fixedDist) == false)
                return false;
        }
        else if (type == 2)
        {
            static const quint8 order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4,
                                              12, 3, 13, 2, 14, 1, 15 };
            const int nlen = br.bits(5) + 257;
            const int ndist = br.bits(5) + 1;
            const int ncode = br.bits(4) + 4;
            if (br.err || nlen > 286 || ndist > 30)
                return false;
            quint8 lengths[320];
            for (int i = 0; i < 19; i++)
                lengths[order[i]] = i < ncode ? quint8(br.bits(3)) : 0;
            Huffman lencode, distcode;
            if (br.err || buildHuffman(lencode, lengths, 19) == false)
                return false;
            int index = 0;
            while (index < nlen + ndist)
            {
                int sym = decodeSymbol(br, lencode);
                if (sym < 0)
                    return false;
                if (sym < 16)
                {
                    lengths[index++] = quint8(sym);
                    continue;
                }
                int len = 0;
                int rep = 0;
                if (sym == 16)
                {
                    if (index == 0)
                        return false;
                    len = lengths[index - 1];
                    rep = 3 + br.bits(2);
                }
                else if (sym == 17)
                    rep = 3 + br.bits(3);
                else
                    rep = 11 + br.bits(7);
                if (br.err || index + rep > nlen + ndist)
                    return false;
                while (rep--)
                    lengths[index++] = quint8(len);
            }
            if (lengths[256] == 0)
                return false;
            if (buildHuffman(lencode, lengths, nlen) == false
                    || buildHuffman(distcode, lengths + nlen, ndist) == false)
                return false;
            if (inflateCodes(br, output, lencode, distcode) == false)
                return false;
        }
        else
            return false;
    } while (last == 0);
    return br.err == false;
}

/*****************************************************************************
 * ZipArchive
 *****************************************************************************/

static quint16 le16(const uchar *p) { return quint16(p[0] | (p[1] << 8)); }
static quint32 le32(const uchar *p)
{
    return quint32(p[0]) | (quint32(p[1]) << 8) | (quint32(p[2]) << 16) | (quint32(p[3]) << 24);
}

bool ZipArchive::open(const QString &path, QString *error)
{
    m_path.clear();
    m_entries.clear();
    m_order.clear();

    QFile f(path);
    if (f.open(QIODevice::ReadOnly) == false)
    {
        if (error) *error = QStringLiteral("cannot open %1").arg(path);
        return false;
    }
    const qint64 size = f.size();
    if (size < 22)
    {
        if (error) *error = QStringLiteral("not a ZIP archive");
        return false;
    }
    // end of central directory record: last 22 bytes + up to 64 KB comment
    const qint64 tail = qMin<qint64>(size, 22 + 65535);
    f.seek(size - tail);
    const QByteArray t = f.read(tail);
    const uchar *tp = reinterpret_cast<const uchar *>(t.constData());
    qint64 eocd = -1;
    for (qint64 i = t.size() - 22; i >= 0; i--)
    {
        if (le32(tp + i) == 0x06054b50u)
        {
            eocd = i;
            break;
        }
    }
    if (eocd < 0)
    {
        if (error) *error = QStringLiteral("not a ZIP archive (no central directory)");
        return false;
    }
    const quint16 count = le16(tp + eocd + 10);
    const quint32 cdSize = le32(tp + eocd + 12);
    const quint32 cdOffset = le32(tp + eocd + 16);
    if (count == 0xffff || cdSize == 0xffffffffu || cdOffset == 0xffffffffu)
    {
        if (error) *error = QStringLiteral("ZIP64 archives are not supported");
        return false;
    }
    if (qint64(cdOffset) + cdSize > size)
    {
        if (error) *error = QStringLiteral("damaged ZIP archive");
        return false;
    }
    f.seek(cdOffset);
    const QByteArray cd = f.read(cdSize);
    const uchar *p = reinterpret_cast<const uchar *>(cd.constData());
    const uchar *end = p + cd.size();
    for (int i = 0; i < count; i++)
    {
        if (end - p < 46 || le32(p) != 0x02014b50u)
        {
            if (error) *error = QStringLiteral("damaged ZIP central directory");
            return false;
        }
        Entry e;
        const quint16 flags = le16(p + 8);
        e.method = le16(p + 10);
        e.crc = le32(p + 16);
        e.compressedSize = le32(p + 20);
        e.size = le32(p + 24);
        const int nameLen = le16(p + 28);
        const int extraLen = le16(p + 30);
        const int commentLen = le16(p + 32);
        e.localOffset = le32(p + 42);
        if (end - p < 46 + nameLen + extraLen + commentLen)
        {
            if (error) *error = QStringLiteral("damaged ZIP central directory");
            return false;
        }
        const QByteArray raw(reinterpret_cast<const char *>(p + 46), nameLen);
        e.name = (flags & 0x0800) ? QString::fromUtf8(raw) : QString::fromLatin1(raw);
        e.name.replace(QLatin1Char('\\'), QLatin1Char('/'));
        p += 46 + nameLen + extraLen + commentLen;
        if (e.name.endsWith(QLatin1Char('/')))
            continue;   // folder entry
        if (flags & 0x0001)
            continue;   // encrypted: not readable
        if (m_entries.contains(e.name) == false)
            m_order.append(e.name);
        m_entries.insert(e.name, e);
    }
    m_path = path;
    return true;
}

const ZipArchive::Entry *ZipArchive::entry(const QString &name) const
{
    QHash<QString, Entry>::const_iterator it = m_entries.constFind(name);
    return it == m_entries.constEnd() ? NULL : &it.value();
}

QString ZipArchive::rootOf(const QString &file) const
{
    QString best;
    int bestDepth = 1 << 30;
    for (const QString &n : m_order)
    {
        if (n == file || n.endsWith(QLatin1Char('/') + file))
        {
            const QString prefix = n.left(n.size() - file.size());
            const int depth = int(prefix.count(QLatin1Char('/')));
            if (depth < bestDepth)
            {
                best = prefix;
                bestDepth = depth;
            }
        }
    }
    return best;
}

qint64 ZipArchive::dataOffset(const QString &name, QString *error) const
{
    const Entry *e = entry(name);
    if (e == NULL)
    {
        if (error) *error = QStringLiteral("%1 not found in archive").arg(name);
        return -1;
    }
    QFile f(m_path);
    if (f.open(QIODevice::ReadOnly) == false || f.seek(e->localOffset) == false)
    {
        if (error) *error = QStringLiteral("cannot read %1").arg(m_path);
        return -1;
    }
    const QByteArray h = f.read(30);
    const uchar *hp = reinterpret_cast<const uchar *>(h.constData());
    if (h.size() < 30 || le32(hp) != 0x04034b50u)
    {
        if (error) *error = QStringLiteral("damaged ZIP entry %1").arg(name);
        return -1;
    }
    return e->localOffset + 30 + le16(hp + 26) + le16(hp + 28);
}

QByteArray ZipArchive::read(const QString &name, QString *error) const
{
    const Entry *e = entry(name);
    const qint64 off = dataOffset(name, error);
    if (e == NULL || off < 0)
        return QByteArray();
    if (e->size > 512LL * 1024 * 1024)
    {
        if (error) *error = QStringLiteral("%1 is too large to read into memory").arg(name);
        return QByteArray();
    }
    QFile f(m_path);
    if (f.open(QIODevice::ReadOnly) == false || f.seek(off) == false)
    {
        if (error) *error = QStringLiteral("cannot read %1").arg(m_path);
        return QByteArray();
    }
    const QByteArray raw = f.read(e->compressedSize);
    if (raw.size() != e->compressedSize)
    {
        if (error) *error = QStringLiteral("truncated ZIP entry %1").arg(name);
        return QByteArray();
    }
    QByteArray out;
    if (e->method == 0)
        out = raw;
    else if (e->method == 8)
    {
        if (inflateRaw(raw, out, e->size) == false)
        {
            if (error) *error = QStringLiteral("cannot decompress %1").arg(name);
            return QByteArray();
        }
    }
    else
    {
        if (error) *error = QStringLiteral("unsupported compression in %1").arg(name);
        return QByteArray();
    }
    if (out.size() != e->size || crc32(out) != e->crc)
    {
        if (error) *error = QStringLiteral("checksum error in %1").arg(name);
        return QByteArray();
    }
    return out;
}

bool ZipArchive::extract(const QString &name, const QString &targetPath, QString *error) const
{
    const Entry *e = entry(name);
    if (e == NULL)
    {
        if (error) *error = QStringLiteral("%1 not found in archive").arg(name);
        return false;
    }
    QSaveFile out(targetPath);
    if (out.open(QIODevice::WriteOnly) == false)
    {
        if (error) *error = QStringLiteral("cannot write %1").arg(targetPath);
        return false;
    }
    if (e->method == 0)
    {
        const qint64 off = dataOffset(name, error);
        QFile f(m_path);
        if (off < 0 || f.open(QIODevice::ReadOnly) == false || f.seek(off) == false)
            return false;
        qint64 left = e->size;
        quint32 crc = 0;
        while (left > 0)
        {
            const QByteArray chunk = f.read(qMin<qint64>(left, 4 * 1024 * 1024));
            if (chunk.isEmpty())
            {
                if (error) *error = QStringLiteral("truncated ZIP entry %1").arg(name);
                return false;
            }
            crc = crc32(chunk, crc);
            out.write(chunk);
            left -= chunk.size();
        }
        if (crc != e->crc)
        {
            if (error) *error = QStringLiteral("checksum error in %1").arg(name);
            return false;
        }
    }
    else
    {
        const QByteArray data = read(name, error);
        if (data.isEmpty() && e->size > 0)
            return false;
        out.write(data);
    }
    if (out.commit() == false)
    {
        if (error) *error = QStringLiteral("cannot write %1").arg(targetPath);
        return false;
    }
    return true;
}

} // namespace MusicMode
