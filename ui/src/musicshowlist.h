/*
  Q Light Controller Plus
  musicshowlist.h

  The small playlist window for the running show: what plays now, what comes
  next, search, and changing the order while the music goes on.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef MUSICSHOWLIST_H
#define MUSICSHOWLIST_H

#include <QDialog>
#include <QPointer>

class MusicPlaylistView;
class QLineEdit;
class QLabel;
class QTimer;

class MusicShowList final : public QDialog
{
    Q_OBJECT
    Q_DISABLE_COPY(MusicShowList)

public:
    explicit MusicShowList(QWidget *parent = NULL);
    ~MusicShowList();

    /** One shared window: shows it, or closes it when it is open. */
    static void toggle(QWidget *parent);
    static bool isOpen();

private slots:
    void slotRefresh();
    void slotMessage(const QString &text);

private:
    QLabel *m_nowLabel;
    QLabel *m_nextLabel;
    QLineEdit *m_search;
    MusicPlaylistView *m_view;
    QLabel *m_infoLabel;
    QTimer *m_timer;
    QTimer *m_messageTimer;

    static QPointer<MusicShowList> s_window;
};

#endif
