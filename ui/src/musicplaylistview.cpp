/*
  Q Light Controller Plus
  musicplaylistview.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QContextMenuEvent>
#include <QHeaderView>
#include <QScrollBar>
#include <QDropEvent>
#include <QKeyEvent>
#include <QFileInfo>
#include <QPointer>
#include <QTimer>
#include <QStyle>
#include <QMenu>

#include "musicplaylistview.h"
#include "musicplaylistplayer.h"
#include "appicons.h"

static const int kPathRole = Qt::UserRole;
static const int kSearchRole = Qt::UserRole + 1;

static QString songTitle(const MusicMode::SongPackage &p)
{
    return p.title.isEmpty() ? QFileInfo(p.path).completeBaseName() : p.title;
}

MusicPlaylistView::MusicPlaylistView(bool compact, QWidget *parent)
    : QTreeWidget(parent)
    , m_compact(compact)
{
    setRootIsDecorated(false);
    setAlternatingRowColors(true);
    setUniformRowHeights(true);
    setAllColumnsShowFocus(true);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setDragDropMode(QAbstractItemView::InternalMove);
    setDragEnabled(true);
    setAcceptDrops(true);
    setDropIndicatorShown(true);
    setHeaderLabels(QStringList() << tr("#") << tr("Title") << tr("Artist") << tr("BPM")
                    << tr("Key") << tr("Length") << tr("Analysis"));
    header()->setStretchLastSection(false);
    header()->setSectionResizeMode(ColTitle, QHeaderView::Stretch);
    if (m_compact)
    {
        header()->setSectionResizeMode(ColArtist, QHeaderView::Stretch);
        for (int c : { ColBpm, ColKey, ColAnalysis })
            hideColumn(c);
    }

    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    connect(player, &MusicPlaylistPlayer::itemsChanged, this, &MusicPlaylistView::refresh);
    connect(player, &MusicPlaylistPlayer::currentChanged, this, &MusicPlaylistView::refresh);
    connect(this, &QTreeWidget::itemDoubleClicked, this, [this, player](QTreeWidgetItem *item)
    {
        player->play(indexOfTopLevelItem(item));
    });
    refresh();
}

QString MusicPlaylistView::formatTime(double sec)
{
    const int s = int(qMax(0.0, sec) + 0.5);
    return QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
}

int MusicPlaylistView::selectedSong() const
{
    const QList<QTreeWidgetItem *> sel = selectedItems();
    return sel.isEmpty() ? -1 : indexOfTopLevelItem(sel.first());
}

void MusicPlaylistView::selectSong(int index)
{
    clearSelection();
    if (index >= 0 && index < topLevelItemCount())
    {
        setCurrentItem(topLevelItem(index));
        topLevelItem(index)->setSelected(true);
    }
}

void MusicPlaylistView::refresh()
{
    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    const QTreeWidgetItem *selected = selectedItems().value(0);
    const QString keep = selected != NULL ? selected->data(ColIndex, kPathRole).toString() : QString();
    const int scroll = verticalScrollBar()->value();
    const int cur = player->currentIndex();
    QSignalBlocker blocker(this);
    clear();
    int select = -1;
    for (int i = 0; i < player->count(); i++)
    {
        const MusicMode::SongPackage &p = player->item(i);
        QTreeWidgetItem *item = new QTreeWidgetItem(this);
        // songs drop between other songs, never onto them
        item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsDragEnabled);
        item->setData(ColIndex, kPathRole, p.path);
        item->setText(ColIndex, QString::number(i + 1));
        item->setText(ColTitle, songTitle(p));
        item->setText(ColArtist, p.artist);
        const double bpm = p.analysis.grid.valid ? p.analysis.grid.bpm : p.track.bpm;
        item->setText(ColBpm, bpm > 0 ? QString::number(bpm, 'f', 1) : QString());
        item->setText(ColKey, p.analysis.key);
        item->setText(ColDuration, p.durationSec > 0 ? formatTime(p.durationSec) : QString());
        QString quality = p.valid ? p.qualityLabel() : tr("Error: %1").arg(p.error);
        if (p.analyzerVersion.isEmpty() == false)
            quality += QStringLiteral(" (%1)").arg(p.analyzerVersion);
        item->setText(ColAnalysis, quality);
        item->setData(ColIndex, kSearchRole, QString(QLatin1Char(' ')
                + MusicMode::SongPackage::folded(QStringList({ songTitle(p), p.artist, p.track.album, p.analysis.key,
                                                               item->text(ColBpm) }).join(QLatin1Char(' ')))));

        QStringList tip = QStringList() << p.path;
        const QList<int> similar = player->similarTo(i);
        if (similar.isEmpty() == false)
        {
            QStringList names;
            for (int other : similar)
                names << QStringLiteral("%1. %2").arg(other + 1).arg(songTitle(player->item(other)));
            item->setIcon(ColTitle, AppIcons::icon("layers", 14));
            tip.prepend(tr("Another version of this song is in the playlist: %1").arg(names.join(QStringLiteral(", "))));
        }
        if (player->upgradeWaiting(i))
            tip.prepend(tr("The newer analysis is used as soon as the song has ended."));
        const bool broken = p.valid == false || p.hasMix() == false;
        if (broken)
        {
            tip.prepend(p.valid ? tr("No mixdown: this song cannot be played") : tr("Error: %1").arg(p.error));
            item->setForeground(m_compact ? int(ColTitle) : int(ColAnalysis), QColor(0xd0, 0x50, 0x40));
        }
        else if (p.hasLightshow)
            item->setForeground(ColAnalysis, QColor(0x3a, 0xa0, 0x5a));
        item->setToolTip(ColTitle, tip.join(QLatin1Char('\n')));
        item->setToolTip(ColArtist, tip.join(QLatin1Char('\n')));

        if (i == cur)
        {
            item->setIcon(ColIndex, style()->standardIcon(QStyle::SP_MediaPlay));
            QFont f = item->font(ColTitle);
            f.setBold(true);
            for (int c = 0; c < ColCount; c++)
                item->setFont(c, f);
        }
        if (select < 0 && p.path == keep)
            select = i;
    }
    for (int c = 0; c < ColCount; c++)
    {
        if (c != ColTitle && (m_compact == false || c != ColArtist))
            resizeColumnToContents(c);
    }
    if (select >= 0)
        selectSong(select);
    applyFilter();
    verticalScrollBar()->setValue(scroll);
    blocker.unblock();
    emit itemSelectionChanged();
}

void MusicPlaylistView::setFilter(const QString &text)
{
    m_filter = text;
    applyFilter();
}

void MusicPlaylistView::applyFilter()
{
    const QStringList words = MusicMode::SongPackage::folded(m_filter).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (int i = 0; i < topLevelItemCount(); i++)
    {
        const QString text = topLevelItem(i)->data(ColIndex, kSearchRole).toString();
        bool match = true;
        for (const QString &word : words)
            match = match && text.contains(QLatin1Char(' ') + word);    // words may be unfinished
        topLevelItem(i)->setHidden(match == false);
    }
}

int MusicPlaylistView::visibleSongs() const
{
    int n = 0;
    for (int i = 0; i < topLevelItemCount(); i++)
        n += topLevelItem(i)->isHidden() ? 0 : 1;
    return n;
}

void MusicPlaylistView::moveSong(int from, int before)
{
    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    const int to = before > from ? before - 1 : before;
    if (from < 0 || from >= player->count() || to < 0 || to >= player->count() || to == from)
        return;
    player->move(from, to);
    selectSong(to);
}

void MusicPlaylistView::dropEvent(QDropEvent *event)
{
    const int from = selectedSong();
    if (event->source() != this || from < 0)
    {
        event->ignore();
        return;
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QTreeWidgetItem *target = itemAt(event->position().toPoint());
#else
    QTreeWidgetItem *target = itemAt(event->pos());
#endif
    int before = topLevelItemCount();
    if (target != NULL)
        before = indexOfTopLevelItem(target) + (dropIndicatorPosition() == QAbstractItemView::BelowItem ? 1 : 0);
    // the list is built anew: the view must not remove the dragged line as well
    event->setDropAction(Qt::IgnoreAction);
    event->accept();
    QPointer<MusicPlaylistView> self(this);
    QTimer::singleShot(0, this, [self, from, before]()
    {
        if (self.isNull() == false)
            self->moveSong(from, before);
    });
}

void MusicPlaylistView::removeSong(int index)
{
    // the running show never stops because of a slip of the mouse
    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    if (index >= 0 && index < player->count() && index != player->currentIndex())
        player->removeAt(index);
}

QMenu *MusicPlaylistView::createMenu(int index)
{
    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    QMenu *menu = new QMenu(this);
    if (index < 0 || index >= player->count())
        return menu;
    const bool current = index == player->currentIndex();
    const QString path = player->item(index).path;
    // the playlist may change while the menu is open
    auto find = [path]()
    {
        return MusicPlaylistPlayer::instance()->indexOf(path);
    };

    QAction *next = menu->addAction(AppIcons::icon("skip-forward", 16), tr("Play next"));
    next->setObjectName("playNext");
    next->setEnabled(current == false);
    connect(next, &QAction::triggered, this, [this, find]()
    {
        MusicPlaylistPlayer *p = MusicPlaylistPlayer::instance();
        const int i = find();
        if (i < 0)
            return;
        const QString title = songTitle(p->item(i));
        p->playNext(i);
        emit message(tr("Plays next: %1").arg(title));
    });
    QAction *now = menu->addAction(AppIcons::icon("play", 16), tr("Play now"));
    now->setObjectName("playNow");
    connect(now, &QAction::triggered, this, [find]() { MusicPlaylistPlayer::instance()->play(qMax(0, int(find()))); });
    menu->addSeparator();
    QAction *top = menu->addAction(tr("Move to the top"));
    top->setObjectName("moveTop");
    connect(top, &QAction::triggered, this, [this, find]() { moveSong(find(), 0); });
    QAction *end = menu->addAction(tr("Move to the end"));
    end->setObjectName("moveEnd");
    connect(end, &QAction::triggered, this, [this, find]() { moveSong(find(), MusicPlaylistPlayer::instance()->count()); });
    const QList<int> similar = player->similarTo(index);
    if (similar.isEmpty() == false)
    {
        QAction *show = menu->addAction(AppIcons::icon("layers", 16), tr("Show the other version"));
        show->setObjectName("showSimilar");
        const int other = similar.first();
        connect(show, &QAction::triggered, this, [this, other]()
        {
            selectSong(other);
            if (other < topLevelItemCount())
            {
                topLevelItem(other)->setHidden(false);
                scrollToItem(topLevelItem(other), QAbstractItemView::PositionAtCenter);
            }
        });
    }
    menu->addSeparator();
    QAction *remove = menu->addAction(AppIcons::icon("trash-2", 16), tr("Remove from the playlist"));
    remove->setObjectName("remove");
    remove->setEnabled(current == false);
    connect(remove, &QAction::triggered, this, [this, find]() { removeSong(find()); });
    return menu;
}

void MusicPlaylistView::contextMenuEvent(QContextMenuEvent *event)
{
    QTreeWidgetItem *item = itemAt(event->pos());
    if (item == NULL)
        item = event->reason() == QContextMenuEvent::Keyboard ? currentItem() : NULL;
    if (item == NULL)
        return;
    QMenu *menu = createMenu(indexOfTopLevelItem(item));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->popup(event->globalPos());
}

void MusicPlaylistView::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Delete)
    {
        removeSong(selectedSong());
        return;
    }
    QTreeWidget::keyPressEvent(event);
}
