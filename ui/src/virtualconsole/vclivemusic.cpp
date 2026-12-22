/*
  Q Light Controller Plus
  vclivemusic.cpp

  Licensed under the Apache License, Version 2.0
*/

#include <QApplication>
#include <QDateTime>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QJsonValue>
#include <QLabel>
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
#include "musicmodeengine.h"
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
    , m_playlistButton(NULL)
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
    // a playlist started from its first song starts the show from scratch:
    // same playlist, same show
    connect(MusicPlaylistPlayer::instance(), &MusicPlaylistPlayer::restartedFromTop, this, [this]()
    {
        if (m_concept != NULL)
            m_concept->reset();
    });
    mainLayout->addWidget(m_operatorBar);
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
    if (enable == false && m_concept != NULL && m_concept->director().headTest())
        conceptControl(QStringLiteral("head_test"), false);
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
        renderConcept(operate && (m_liveEnabled || m_concept->director().headTest()));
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
    updateOperatorBar();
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
        ds.fogEnabled = cs.fogEnabled && preset->m_settings.allowSmoke;
        ds.variety = cs.variety;
        ds.allowStrobe = preset->m_settings.allowStrobe;
        ds.maxStrobeSec = preset->m_settings.maxStrobeSeconds;
        ds.fullBlackout = cs.fullBlackout;
        ds.energyBias = cs.energyBias;
        ds.headSpeed = cs.headSpeed;
        ds.paletteLock = cs.paletteLock;
        ds.excitement = qBound(0.0, preset->m_settings.energy / 100.0, 1.0);
        ds.grandMaster = qBound(0.0, preset->m_settings.intensityLimit / 100.0, 1.0);
        ds.movementSize = preset->m_settings.allowMovement
                ? qBound(0.0, preset->m_settings.movementRange / 100.0, 1.0) : 0.0;
        m_concept->setSettings(ds);
    }
    m_concept->setFixtures(configs);
    m_conceptLayoutDirty = true;
    updateLocalAudio();
    updateOperatorBar();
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
    if (m_conceptLayoutDirty)
        refreshConceptLayout();

    const qint64 now = hub->nowMs();
    const QList<MusicMode::LiveEvent> events = hub->takeEvents(m_consumer);
    const QList<MusicMode::ControlCommand> controls = hub->takeControls(m_consumer);
    const VCLiveMusicPreset *preset = currentPreset();
    MusicMode::LiveFeatures local;
    if (preset != NULL && preset->m_concept.localAudio && localAudioWanted())
        local = hub->localFeatures();

    MusicMode::DmxFrame frame = m_concept->render(m_doc, hub->registry(), now, events, controls, local);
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
    hub->publishShowState(m_concept->showStateJson(), musical);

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
    info += tr("%1 BPM  •  %2  •  E%3  •  T%4")
            .arg(s.bpm > 0 ? QString::number(s.bpm, 'f', 1) : QString("--"))
            .arg(MusicMode::sectionName(s.section))
            .arg(plan.energyBand)
            .arg(s.tier);
    m_infoLabel->setText(m_infoLabel->fontMetrics().elidedText(
                             info, Qt::ElideRight, qMax(40, m_infoLabel->width() - 2)));
    m_infoLabel->setToolTip(m_concept->rigSummary().join("\n"));

    VCLiveMusicPreset *preset = currentPreset();
    m_sceneLabel->setText(QString("%1  •  %2  •  %3")
            .arg(preset != NULL ? preset->m_name : tr("no preset"))
            .arg(plan.lookLabel)
            .arg(plan.palette.id));
    QStringList tip;
    tip << tr("Look: %1 (L%2)").arg(plan.lookLabel).arg(plan.escalation);
    tip << tr("Palette: %1").arg(plan.palette.id);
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
    QHBoxLayout *layout = new QHBoxLayout(m_operatorBar);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);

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
        { "safe_mode", QT_TR_NOOP("SAFE"), QT_TR_NOOP("Safe mode: 3 Hz cap, no blinders, no fog, no narrow beams into the audience"), 0 },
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
    layout->addStretch(1);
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
    sync("safe_mode", d.safeMode());
    sync("head_test", d.headTest());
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
