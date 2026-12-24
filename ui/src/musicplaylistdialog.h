/*
  Q Light Controller Plus
  musicplaylistdialog.h

  Playlist window for imported Stem Mixer packages: add songs and folders,
  order them, play the planned show and watch what Music Mode does.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef MUSICPLAYLISTDIALOG_H
#define MUSICPLAYLISTDIALOG_H

#include <QDialog>
#include <QPointer>

class MusicPlaylistView;
class QPushButton;
class QToolButton;
class QSlider;
class QLabel;
class QDoubleSpinBox;
class QSpinBox;
class QComboBox;
class QPlainTextEdit;
class QTimer;

class MusicPlaylistDialog final : public QDialog
{
    Q_OBJECT
    Q_DISABLE_COPY(MusicPlaylistDialog)

public:
    explicit MusicPlaylistDialog(QWidget *parent = NULL);
    ~MusicPlaylistDialog();

    /** One shared window (created on demand). */
    static void showPlaylist(QWidget *parent);

private slots:
    void slotRefreshTransport();
    void slotAddFiles();
    void slotAddFolder();
    void slotRemove();
    void slotUp();
    void slotDown();
    void slotReload();
    void slotPlayPause();
    void slotSelectionChanged();
    void slotError(const QString &message);

private:
    int selectedRow() const;
    void showReport(const QString &text);
    void refreshIssue();

    MusicPlaylistView *m_list;
    QLabel *m_addLabel;
    QToolButton *m_prevButton;
    QToolButton *m_playButton;
    QToolButton *m_stopButton;
    QToolButton *m_nextButton;
    QSlider *m_seek;
    bool m_seeking;
    QLabel *m_timeLabel;
    QLabel *m_showLabel;
    QLabel *m_issueLabel;
    QPushButton *m_startButton;
    QDoubleSpinBox *m_crossfade;
    QSpinBox *m_latency;
    QSlider *m_volume;
    QComboBox *m_device;
    QPlainTextEdit *m_details;
    QTimer *m_timer;
    QString m_lastDir;

    static QPointer<MusicPlaylistDialog> s_dialog;
};

#endif
