/*
  Q Light Controller Plus
  mmzip.h

  Minimal read-only ZIP access for Stem Mixer packages (.smpkg): central
  directory, STORED and DEFLATED entries, CRC check. No ZIP64, no encryption
  (the package format does not use them).

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef MMZIP_H
#define MMZIP_H

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QHash>

namespace MusicMode
{

/** Raw DEFLATE (RFC 1951) decoder. Returns false on corrupt data. */
bool inflateRaw(const QByteArray &input, QByteArray &output, qint64 expectedSize = -1);

/** CRC-32 (IEEE, as used by ZIP). */
quint32 crc32(const QByteArray &data, quint32 crc = 0);

class ZipArchive
{
public:
    struct Entry
    {
        Entry() : method(0), crc(0), compressedSize(0), size(0), localOffset(0) { }
        QString name;
        int method;             //!< 0 stored, 8 deflated
        quint32 crc;
        qint64 compressedSize;
        qint64 size;
        qint64 localOffset;
    };

    bool open(const QString &path, QString *error = NULL);
    bool isOpen() const { return m_path.isEmpty() == false; }
    QString path() const { return m_path; }

    QStringList entryNames() const { return m_order; }
    bool contains(const QString &name) const { return m_entries.contains(name); }
    const Entry *entry(const QString &name) const;

    /** The shallowest folder prefix that holds `file` ("" or "Song/"),
     *  for archives whose content sits inside one top-level folder. */
    QString rootOf(const QString &file) const;

    /** Read and decompress an entry (CRC verified). */
    QByteArray read(const QString &name, QString *error = NULL) const;

    /** File offset of the raw data of a STORED entry (for streaming or
     *  copying large audio without decompression). -1 on error. */
    qint64 dataOffset(const QString &name, QString *error = NULL) const;

    /** Copy an entry to a file (STORED entries are copied in chunks). */
    bool extract(const QString &name, const QString &targetPath, QString *error = NULL) const;

private:
    QString m_path;
    QHash<QString, Entry> m_entries;
    QStringList m_order;
};

} // namespace MusicMode

#endif
