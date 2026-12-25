/*
  Q Light Controller Plus
  musicplaylistview.h

  The songs of the playlist: drag and drop, right click, search. Used by the
  playlist window (all columns) and by the small one for the running show.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef MUSICPLAYLISTVIEW_H
#define MUSICPLAYLISTVIEW_H

#include <QTreeWidget>

class MusicPlaylistView final : public QTreeWidget
{
    Q_OBJECT
    Q_DISABLE_COPY(MusicPlaylistView)

public:
    enum Column { ColIndex, ColTitle, ColArtist, ColBpm, ColKey, ColDuration, ColAnalysis, ColCount };

    /** \a compact: number, title, artist and length only. */
    explicit MusicPlaylistView(bool compact, QWidget *parent = NULL);

    /** Song of the selected line, -1 = none. */
    int selectedSong() const;
    void selectSong(int index);
    /** Show only songs that contain all of these words (title, artist, album, key, BPM). */
    void setFilter(const QString &text);
    /** Songs that match the filter now. */
    int visibleSongs() const;

    /** Put the song \a from in front of the song \a before (count() = at the end). */
    void moveSong(int from, int before);
    /** The right click menu of a song. */
    QMenu *createMenu(int index);

    static QString formatTime(double sec);

public slots:
    void refresh();

signals:
    /** Something worth telling, e.g. "plays next". */
    void message(const QString &text);

protected:
    void dropEvent(QDropEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    void applyFilter();
    void removeSong(int index);

    bool m_compact;
    QString m_filter;
};

#endif
