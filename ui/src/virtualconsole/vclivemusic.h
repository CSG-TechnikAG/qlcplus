/*
  Q Light Controller Plus
  vclivemusic.h

  Live Music virtual console widget. It pulls live SongRequest playback
  data and drives a beat/drop synchronised automatic light show inside
  user-defined fixture/channel boundaries.

  Licensed under the Apache License, Version 2.0
*/

#ifndef VCLIVEMUSIC_H
#define VCLIVEMUSIC_H

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QMap>
#include <QPointer>
#include <QSharedPointer>

#include "vcwidget.h"
#include "livemusicengine.h"
#include "vclivemusicpreset.h"
#include "mmfocus.h"

class QXmlStreamReader;
class QXmlStreamWriter;
class SongRequestClient;
class GenericDMXSource;
class InputSelectionWidget;
class QLabel;
class QToolButton;
class QPushButton;
class QProgressBar;
class QSlider;
class QTimer;
class FlowLayout;
class VCLiveMusicProperties;
class AppSwitch;
class ThumbnailWidget;
class MusicFocusDialog;
class QImage;
class QJsonValue;

namespace MusicMode
{
class MusicModeEngine;
struct RigFixture;
struct VisualSnapshot;
struct VisualSettings;
}

/** @addtogroup ui_vc_widgets
 * @{
 */

#define KXMLQLCVCLiveMusic              QStringLiteral("LiveMusic")
#define KXMLQLCVCLiveMusicEnabled       QStringLiteral("Enabled")
#define KXMLQLCVCLiveMusicCurrentPreset QStringLiteral("CurrentPreset")
#define KXMLQLCVCLiveMusicEnableInput   QStringLiteral("EnableInput")
#define KXMLQLCVCLiveMusicFocus         QStringLiteral("GoboFocus")
#define KXMLQLCVCLiveMusicFocusPoint    QStringLiteral("Point")

class VCLiveMusic final : public VCWidget
{
    Q_OBJECT
    Q_DISABLE_COPY(VCLiveMusic)

public:
    static const quint8 enableInputSourceId;
    static const quint8 presetInputBaseId;

    /*********************************************************************
     * Initialization
     *********************************************************************/
public:
    VCLiveMusic(QWidget *parent, Doc *doc);
    ~VCLiveMusic();

    /*********************************************************************
     * Type
     *********************************************************************/
public:
    enum { widgetType = VCWidget::LiveMusicWidget };

    /*********************************************************************
     * Live state
     *********************************************************************/
public:
    void setLiveEnabled(bool enabled);
    bool liveEnabled() const;
    void toggleLiveEnabled();

    /** @reimp */
    void enableWidgetUI(bool enable) override;

    /** Clicks on the progress bar jump within the playlist song. */
    bool eventFilter(QObject *object, QEvent *event) override;

    /*********************************************************************
     * Presets
     *********************************************************************/
public:
    QList<VCLiveMusicPreset *> presets() const;
    void addPreset(const VCLiveMusicPreset &preset);
    void resetPresets();
    void setCurrentPresetIndex(int index);
    int currentPresetIndex() const;
    VCLiveMusicPreset *currentPreset() const;

    /** Create the "Full stage" preset with all fixtures when there is no
     *  preset yet. Returns false if that needs fixtures first. */
    bool ensureDefaultPreset();

    /** What keeps this widget from lighting a planned show. */
    enum ShowIssue { ShowReady, NoFixtures, EmptyPreset, ClassicEngine, NotStarted };
    ShowIssue showIssue() const;
    /** Switch to Operate mode and enable the live output. */
    void startShow();
    /** The widget that runs the planned show, NULL if there is none. */
    static VCLiveMusic *showWidget();

    /** True when the current preset runs the Music Mode concept engine. */
    bool conceptMode() const;
    MusicMode::MusicModeEngine *conceptEngine() const { return m_concept; }
    /** Middle of the DJ booth's front edge in metres (Stage Geometry), +1/-1 = side
     *  of the audience, name of the preset. False without a Music Mode preset. */
    bool booth(QPointF &front, double &audienceSign, QString &preset) const;
    /** The booth of the current preset stands here from now on. */
    void setBooth(const QPointF &front);

    /** Sharp focus values, measured once per type of moving head. */
    MusicMode::FocusCurve focusCurve(const QString &lampType) const { return m_focusCurves.value(lampType); }
    void setFocusCurve(const QString &lampType, const MusicMode::FocusCurve &curve);
    /** Lamps with the same type share their focus values. */
    static QString lampType(const Fixture *fixture);
    /** A moving head with gobos and a focus channel. */
    static bool canFocusGobos(const MusicMode::RigFixture &rf);

    /** What the current preset wants from the screens. */
    MusicMode::VisualSettings visualSettings() const;

    /** Operator control for the concept engine and the screens (blackout, strobe, ...). */
    void conceptControl(const QString &action, const QJsonValue &value);

signals:
    /** After every frame of the lights: what the screens need to know. */
    void engineFrame(const MusicMode::VisualSnapshot &snapshot);
    /** Another preset, or new settings for the same one. */
    void visualSettingsChanged();

private:
    void rebuildPresetWidgets();
    void applyCurrentPreset();

    QList<VCLiveMusicPreset *> m_presets;
    int m_currentPresetIndex;
    QHash<QPushButton *, VCLiveMusicPreset *> m_presetButtons;

    /*********************************************************************
     * Clipboard
     *********************************************************************/
public:
    VCWidget *createCopy(VCWidget *parent) const override;
    bool copyFrom(const VCWidget *widget) override;

    /*********************************************************************
     * Properties
     *********************************************************************/
public:
    void editProperties() override;

    /*********************************************************************
     * QLC Mode
     *********************************************************************/
public slots:
    void slotModeChanged(Doc::Mode mode) override;

    /*********************************************************************
     * External input
     *********************************************************************/
public:
    void updateFeedback() override;

    /** Set the key combination that turns the live show on/off. */
    void setEnableKeySequence(const QKeySequence &keySequence);
    QKeySequence enableKeySequence() const;

    /** Input source used by the settings dialog for the on/off switch. */
    QSharedPointer<QLCInputSource> enableInputSource() const;

protected slots:
    void slotInputValueChanged(quint32 universe, quint32 channel, uchar value) override;
    void slotKeyPressed(const QKeySequence &keySequence) override;

    /*********************************************************************
     * Live data
     *********************************************************************/
private slots:
    void slotTick();
    void slotPlayerChanged(const LiveMusic::Playback &playback);
    void slotSongAnalysisReady(const QString &songKey, const LiveMusic::Song &song);
    void slotEnableClicked(bool checked);
    void slotPresetClicked();
    void slotPrevClicked();
    void slotPlayClicked();
    void slotNextClicked();
    void slotStopClicked();
    void slotFixturesChanged();
    void slotVolumeButtonClicked();
    void slotVolumeSliderChanged(int value);
    void slotVolumeDebounce();
    void slotThumbnailReady(const QString &songKey, const QImage &thumbnail);

private:
    void startTracking();
    void stopTrackingIfUnused();
    void updateUI(const LiveMusic::FrameInfo &info);
    void clearOutput();
    void refreshStageCalibration();
    void updatePlaybackControls();
    /** True when the buttons drive the playlist instead of SongRequest. */
    bool playlistControls() const;
    void seekPlaylist(double fraction);
    /** False when the audio input would only disturb the playlist show. */
    bool localAudioWanted() const;

    // Music Mode concept engine
    void applyConceptPreset();
    void refreshConceptLayout();
    void renderConcept(bool output);
    void updateConceptUI();
    void updateLocalAudio();
    void buildOperatorBar();
    void updateOperatorBar();
    void updateFocusButton();
    void showFocusDialog();
    /** One slider for every live control: it moves on its own until somebody takes it. */
    void buildControlBank();
    /** Show the sliders if they are wanted and fit. `grow`: make the widget taller for them
     *  if there is room, `force`: also above the widgets below. */
    void fitControlBank(bool grow, bool force = false);
    void arrangeControlBank(int columns);
    void updateControlBank();
    /** Buttons, state and small picture of the screens: only there when the
     *  workspace has screens. */
    void buildVisualBar();
    void updateVisualBar();
    /** Preview window of a screen; with several screens a menu asks for which one. */
    void slotPopOut();

    static int s_widgetCount;
    static QList<VCLiveMusic *> s_widgets;

    SongRequestClient *m_client;
    GenericDMXSource *m_source;
    LiveMusic::LiveMusicEngine *m_engine;
    QTimer *m_renderTimer;
    QElapsedTimer m_positionClock;
    LiveMusic::Playback m_playback;
    LiveMusic::Song m_song;
    LiveMusic::FrameInfo m_lastInfo;
    QList<QPair<quint32, quint32> > m_lastFrameKeys;
    bool m_liveEnabled;
    bool m_outputActive;
    qint64 m_lastUIUpdate;
    QKeySequence m_enableKeySequence;
    bool m_syncingControls;
    double m_lastVolumeBeforeMute;
    int m_pendingVolume;
    QTimer *m_volumeDebounce;

    MusicMode::MusicModeEngine *m_concept;
    int m_consumer;
    bool m_localAudio;
    bool m_conceptLayoutDirty;
    QMap<QString, MusicMode::FocusCurve> m_focusCurves;     //!< by lampType()
    QPointer<MusicFocusDialog> m_focusDialog;

    /** The fixtures of the workspace the show was last set up for. */
    QList<QPair<quint32, const void *> > fixtureStamp() const;
    QList<QPair<quint32, const void *> > m_fixtureStamp;
    double m_seekFraction;      //!< position being chosen on the progress bar, -1 = none

    /*********************************************************************
     * Widgets
     *********************************************************************/
private:
    AppSwitch *m_enableSwitch;
    QLabel *m_liveLabel;
    ThumbnailWidget *m_thumbnail;
    QToolButton *m_prevButton;
    QToolButton *m_playButton;
    QToolButton *m_stopButton;
    QToolButton *m_nextButton;
    QToolButton *m_volumeButton;
    QSlider *m_volumeSlider;
    QLabel *m_songLabel;
    QLabel *m_infoLabel;
    QLabel *m_sceneLabel;
    QLabel *m_timeLabel;
    QWidget *m_beatIndicator;
    QProgressBar *m_progressBar;
    QWidget *m_presetContainer;
    FlowLayout *m_presetLayout;
    QWidget *m_operatorBar;
    QWidget *m_headBar;             //!< speed of the moving heads and its test
    QSlider *m_headSpeedSlider;
    QLabel *m_headSpeedLabel;
    struct ControlRow
    {
        QLabel *label;
        QSlider *slider;
        QLabel *value;
        QToolButton *autoButton;
    };
    QWidget *m_visualBar;
    QLabel *m_visualPreview;
    QLabel *m_visualStatus;
    QToolButton *m_popOutButton;
    QWidget *m_controlBank;
    QToolButton *m_allAutoButton;
    int m_controlColumns;
    QList<ControlRow> m_controlRows;    //!< by MusicMode::LiveControl
    QToolButton *m_playlistButton;
    QToolButton *m_showListButton;  //!< Operate mode only
    QHash<QString, QToolButton *> m_operatorButtons;

    /*********************************************************************
     * Painting
     *********************************************************************/
protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;

    /*********************************************************************
     * Load & Save
     *********************************************************************/
public:
    bool loadXML(QXmlStreamReader &root) override;
    bool saveXML(QXmlStreamWriter *doc) override;
    void postLoad() override;
};

/** @} */

#endif // VCLIVEMUSIC_H
