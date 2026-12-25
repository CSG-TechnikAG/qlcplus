/*
  Q Light Controller Plus
  mmstream.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmstream.h"

#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>

namespace MusicMode
{

qint64 MessageStream::startMs() const
{
    return m_messages.isEmpty() ? 0 : m_messages.first().atMs;
}

qint64 MessageStream::endMs() const
{
    return m_messages.isEmpty() ? 0 : m_messages.last().atMs;
}

void MessageStream::append(QJsonObject message, const QString &sourceId, qint64 atMs)
{
    message.insert("atMs", double(atMs));
    m_messages << Entry{ atMs, sourceId, message };
}

bool MessageStream::save(const QString &path, QString *error) const
{
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly) == false)
    {
        if (error) *error = file.errorString();
        return false;
    }
    for (const Entry &e : m_messages)
    {
        QJsonObject o = e.message;
        // the connection the message came from
        if (o.contains("source") == false)
            o.insert("source", QJsonObject{ { "id", e.sourceId } });
        file.write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n');
    }
    if (file.commit())
        return true;
    if (error) *error = file.errorString();
    return false;
}

bool MessageStream::load(const QString &path, QString *error)
{
    m_messages.clear();
    m_next = 0;
    QFile file(path);
    if (file.open(QIODevice::ReadOnly) == false)
    {
        if (error) *error = file.errorString();
        return false;
    }
    int line = 0;
    qint64 last = 0;
    while (file.atEnd() == false)
    {
        line++;
        const QByteArray text = file.readLine().trimmed();
        if (text.isEmpty())
            continue;
        QJsonParseError parse;
        const QJsonObject o = QJsonDocument::fromJson(text, &parse).object();
        const qint64 at = qint64(o.value("atMs").toDouble(-1));
        if (o.isEmpty() || at < 0 || at < last)
        {
            if (error) *error = QStringLiteral("line %1: %2").arg(line).arg(o.isEmpty() ? parse.errorString()
                    : QStringLiteral("atMs is missing or goes back in time"));
            m_messages.clear();
            return false;
        }
        last = at;
        m_messages << Entry{ at, o.value("source").toObject().value("id").toString(), o };
    }
    return true;
}

int MessageStream::feed(SourceRegistry &registry, qint64 untilMs)
{
    int rejected = 0;
    for (; m_next < m_messages.size() && m_messages.at(m_next).atMs <= untilMs; m_next++)
    {
        const Entry &e = m_messages.at(m_next);
        if (registry.ingest(e.message, e.sourceId, e.atMs) == false)
            rejected++;
    }
    return rejected;
}

} // namespace MusicMode
