/*
  Q Light Controller Plus
  mmstream.h

  A recording of Music Data API messages: one JSON message per line, each
  with "atMs". Played back it gives the same input again, frame by frame.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMSTREAM_H
#define MMSTREAM_H

#include <QJsonObject>
#include <QList>
#include <QString>

#include "mmsources.h"

namespace MusicMode
{

class MessageStream
{
public:
    MessageStream() : m_next(0) { }

    bool isEmpty() const { return m_messages.isEmpty(); }
    int count() const { return m_messages.size(); }
    /** Time of the first and the last message. */
    qint64 startMs() const;
    qint64 endMs() const;

    /** Messages have to be appended in the order of their time. */
    void append(QJsonObject message, const QString &sourceId, qint64 atMs);
    bool save(const QString &path, QString *error = NULL) const;
    bool load(const QString &path, QString *error = NULL);

    void rewind() { m_next = 0; }
    /** Hand everything up to \a untilMs to the registry. Returns the number of
     *  messages it did not accept. */
    int feed(SourceRegistry &registry, qint64 untilMs);
    bool atEnd() const { return m_next >= m_messages.size(); }

private:
    struct Entry
    {
        qint64 atMs;
        QString sourceId;
        QJsonObject message;
    };
    QList<Entry> m_messages;
    int m_next;
};

} // namespace MusicMode

#endif // MMSTREAM_H
