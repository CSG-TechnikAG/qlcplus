/*
  Q Light Controller Plus
  vclivemusic.cpp

  Licensed under the Apache License, Version 2.0
*/

#include <QApplication>
#include <QDateTime>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QJsonValue>
#include <QLabel>
#include <QMenu>
#include <QMetaMethod>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QSlider>
#include <QStyle>
#include <QTime>
#include <QToolButton>
#include <QToolTip>
#include <QTimer>
#include <QVBoxLayout>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <algorithm>
#include <cmath>

#include "vclivemusic.h"
#include "vclivemusicproperties.h"
#include "songrequestclient.h"
#include "genericdmxsource.h"
#include "flowlayout.h"
#include "virtualconsole.h"
#include "components/appswitch.h"
#include "appicons.h"
#include "theme.h"
#include "fixture.h"
#include "qlcchannel.h"
#include "qlcfile.h"
#include "stagegeometry/stagegeometry.h"
#include "preview3d/preview3d.h"
#include "preview3d/fixturescene.h"
#include "musicdataserver.h"
#include "musicplaylistplayer.h"
#include "musicplaylistdialog.h"
#include "musicshowlist.h"
#include "musicfocusdialog.h"
#include "musicmodeengine.h"
#include "visuals/visualmanager.h"
#include "mmvisual.h"
#include "doc.h"

const quint8 VCLiveMusic::enableInputSourceId = 0;
const quint8 VCLiveMusic::presetInputBaseId = 1;
int VCLiveMusic::s_widgetCount = 0;
QList<VCLiveMusic *> VCLiveMusic::s_widgets;

/*****************************************************************************
 * Thumbnail widget
 *****************************************************************************/

class ThumbnailWidget final : public QWidget
{
public:
    explicit ThumbnailWidget(QWidget *parent = NULL)
        : QWidget(parent)
        , m_hasImage(false)
    {
        setFixedSize(96, 54);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        connect(Theme::instance(), &Theme::changed, this, [this]() { update(); });
    }

    void setImage(const QImage &image)
    {
        m_image = image;
        m_hasImage = image.isNull() == false;
        update();
    }

    void clear()
    {
        m_image = QImage();
        m_hasImage = false;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        Theme *theme = Theme::instance();
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const QRectF bounds = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath path;
        path.addRoundedRect(bounds, 7, 7);
        painter.setClipPath(path);

        if (m_hasImage == true)
        {
            const QPixmap pixmap = QPixmap::fromImage(m_image);
            const QSize target = size();
            const QPixmap scaled = pixmap.scaled(target,
                                                 Qt::KeepAspectRatioByExpanding,
                                                 Qt::SmoothTransformation);
            const int x = (scaled.width() - target.width()) / 2;
            const int y = (scaled.height() - target.height()) / 2;
            painter.drawPixmap(0, 0, scaled.copy(x, y, target.width(), target.height()));
        }
        else
        {
            painter.fillRect(rect(), theme->color(Theme::SurfaceHover));
            const QPixmap icon = AppIcons::pixmap("music", 22,
                                                  theme->color(Theme::TextDim),
                                                  devicePixelRatioF());
            const qreal dpr = icon.devicePixelRatio() > 0 ? icon.devicePixelRatio() : 1.0;
            const QSize logical(qRound(icon.width() / dpr), qRound(icon.height() / dpr));
            painter.drawPixmap((width() - logical.width()) / 2,
                               (height() - logical.height()) / 2,
                               icon);
        }

        painter.setClipping(false);
        painter.setPen(QPen(theme->color(Theme::Border), 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(bounds, 7, 7);
    }

private:
    QImage m_image;
    bool m_hasImage;
};

/*****************************************************************************
 * BeatIndicatorWidget
 *****************************************************************************/

class BeatIndicatorWidget final : public QWidget
{
public:
    explicit BeatIndicatorWidget(QWidget *parent = NULL)
        : QWidget(parent)
        , m_playing(false)
        , m_beatKnown(false)
        , m_bpm(0.0)
        , m_phase(1.0)
        , m_beatIndex(0)
        , m_tempoStable(true)
        , m_drop(false)
    {
        setObjectName("LiveMusicBeatIndicator");
        setFixedSize(22, 22);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        setProperty("beatActive", false);
        setProperty("beatBpm", 0.0);
        setProperty("beatPhase", 1.0);
        setProperty("beatDownbeat", false);
        setProperty("beatStable", true);
        setToolTip(tr("Synchronized beat: idle"));
        connect(Theme::instance(), &Theme::changed, this, [this]() { update(); });
    }

    void setBeat(bool playing, bool beatKnown, double bpm, double phase,
                 int beatIndex, bool tempoStable, bool drop)
    {
        m_playing = playing;
        m_beatKnown = beatKnown;
        m_bpm = bpm;
        m_phase = qBound(0.0, phase, 1.0);
        m_beatIndex = qMax(0, beatIndex);
        m_tempoStable = tempoStable;
        m_drop = drop;

        const bool active = m_playing && m_beatKnown;
        setProperty("beatActive", active);
        setProperty("beatBpm", m_bpm);
        setProperty("beatPhase", m_phase);
        setProperty("beatDownbeat", active && (m_beatIndex % 4 == 0));
        setProperty("beatStable", m_tempoStable);

        if (active)
        {
            QString text = tr("Synchronized beat: %1 BPM  •  bar %2, beat %3")
                    .arg(m_bpm, 0, 'f', 1)
                    .arg(m_beatIndex / 4 + 1)
                    .arg(m_beatIndex % 4 + 1);
            if (m_tempoStable == false)
                text += tr("  (tempo uncertain)");
            if (m_drop)
                text += tr("  •  DROP");
            setToolTip(text);
        }
        else if (m_playing && m_beatKnown == false)
        {
            setToolTip(tr("Synchronized beat: waiting for song analysis"));
        }
        else
        {
            setToolTip(tr("Synchronized beat: idle"));
        }
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        Theme *theme = Theme::instance();
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const QRectF bounds = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0);
        const QPointF centre = bounds.center();
        const bool active = m_playing && m_beatKnown;
        const bool downbeat = active && (m_beatIndex % 4 == 0);
        const double pulse = active ? std::pow(1.0 - m_phase, 2.2) : 0.0;

        // Outer ring
        painter.setPen(QPen(theme->color(Theme::Border), 1.0));
        painter.setBrush(theme->color(Theme::SurfaceHover));
        painter.drawEllipse(bounds);

        QColor led = active ? theme->accent() : theme->color(Theme::TextDim);
        if (active && m_tempoStable == false)
            led = led.darker(130);

        // Soft glow around the pulse
        if (active && pulse > 0.01)
        {
            QColor halo = led;
            halo.setAlpha(int((downbeat ? 95.0 : 65.0) * pulse));
            painter.setPen(Qt::NoPen);
            painter.setBrush(halo);
            const double haloRadius = bounds.width() * 0.5;
            painter.drawEllipse(centre, haloRadius, haloRadius);
        }

        // LED body: grows and brightens sharply on the beat, then decays
        const double baseRadius = downbeat ? 4.8 : 4.0;
        const double radius = baseRadius + pulse * (downbeat ? 4.4 : 3.4);
        QColor body = led;
        body.setAlpha(active ? int(105.0 + 150.0 * pulse) : 75);
        painter.setPen(Qt::NoPen);
        painter.setBrush(body);
        painter.drawEllipse(centre, radius, radius);

        if (active && pulse > 0.55)
        {
            QColor highlight = QColor(Qt::white);
            highlight.setAlpha(int((pulse - 0.55) / 0.45 * 155.0));
            painter.setBrush(highlight);
            const double hotRadius = radius * 0.36;
            painter.drawEllipse(centre, hotRadius, hotRadius);
        }
    }

private:
    bool m_playing;
    bool m_beatKnown;
    double m_bpm;
    double m_phase;
    int m_beatIndex;
    bool m_tempoStable;
    bool m_drop;
};

/*****************************************************************************
 * VCLiveMusic
 *****************************************************************************/

VCLiveMusic::VCLiveMusic(QWidget *parent, Doc *doc)
    : VCWidget(parent, doc)
    , m_currentPresetIndex(-1)
    , m_client(SongRequestClient::instance())
    , m_source(new GenericDMXSource(doc))
    , m_engine(new LiveMusic::LiveMusicEngine(doc))
    , m_renderTimer(new QTimer(this))
    , m_liveEnabled(false)
    , m_outputActive(false)
    , m_lastUIUpdate(0)
    , m_syncingControls(false)
    , m_lastVolumeBeforeMute(1.0)
    , m_pendingVolume(100)
    , m_concept(new MusicMode::MusicModeEngine())
    , m_consumer(MusicDataServer::instance()->attachConsumer())
    , m_localAudio(false)
    , m_conceptLayoutDirty(true)
    , m_seekFraction(-1.0)
    , m_operatorBar(NULL)
    , m_headBar(NULL)
    , m_headSpeedSlider(NULL)
    , m_headSpeedLabel(NULL)
    , m_visualBar(NULL)
    , m_visualPreview(NULL)
    , m_visualStatus(NULL)
    , m_popOutButton(NULL)
    , m_controlBank(NULL)
    , m_allAutoButton(NULL)
    , m_controlColumns(0)
    , m_playlistButton(NULL)
    , m_showListButton(NULL)
{
    setObjectName(VCLiveMusic::staticMetaObject.className());
    setType(VCWidget::LiveMusicWidget);
    setCaption(tr("Live Music"));
    resize(QSize(400, 190));
    setMinimumSize(QSize(260, 138));

    m_source->setOutputEnabled(false);

    m_volumeDebounce = new QTimer(this);
    m_volumeDebounce->setSingleShot(true);
    m_volumeDebounce->setInterval(90);
    connect(m_volumeDebounce, &QTimer::timeout,
            this, &VCLiveMusic::slotVolumeDebounce);

    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(10, 8, 10, 8);
    mainLayout->setSpacing(4);

    QHBoxLayout *topLayout = new QHBoxLayout();
    topLayout->setContentsMargins(0, 0, 0, 0);
    topLayout->setSpacing(10);

    m_thumbnail = new ThumbnailWidget(this);
    topLayout->addWidget(m_thumbnail, 0, Qt::AlignTop);

    QVBoxLayout *infoColumn = new QVBoxLayout();
    infoColumn->setContentsMargins(0, 0, 0, 0);
    infoColumn->setSpacing(1);

    QHBoxLayout *titleRow = new QHBoxLayout();
    titleRow->setContentsMargins(0, 0, 0, 0);
    titleRow->setSpacing(6);

    m_songLabel = new QLabel(tr("No song playing"), this);
    m_songLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_songLabel->setMinimumWidth(40);
    QFont songFont = font();
    songFont.setBold(true);
    songFont.setPixelSize(13);
    m_songLabel->setFont(songFont);
    titleRow->addWidget(m_songLabel, 1);

    m_liveLabel = new QLabel(tr("LIVE"), this);
    QFont liveFont = font();
    liveFont.setBold(true);
    liveFont.setPixelSize(10);
    liveFont.setLetterSpacing(QFont::AbsoluteSpacing, 0.8);
    m_liveLabel->setFont(liveFont);
    titleRow->addWidget(m_liveLabel);

    m_enableSwitch = new AppSwitch(this);
    m_enableSwitch->setToolTip(tr("Enable/disable the automatic live light show"));
    titleRow->addWidget(m_enableSwitch);
    infoColumn->addLayout(titleRow);

    m_infoLabel = new QLabel(tr("BPM --  •  Music"), this);
    m_infoLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    QFont smallFont = font();
    smallFont.setPixelSize(10);
    m_infoLabel->setFont(smallFont);
    infoColumn->addWidget(m_infoLabel);

    QHBoxLayout *progressRow = new QHBoxLayout();
    progressRow->setContentsMargins(0, 2, 0, 0);
    progressRow->setSpacing(6);

    m_progressBar = new QProgressBar(this);
    m_progressBar->setRange(0, 1000);
    m_progressBar->setValue(0);
    m_progressBar->setTextVisible(false);
    m_progressBar->setFixedHeight(4);
    m_progressBar->installEventFilter(this);
    progressRow->addWidget(m_progressBar, 1);

    m_timeLabel = new QLabel("--:--", this);
    m_timeLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    QFont timeFont = font();
    timeFont.setPixelSize(10);
    m_timeLabel->setFont(timeFont);
    progressRow->addWidget(m_timeLabel);
    infoColumn->addLayout(progressRow);

    topLayout->addLayout(infoColumn, 1);
    mainLayout->addLayout(topLayout);

    QHBoxLayout *controlsLayout = new QHBoxLayout();
    controlsLayout->setContentsMargins(0, 1, 0, 0);
    controlsLayout->setSpacing(2);

    m_prevButton = new QToolButton(this);
    m_prevButton->setProperty("uiRole", "ghost");
    m_prevButton->setIcon(AppIcons::icon("skip-back", 16));
    m_prevButton->setIconSize(QSize(16, 16));
    m_prevButton->setFixedSize(26, 24);
    m_prevButton->setToolTip(tr("Previous track"));
    m_prevButton->setFocusPolicy(Qt::TabFocus);
    controlsLayout->addWidget(m_prevButton);

    m_playButton = new QToolButton(this);
    m_playButton->setProperty("uiRole", "ghost");
    m_playButton->setIcon(AppIcons::icon("play", 17));
    m_playButton->setIconSize(QSize(17, 17));
    m_playButton->setFixedSize(28, 24);
    m_playButton->setToolTip(tr("Play / pause"));
    m_playButton->setFocusPolicy(Qt::TabFocus);
    controlsLayout->addWidget(m_playButton);

    m_stopButton = new QToolButton(this);
    m_stopButton->setObjectName("stopButton");
    m_stopButton->setProperty("uiRole", "ghost");
    m_stopButton->setIcon(AppIcons::icon("square", 15));
    m_stopButton->setIconSize(QSize(15, 15));
    m_stopButton->setFixedSize(26, 24);
    m_stopButton->setToolTip(tr("Stop: the light show fades to black"));
    m_stopButton->setFocusPolicy(Qt::TabFocus);
    controlsLayout->addWidget(m_stopButton);

    m_nextButton = new QToolButton(this);
    m_nextButton->setProperty("uiRole", "ghost");
    m_nextButton->setIcon(AppIcons::icon("skip-forward", 16));
    m_nextButton->setIconSize(QSize(16, 16));
    m_nextButton->setFixedSize(26, 24);
    m_nextButton->setToolTip(tr("Next track"));
    m_nextButton->setFocusPolicy(Qt::TabFocus);
    controlsLayout->addWidget(m_nextButton);

    controlsLayout->addSpacing(4);

    m_volumeButton = new QToolButton(this);
    m_volumeButton->setProperty("uiRole", "ghost");
    m_volumeButton->setIcon(AppIcons::icon("volume-2", 16));
    m_volumeButton->setIconSize(QSize(16, 16));
    m_volumeButton->setFixedSize(24, 24);
    m_volumeButton->setToolTip(tr("Mute / unmute"));
    m_volumeButton->setFocusPolicy(Qt::TabFocus);
    controlsLayout->addWidget(m_volumeButton);

    m_volumeSlider = new QSlider(Qt::Horizontal, this);
    m_volumeSlider->setRange(0, 100);
    m_volumeSlider->setValue(100);
    m_volumeSlider->setMinimumWidth(24);
    m_volumeSlider->setMaximumWidth(76);
    m_volumeSlider->setToolTip(tr("Player volume"));
    m_volumeSlider->setFocusPolicy(Qt::TabFocus);
    controlsLayout->addWidget(m_volumeSlider);
    controlsLayout->addSpacing(4);

    // always reachable: planned shows are prepared in Design mode, before
    // any preset exists
    m_playlistButton = new QToolButton(this);
    m_playlistButton->setObjectName("playlistButton");
    m_playlistButton->setText(tr("PLAYLIST"));
    m_playlistButton->setToolTip(tr("Import analysed Stem Mixer songs (.smpkg) and play them as a planned light show"));
    QFont playlistFont = font();
    playlistFont.setPixelSize(9);
    playlistFont.setBold(true);
    m_playlistButton->setFont(playlistFont);
    m_playlistButton->setFixedHeight(20);
    m_playlistButton->setFocusPolicy(Qt::TabFocus);
    controlsLayout->addWidget(m_playlistButton);

    // the running show: order, search and "play next" in a small window
    m_showListButton = new QToolButton(this);
    m_showListButton->setObjectName("showListButton");
    m_showListButton->setProperty("uiRole", "ghost");
    m_showListButton->setIcon(AppIcons::icon("list-ordered", 16));
    m_showListButton->setIconSize(QSize(16, 16));
    m_showListButton->setFixedSize(26, 24);
    m_showListButton->setToolTip(tr("Pop out the playlist: search songs, change the order, play a song next"));
    m_showListButton->setFocusPolicy(Qt::TabFocus);
    m_showListButton->setVisible(m_doc->mode() == Doc::Operate);
    controlsLayout->addWidget(m_showListButton);

    controlsLayout->addStretch(1);

    m_sceneLabel = new QLabel(tr("No preset"), this);
    m_sceneLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_sceneLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_sceneLabel->setFont(smallFont);
    controlsLayout->addWidget(m_sceneLabel, 1);
    controlsLayout->addSpacing(3);
    m_beatIndicator = new BeatIndicatorWidget(this);
    controlsLayout->addWidget(m_beatIndicator, 0, Qt::AlignVCenter);
    mainLayout->addLayout(controlsLayout);

    m_presetContainer = new QWidget(this);
    m_presetContainer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_presetLayout = new FlowLayout(m_presetContainer, 2, 2, 2);
    buildOperatorBar();
    buildVisualBar();
    buildControlBank();
    // a playlist started from its first song starts the show from scratch:
    // same playlist, same show
    connect(MusicPlaylistPlayer::instance(), &MusicPlaylistPlayer::restartedFromTop, this, [this]()
    {
        if (m_concept != NULL)
            m_concept->reset();
    });
    mainLayout->addWidget(m_operatorBar);
    mainLayout->addWidget(m_visualBar);
    mainLayout->addWidget(m_controlBank);
    mainLayout->addWidget(m_headBar);
    mainLayout->addWidget(m_presetContainer);

    mainLayout->addStretch(1);

    connect(m_enableSwitch, &QAbstractButton::toggled,
            this, &VCLiveMusic::slotEnableClicked);
    connect(m_prevButton, &QToolButton::clicked,
            this, &VCLiveMusic::slotPrevClicked);
    connect(m_playButton, &QToolButton::clicked,
            this, &VCLiveMusic::slotPlayClicked);
    connect(m_nextButton, &QToolButton::clicked,
            this, &VCLiveMusic::slotNextClicked);
    connect(m_playlistButton, &QToolButton::clicked, this, [this]()
    {
        if (m_presets.isEmpty() && ensureDefaultPreset())
            m_doc->setModified();
        MusicPlaylistDialog::showPlaylist(this);
    });
    connect(m_showListButton, &QToolButton::clicked, this, [this]() { MusicShowList::toggle(this); });
    connect(m_stopButton, &QToolButton::clicked,
            this, &VCLiveMusic::slotStopClicked);
    connect(MusicPlaylistPlayer::instance(), &MusicPlaylistPlayer::stateChanged,
            this, &VCLiveMusic::updatePlaybackControls);
    connect(MusicPlaylistPlayer::instance(), &MusicPlaylistPlayer::itemsChanged,
            this, &VCLiveMusic::updatePlaybackControls);
    connect(MusicPlaylistPlayer::instance(), &MusicPlaylistPlayer::currentChanged,
            this, &VCLiveMusic::updatePlaybackControls);
    connect(m_volumeButton, &QToolButton::clicked,
            this, &VCLiveMusic::slotVolumeButtonClicked);
    connect(m_volumeSlider, &QSlider::valueChanged,
            this, &VCLiveMusic::slotVolumeSliderChanged);
    connect(m_volumeSlider, &QSlider::sliderReleased, this, [this]()
    {
        if (m_volumeDebounce->isActive())
        {
            m_volumeDebounce->stop();
            slotVolumeDebounce();
        }
    });

    connect(m_client, &SongRequestClient::playerChanged,
            this, &VCLiveMusic::slotPlayerChanged);
    connect(m_client, &SongRequestClient::songAnalysisReady,
            this, &VCLiveMusic::slotSongAnalysisReady);
    connect(m_client, &SongRequestClient::thumbnailReady,
            this, &VCLiveMusic::slotThumbnailReady);
    connect(m_client, &SongRequestClient::statusChanged, this, [this]()
    {
        updateUI(m_lastInfo);
        updatePlaybackControls();
    });
    connect(Theme::instance(), &Theme::changed, this, [this]()
    {
        update();
        updateUI(m_lastInfo);
    });

    // the show uses the fixtures of the open workspace: follow the patch
    connect(m_doc, &Doc::fixtureAdded, this, &VCLiveMusic::slotFixturesChanged);
    connect(m_doc, &Doc::fixtureRemoved, this, &VCLiveMusic::slotFixturesChanged);
    connect(m_doc, &Doc::fixtureChanged, this, &VCLiveMusic::slotFixturesChanged);
    m_fixtureStamp = fixtureStamp();

    // Follow calibrated stage/room geometry so moving heads aim at real
    // stage and room points instead of using raw pan/tilt percentages.
    if (StageGeometry *sg = StageGeometry::instance())
    {
        connect(sg, &StageGeometry::stageChanged,
                this, &VCLiveMusic::refreshStageCalibration);
        connect(sg, &StageGeometry::fixturesChanged,
                this, &VCLiveMusic::refreshStageCalibration);
        connect(sg, &StageGeometry::fixturePositionChanged, this,
                [this](quint32, double, double, double)
        {
            refreshStageCalibration();
        });
    }
    refreshStageCalibration();

    // Music Mode concept engine: positions from the 3D view
    if (Preview3D *preview = Preview3D::instance())
    {
        if (preview->fixtureScene() != NULL)
            connect(preview->fixtureScene(), &FixtureScene::changed, this, [this]()
            {
                m_conceptLayoutDirty = true;
            });
    }

    m_renderTimer->setInterval(33); // ~30 fps, smooth movement without flooding DMX
    connect(m_renderTimer, &QTimer::timeout, this, &VCLiveMusic::slotTick);
    m_positionClock.start();
    m_renderTimer->start();

    s_widgetCount++;
    s_widgets.append(this);

    // A brand new widget starts with a useful "whole stage" preset so the
    // show is literally set-and-forget once the user turns it on.
    ensureDefaultPreset();

    enableWidgetUI(false);
    updateUI(m_lastInfo);
    // Keep now-playing metadata and thumbnails live in both Design and
    // Operate mode; only DMX output is gated by Operate mode.
    startTracking();
}

VCLiveMusic::~VCLiveMusic()
{
    delete m_focusDialog;
    m_renderTimer->stop();
    m_source->unsetAll();
    m_source->setOutputEnabled(false);
    delete m_source;
    delete m_engine;
    if (m_localAudio)
        MusicDataServer::instance()->requestLocalAudio(m_doc, false);
    MusicDataServer::instance()->detachConsumer(m_consumer);
    delete m_concept;

    resetPresets();
    s_widgetCount--;
    s_widgets.removeAll(this);
    if (Preview3D *preview = Preview3D::instance())
        preview->refreshBooth();
    stopTrackingIfUnused();
}

void VCLiveMusic::enableWidgetUI(bool enable)
{
    m_enableSwitch->setEnabled(enable);
    m_presetContainer->setEnabled(enable);
    if (m_operatorBar != NULL)
        m_operatorBar->setEnabled(enable);
    if (m_headBar != NULL)
        m_headBar->setEnabled(enable);
    if (m_controlBank != NULL)
        m_controlBank->setEnabled(enable);
    if (enable == false && m_concept != NULL && m_concept->director().headTest())
        conceptControl(QStringLiteral("head_test"), false);
    if (enable == false)
        delete m_focusDialog;
    m_showListButton->setVisible(m_doc->mode() == Doc::Operate);
    updatePlaybackControls();
}

void VCLiveMusic::updatePlaybackControls()
{
    const bool uiEnabled = m_enableSwitch->isEnabled();
    const bool configured = (m_client != NULL && m_client->isConfigured());
    const bool controls = uiEnabled && configured;

    // the playlist also plays in Design mode, like in its own window
    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    const bool playlist = playlistControls();
    const bool active = playlist && player->state() != MusicPlaylistPlayer::Stopped;
    const bool playing = playlist ? player->state() == MusicPlaylistPlayer::Playing : m_playback.playing;
    const bool seekable = active && conceptMode();

    m_prevButton->setEnabled(playlist ? active : controls);
    m_playButton->setEnabled(playlist || controls);
    m_nextButton->setEnabled(playlist ? active && player->currentIndex() + 1 < player->count() : controls);
    m_stopButton->setVisible(playlist);
    m_stopButton->setEnabled(active);
    m_playButton->setIcon(AppIcons::icon(playing ? "pause" : "play", 17));
    m_playButton->setToolTip(playing ? tr("Pause") : (playlist ? tr("Play playlist") : tr("Play")));
    m_progressBar->setFixedHeight(seekable ? 8 : 4);
    m_progressBar->setCursor(seekable ? Qt::PointingHandCursor : Qt::ArrowCursor);
    m_progressBar->setToolTip(seekable ? tr("Click to jump to this position") : QString());

    const double volume = qBound(0.0, playlist ? player->volume() : m_playback.volume, 1.0);
    m_volumeButton->setIcon(AppIcons::icon(volume > 0.01 ? "volume-2" : "volume-x", 16));
    if (m_volumeSlider->isSliderDown() == false && m_volumeDebounce->isActive() == false)
    {
        const bool syncing = m_syncingControls;
        m_syncingControls = true;
        m_volumeSlider->setValue(int(volume * 100.0 + 0.5));
        m_syncingControls = syncing;
        m_pendingVolume = int(volume * 100.0 + 0.5);
    }

    const bool volumeEnabled = playlist || (controls && m_playback.canControlVolume);
    m_volumeButton->setEnabled(volumeEnabled);
    m_volumeSlider->setEnabled(volumeEnabled);
}

bool VCLiveMusic::playlistControls() const
{
    const MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    if (player->count() == 0)
        return false;
    // a stopped playlist leaves the buttons to a player that is running
    return player->state() != MusicPlaylistPlayer::Stopped || m_playback.playing == false;
}

void VCLiveMusic::seekPlaylist(double fraction)
{
    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    if (player->state() == MusicPlaylistPlayer::Stopped || player->duration() <= 0.0)
        return;
    player->seek(qBound(0.0, fraction, 1.0) * player->duration());
}

bool VCLiveMusic::eventFilter(QObject *object, QEvent *event)
{
    if (object == m_progressBar && conceptMode() && playlistControls()
            && MusicPlaylistPlayer::instance()->state() != MusicPlaylistPlayer::Stopped
            && (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonRelease
                || event->type() == QEvent::MouseMove))
    {
        const QMouseEvent *mouse = static_cast<QMouseEvent *>(event);
        const double x = mouse->pos().x();
        const double fraction = x / qMax(1, m_progressBar->width());
        if (event->type() == QEvent::MouseButtonPress && mouse->button() == Qt::LeftButton)
            m_seekFraction = fraction;
        else if (event->type() == QEvent::MouseMove && m_seekFraction >= 0.0)
            m_seekFraction = fraction;
        else if (event->type() == QEvent::MouseButtonRelease && m_seekFraction >= 0.0)
        {
            m_seekFraction = -1.0;
            seekPlaylist(fraction);
        }
        if (m_seekFraction >= 0.0)
            m_progressBar->setValue(int(qBound(0.0, m_seekFraction, 1.0) * 1000.0));
        return true;    // do not start dragging the widget
    }
    return VCWidget::eventFilter(object, event);
}

QList<QPair<quint32, const void *> > VCLiveMusic::fixtureStamp() const
{
    QList<QPair<quint32, const void *> > stamp;
    for (const Fixture *fixture : m_doc->fixtures())
        stamp << qMakePair(fixture->id(), static_cast<const void *>(fixture));
    return stamp;
}

void VCLiveMusic::slotFixturesChanged()
{
    for (VCLiveMusicPreset *preset : m_presets)
        preset->syncFixtures(m_doc);
    m_fixtureStamp = fixtureStamp();
    // a widget added before the first fixture starts to work now
    if (m_presets.isEmpty() && ensureDefaultPreset() && m_currentPresetIndex < 0)
        setCurrentPresetIndex(0);
    // the rig keeps pointers to the fixtures: rebuild it in any case
    applyCurrentPreset();
    updateUI(m_lastInfo);
}

void VCLiveMusic::setLiveEnabled(bool enabled)
{
    if (m_liveEnabled == enabled)
        return;

    m_liveEnabled = enabled;
    m_enableSwitch->setChecked(enabled);

    if (enabled)
    {
        if (m_currentPresetIndex < 0 && m_presets.isEmpty() == false)
            setCurrentPresetIndex(0);
        applyCurrentPreset();
        if (mode() == Doc::Operate)
        {
            startTracking();
            m_positionClock.restart();
            if (m_renderTimer->isActive() == false)
                m_renderTimer->start();
        }
    }
    else
    {
        clearOutput();
    }

    updateLocalAudio();
    updateFeedback();
    updateUI(m_lastInfo);
    update();
}

bool VCLiveMusic::liveEnabled() const
{
    return m_liveEnabled;
}

void VCLiveMusic::toggleLiveEnabled()
{
    setLiveEnabled(!m_liveEnabled);
}

void VCLiveMusic::startTracking()
{
    if (m_client != NULL)
        m_client->startLiveTracking();
}

void VCLiveMusic::stopTrackingIfUnused()
{
    if (s_widgetCount <= 0 && m_client != NULL)
        m_client->stopLiveTracking();
}

/*********************************************************************
 * Presets
 *********************************************************************/

QList<VCLiveMusicPreset *> VCLiveMusic::presets() const
{
    return m_presets;
}

void VCLiveMusic::addPreset(const VCLiveMusicPreset &preset)
{
    VCLiveMusicPreset *copy = new VCLiveMusicPreset(preset);
    m_presets.append(copy);
    std::sort(m_presets.begin(), m_presets.end(), VCLiveMusicPreset::compare);
    rebuildPresetWidgets();

    if (m_currentPresetIndex < 0)
        setCurrentPresetIndex(0);
}

bool VCLiveMusic::ensureDefaultPreset()
{
    if (m_presets.isEmpty() == false)
        return true;
    if (m_doc == NULL || m_doc->fixtures().isEmpty())
        return false;

    VCLiveMusicPreset preset(presetInputBaseId);
    preset.m_name = tr("Full stage");
    preset.addShowFixtures(m_doc);
    addPreset(preset);
    return true;
}

VCLiveMusic *VCLiveMusic::showWidget()
{
    for (VCLiveMusic *widget : s_widgets)
    {
        if (widget->showIssue() == ShowReady)
            return widget;
    }
    for (VCLiveMusic *widget : s_widgets)
    {
        if (widget->conceptMode())
            return widget;
    }
    return s_widgets.isEmpty() ? NULL : s_widgets.first();
}

VCLiveMusic::ShowIssue VCLiveMusic::showIssue() const
{
    const VCLiveMusicPreset *preset = currentPreset();
    if (preset == NULL)
        return m_doc == NULL || m_doc->fixtures().isEmpty() ? NoFixtures : NotStarted;
    if (conceptMode() == false)
        return ClassicEngine;
    bool found = false;
    for (const LiveMusic::FixtureConfig &config : preset->m_fixtures)
        found = found || (m_doc != NULL && m_doc->fixture(config.fixtureId) != NULL);
    if (found == false)
        return m_doc == NULL || m_doc->fixtures().isEmpty() ? NoFixtures : EmptyPreset;
    if (m_doc->mode() != Doc::Operate || m_liveEnabled == false)
        return NotStarted;
    return ShowReady;
}

void VCLiveMusic::startShow()
{
    if (ensureDefaultPreset() == false)
        return;
    if (m_doc->mode() != Doc::Operate)
        m_doc->setMode(Doc::Operate);
    setLiveEnabled(true);
}

void VCLiveMusic::resetPresets()
{
    for (QPushButton *button : m_presetButtons.keys())
        delete button;
    m_presetButtons.clear();

    for (VCLiveMusicPreset *preset : m_presets)
    {
        if (preset->m_inputSource.isNull() == false)
            setInputSource(QSharedPointer<QLCInputSource>(), preset->m_id);
        delete preset;
    }
    m_presets.clear();
    m_currentPresetIndex = -1;
}

void VCLiveMusic::setCurrentPresetIndex(int index)
{
    if (index < 0 || index >= m_presets.size())
        index = m_presets.isEmpty() ? -1 : 0;

    m_currentPresetIndex = index;
    applyCurrentPreset();
    updateFeedback();
    updateUI(m_lastInfo);
    update();
}

int VCLiveMusic::currentPresetIndex() const
{
    return m_currentPresetIndex;
}

VCLiveMusicPreset *VCLiveMusic::currentPreset() const
{
    if (m_currentPresetIndex < 0 || m_currentPresetIndex >= m_presets.size())
        return NULL;
    return m_presets.at(m_currentPresetIndex);
}

void VCLiveMusic::rebuildPresetWidgets()
{
    for (QPushButton *button : m_presetButtons.keys())
        delete button;
    m_presetButtons.clear();

    for (VCLiveMusicPreset *preset : m_presets)
    {
        QPushButton *button = new QPushButton(m_presetContainer);
        button->setText(fontMetrics().elidedText(preset->m_name, Qt::ElideRight, 96));
        button->setToolTip(preset->m_name);
        button->setCheckable(true);
        button->setAutoDefault(false);
        button->setMinimumWidth(56);
        button->setMaximumWidth(130);
        button->setFocusPolicy(Qt::TabFocus);
        m_presetLayout->addWidget(button);
        m_presetButtons.insert(button, preset);
        connect(button, &QPushButton::clicked,
                this, &VCLiveMusic::slotPresetClicked);

        if (preset->m_inputSource.isNull() == false)
            setInputSource(preset->m_inputSource, preset->m_id);
        else
            setInputSource(QSharedPointer<QLCInputSource>(), preset->m_id);
    }
}

void VCLiveMusic::applyCurrentPreset()
{
    refreshStageCalibration();

    applyConceptPreset();

    VCLiveMusicPreset *preset = currentPreset();
    if (preset == NULL)
    {
        m_engine->setFixtures(QList<LiveMusic::FixtureConfig>());
        return;
    }

    m_engine->setSettings(preset->m_settings);
    m_engine->setFixtures(preset->m_fixtures);
    m_engine->setSong(m_song);
    m_engine->setPlayback(m_playback);
    m_engine->invalidate();
}

void VCLiveMusic::refreshStageCalibration()
{
    LiveMusic::StageCalibration calibration;
    if (conceptMode())
        m_conceptLayoutDirty = true;
    StageGeometry *sg = StageGeometry::instance();
    if (sg != NULL)
    {
        const StageGeom::Stage st = sg->stage();
        const StageGeom::Room room = sg->room();
        calibration.stageWidth = st.sx();
        calibration.stageDepth = st.sy();
        calibration.roomMinX = room.minX();
        calibration.roomMaxX = room.maxX();
        calibration.roomMinY = room.minY();
        calibration.roomMaxY = room.maxY();
        calibration.roomMinZ = room.minZ();
        calibration.roomMaxZ = room.maxZ();

        for (quint32 id : sg->calibratedFixtureIds())
        {
            double x = 0, y = 0, z = 0;
            double panK = 0, panT = 0, tiltK = 0, tiltT = 0;
            int panCh = -1, tiltCh = -1, dimCh = -1;
            if (sg->fixtureAimData(id, x, y, z, panK, panT, tiltK, tiltT,
                                   panCh, tiltCh, dimCh) == false)
                continue;
            LiveMusic::CalibratedMovingHead head;
            head.fixtureId = id;
            head.x = x;
            head.y = y;
            head.z = z;
            head.panK = panK;
            head.panT = panT;
            head.tiltK = tiltK;
            head.tiltT = tiltT;
            calibration.heads.insert(id, head);
        }
    }
    m_engine->setStageCalibration(calibration);
}

/*********************************************************************
 * Clipboard
 *********************************************************************/

VCWidget *VCLiveMusic::createCopy(VCWidget *parent) const
{
    Q_ASSERT(parent != NULL);

    VCLiveMusic *copy = new VCLiveMusic(parent, m_doc);
    if (copy->copyFrom(this) == false)
    {
        delete copy;
        copy = NULL;
    }
    return copy;
}

bool VCLiveMusic::copyFrom(const VCWidget *widget)
{
    const VCLiveMusic *other = qobject_cast<const VCLiveMusic *>(widget);
    if (other == NULL)
        return false;

    resetPresets();
    for (VCLiveMusicPreset *preset : other->presets())
        addPreset(*preset);

    setCurrentPresetIndex(other->currentPresetIndex());
    setEnableKeySequence(other->enableKeySequence());
    setLiveEnabled(other->liveEnabled());
    m_focusCurves = other->m_focusCurves;
    applyConceptPreset();

    return VCWidget::copyFrom(widget);
}

/*********************************************************************
 * Properties
 *********************************************************************/

void VCLiveMusic::editProperties()
{
    ensureDefaultPreset();

    VCLiveMusicProperties properties(this, m_doc);
    if (properties.exec() == QDialog::Accepted)
        m_doc->setModified();
}

void VCLiveMusic::setEnableKeySequence(const QKeySequence &keySequence)
{
    m_enableKeySequence = QKeySequence(keySequence);
}

QKeySequence VCLiveMusic::enableKeySequence() const
{
    return m_enableKeySequence;
}

QSharedPointer<QLCInputSource> VCLiveMusic::enableInputSource() const
{
    return inputSource(enableInputSourceId);
}

/*********************************************************************
 * QLC mode
 *********************************************************************/

void VCLiveMusic::slotModeChanged(Doc::Mode mode)
{
    if (mode == Doc::Operate)
    {
        enableWidgetUI(true);
        startTracking();
        m_positionClock.restart();
        m_renderTimer->start();
        if (m_liveEnabled)
            applyCurrentPreset();
        updateFeedback();
        updateUI(m_lastInfo);
    }
    else
    {
        clearOutput();
        enableWidgetUI(false);
    }
    updateLocalAudio();

    VCWidget::slotModeChanged(mode);
}

/*********************************************************************
 * Live data
 *********************************************************************/

void VCLiveMusic::slotPlayerChanged(const LiveMusic::Playback &playback)
{
    const bool songChanged = (m_song.id != playback.id);
    m_playback = playback;
    m_positionClock.restart();

    if (songChanged)
    {
        m_song = LiveMusic::Song();
        m_song.id = playback.id;
        m_song.title = playback.title;
        m_song.artist = playback.artist;
        m_song.album = playback.album;
        m_song.genre = playback.genre;
        m_song.duration = playback.duration;
        m_engine->setSong(m_song);
        m_thumbnail->clear();

        if (playback.id.isEmpty() == false)
        {
            const QImage cached = m_client->thumbnail(playback.id);
            if (cached.isNull() == false)
                m_thumbnail->setImage(cached);
        }
    }

    m_engine->setPlayback(m_playback);
    if (m_liveEnabled)
    {
        if (m_currentPresetIndex < 0 && m_presets.isEmpty() == false)
            setCurrentPresetIndex(0);
    }

    updatePlaybackControls();
    updateUI(m_engine->frameInfo(m_playback.position));
}

void VCLiveMusic::slotSongAnalysisReady(const QString &songKey,
                                        const LiveMusic::Song &song)
{
    // Ignore late analysis results for a track that is no longer current.
    if (m_playback.id.isEmpty() == false && songKey != m_playback.id)
        return;

    m_song = song;
    if (m_song.id.isEmpty())
        m_song.id = songKey;
    if (m_song.title.isEmpty())
        m_song.title = m_playback.title;
    if (m_song.artist.isEmpty())
        m_song.artist = m_playback.artist;
    if (m_playback.duration <= 0.0)
        m_playback.duration = m_song.duration;
    m_engine->setSong(m_song);
    m_engine->setPlayback(m_playback);
    applyCurrentPreset();
    updateUI(m_engine->frameInfo(m_playback.position));
}

void VCLiveMusic::slotThumbnailReady(const QString &songKey,
                                     const QImage &thumbnail)
{
    if (m_playback.id.isEmpty() || songKey != m_playback.id)
        return;
    if (thumbnail.isNull())
        m_thumbnail->clear();
    else
        m_thumbnail->setImage(thumbnail);
}

void VCLiveMusic::slotTick()
{
    // remapping replaces all fixtures of the workspace without a signal
    if (fixtureStamp() != m_fixtureStamp)
        slotFixturesChanged();

    if (conceptMode())
    {
        const bool operate = m_doc->mode() == Doc::Operate && isDisabled() == false && isEnabled();
        // the speed test also works while the show is off
        renderConcept(operate && (m_liveEnabled || m_concept->director().headTest()
                                  || m_concept->director().focusTest().on));
        return;
    }

    if (m_doc->mode() != Doc::Operate || isDisabled() || isEnabled() == false)
    {
        if (m_outputActive)
            clearOutput();
        double position = m_playback.position;
        if (m_playback.playing)
        {
            position += m_positionClock.elapsed() / 1000.0;
            if (m_playback.duration > 0.0)
                position = qMin(position, m_playback.duration);
        }
        updateUI(m_engine->frameInfo(position));
        return;
    }

    if (m_liveEnabled == false)
    {
        if (m_outputActive)
            clearOutput();
        double position = m_playback.position;
        if (m_playback.playing)
        {
            position += m_positionClock.elapsed() / 1000.0;
            if (m_playback.duration > 0.0)
                position = qMin(position, m_playback.duration);
        }
        updateUI(m_engine->frameInfo(position));
        return;
    }

    if (m_playback.playing == false)
    {
        if (m_outputActive)
            clearOutput();
        m_engine->setPlayback(m_playback);
        updateUI(m_engine->frameInfo(m_playback.position));
        return;
    }

    m_source->setOutputEnabled(true);

    double position = m_playback.position + m_positionClock.elapsed() / 1000.0;
    if (m_playback.duration > 0.0)
        position = qMin(position, m_playback.duration);

    m_engine->setPlayback(m_playback);
    refreshStageCalibration();

    LiveMusic::FrameInfo info;
    const QMap<QPair<quint32, quint32>, uchar> frame = m_engine->render(position, &info);
    m_lastInfo = info;

    // Remove channels that were in the previous frame but are no longer used
    // (scene changes, feature switches, preset changes...).
    QList<QPair<quint32, quint32> > frameKeys = frame.keys();
    for (const QPair<quint32, quint32> &key : m_lastFrameKeys)
    {
        if (frame.contains(key) == false)
            m_source->unset(key.first, key.second);
    }

    QMapIterator<QPair<quint32, quint32>, uchar> it(frame);
    while (it.hasNext())
    {
        it.next();
        m_source->set(it.key().first, it.key().second, it.value());
    }
    m_lastFrameKeys = frameKeys;
    m_outputActive = (frame.isEmpty() == false);

    updateUI(info);
}

void VCLiveMusic::clearOutput()
{
    if (m_outputActive)
    {
        m_source->unsetAll();
        m_lastFrameKeys.clear();
        m_outputActive = false;
    }
    m_source->setOutputEnabled(false);
}

void VCLiveMusic::updateUI(const LiveMusic::FrameInfo &info)
{
    if (conceptMode())
    {
        updateConceptUI();
        return;
    }

    if (m_beatIndicator != NULL)
    {
        const bool beatKnown = (m_song.bpm > 20.0
                                || m_song.bpmSegments.isEmpty() == false);
        static_cast<BeatIndicatorWidget *>(m_beatIndicator)->setBeat(
                    m_playback.playing, beatKnown, info.bpm,
                    info.beatPhase, info.beat, info.tempoStable,
                    info.drop > 0.15);
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - m_lastUIUpdate < 90 && m_lastUIUpdate != 0)
        return;
    m_lastUIUpdate = now;

    Theme *theme = Theme::instance();

    QString title = m_playback.title;
    if (title.isEmpty())
        title = m_song.title;
    QString artist = m_playback.artist;
    if (artist.isEmpty())
        artist = m_song.artist;

    QString song;
    if (title.isEmpty())
    {
        if (m_client->isConfigured() == false)
            song = tr("SongRequest not configured");
        else if (m_client->status() == SongRequestClient::Disconnected)
            song = tr("SongRequest disconnected");
        else
            song = m_liveEnabled ? tr("Waiting for SongRequest...") : tr("Live music show off");
    }
    else
        song = title;
    m_songLabel->setText(m_songLabel->fontMetrics().elidedText(
                             song, Qt::ElideRight, qMax(40, m_songLabel->width() - 4)));
    m_songLabel->setToolTip(artist.isEmpty() ? song : QString("%1 — %2").arg(title, artist));

    // Show the local segmented BPM when the engine is following a tempo
    // segment; fall back to the global song BPM before analysis arrives.
    const double bpm = (info.bpm > 20.0) ? info.bpm : m_song.bpm;
    QString infoText;
    if (artist.isEmpty() == false)
        infoText = artist + QString("  •  ");
    infoText += tr("%1 BPM  •  %2  •  %3")
            .arg(bpm > 0 ? QString::number(bpm, 'f', 1) : QString("--"))
            .arg(LiveMusic::sectionName(info.section))
            .arg(LiveMusic::styleName(info.style));
    if (info.drop > 0.1)
        infoText += tr("  •  DROP");
    m_infoLabel->setText(m_infoLabel->fontMetrics().elidedText(
                             infoText, Qt::ElideRight, qMax(40, m_infoLabel->width() - 2)));

    VCLiveMusicPreset *preset = currentPreset();
    m_sceneLabel->setText(QString("%1  •  %2")
            .arg(preset != NULL ? preset->m_name : tr("no preset"))
            .arg(m_playback.playing ? LiveMusic::sceneName(info.scene) : tr("idle")));
    m_sceneLabel->setToolTip(m_sceneLabel->text());

    const double duration = m_playback.duration > 0.0 ? m_playback.duration : m_song.duration;
    const double position = qBound(0.0, info.position, duration > 0.0 ? duration : info.position);
    m_timeLabel->setText(QString("%1 / %2")
            .arg(QTime(0, 0).addSecs(int(position)).toString("mm:ss"))
            .arg(duration > 0.0 ? QTime(0, 0).addSecs(int(duration)).toString("mm:ss") : "--:--"));

    if (duration > 0.0)
        m_progressBar->setValue(int(qBound(0.0, position / duration, 1.0) * 1000.0));
    else
        m_progressBar->setValue(0);

    m_enableSwitch->setChecked(m_liveEnabled);

    m_liveLabel->setStyleSheet(QString("color: %1;").arg(
            (m_liveEnabled ? theme->accent() : theme->color(Theme::TextDim)).name()));

    updatePlaybackControls();

    for (QPushButton *button : m_presetButtons.keys())
    {
        VCLiveMusicPreset *buttonPreset = m_presetButtons.value(button);
        button->setChecked(buttonPreset == preset);
    }

    if (m_liveEnabled && m_client->isConfigured() == false)
        m_infoLabel->setToolTip(tr("Configure SongRequest in the Inputs/Outputs toolbar first."));
    else
        m_infoLabel->setToolTip(QString());
}

/*********************************************************************
 * Playback controls
 *********************************************************************/

void VCLiveMusic::slotPrevClicked()
{
    if (playlistControls())
        MusicPlaylistPlayer::instance()->previous();
    else if (m_client != NULL)
        m_client->previous();
}

void VCLiveMusic::slotPlayClicked()
{
    if (playlistControls())
    {
        MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
        if (player->state() == MusicPlaylistPlayer::Playing)
            player->pause();
        else
            player->play();
    }
    else if (m_client != NULL)
        m_client->playPause();
}

void VCLiveMusic::slotStopClicked()
{
    MusicPlaylistPlayer::instance()->stop();
}

void VCLiveMusic::slotNextClicked()
{
    if (playlistControls())
        MusicPlaylistPlayer::instance()->next();
    else if (m_client != NULL)
        m_client->next();
}

void VCLiveMusic::slotVolumeButtonClicked()
{
    if (playlistControls())
    {
        MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
        if (player->volume() > 0.01)
        {
            m_lastVolumeBeforeMute = player->volume();
            player->setVolume(0.0);
        }
        else
            player->setVolume(m_lastVolumeBeforeMute > 0.01 ? m_lastVolumeBeforeMute : 1.0);
        updatePlaybackControls();
        return;
    }
    if (m_client == NULL)
        return;
    if (m_playback.volume > 0.01)
    {
        m_lastVolumeBeforeMute = m_playback.volume;
        m_client->setVolume(0.0);
    }
    else
    {
        m_client->setVolume(m_lastVolumeBeforeMute > 0.01 ? m_lastVolumeBeforeMute : 1.0);
    }
}

void VCLiveMusic::slotVolumeSliderChanged(int value)
{
    if (m_syncingControls)
        return;
    m_pendingVolume = value;
    if (playlistControls())
    {
        // local playback: no need to wait for the end of the movement
        MusicPlaylistPlayer::instance()->setVolume(value / 100.0);
        if (value > 0)
            m_lastVolumeBeforeMute = value / 100.0;
        return;
    }
    m_volumeDebounce->start();
}

void VCLiveMusic::slotVolumeDebounce()
{
    if (m_client == NULL)
        return;
    const double volume = qBound(0.0, m_pendingVolume / 100.0, 1.0);
    if (volume > 0.01)
        m_lastVolumeBeforeMute = volume;
    m_client->setVolume(volume);
}

/*********************************************************************
 * External input
 *********************************************************************/

void VCLiveMusic::updateFeedback()
{
    sendFeedback(m_liveEnabled ? UCHAR_MAX : 0, enableInputSourceId);

    for (VCLiveMusicPreset *preset : m_presets)
    {
        QSharedPointer<QLCInputSource> src = inputSource(preset->m_id);
        if (src.isNull() || src->isValid() == false)
            continue;
        const bool selected = (preset == currentPreset());
        sendFeedback(selected ? src->feedbackValue(QLCInputFeedback::UpperValue)
                              : src->feedbackValue(QLCInputFeedback::LowerValue),
                     src);
    }
}

void VCLiveMusic::slotInputValueChanged(quint32 universe, quint32 channel, uchar value)
{
    if (acceptsInput() == false)
        return;

    const quint32 pagedCh = (page() << 16) | channel;

    if (checkInputSource(universe, pagedCh, value, sender(), enableInputSourceId))
    {
        setLiveEnabled(value >= 64);
        return;
    }

    for (int i = 0; i < m_presets.size(); i++)
    {
        VCLiveMusicPreset *preset = m_presets.at(i);
        QSharedPointer<QLCInputSource> src = inputSource(preset->m_id);
        if (src.isNull() || src->isValid() == false)
            continue;
        if (src->universe() == universe
                && src->channel() == pagedCh
                && value >= 64)
        {
            setCurrentPresetIndex(i);
            return;
        }
    }
}

void VCLiveMusic::slotKeyPressed(const QKeySequence &keySequence)
{
    if (acceptsInput() == false)
        return;

    if (m_enableKeySequence.isEmpty() == false && m_enableKeySequence == keySequence)
    {
        toggleLiveEnabled();
        return;
    }

    for (int i = 0; i < m_presets.size(); i++)
    {
        if (m_presets.at(i)->m_keySequence.isEmpty() == false
                && m_presets.at(i)->m_keySequence == keySequence)
        {
            setCurrentPresetIndex(i);
            return;
        }
    }
}

void VCLiveMusic::slotEnableClicked(bool checked)
{
    setLiveEnabled(checked);
}

void VCLiveMusic::slotPresetClicked()
{
    QPushButton *button = qobject_cast<QPushButton *>(sender());
    if (button == NULL)
        return;
    VCLiveMusicPreset *preset = m_presetButtons.value(button);
    if (preset == NULL)
        return;
    const int index = m_presets.indexOf(preset);
    if (index >= 0)
        setCurrentPresetIndex(index);
}

/*********************************************************************
 * Painting
 *********************************************************************/

void VCLiveMusic::paintEvent(QPaintEvent *e)
{
    Theme *theme = Theme::instance();

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF bounds = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const int radius = qMax(4, theme->radius());
    painter.setPen(QPen(m_liveEnabled ? theme->accent() : theme->color(Theme::Border),
                        m_liveEnabled ? 1.2 : 1.0));
    painter.setBrush(theme->color(Theme::SurfaceRaised));
    painter.drawRoundedRect(bounds, radius, radius);

    if (m_liveEnabled)
    {
        const double pulse = 1.0 - qBound(0.0, m_lastInfo.beatPhase, 1.0);
        QColor glow = theme->accent();
        glow.setAlpha(int(16 + pulse * 26.0));
        painter.setPen(Qt::NoPen);
        painter.setBrush(glow);
        painter.drawRoundedRect(bounds.adjusted(1, 1, -1, -1),
                                qMax(1, radius - 1), qMax(1, radius - 1));
    }
    painter.end();

    VCWidget::paintEvent(e);
}

/*********************************************************************
 * Load & Save
 *********************************************************************/

bool VCLiveMusic::loadXML(QXmlStreamReader &root)
{
    if (root.name() != KXMLQLCVCLiveMusic)
    {
        qWarning() << Q_FUNC_INFO << "Live Music node not found";
        return false;
    }

    loadXMLCommon(root);

    QList<VCLiveMusicPreset> newPresets;
    bool enabled = false;
    int currentPreset = -1;
    QMap<QString, MusicMode::FocusCurve> focusCurves;

    while (root.readNextStartElement())
    {
        if (root.name() == KXMLQLCWindowState)
        {
            int x = 0, y = 0, w = 0, h = 0;
            bool visible = true;
            loadXMLWindowState(root, &x, &y, &w, &h, &visible);
            setGeometry(x, y, w, h);
        }
        else if (root.name() == KXMLQLCVCWidgetAppearance)
        {
            loadXMLAppearance(root);
        }
        else if (root.name() == KXMLQLCVCLiveMusicEnabled)
        {
            enabled = (root.readElementText() == KXMLQLCTrue);
        }
        else if (root.name() == KXMLQLCVCLiveMusicCurrentPreset)
        {
            currentPreset = root.readElementText().toInt();
        }
        else if (root.name() == KXMLQLCVCLiveMusicEnableInput)
        {
            QString key = loadXMLSources(root, enableInputSourceId);
            if (key.isEmpty() == false)
                setEnableKeySequence(stripKeySequence(QKeySequence(key)));
        }
        else if (root.name() == KXMLQLCVCLiveMusicPreset)
        {
            VCLiveMusicPreset preset(presetInputBaseId);
            if (preset.loadXML(root))
                newPresets.append(preset);
        }
        else if (root.name() == KXMLQLCVCLiveMusicFocus)
        {
            const QString lamp = root.attributes().value(QStringLiteral("Lamp")).toString();
            MusicMode::FocusCurve curve;
            while (root.readNextStartElement())
            {
                const QXmlStreamAttributes a = root.attributes();
                const double distance = a.value(QStringLiteral("Distance")).toString().toDouble();
                if (root.name() == KXMLQLCVCLiveMusicFocusPoint && distance > 0.0)
                    MusicMode::addFocusPoint(curve, MusicMode::FocusPoint(qBound(1, a.value(QStringLiteral("Wheel")).toString().toInt(), 2), distance,
                                                                          qBound(0, a.value(QStringLiteral("Value")).toString().toInt(), 255)));
                root.skipCurrentElement();
            }
            if (lamp.isEmpty() == false && curve.isEmpty() == false)
                focusCurves.insert(lamp, curve);
        }
        else if (root.name() == KXMLQLCMusicPlaylist)
        {
            MusicPlaylistPlayer::instance()->loadXML(root);
        }
        else
        {
            qWarning() << Q_FUNC_INFO << "Unknown Live Music tag:" << root.name().toString();
            root.skipCurrentElement();
        }
    }

    // Older presets were saved before the dedicated white-bar accent
    // channels were classified. Automatically enable those channels on load
    // so NerveStrobe white bars work without re-editing the preset.
    if (m_doc != NULL)
    {
        for (VCLiveMusicPreset &preset : newPresets)
        {
            for (LiveMusic::FixtureConfig &config : preset.m_fixtures)
            {
                if (config.allChannels)
                    continue;
                Fixture *fixture = m_doc->fixture(config.fixtureId);
                if (fixture == NULL)
                    continue;
                for (quint32 ch = 0; ch < fixture->channels(); ch++)
                {
                    const QLCChannel *channel = fixture->channel(ch);
                    if (channel != NULL
                            && channel->name().contains("white bar",
                                                        Qt::CaseInsensitive))
                        config.allowedChannels.insert(ch);
                }
            }
        }
    }

    m_focusCurves = focusCurves;
    resetPresets();
    for (VCLiveMusicPreset &preset : newPresets)
    {
        preset.syncFixtures(m_doc);
        addPreset(preset);
    }

    if (m_presets.isEmpty() && m_doc != NULL && m_doc->fixtures().isEmpty() == false)
    {
        VCLiveMusicPreset preset(presetInputBaseId);
        preset.m_name = tr("Full stage");
        preset.addShowFixtures(m_doc);
        addPreset(preset);
        if (currentPreset < 0)
            currentPreset = 0;
    }

    setCurrentPresetIndex(currentPreset);
    setLiveEnabled(enabled);

    return true;
}

bool VCLiveMusic::saveXML(QXmlStreamWriter *doc)
{
    Q_ASSERT(doc != NULL);

    doc->writeStartElement(KXMLQLCVCLiveMusic);
    saveXMLCommon(doc);
    saveXMLWindowState(doc);
    saveXMLAppearance(doc);

    doc->writeTextElement(KXMLQLCVCLiveMusicEnabled,
                          m_liveEnabled ? KXMLQLCTrue : KXMLQLCFalse);
    if (m_currentPresetIndex >= 0)
        doc->writeTextElement(KXMLQLCVCLiveMusicCurrentPreset,
                              QString::number(m_currentPresetIndex));

    const QSharedPointer<QLCInputSource> enableSrc = inputSource(enableInputSourceId);
    if (m_enableKeySequence.isEmpty() == false
            || (enableSrc.isNull() == false && enableSrc->isValid()))
    {
        doc->writeStartElement(KXMLQLCVCLiveMusicEnableInput);
        if (m_enableKeySequence.isEmpty() == false)
            doc->writeTextElement(KXMLQLCVCWidgetKey, m_enableKeySequence.toString());
        saveXMLInput(doc, enableSrc);
        doc->writeEndElement();
    }

    for (VCLiveMusicPreset *preset : m_presets)
        preset->saveXML(doc);

    for (QMap<QString, MusicMode::FocusCurve>::const_iterator it = m_focusCurves.constBegin(); it != m_focusCurves.constEnd(); ++it)
    {
        doc->writeStartElement(KXMLQLCVCLiveMusicFocus);
        doc->writeAttribute(QStringLiteral("Lamp"), it.key());
        for (const MusicMode::FocusPoint &p : it.value())
        {
            doc->writeStartElement(KXMLQLCVCLiveMusicFocusPoint);
            doc->writeAttribute(QStringLiteral("Wheel"), QString::number(p.wheel));
            doc->writeAttribute(QStringLiteral("Distance"), QString::number(p.distance, 'f', 2));
            doc->writeAttribute(QStringLiteral("Value"), QString::number(p.value));
            doc->writeEndElement();
        }
        doc->writeEndElement();
    }

    if (MusicPlaylistPlayer::instance()->count() > 0)
        MusicPlaylistPlayer::instance()->saveXML(doc);

    doc->writeEndElement();
    return true;
}

void VCLiveMusic::postLoad()
{
    rebuildPresetWidgets();
    if (m_currentPresetIndex < 0 && m_presets.isEmpty() == false)
        setCurrentPresetIndex(0);
    else
        applyCurrentPreset();
}

/*********************************************************************
 * Music Mode concept engine
 *********************************************************************/

bool VCLiveMusic::conceptMode() const
{
    const VCLiveMusicPreset *preset = currentPreset();
    return preset != NULL && preset->m_concept.engine == LiveMusicConceptSettings::EngineConcept;
}

void VCLiveMusic::conceptControl(const QString &action, const QJsonValue &value)
{
    m_concept->control(action, value);
    if (VisualManager *visuals = VisualManager::instance())
        visuals->control(action, value);
    updateOperatorBar();
    updateVisualBar();
}

void VCLiveMusic::applyConceptPreset()
{
    QList<MusicMode::RigFixtureConfig> configs;
    VCLiveMusicPreset *preset = currentPreset();
    if (preset != NULL)
    {
        const LiveMusicConceptSettings &cs = preset->m_concept;
        for (const LiveMusic::FixtureConfig &fc : preset->m_fixtures)
        {
            MusicMode::RigFixtureConfig rc;
            rc.config = fc;
            rc.role = cs.roles.value(fc.fixtureId, MusicMode::RoleAuto);
            rc.fixtureClass = cs.classes.value(fc.fixtureId, -1);
            rc.focus = m_focusCurves.value(lampType(m_doc->fixture(fc.fixtureId)));
            configs << rc;
        }

        MusicMode::DirectorSettings ds = m_concept->settings();
        ds.venue = cs.venue;
        ds.genreOverride = cs.genreOverride;
        ds.harmonic = cs.harmonic;
        ds.expertFlash = cs.expertFlash;
        ds.expertFlashHz = cs.expertFlashHz;
        ds.riserFlashLimit = cs.riserFlashLimit;
        ds.atmosphereAvailable = cs.atmosphere;
        ds.allowFog = preset->m_settings.allowSmoke;
        ds.fogEnabled = cs.fogEnabled && preset->m_settings.allowSmoke;
        ds.variety = cs.variety;
        ds.allowStrobe = preset->m_settings.allowStrobe;
        ds.maxStrobeSec = preset->m_settings.maxStrobeSeconds;
        ds.fullBlackout = cs.fullBlackout;
        ds.energyBias = cs.energyBias;
        ds.headSpeed = cs.headSpeed;
        for (int c = 0; c < MusicMode::CtlCount; c++)
            ds.controls[c] = cs.controls[c];
        ds.paletteLock = cs.paletteLock;
        ds.excitement = qBound(0.0, preset->m_settings.energy / 100.0, 1.0);
        ds.grandMaster = qBound(0.0, preset->m_settings.intensityLimit / 100.0, 1.0);
        ds.movementSize = preset->m_settings.allowMovement
                ? qBound(0.0, preset->m_settings.movementRange / 100.0, 1.0) : 0.0;
        m_concept->setSettings(ds);
    }
    m_concept->setFixtures(configs);
    m_conceptLayoutDirty = true;
    emit visualSettingsChanged();
    updateLocalAudio();
    updateOperatorBar();
    fitControlBank(true);
}

MusicMode::VisualSettings VCLiveMusic::visualSettings() const
{
    MusicMode::VisualSettings s;
    if (const VCLiveMusicPreset *preset = currentPreset())
    {
        const LiveMusicVisualSettings &vs = preset->m_concept.visuals;
        s.families = vs.families & ((1u << MusicMode::SceneFamilyCount) - 1);
        s.master = vs.master;
        s.safeMode = vs.safeMode;
        s.followLightBlackout = vs.followBlackout;
        s.stoppedIdleCard = vs.stoppedCard;
        s.idleWithoutShow = vs.idleCard;
    }
    return s;
}

void VCLiveMusic::refreshConceptLayout()
{
    m_conceptLayoutDirty = false;

    QList<MusicMode::LayoutInput> layout;
    MusicMode::RoomInput room;
    StageGeometry *sg = StageGeometry::instance();
    if (sg != NULL)
    {
        const StageGeom::Stage st = sg->stage();
        const StageGeom::Room rm = sg->room();
        room.valid = true;
        room.stageWidth = st.sx();
        room.stageDepth = st.sy();
        room.minX = rm.minX();
        room.maxX = rm.maxX();
        room.minY = rm.minY();
        room.maxY = rm.maxY();
        room.minZ = rm.minZ();
        room.maxZ = rm.maxZ();
    }
    if (const VCLiveMusicPreset *preset = currentPreset())
    {
        const LiveMusicConceptSettings &cs = preset->m_concept;
        if (cs.customDj)
        {
            room.djX = cs.djX;
            room.djY = cs.djY;
        }
        room.audienceSign = cs.audienceSign;
        room.eyeLow = cs.eyeLow;
        room.eyeHigh = cs.eyeHigh;
    }

    // positions from the 3D view (same world as Stage Geometry)
    QHash<quint32, int> index;
    Preview3D *preview = Preview3D::instance();
    if (preview != NULL && preview->fixtureScene() != NULL)
    {
        for (const FixtureInstance &fi : preview->fixtureScene()->fixtures())
        {
            MusicMode::LayoutInput li;
            li.fixtureId = fi.id;
            li.hasPosition = true;
            li.hasHeight = true;
            li.x = fi.pos.x();
            li.y = fi.pos.y();
            li.z = fi.pos.z();
            li.yaw = fi.yaw;
            li.pitch = fi.pitch;
            li.beamDeg = fi.beamDeg;
            index.insert(fi.id, layout.size());
            layout << li;
        }
    }
    // calibrated moving heads (3D path implementation / Stage Geometry)
    if (sg != NULL)
    {
        for (quint32 id : sg->calibratedFixtureIds())
        {
            double x = 0, y = 0, z = 0;
            double panK = 0, panT = 0, tiltK = 0, tiltT = 0;
            int panCh = -1, tiltCh = -1, dimCh = -1;
            if (sg->fixtureAimData(id, x, y, z, panK, panT, tiltK, tiltT, panCh, tiltCh, dimCh) == false)
                continue;
            if (index.contains(id) == false)
            {
                MusicMode::LayoutInput li;
                li.fixtureId = id;
                index.insert(id, layout.size());
                layout << li;
            }
            MusicMode::LayoutInput &li = layout[index.value(id)];
            li.hasPosition = true;
            li.hasHeight = true;
            li.x = x;
            li.y = y;
            li.z = z;
            li.calibrated = true;
            li.panK = panK;
            li.panT = panT;
            li.tiltK = tiltK;
            li.tiltT = tiltT;
        }
    }
    m_concept->setLayout(layout, room);
    if (preview != NULL)
        preview->refreshBooth();
}

bool VCLiveMusic::booth(QPointF &front, double &audienceSign, QString &name) const
{
    const VCLiveMusicPreset *preset = currentPreset();
    const StageGeometry *sg = StageGeometry::instance();
    if (sg == NULL || conceptMode() == false)
        return false;
    const LiveMusicConceptSettings &cs = preset->m_concept;
    audienceSign = cs.audienceSign < 0.0 ? -1.0 : 1.0;
    name = preset->m_name;
    // without a place of its own it stands in the middle of the stage's front edge
    front = cs.customDj ? QPointF(cs.djX, cs.djY)
                        : QPointF(sg->stage().sx() / 2.0, audienceSign > 0.0 ? sg->stage().sy() : 0.0);
    return true;
}

void VCLiveMusic::setBooth(const QPointF &front)
{
    VCLiveMusicPreset *preset = currentPreset();
    if (preset == NULL)
        return;
    preset->m_concept.customDj = true;
    preset->m_concept.djX = front.x();
    preset->m_concept.djY = front.y();
    m_conceptLayoutDirty = true;
    m_doc->setModified();
}

QString VCLiveMusic::lampType(const Fixture *fixture)
{
    if (fixture == NULL || fixture->fixtureDef() == NULL)
        return QString();
    return fixture->fixtureDef()->manufacturer() + QLatin1Char(' ') + fixture->fixtureDef()->model();
}

bool VCLiveMusic::canFocusGobos(const MusicMode::RigFixture &rf)
{
    return rf.isMover && rf.focus.isEmpty() == false && (rf.gobo1Slots.isEmpty() == false || rf.gobo2Slots.isEmpty() == false)
            && lampType(rf.fixture).isEmpty() == false;
}

void VCLiveMusic::setFocusCurve(const QString &type, const MusicMode::FocusCurve &curve)
{
    if (type.isEmpty())
        return;
    if (curve.isEmpty())
        m_focusCurves.remove(type);
    else
        m_focusCurves.insert(type, curve);
    m_doc->setModified();
    applyConceptPreset();
    updateFocusButton();
}

void VCLiveMusic::updateFocusButton()
{
    QToolButton *button = m_operatorButtons.value(QStringLiteral("focus_test"));
    if (button == NULL)
        return;
    int lamps = 0, open = 0;
    for (const MusicMode::RigFixture &rf : m_concept->rig().fixtures())
    {
        if (canFocusGobos(rf) == false)
            continue;
        lamps++;
        open += m_focusCurves.contains(lampType(rf.fixture)) ? 0 : 1;
    }
    button->setVisible(lamps > 0);
    button->setIcon(AppIcons::icon(open > 0 ? "circle-alert" : "circle-check", 12));
    button->setToolTip(open > 0
            ? tr("The focus of the gobos is not measured yet: they are only sharp by chance. "
                 "Click to measure it with one head, it takes about two minutes.")
            : tr("The gobos stay sharp at every distance. Click to measure the focus again."));
}

void VCLiveMusic::showFocusDialog()
{
    if (m_focusDialog.isNull() == false && m_focusDialog->isVisible() == false)
        delete m_focusDialog;       // closed a moment ago
    if (m_focusDialog.isNull())
        m_focusDialog = new MusicFocusDialog(this);
    m_focusDialog->show();
    m_focusDialog->raise();
    m_focusDialog->activateWindow();
}

void VCLiveMusic::updateLocalAudio()
{
    const VCLiveMusicPreset *preset = currentPreset();
    const bool want = preset != NULL && conceptMode() && preset->m_concept.localAudio
            && m_liveEnabled && m_doc != NULL && m_doc->mode() == Doc::Operate;
    if (want == m_localAudio)
        return;
    m_localAudio = want;
    MusicDataServer::instance()->requestLocalAudio(m_doc, want);
}

bool VCLiveMusic::localAudioWanted() const
{
    // The playlist knows its songs exactly. The audio input would mix room
    // noise into the show and keep it running after the music has stopped.
    if (MusicPlaylistPlayer::instance()->count() == 0)
        return true;
    if (MusicPlaylistPlayer::instance()->state() != MusicPlaylistPlayer::Stopped)
        return false;
    const MusicMode::SourceRegistry &registry = MusicDataServer::instance()->registry();
    for (const MusicMode::DeckRef &ref : registry.decks())
    {
        const MusicMode::DeckState *deck = registry.deckState(ref);
        if (deck != NULL && deck->playing && ref.sourceId != MusicPlaylistPlayer::sourceId())
            return true;
    }
    return false;
}

void VCLiveMusic::renderConcept(bool output)
{
    MusicDataServer *hub = MusicDataServer::instance();
    const bool rebuilt = m_conceptLayoutDirty;
    if (m_conceptLayoutDirty)
        refreshConceptLayout();

    const qint64 now = hub->nowMs();
    const QList<MusicMode::LiveEvent> events = hub->takeEvents(m_consumer);
    const QList<MusicMode::ControlCommand> controls = hub->takeControls(m_consumer);
    const VCLiveMusicPreset *preset = currentPreset();
    MusicMode::LiveFeatures local;
    if (preset != NULL && preset->m_concept.localAudio && localAudioWanted())
        local = hub->localFeatures();

    VisualManager *visuals = VisualManager::instance();
    if (visuals != NULL && controls.isEmpty() == false && showWidget() == this)
    {
        for (const MusicMode::ControlCommand &c : controls)
            visuals->control(c.action, c.value);
    }
    MusicMode::DmxFrame frame = m_concept->render(m_doc, hub->registry(), now, events, controls, local);
    if (rebuilt)
        updateFocusButton();
    if (output && m_liveEnabled == false)
    {
        // only the heads under test, the other lights belong to somebody else
        QSet<quint32> heads;
        for (const MusicMode::RigFixture &rf : m_concept->rig().fixtures())
        {
            if (rf.isMover)
                heads.insert(rf.id);
        }
        for (MusicMode::DmxFrame::iterator it = frame.begin(); it != frame.end();)
            it = heads.contains(it.key().first) ? std::next(it) : frame.erase(it);
    }
    if (controls.isEmpty() == false)
        updateOperatorBar();

    if (output)
    {
        m_source->setOutputEnabled(true);
        const QList<QPair<quint32, quint32> > frameKeys = frame.keys();
        for (const QPair<quint32, quint32> &key : m_lastFrameKeys)
        {
            if (frame.contains(key) == false)
                m_source->unset(key.first, key.second);
        }
        for (MusicMode::DmxFrame::const_iterator it = frame.constBegin(); it != frame.constEnd(); ++it)
            m_source->set(it.key().first, it.key().second, it.value());
        m_lastFrameKeys = frameKeys;
        m_outputActive = frame.isEmpty() == false;
    }
    else if (m_outputActive)
    {
        clearOutput();
    }

    const MusicMode::MusicalState &s = m_concept->state();
    QJsonObject musical;
    musical.insert("trackId", s.trackId);
    musical.insert("title", s.track.title);
    musical.insert("artist", s.track.artist);
    musical.insert("playing", s.playing);
    musical.insert("tier", s.tier);
    musical.insert("bpm", s.bpm);
    musical.insert("feelBpm", s.feelBpm);
    musical.insert("beat", s.beat);
    musical.insert("beatInBar", s.beatInBar);
    musical.insert("barInPhrase", s.barInPhrase);
    musical.insert("section", MusicMode::sectionName(s.section));
    musical.insert("sectionProgress", s.sectionProgress);
    musical.insert("energy", s.energy);
    musical.insert("energyBand", s.energyBand);
    musical.insert("lowPresence", s.lowPresence);
    musical.insert("vocalPresence", s.vocalPresence);
    musical.insert("genre", MusicMode::genreName(s.genre));
    musical.insert("output", output);
    // the screens first: the state below tells what they show in this frame
    static const QMetaMethod frameSignal = QMetaMethod::fromSignal(&VCLiveMusic::engineFrame);
    if (isSignalConnected(frameSignal))
        emit engineFrame(m_concept->snapshot(output && m_liveEnabled));

    QJsonObject show = m_concept->showStateJson();
    if (visuals != NULL && visuals->scene()->screens().isEmpty() == false && showWidget() == this)
        show.insert("visuals", visuals->stateJson());
    hub->publishShowState(show, musical);

    updateConceptUI();
}

void VCLiveMusic::updateConceptUI()
{
    const MusicMode::MusicalState &s = m_concept->state();
    const MusicMode::ShowPlan &plan = m_concept->plan();

    if (m_beatIndicator != NULL)
    {
        static_cast<BeatIndicatorWidget *>(m_beatIndicator)->setBeat(
                    s.playing, s.hasClock, s.bpm, s.beatPhase, s.beatIndex,
                    s.clockConfidence >= 0.6, plan.look == MusicMode::LookDrop && s.isDownbeat);
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - m_lastUIUpdate < 90 && m_lastUIUpdate != 0)
        return;
    m_lastUIUpdate = now;
    updateControlBank();
    updateVisualBar();

    Theme *theme = Theme::instance();
    MusicDataServer *hub = MusicDataServer::instance();

    QString title = s.track.title;
    QString artist = s.track.artist;
    if (title.isEmpty() && s.trackId == m_playback.id)
    {
        title = m_playback.title;
        artist = m_playback.artist;
    }
    QString song = title;
    if (song.isEmpty())
    {
        if (playlistControls())
            song = tr("Playlist ready: %1 song(s)").arg(MusicPlaylistPlayer::instance()->count());
        else if (hub->registry().hasSources() == false && m_concept->state().sourcesLost)
            song = hub->isListening() ? tr("Waiting for music data (port %1)...").arg(hub->port())
                                      : tr("Music Data API offline: %1").arg(hub->errorString());
        else if (s.silence)
            song = tr("Silence");
        else
            song = tr("Live input");
    }
    m_songLabel->setText(m_songLabel->fontMetrics().elidedText(
                             song, Qt::ElideRight, qMax(40, m_songLabel->width() - 4)));
    m_songLabel->setToolTip(artist.isEmpty() ? song : QString("%1 — %2").arg(title, artist));

    QString info;
    if (artist.isEmpty() == false)
        info = artist + QString("  •  ");
    info += tr("%1 BPM  •  %2  •  %5  •  E%3  •  T%4")
            .arg(s.bpm > 0 ? QString::number(s.bpm, 'f', 1) : QString("--"))
            .arg(MusicMode::sectionName(s.section))
            .arg(plan.energyBand)
            .arg(s.tier)
            .arg(MusicMode::lightStyleName(plan.style));
    m_infoLabel->setText(m_infoLabel->fontMetrics().elidedText(
                             info, Qt::ElideRight, qMax(40, m_infoLabel->width() - 2)));
    m_infoLabel->setToolTip(m_concept->rigSummary().join("\n"));

    VCLiveMusicPreset *preset = currentPreset();
    QString scene = QString("%1  •  %2  •  %3").arg(preset != NULL ? preset->m_name : tr("no preset"), plan.lookLabel, plan.palette.id);
    const VisualManager *visuals = VisualManager::instance();
    if (visuals != NULL && visuals->scene()->isEnabled() && visuals->scene()->screens().isEmpty() == false && showWidget() == this)
        scene += QString("  •  %1").arg(visuals->plan().label);
    m_sceneLabel->setText(scene);
    QStringList tip;
    tip << tr("Look: %1 (L%2)").arg(plan.lookLabel).arg(plan.escalation);
    tip << tr("Palette: %1").arg(plan.palette.id);
    tip << tr("Light style: %1 (%2)").arg(MusicMode::lightStyleName(plan.style), MusicMode::genreName(s.genre));
    if (s.planned && s.power < 0.99)
        tip << tr("Holds back for a bigger part: %1 %").arg(int(100.0 * s.power + 0.5));
    tip << tr("Sources: %1").arg(hub->registry().sources().size());
    tip << m_concept->rigWarnings();
    m_sceneLabel->setToolTip(tip.join("\n"));

    const double duration = s.durationSec;
    const double position = qMax(0.0, s.positionSec);
    m_timeLabel->setText(QString("%1 / %2")
            .arg(QTime(0, 0).addSecs(int(position)).toString("mm:ss"))
            .arg(duration > 0.0 ? QTime(0, 0).addSecs(int(duration)).toString("mm:ss") : "--:--"));
    if (m_seekFraction < 0.0)
        m_progressBar->setValue(duration > 0.0 ? int(qBound(0.0, position / duration, 1.0) * 1000.0) : 0);

    m_enableSwitch->setChecked(m_liveEnabled);
    m_liveLabel->setStyleSheet(QString("color: %1;").arg(
            (m_liveEnabled ? theme->accent() : theme->color(Theme::TextDim)).name()));
    updatePlaybackControls();

    for (QPushButton *button : m_presetButtons.keys())
        button->setChecked(m_presetButtons.value(button) == preset);
}

void VCLiveMusic::buildOperatorBar()
{
    m_operatorBar = new QWidget(this);
    // a second line when the widget is narrow, never cut off texts
    FlowLayout *layout = new FlowLayout(m_operatorBar, 0, 2, 2);

    struct Def
    {
        const char *action;
        const char *label;
        const char *tip;
        int kind; // 0 latch, 1 hold, 2 trigger
    };
    const Def defs[] = {
        { "blackout", QT_TR_NOOP("BO"), QT_TR_NOOP("Blackout (ambient floor stays unless full blackout is set)"), 0 },
        { "hold_look", QT_TR_NOOP("HOLD"), QT_TR_NOOP("Freeze the current look"), 0 },
        { "force_build", QT_TR_NOOP("BUILD"), QT_TR_NOOP("Run an 8 bar build ending in a drop"), 2 },
        { "arm_drop", QT_TR_NOOP("DROP"), QT_TR_NOOP("Fire a drop hit on the next downbeat"), 2 },
        { "next_variation", QT_TR_NOOP("VAR"), QT_TR_NOOP("Next big variation"), 2 },
        { "strobe", QT_TR_NOOP("STROBE"), QT_TR_NOOP("Strobe while held (max 4 s, flash cap applies)"), 1 },
        { "blinder", QT_TR_NOOP("BLIND"), QT_TR_NOOP("Blinder while held (max 2 s)"), 1 },
        { "fog", QT_TR_NOOP("FOG"), QT_TR_NOOP("Fog while held (max 3 s)"), 1 },
        { "dj_spot", QT_TR_NOOP("SPOT"), QT_TR_NOOP("Focus light on the DJ"), 0 },
        { "dj_moment", QT_TR_NOOP("DJ"), QT_TR_NOOP("DJ moment: the moving heads frame the DJ booth until you switch it off. The face stays free of light"), 0 },
        { "safe_mode", QT_TR_NOOP("SAFE"), QT_TR_NOOP("Safe mode: 3 Hz cap, no blinders, no fog, no narrow beams into the audience"), 0 },
        { "visuals", QT_TR_NOOP("SCREENS"), QT_TR_NOOP("Open the visuals on the screens. Off closes their windows: for a dark screen use SCREENS BO"), 0 },
        { "screens_blackout", QT_TR_NOOP("SCREENS BO"), QT_TR_NOOP("All screens black, the lamps go on"), 0 },
    };
    QFont f = font();
    f.setPixelSize(9);
    f.setBold(true);
    for (const Def &d : defs)
    {
        QToolButton *b = new QToolButton(m_operatorBar);
        b->setText(tr(d.label));
        b->setToolTip(tr(d.tip));
        b->setFont(f);
        b->setFixedHeight(20);
        b->setMinimumWidth(30);
        b->setFocusPolicy(Qt::TabFocus);
        b->setAutoRaise(false);
        const QString action = QString::fromLatin1(d.action);
        if (d.kind == 0)
        {
            b->setCheckable(true);
            connect(b, &QToolButton::toggled, this, [this, action](bool on)
            {
                if (m_syncingControls == false)
                    conceptControl(action, on);
            });
        }
        else if (d.kind == 1)
        {
            connect(b, &QToolButton::pressed, this, [this, action]() { conceptControl(action, true); });
            connect(b, &QToolButton::released, this, [this, action]() { conceptControl(action, false); });
        }
        else
        {
            connect(b, &QToolButton::clicked, this, [this, action]()
            {
                if (action == "force_build")
                    conceptControl(action, 8);
                else if (action == "next_variation")
                    conceptControl(action, QStringLiteral("big"));
                else
                    conceptControl(action, true);
            });
        }
        layout->addWidget(b);
        m_operatorButtons.insert(action, b);
    }
    QToolButton *tune = new QToolButton(m_operatorBar);
    tune->setObjectName("showControlsButton");
    tune->setText(tr("SLIDERS"));
    tune->setToolTip(tr("Show or hide the live sliders"));
    tune->setFont(f);
    tune->setFixedHeight(20);
    tune->setCheckable(true);
    tune->setFocusPolicy(Qt::TabFocus);
    layout->addWidget(tune);
    m_operatorButtons.insert(QStringLiteral("show_controls"), tune);
    connect(tune, &QToolButton::toggled, this, [this](bool on)
    {
        VCLiveMusicPreset *preset = currentPreset();
        if (m_syncingControls || preset == NULL)
            return;
        preset->m_concept.showControls = on;
        m_doc->setModified();
        fitControlBank(true, true);
        updateControlBank();
    });
    m_operatorBar->setVisible(false);
    m_operatorBar->setEnabled(false);

    // how fast the moving heads may turn: found out with the test button
    m_headBar = new QWidget(this);
    m_headBar->setObjectName("headBar");
    QHBoxLayout *headLayout = new QHBoxLayout(m_headBar);
    headLayout->setContentsMargins(0, 0, 0, 0);
    headLayout->setSpacing(4);
    QLabel *headLabel = new QLabel(tr("HEAD SPEED"), m_headBar);
    headLabel->setFont(f);
    headLayout->addWidget(headLabel);
    m_headSpeedSlider = new QSlider(Qt::Horizontal, m_headBar);
    m_headSpeedSlider->setObjectName("headSpeedSlider");
    m_headSpeedSlider->setRange(10, 300);
    m_headSpeedSlider->setSingleStep(5);
    m_headSpeedSlider->setPageStep(10);
    m_headSpeedSlider->setValue(80);
    m_headSpeedSlider->setFocusPolicy(Qt::TabFocus);
    m_headSpeedSlider->setToolTip(tr("Fastest movement of the moving heads. The show slows its movements down until the "
                                     "heads can follow. Press TEST and raise the speed until the heads no longer "
                                     "reach both ends in time, then go back a little."));
    headLayout->addWidget(m_headSpeedSlider, 1);
    m_headSpeedLabel = new QLabel(m_headBar);
    m_headSpeedLabel->setFont(f);
    m_headSpeedLabel->setMinimumWidth(40);
    m_headSpeedLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    headLayout->addWidget(m_headSpeedLabel);
    QToolButton *test = new QToolButton(m_headBar);
    test->setObjectName("headTestButton");
    test->setText(tr("TEST"));
    test->setToolTip(tr("All moving heads swing by 90 degrees at exactly this speed, also without music. The light "
                        "blinks twice when a head should have arrived: if it is still moving then, the speed is too high."));
    test->setFont(f);
    test->setFixedHeight(20);
    test->setMinimumWidth(36);
    test->setCheckable(true);
    test->setFocusPolicy(Qt::TabFocus);
    headLayout->addWidget(test);
    m_operatorButtons.insert(QStringLiteral("head_test"), test);
    QToolButton *focus = new QToolButton(m_headBar);
    focus->setObjectName("focusButton");
    focus->setText(tr("FOCUS"));
    focus->setFont(f);
    focus->setFixedHeight(20);
    focus->setIconSize(QSize(12, 12));
    focus->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    focus->setFocusPolicy(Qt::TabFocus);
    headLayout->addWidget(focus);
    m_operatorButtons.insert(QStringLiteral("focus_test"), focus);
    connect(focus, &QToolButton::clicked, this, &VCLiveMusic::showFocusDialog);
    connect(test, &QToolButton::toggled, this, [this](bool on)
    {
        if (m_syncingControls == false)
            conceptControl(QStringLiteral("head_test"), on);
    });
    connect(m_headSpeedSlider, &QSlider::valueChanged, this, [this](int value)
    {
        m_headSpeedLabel->setText(tr("%1 °/s").arg(value));
        if (m_syncingControls)
            return;
        VCLiveMusicPreset *preset = currentPreset();
        if (preset != NULL && qRound(preset->m_concept.headSpeed) != value)
        {
            preset->m_concept.headSpeed = value;
            m_doc->setModified();
        }
        m_concept->control(QStringLiteral("head_speed"), value);
    });
    m_headSpeedLabel->setText(tr("%1 °/s").arg(m_headSpeedSlider->value()));
    m_headBar->setVisible(false);
    m_headBar->setEnabled(false);
}

void VCLiveMusic::buildVisualBar()
{
    m_visualBar = new QWidget(this);
    m_visualBar->setObjectName("visualBar");
    QHBoxLayout *layout = new QHBoxLayout(m_visualBar);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    m_visualPreview = new QLabel(m_visualBar);
    m_visualPreview->setObjectName("visualPreview");
    m_visualPreview->setFixedSize(112, 63);
    m_visualPreview->setStyleSheet("background: black;");
    m_visualPreview->setToolTip(tr("What the screens show now"));
    layout->addWidget(m_visualPreview);
    m_visualStatus = new QLabel(m_visualBar);
    m_visualStatus->setObjectName("visualStatus");
    m_visualStatus->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    QFont f = font();
    f.setPixelSize(10);
    m_visualStatus->setFont(f);
    layout->addWidget(m_visualStatus, 1);
    m_popOutButton = new QToolButton(m_visualBar);
    m_popOutButton->setObjectName("popOutButton");
    m_popOutButton->setText(tr("PREVIEW"));
    m_popOutButton->setToolTip(tr("Shows the visuals of one screen in a window of its own. No display is filled for it"));
    QFont small = font();
    small.setPixelSize(9);
    small.setBold(true);
    m_popOutButton->setFont(small);
    m_popOutButton->setFixedHeight(20);
    m_popOutButton->setCheckable(true);
    m_popOutButton->setFocusPolicy(Qt::TabFocus);
    layout->addWidget(m_popOutButton);
    connect(m_popOutButton, &QToolButton::clicked, this, &VCLiveMusic::slotPopOut);
    m_visualPreview->setVisible(false);
    m_visualBar->setVisible(false);
    if (VisualManager *visuals = VisualManager::instance())
    {
        connect(visuals, &VisualManager::statusChanged, this, &VCLiveMusic::updateVisualBar);
        connect(visuals, &VisualManager::previewChanged, this, [this](const QImage &image)
        {
            if (m_visualPreview->isVisible())
                m_visualPreview->setPixmap(QPixmap::fromImage(image.scaled(m_visualPreview->size() * devicePixelRatioF(),
                                                              Qt::IgnoreAspectRatio, Qt::SmoothTransformation)));
        });
    }
    updateVisualBar();
}

void VCLiveMusic::slotPopOut()
{
    VisualManager *visuals = VisualManager::instance();
    if (visuals == NULL)
        return;
    const QList<ScreenSurface> screens = visuals->scene()->screens();
    if (screens.size() == 1)
    {
        visuals->setPopOut(screens.first().id, visuals->hasPopOut(screens.first().id) == false);
    }
    else
    {
        QMenu menu(this);
        for (const ScreenSurface &s : screens)
        {
            QAction *action = menu.addAction(s.name);
            action->setCheckable(true);
            action->setChecked(visuals->hasPopOut(s.id));
            action->setData(s.id);
        }
        if (const QAction *chosen = menu.exec(m_popOutButton->mapToGlobal(QPoint(0, m_popOutButton->height()))))
            visuals->setPopOut(chosen->data().toInt(), chosen->isChecked());
    }
    updateVisualBar();
}

void VCLiveMusic::updateVisualBar()
{
    if (m_visualBar == NULL)
        return;
    VisualManager *visuals = VisualManager::instance();
    const VCLiveMusicPreset *preset = currentPreset();
    const bool show = visuals != NULL && conceptMode() && visuals->scene()->screens().isEmpty() == false;
    const bool preview = show && preset->m_concept.visuals.preview && visuals->scene()->isEnabled();
    bool changed = m_visualBar->isHidden() == show || m_visualPreview->isHidden() == preview;
    m_visualBar->setVisible(show);
    m_visualPreview->setVisible(preview);
    for (const char *action : { "visuals", "screens_blackout" })
    {
        QToolButton *b = m_operatorButtons.value(QLatin1String(action));
        const bool on = show && (action[0] == 'v' ? visuals->scene()->isEnabled() : visuals->director().blackout());
        const bool syncing = m_syncingControls;
        m_syncingControls = true;
        b->setVisible(show);
        if (b->isChecked() != on)
            b->setChecked(on);
        m_syncingControls = syncing;
    }
    if (visuals != NULL)
        visuals->setPreviewWanted(this, preview && isVisible());
    if (show)
    {
        bool open = false;
        for (const ScreenSurface &s : visuals->scene()->screens())
            open = open || visuals->hasPopOut(s.id);
        m_popOutButton->setChecked(open);
        m_popOutButton->setEnabled(visuals->isSupported());
        const QString text = visuals->statusText();
        m_visualStatus->setText(m_visualStatus->fontMetrics().elidedText(text, Qt::ElideRight, qMax(40, m_visualStatus->width() - 2)));
        m_visualStatus->setToolTip(text);
    }
    if (changed)
        fitControlBank(true);
}

void VCLiveMusic::buildControlBank()
{
    struct Def
    {
        const char *label;
        const char *tip;
    };
    const Def defs[MusicMode::CtlCount] = {
        { QT_TR_NOOP("PATTERNS"), QT_TR_NOOP("Pattern variance: how often the animations change and how many different ones take part") },
        { QT_TR_NOOP("COLOURS"), QT_TR_NOOP("Colour variance: left one colour family, middle own colours for every part of the song, right colours that keep changing") },
        { QT_TR_NOOP("ENERGY"), QT_TR_NOOP("Power of the show. The song still moves around the value you set") },
        { QT_TR_NOOP("FLASHES"), QT_TR_NOOP("Flash limit: most flashes per second. More than 3 only with expert flash rates in the properties") },
        { QT_TR_NOOP("PULSE"), QT_TR_NOOP("How deep the lamps pulse with the beat") },
        { QT_TR_NOOP("DARKNESS"), QT_TR_NOOP("How many lamps rest and how dark they get. Something always stays lit") },
        { QT_TR_NOOP("SPEED"), QT_TR_NOOP("Always in time with the song: half time (changes every 2 beats), normal (every beat) or double time (every half beat)") },
        { QT_TR_NOOP("LED BARS"), QT_TR_NOOP("From calm, wide pictures to wild ones on the LED bars") },
    };
    QFont f = font();
    f.setPixelSize(9);
    f.setBold(true);
    m_controlBank = new QWidget(this);
    m_controlBank->setObjectName("controlBank");
    for (int c = 0; c < MusicMode::CtlCount; c++)
    {
        const QString name = MusicMode::liveControlName(c);
        ControlRow r;
        r.label = new QLabel(tr(defs[c].label), m_controlBank);
        r.label->setFont(f);
        r.slider = new QSlider(Qt::Horizontal, m_controlBank);
        r.slider->setObjectName(name);
        r.slider->setRange(0, c == MusicMode::CtlFlashLimit ? 3 : 100);
        r.slider->setPageStep(c == MusicMode::CtlFlashLimit ? 1 : 10);
        r.slider->setFocusPolicy(Qt::TabFocus);
        r.slider->setMinimumWidth(40);
        r.value = new QLabel(m_controlBank);
        r.value->setFont(f);
        r.value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        r.value->setFixedWidth(QFontMetrics(f).horizontalAdvance(tr("DOUBLE")) + 4);
        r.autoButton = new QToolButton(m_controlBank);
        r.autoButton->setObjectName(name + "Auto");
        r.autoButton->setText(tr("AUTO"));
        r.autoButton->setToolTip(tr("Lit: the software moves this slider. Move the slider to take over, press to give it back"));
        r.autoButton->setFont(f);
        r.autoButton->setFixedHeight(18);
        r.autoButton->setCheckable(true);
        r.autoButton->setFocusPolicy(Qt::TabFocus);
        for (QWidget *w : { static_cast<QWidget *>(r.label), static_cast<QWidget *>(r.slider) })
            w->setToolTip(tr(defs[c].tip));
        m_controlRows << r;

        connect(r.slider, &QSlider::valueChanged, this, [this, c, name](int value)
        {
            if (m_syncingControls)
                return;
            m_concept->control(name, c == MusicMode::CtlFlashLimit ? double(value) : value / 100.0);
            updateControlBank();
        });
        connect(r.autoButton, &QToolButton::clicked, this, [this, c, name](bool on)
        {
            // taking over keeps the value the slider shows now
            m_concept->control(name, on ? QJsonValue(QStringLiteral("auto")) : QJsonValue(m_concept->director().control(c)));
            updateControlBank();
        });
    }
    QToolButton *all = new QToolButton(m_controlBank);
    all->setObjectName("allAutoButton");
    all->setText(tr("ALL AUTO"));
    all->setToolTip(tr("Give all sliders back to the software"));
    all->setFont(f);
    all->setFixedHeight(18);
    all->setFocusPolicy(Qt::TabFocus);
    m_allAutoButton = all;
    arrangeControlBank(2);
    connect(all, &QToolButton::clicked, this, [this]()
    {
        m_concept->control(QStringLiteral("controls_auto"), true);
        updateControlBank();
    });
    m_controlBank->setVisible(false);
    m_controlBank->setEnabled(false);
}

void VCLiveMusic::arrangeControlBank(int columns)
{
    if (columns == m_controlColumns)
        return;
    m_controlColumns = columns;
    delete m_controlBank->layout();
    QGridLayout *grid = new QGridLayout(m_controlBank);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(4);
    grid->setVerticalSpacing(1);
    const int rows = (m_controlRows.size() + columns - 1) / columns;
    for (int c = 0; c < m_controlRows.size(); c++)
    {
        const ControlRow &r = m_controlRows.at(c);
        const int row = c % rows, column = c / rows * 5;
        grid->addWidget(r.label, row, column);
        grid->addWidget(r.slider, row, column + 1);
        grid->addWidget(r.value, row, column + 2);
        grid->addWidget(r.autoButton, row, column + 3);
        grid->setColumnStretch(column + 1, 1);
        if (column > 0)
            grid->setColumnMinimumWidth(column - 1, 4);
    }
    grid->addWidget(m_allAutoButton, rows, 0, 1, 5 * columns - 1, Qt::AlignRight);
}

void VCLiveMusic::fitControlBank(bool grow, bool force)
{
    if (m_controlBank == NULL || layout() == NULL)
        return;
    const VCLiveMusicPreset *preset = currentPreset();
    bool show = conceptMode() && preset != NULL && preset->m_concept.showControls;
    if (show)
    {
        arrangeControlBank(width() < 370 ? 1 : 2);
        m_controlBank->layout()->activate();
        // what everything needs together with the sliders
        const QMargins margins = layout()->contentsMargins();
        const int inside = width() - margins.left() - margins.right();
        int need = margins.top() + margins.bottom(), parts = 0;
        for (int i = 0; i < layout()->count(); i++)
        {
            QLayoutItem *item = layout()->itemAt(i);
            QWidget *w = item->widget();
            int h = item->minimumSize().height();
            if (w == m_controlBank)
                h = m_controlBank->layout()->minimumSize().height();
            else if (w == m_presetContainer)
                h = m_presetLayout->heightForWidth(inside);
            else if (w != NULL && w->isVisibleTo(this) == false)
                continue;
            else if (w == m_operatorBar)
                h = w->layout()->heightForWidth(inside);
            else if (w != NULL)
                h = qMax(w->minimumHeight(), w->minimumSizeHint().height());
            else if (item->spacerItem() != NULL)
                h = 0;
            need += h;
            parts++;
        }
        need += qMax(0, parts - 1) * qMax(0, layout()->spacing());
        const int raster = 5;       // resize() rounds down to the raster of the console
        need += (raster - need % raster) % raster;
        if (height() < need && grow)
        {
            const QRect wanted(x(), y(), width(), need);
            bool room = parentWidget() == NULL || wanted.bottom() < parentWidget()->height();
            if (parentWidget() != NULL)
            {
                for (const QObject *child : parentWidget()->children())
                {
                    const VCWidget *other = qobject_cast<const VCWidget *>(child);
                    if (other != NULL && other != this && other->isHidden() == false
                            && wanted.intersects(other->geometry()) && geometry().intersects(other->geometry()) == false)
                        room = false;
                }
            }
            if (room || force)
            {
                resize(QSize(width(), need));
                if (force)
                    raise();
            }
        }
        show = height() >= need;
    }
    m_controlBank->setVisible(show);
    QToolButton *button = m_operatorButtons.value(QStringLiteral("show_controls"));
    if (button != NULL && button->isChecked() != show)
    {
        const bool syncing = m_syncingControls;
        m_syncingControls = true;
        button->setChecked(show);
        m_syncingControls = syncing;
    }
}

void VCLiveMusic::resizeEvent(QResizeEvent *e)
{
    VCWidget::resizeEvent(e);
    fitControlBank(false);
}

void VCLiveMusic::updateControlBank()
{
    VCLiveMusicPreset *preset = currentPreset();
    if (m_controlBank == NULL || preset == NULL || conceptMode() == false)
        return;
    const MusicMode::ShowDirector &d = m_concept->director();
    const bool syncing = m_syncingControls;
    m_syncingControls = true;
    const QColor own = Theme::instance()->accent(), dim = Theme::instance()->color(Theme::TextDim);
    for (int c = 0; c < m_controlRows.size(); c++)
    {
        const ControlRow &r = m_controlRows.at(c);
        const bool manual = d.controlManual(c);
        // what the operator sets stays, wherever it was set: here or through the API
        double &stored = preset->m_concept.controls[c];
        const double wanted = manual ? m_concept->settings().controls[c] : -1.0;
        if (qAbs(stored - wanted) > 0.004)
        {
            stored = wanted;
            m_doc->setModified();
        }
        const double value = d.control(c);
        QString text;
        if (c == MusicMode::CtlFlashLimit)
        {
            r.slider->setMaximum(qMax(1, qRound(d.controlMax(c))));
            r.slider->setValue(qRound(value));
            text = tr("%1/s").arg(qRound(value));
        }
        else
        {
            const int target = qRound(100.0 * value), now = r.slider->value();
            // it glides to a new value like a motor fader
            const int step = qRound((target - now) * 0.35);
            if (r.slider->isSliderDown() == false)
                r.slider->setValue(manual || qAbs(target - now) <= 2 || step == 0 ? target : now + step);
            const double beats = MusicMode::speedStep(value);
            text = c == MusicMode::CtlSpeed ? (beats > 1.0 ? tr("HALF") : (beats < 1.0 ? tr("DOUBLE") : tr("NORMAL")))
                                            : QString("%1%").arg(target);
        }
        if (r.value->text() != text)
            r.value->setText(text);
        if (r.autoButton->isChecked() == manual)
            r.autoButton->setChecked(manual == false);
        const QString style = QString("color: %1;").arg((manual ? own : dim).name());
        if (r.value->styleSheet() != style)
            r.value->setStyleSheet(style);
    }
    m_syncingControls = syncing;
}

void VCLiveMusic::updateOperatorBar()
{
    if (m_operatorBar == NULL)
        return;
    m_operatorBar->setVisible(conceptMode());
    const MusicMode::ShowDirector &d = m_concept->director();
    m_syncingControls = true;
    auto sync = [this](const char *action, bool on)
    {
        QToolButton *b = m_operatorButtons.value(QString::fromLatin1(action));
        if (b != NULL && b->isChecked() != on)
            b->setChecked(on);
    };
    sync("blackout", d.blackout());
    sync("hold_look", d.holdLook());
    sync("dj_spot", d.djSpot());
    sync("dj_moment", d.djButton());
    sync("safe_mode", d.safeMode());
    sync("head_test", d.headTest());
    updateControlBank();
    if (m_headBar != NULL)
    {
        const VCLiveMusicPreset *preset = currentPreset();
        bool movers = false;
        if (preset != NULL)
        {
            for (const LiveMusic::FixtureConfig &fc : preset->m_fixtures)
            {
                const Fixture *fxi = m_doc->fixture(fc.fixtureId);
                for (quint32 ch = 0; movers == false && fxi != NULL && ch < fxi->channels(); ch++)
                    movers = fxi->channel(ch) != NULL && fxi->channel(ch)->group() == QLCChannel::Pan;
            }
        }
        m_headBar->setVisible(conceptMode() && movers);
        if (preset != NULL)
            m_headSpeedSlider->setValue(qRound(preset->m_concept.headSpeed));
    }
    m_syncingControls = false;
}
