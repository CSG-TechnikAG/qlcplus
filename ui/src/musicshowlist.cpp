/*
  Q Light Controller Plus
  musicshowlist.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QFileInfo>
#include <QLineEdit>
#include <QSettings>
#include <QShortcut>
#include <QLayout>
#include <QLabel>
#include <QTimer>

#include "musicshowlist.h"
#include "musicplaylistview.h"
#include "musicplaylistplayer.h"
#include "theme.h"

#define SETTINGS_GEOMETRY QStringLiteral("musicplaylist/showlistgeometry")

QPointer<MusicShowList> MusicShowList::s_window;

void MusicShowList::toggle(QWidget *parent)
{
    if (isOpen())
    {
        s_window->close();
        return;
    }
    delete s_window;        // closed a moment ago
    if (s_window.isNull())
        s_window = new MusicShowList(parent != NULL ? parent->window() : NULL);
    s_window->show();
    s_window->raise();
    s_window->activateWindow();
}

bool MusicShowList::isOpen()
{
    return s_window.isNull() == false && s_window->isVisible();
}

MusicShowList::MusicShowList(QWidget *parent)
    : QDialog(parent, Qt::Tool | Qt::WindowTitleHint | Qt::WindowCloseButtonHint)
    , m_nowLabel(new QLabel(this))
    , m_nextLabel(new QLabel(this))
    , m_search(new QLineEdit(this))
    , m_view(new MusicPlaylistView(true, this))
    , m_infoLabel(new QLabel(this))
    , m_timer(new QTimer(this))
    , m_messageTimer(new QTimer(this))
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("Playlist"));
    resize(420, 520);
    setMinimumSize(280, 240);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);
    for (QLabel *label : { m_nowLabel, m_nextLabel })
    {
        // long titles are cut, they do not make the window wider
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        label->setTextFormat(Qt::PlainText);
        layout->addWidget(label);
    }
    m_nowLabel->setObjectName("nowPlaying");
    m_nextLabel->setObjectName("nextSong");
    QFont bold = m_nowLabel->font();
    bold.setBold(true);
    m_nowLabel->setFont(bold);

    m_search->setObjectName("playlistSearch");
    m_search->setPlaceholderText(tr("Search title, artist, key or BPM"));
    m_search->setClearButtonEnabled(true);
    layout->addWidget(m_search);
    layout->addWidget(m_view, 1);
    m_infoLabel->setObjectName("playlistInfo");
    m_infoLabel->setWordWrap(true);
    layout->addWidget(m_infoLabel);

    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &text)
    {
        m_view->setFilter(text);
        slotRefresh();
    });
    // Enter chooses the first song that was found
    connect(m_search, &QLineEdit::returnPressed, this, [this]()
    {
        for (int i = 0; i < m_view->topLevelItemCount(); i++)
        {
            if (m_view->topLevelItem(i)->isHidden())
                continue;
            m_view->selectSong(i);
            m_view->setFocus();
            break;
        }
    });
    QShortcut *find = new QShortcut(QKeySequence::Find, this);
    connect(find, &QShortcut::activated, this, [this]()
    {
        m_search->setFocus();
        m_search->selectAll();
    });
    connect(m_view, &MusicPlaylistView::message, this, &MusicShowList::slotMessage);

    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    connect(player, &MusicPlaylistPlayer::itemsChanged, this, &MusicShowList::slotRefresh);
    connect(player, &MusicPlaylistPlayer::currentChanged, this, &MusicShowList::slotRefresh);
    connect(player, &MusicPlaylistPlayer::stateChanged, this, &MusicShowList::slotRefresh);
    connect(player, &MusicPlaylistPlayer::errorOccurred, this, &MusicShowList::slotMessage);
    m_timer->setInterval(500);
    connect(m_timer, &QTimer::timeout, this, &MusicShowList::slotRefresh);
    m_timer->start();
    m_messageTimer->setSingleShot(true);
    m_messageTimer->setInterval(6000);
    connect(m_messageTimer, &QTimer::timeout, this, &MusicShowList::slotRefresh);

    restoreGeometry(QSettings().value(SETTINGS_GEOMETRY).toByteArray());
    const int current = player->currentIndex();
    if (current >= 0 && current < m_view->topLevelItemCount())
        m_view->scrollToItem(m_view->topLevelItem(current), QAbstractItemView::PositionAtCenter);
    m_search->setFocus();
    slotRefresh();
    // once more with the real width of the window
    QTimer::singleShot(0, this, &MusicShowList::slotRefresh);
}

MusicShowList::~MusicShowList()
{
    QSettings().setValue(SETTINGS_GEOMETRY, saveGeometry());
}

void MusicShowList::slotMessage(const QString &text)
{
    m_infoLabel->setText(text);
    m_messageTimer->start();
}

void MusicShowList::slotRefresh()
{
    const MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    auto name = [player](int index)
    {
        const MusicMode::SongPackage &p = player->item(index);
        const QString title = p.title.isEmpty() ? QFileInfo(p.path).completeBaseName() : p.title;
        return p.artist.isEmpty() ? title : QStringLiteral("%1 \u2013 %2").arg(title, p.artist);
    };
    auto show = [](QLabel *label, const QString &text)
    {
        const QString cut = label->fontMetrics().elidedText(text, Qt::ElideRight, qMax(80, label->width()));
        if (label->text() != cut)
            label->setText(cut);
        label->setToolTip(text);
    };
    const int cur = player->currentIndex();
    if (cur >= 0 && cur < player->count())
        show(m_nowLabel, QStringLiteral("%1  %2").arg(MusicPlaylistView::formatTime(player->duration() - player->position()), name(cur)));
    else
        show(m_nowLabel, tr("The playlist is stopped"));
    const int next = cur + 1;
    show(m_nextLabel, next < player->count() ? tr("Next: %1").arg(name(next)) : tr("Next: nothing, the playlist ends"));

    if (m_messageTimer->isActive())
        return;
    const int all = player->count(), found = m_view->visibleSongs();
    if (all == 0)
        m_infoLabel->setText(tr("The playlist is empty. Songs are added in the playlist window (PLAYLIST button)."));
    else if (m_search->text().trimmed().isEmpty() == false)
        m_infoLabel->setText(found == 0 ? tr("No song found") : tr("%1 of %2 songs").arg(found).arg(all));
    else
        m_infoLabel->setText(tr("Drag songs to change the order, right-click for more"));
}
