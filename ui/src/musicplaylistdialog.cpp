/*
  Q Light Controller Plus
  musicplaylistdialog.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QDoubleSpinBox>
#include <QDialogButtonBox>
#include <QPlainTextEdit>
#include <QTreeWidget>
#include <QPushButton>
#include <QToolButton>
#include <QFileDialog>
#include <QHeaderView>
#include <QMessageBox>
#include <QJsonObject>
#include <QJsonArray>
#include <QFileInfo>
#include <QComboBox>
#include <QSettings>
#include <QSpinBox>
#include <QSlider>
#include <QLabel>
#include <QTimer>
#include <QStyle>
#include <QLayout>

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
 #include <QMediaDevices>
 #include <QAudioDevice>
#endif

#include "musicplaylistdialog.h"
#include "musicplaylistplayer.h"
#include "musicdataserver.h"
#include "vclivemusic.h"

#define SETTINGS_LASTDIR QStringLiteral("musicplaylist/lastdir")

enum { ColIndex, ColTitle, ColArtist, ColBpm, ColKey, ColDuration, ColAnalysis };

QPointer<MusicPlaylistDialog> MusicPlaylistDialog::s_dialog;

void MusicPlaylistDialog::showPlaylist(QWidget *parent)
{
    if (s_dialog.isNull())
        s_dialog = new MusicPlaylistDialog(parent != NULL ? parent->window() : NULL);
    s_dialog->show();
    s_dialog->raise();
    s_dialog->activateWindow();
}

MusicPlaylistDialog::MusicPlaylistDialog(QWidget *parent)
    : QDialog(parent, Qt::Tool | Qt::WindowTitleHint | Qt::WindowCloseButtonHint)
    , m_seeking(false)
    , m_timer(new QTimer(this))
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("Music Mode playlist"));
    resize(860, 560);
    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();

    QVBoxLayout *main = new QVBoxLayout(this);

    QLabel *intro = new QLabel(tr("Songs exported by Stem Mixer (.smpkg). With the light show analysis "
                                  "and a mixdown, QLC+ plays them and Music Mode follows the analysis "
                                  "exactly. The same playlist gives the same show every time."), this);
    intro->setWordWrap(true);
    main->addWidget(intro);

    // ------------------------------------------------------------------ list
    m_list = new QTreeWidget(this);
    m_list->setRootIsDecorated(false);
    m_list->setAlternatingRowColors(true);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setHeaderLabels(QStringList() << tr("#") << tr("Title") << tr("Artist") << tr("BPM")
                            << tr("Key") << tr("Length") << tr("Analysis"));
    m_list->header()->setSectionResizeMode(ColTitle, QHeaderView::Stretch);
    m_list->header()->setStretchLastSection(false);
    main->addWidget(m_list, 1);

    QHBoxLayout *edit = new QHBoxLayout();
    QPushButton *addFiles = new QPushButton(tr("Add songs..."), this);
    QPushButton *addFolder = new QPushButton(tr("Add folder..."), this);
    QPushButton *remove = new QPushButton(tr("Remove"), this);
    QPushButton *up = new QPushButton(tr("Up"), this);
    QPushButton *down = new QPushButton(tr("Down"), this);
    QPushButton *reload = new QPushButton(tr("Reload"), this);
    reload->setToolTip(tr("Read the selected package again (after a new export)"));
    QPushButton *clear = new QPushButton(tr("Clear"), this);
    edit->addWidget(addFiles);
    edit->addWidget(addFolder);
    edit->addSpacing(12);
    edit->addWidget(remove);
    edit->addWidget(up);
    edit->addWidget(down);
    edit->addWidget(reload);
    edit->addStretch(1);
    edit->addWidget(clear);
    main->addLayout(edit);

    m_details = new QPlainTextEdit(this);
    m_details->setReadOnly(true);
    m_details->setMaximumHeight(84);
    m_details->setPlaceholderText(tr("Select a song to see its analysis details"));
    main->addWidget(m_details);

    // ------------------------------------------------------------- transport
    QHBoxLayout *transport = new QHBoxLayout();
    m_prevButton = new QToolButton(this);
    m_prevButton->setIcon(style()->standardIcon(QStyle::SP_MediaSkipBackward));
    m_prevButton->setToolTip(tr("Previous song"));
    m_playButton = new QToolButton(this);
    m_playButton->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
    m_playButton->setToolTip(tr("Play / pause (double-click a song to start it)"));
    m_stopButton = new QToolButton(this);
    m_stopButton->setIcon(style()->standardIcon(QStyle::SP_MediaStop));
    m_stopButton->setToolTip(tr("Stop"));
    m_nextButton = new QToolButton(this);
    m_nextButton->setIcon(style()->standardIcon(QStyle::SP_MediaSkipForward));
    m_nextButton->setToolTip(tr("Next song"));
    m_seek = new QSlider(Qt::Horizontal, this);
    m_seek->setRange(0, 0);
    m_timeLabel = new QLabel(QStringLiteral("0:00 / 0:00"), this);
    m_timeLabel->setMinimumWidth(100);
    transport->addWidget(m_prevButton);
    transport->addWidget(m_playButton);
    transport->addWidget(m_stopButton);
    transport->addWidget(m_nextButton);
    transport->addWidget(m_seek, 1);
    transport->addWidget(m_timeLabel);
    main->addLayout(transport);

    m_showLabel = new QLabel(this);
    m_showLabel->setTextFormat(Qt::RichText);
    main->addWidget(m_showLabel);

    QHBoxLayout *issueRow = new QHBoxLayout();
    m_issueLabel = new QLabel(this);
    m_issueLabel->setObjectName("showIssue");
    m_issueLabel->setWordWrap(true);
    issueRow->addWidget(m_issueLabel, 1);
    m_startButton = new QPushButton(tr("Start light show"), this);
    m_startButton->setObjectName("startShow");
    m_startButton->setToolTip(tr("Switch to Operate mode and turn on LIVE in the Live Music widget"));
    issueRow->addWidget(m_startButton);
    main->addLayout(issueRow);
    connect(m_startButton, &QPushButton::clicked, this, [this]()
    {
        if (VCLiveMusic *widget = VCLiveMusic::showWidget())
            widget->startShow();
        refreshIssue();
    });

    // -------------------------------------------------------------- settings
    QHBoxLayout *settings = new QHBoxLayout();
    settings->addWidget(new QLabel(tr("Crossfade"), this));
    m_crossfade = new QDoubleSpinBox(this);
    m_crossfade->setRange(0.0, 30.0);
    m_crossfade->setSingleStep(1.0);
    m_crossfade->setDecimals(1);
    m_crossfade->setSuffix(tr(" s"));
    m_crossfade->setValue(player->crossfadeSec());
    m_crossfade->setToolTip(tr("0 = songs follow each other without overlap"));
    settings->addWidget(m_crossfade);
    settings->addSpacing(12);
    settings->addWidget(new QLabel(tr("Audio latency"), this));
    m_latency = new QSpinBox(this);
    m_latency->setRange(-1000, 1000);
    m_latency->setSingleStep(10);
    m_latency->setSuffix(tr(" ms"));
    m_latency->setValue(player->latencyMs());
    m_latency->setToolTip(tr("How long the audio takes from QLC+ to the speakers. Raise it if the "
                             "light comes before the beat."));
    settings->addWidget(m_latency);
    settings->addSpacing(12);
    settings->addWidget(new QLabel(tr("Volume"), this));
    m_volume = new QSlider(Qt::Horizontal, this);
    m_volume->setRange(0, 100);
    m_volume->setValue(int(player->volume() * 100.0));
    m_volume->setMaximumWidth(120);
    settings->addWidget(m_volume);
    settings->addSpacing(12);
    settings->addWidget(new QLabel(tr("Output"), this));
    m_device = new QComboBox(this);
    m_device->addItem(tr("Default"), QByteArray());
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    for (const QAudioDevice &dev : QMediaDevices::audioOutputs())
        m_device->addItem(dev.description(), dev.id());
#endif
    const int devIdx = m_device->findData(player->outputDevice());
    m_device->setCurrentIndex(devIdx >= 0 ? devIdx : 0);
    settings->addWidget(m_device, 1);
    main->addLayout(settings);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
    main->addWidget(buttons);

    QSettings settingsStore;
    m_lastDir = settingsStore.value(SETTINGS_LASTDIR).toString();

    // ----------------------------------------------------------- connections
    connect(addFiles, &QPushButton::clicked, this, &MusicPlaylistDialog::slotAddFiles);
    connect(addFolder, &QPushButton::clicked, this, &MusicPlaylistDialog::slotAddFolder);
    connect(remove, &QPushButton::clicked, this, &MusicPlaylistDialog::slotRemove);
    connect(up, &QPushButton::clicked, this, &MusicPlaylistDialog::slotUp);
    connect(down, &QPushButton::clicked, this, &MusicPlaylistDialog::slotDown);
    connect(reload, &QPushButton::clicked, this, &MusicPlaylistDialog::slotReload);
    connect(clear, &QPushButton::clicked, this, [this, player]()
    {
        if (player->count() > 0
                && QMessageBox::question(this, windowTitle(), tr("Remove all songs from the playlist?"))
                   == QMessageBox::Yes)
            player->clear();
    });
    connect(m_list, &QTreeWidget::itemDoubleClicked, this, [this, player](QTreeWidgetItem *item)
    {
        player->play(m_list->indexOfTopLevelItem(item));
    });
    connect(m_list, &QTreeWidget::itemSelectionChanged, this, &MusicPlaylistDialog::slotSelectionChanged);
    connect(m_prevButton, &QToolButton::clicked, player, &MusicPlaylistPlayer::previous);
    connect(m_playButton, &QToolButton::clicked, this, &MusicPlaylistDialog::slotPlayPause);
    connect(m_stopButton, &QToolButton::clicked, player, &MusicPlaylistPlayer::stop);
    connect(m_nextButton, &QToolButton::clicked, player, &MusicPlaylistPlayer::next);
    connect(m_seek, &QSlider::sliderPressed, this, [this]() { m_seeking = true; });
    connect(m_seek, &QSlider::sliderReleased, this, [this, player]()
    {
        m_seeking = false;
        player->seek(m_seek->value() / 10.0);
    });
    connect(m_crossfade, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            player, &MusicPlaylistPlayer::setCrossfadeSec);
    connect(m_latency, QOverload<int>::of(&QSpinBox::valueChanged),
            player, &MusicPlaylistPlayer::setLatencyMs);
    connect(m_volume, &QSlider::valueChanged, this, [player](int v) { player->setVolume(v / 100.0); });
    connect(m_device, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, player](int)
    {
        player->setOutputDevice(m_device->currentData().toByteArray());
    });
    connect(player, &MusicPlaylistPlayer::itemsChanged, this, &MusicPlaylistDialog::slotRefreshList);
    connect(player, &MusicPlaylistPlayer::currentChanged, this, &MusicPlaylistDialog::slotRefreshList);
    connect(player, &MusicPlaylistPlayer::stateChanged, this, &MusicPlaylistDialog::slotRefreshTransport);
    connect(player, &MusicPlaylistPlayer::errorOccurred, this, &MusicPlaylistDialog::slotError);

    m_timer->setInterval(100);
    connect(m_timer, &QTimer::timeout, this, &MusicPlaylistDialog::slotRefreshTransport);
    m_timer->start();

    slotRefreshList();
    slotRefreshTransport();
}

MusicPlaylistDialog::~MusicPlaylistDialog()
{
    QSettings settingsStore;
    settingsStore.setValue(SETTINGS_LASTDIR, m_lastDir);
}

QString MusicPlaylistDialog::formatTime(double sec)
{
    if (sec < 0)
        sec = 0;
    const int s = int(sec + 0.5);
    return QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
}

int MusicPlaylistDialog::selectedRow() const
{
    const QList<QTreeWidgetItem *> sel = m_list->selectedItems();
    return sel.isEmpty() ? -1 : m_list->indexOfTopLevelItem(sel.first());
}

void MusicPlaylistDialog::slotRefreshList()
{
    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    const int keep = selectedRow();
    const int cur = player->currentIndex();
    m_list->clear();
    for (int i = 0; i < player->count(); i++)
    {
        const MusicMode::SongPackage &p = player->item(i);
        QTreeWidgetItem *item = new QTreeWidgetItem(m_list);
        item->setText(ColIndex, QString::number(i + 1));
        item->setText(ColTitle, p.title.isEmpty() ? QFileInfo(p.path).completeBaseName() : p.title);
        item->setText(ColArtist, p.artist);
        const double bpm = p.analysis.grid.valid ? p.analysis.grid.bpm : p.track.bpm;
        item->setText(ColBpm, bpm > 0 ? QString::number(bpm, 'f', 1) : QString());
        item->setText(ColKey, p.analysis.key);
        item->setText(ColDuration, p.durationSec > 0 ? formatTime(p.durationSec) : QString());
        item->setText(ColAnalysis, p.valid ? p.qualityLabel() : tr("Error: %1").arg(p.error));
        item->setToolTip(ColTitle, p.path);
        if (p.valid == false || p.hasMix() == false)
            item->setForeground(ColAnalysis, QColor(0xd0, 0x50, 0x40));
        else if (p.hasLightshow)
            item->setForeground(ColAnalysis, QColor(0x3a, 0xa0, 0x5a));
        if (i == cur)
        {
            item->setIcon(ColIndex, style()->standardIcon(QStyle::SP_MediaPlay));
            QFont f = item->font(ColTitle);
            f.setBold(true);
            for (int c = 0; c <= ColAnalysis; c++)
                item->setFont(c, f);
        }
    }
    for (int c = 0; c <= ColAnalysis; c++)
    {
        if (c != ColTitle)
            m_list->resizeColumnToContents(c);
    }
    if (keep >= 0 && keep < m_list->topLevelItemCount())
        m_list->topLevelItem(keep)->setSelected(true);
    slotSelectionChanged();
}

void MusicPlaylistDialog::refreshIssue()
{
    const VCLiveMusic *widget = VCLiveMusic::showWidget();
    const VCLiveMusic::ShowIssue issue = widget != NULL ? widget->showIssue() : VCLiveMusic::ShowReady;
    QString text;
    if (widget == NULL)
        text = tr("Light show: add a Live Music widget to the Virtual Console.");
    else if (issue == VCLiveMusic::NoFixtures)
        text = tr("Light show: this workspace has no fixtures yet. Add your fixtures first.");
    else if (issue == VCLiveMusic::EmptyPreset)
        text = tr("Light show: the current preset has no fixtures. Select them in the widget properties.");
    else if (issue == VCLiveMusic::ClassicEngine)
        text = tr("Light show: the current preset uses the classic engine, which does not follow the "
                  "playlist. Choose the Music Mode engine in the widget properties.");
    else if (issue == VCLiveMusic::NotStarted)
        text = tr("Light show: ready, but the light output is off.");
    if (m_issueLabel->text() != text)
        m_issueLabel->setText(text);
    m_issueLabel->setVisible(text.isEmpty() == false);
    m_startButton->setVisible(widget != NULL && issue == VCLiveMusic::NotStarted);
}

void MusicPlaylistDialog::slotRefreshTransport()
{
    refreshIssue();
    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    const bool playing = player->state() == MusicPlaylistPlayer::Playing;
    m_playButton->setIcon(style()->standardIcon(playing ? QStyle::SP_MediaPause : QStyle::SP_MediaPlay));
    m_stopButton->setEnabled(player->state() != MusicPlaylistPlayer::Stopped);
    const double dur = player->duration();
    const double pos = player->position();
    if (m_seeking == false)
    {
        m_seek->setRange(0, int(dur * 10.0));
        m_seek->setValue(int(pos * 10.0));
    }
    m_timeLabel->setText(QStringLiteral("%1 / %2").arg(formatTime(m_seeking ? m_seek->value() / 10.0 : pos),
                                                       formatTime(dur)));

    const QJsonObject st = MusicDataServer::instance()->showState();
    if (player->state() == MusicPlaylistPlayer::Stopped)
        m_showLabel->setText(tr("Stopped"));
    else if (st.isEmpty())
        m_showLabel->setText(tr("Playing"));
    else
    {
        QString colors;
        for (const QJsonValue &v : st.value("palette").toObject().value("colors").toArray())
            colors += QStringLiteral("<span style=\"color:%1\">&#9632;</span>").arg(v.toString());
        m_showLabel->setText(tr("Section <b>%1</b> &middot; energy %2 &middot; look <b>%3</b> &middot; "
                                "%4 BPM &middot; palette %5 %6")
                             .arg(st.value("section").toString(),
                                  QString::number(st.value("energyBand").toInt()),
                                  st.value("look").toString(),
                                  QString::number(st.value("bpm").toDouble(), 'f', 1),
                                  st.value("palette").toObject().value("id").toString(), colors));
    }
}

void MusicPlaylistDialog::slotSelectionChanged()
{
    const int row = selectedRow();
    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    if (row < 0 || row >= player->count())
    {
        m_details->clear();
        return;
    }
    const MusicMode::SongPackage &p = player->item(row);
    QStringList lines;
    lines << p.path;
    if (p.valid == false)
        lines << tr("Error: %1").arg(p.error);
    else
    {
        const MusicMode::TrackAnalysis &a = p.analysis;
        lines << tr("Tier %1 · %2 sections · %3 events · energy curve %4 · stems %5 · onsets %6")
                     .arg(a.tier).arg(a.sections.size()).arg(a.events.size())
                     .arg(a.energy.isEmpty() ? tr("no") : tr("yes"))
                     .arg(a.hasStems() ? tr("yes") : tr("no"))
                     .arg(a.kicks.isEmpty() ? tr("no") : QString::number(a.kicks.size()));
        lines << tr("Mixdown: %1").arg(p.hasMix() ? p.mixFile : tr("none"));
        for (const QString &w : p.warnings)
            lines << tr("Note: %1").arg(w);
    }
    m_details->setPlainText(lines.join(QLatin1Char('\n')));
}

void MusicPlaylistDialog::slotAddFiles()
{
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Add songs"), m_lastDir,
                                                            tr("Stem Mixer packages (*.smpkg);;All files (*)"));
    if (files.isEmpty())
        return;
    m_lastDir = QFileInfo(files.first()).absolutePath();
    if (MusicPlaylistPlayer::instance()->addPaths(files) == 0)
        QMessageBox::information(this, windowTitle(), tr("No Stem Mixer packages found."));
}

void MusicPlaylistDialog::slotAddFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Add folder"), m_lastDir);
    if (dir.isEmpty())
        return;
    m_lastDir = dir;
    if (MusicPlaylistPlayer::instance()->addPaths(QStringList() << dir) == 0)
        QMessageBox::information(this, windowTitle(),
                                 tr("No Stem Mixer packages (.smpkg files or package folders) in %1.").arg(dir));
}

void MusicPlaylistDialog::slotRemove()
{
    MusicPlaylistPlayer::instance()->removeAt(selectedRow());
}

void MusicPlaylistDialog::slotUp()
{
    const int row = selectedRow();
    if (row <= 0)
        return;
    MusicPlaylistPlayer::instance()->move(row, row - 1);
    m_list->clearSelection();
    m_list->topLevelItem(row - 1)->setSelected(true);
}

void MusicPlaylistDialog::slotDown()
{
    const int row = selectedRow();
    if (row < 0 || row + 1 >= m_list->topLevelItemCount())
        return;
    MusicPlaylistPlayer::instance()->move(row, row + 1);
    m_list->clearSelection();
    m_list->topLevelItem(row + 1)->setSelected(true);
}

void MusicPlaylistDialog::slotReload()
{
    MusicPlaylistPlayer::instance()->reload(selectedRow());
}

void MusicPlaylistDialog::slotPlayPause()
{
    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    if (player->state() == MusicPlaylistPlayer::Playing)
        player->pause();
    else if (player->state() == MusicPlaylistPlayer::Paused)
        player->play();
    else
        player->play(qMax(0, selectedRow()));
}

void MusicPlaylistDialog::slotError(const QString &message)
{
    m_showLabel->setText(QStringLiteral("<span style=\"color:#d05040\">%1</span>").arg(message.toHtmlEscaped()));
}
