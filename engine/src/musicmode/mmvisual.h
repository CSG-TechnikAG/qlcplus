/*
  Q Light Controller Plus
  mmvisual.h

  Music Mode visuals: vocabulary of the generative images on the screens, the
  settings, the snapshot of the show they are made from and the plan the
  renderer of the screens follows. Everything here works without a GPU.
  Implements the "Music Mode Visuals Concept v1.2"; section numbers in the
  comments refer to it, "LC" is the lighting concept.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMVISUAL_H
#define MMVISUAL_H

#include <QJsonObject>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QVector>

#include "mmdirector.h"
#include "mmflash.h"
#include "mmrender.h"
#include "mmstate.h"

namespace MusicMode
{

/*****************************************************************************
 * Vocabulary (7)
 *****************************************************************************/

/** Types of generative worlds (7.1). */
enum SceneFamily
{
    SceneVoid = 0, SceneTunnel, SceneGeometry, SceneLattice, SceneParticles, SceneFluid, SceneCosmos, SceneKaleido,
    SceneFractal, SceneLiquid, SceneOrganic, SceneGlitch, SceneSpectrum, SceneRigEcho, SceneTypo, SceneFamilyCount
};
QString sceneFamilyName(int family);
int sceneFamilyFromName(const QString &name);
typedef quint32 SceneMask;
inline SceneMask sceneBit(int family) { return 1u << family; }

/** What a scene does when the music accents something (7.2). */
enum AccentHook { HookPulse = 0, HookHit, HookShockwave, HookSparkle, HookFreeze, AccentHookCount };
QString accentHookName(int hook);

enum CameraMode
{
    CamStatic = 0, CamDrift, CamDolly, CamOrbit, CamCrane, CamPushIn, CamPullBack, CameraModeCount
};
QString cameraModeName(int mode);

/** How one picture turns into the next one (7.5). */
enum VisualTransition
{
    TransitionCut = 0, TransitionDissolve, TransitionBlackDip, TransitionFlashCut, TransitionWipeField, TransitionZoomThrough,
    TransitionMorph, TransitionGlitchCut, VisualTransitionCount
};
QString visualTransitionName(int transition);

/** How screens and lights share the show (15.2). */
enum CouplingMode { CoupleUnison = 0, CoupleComplement, CoupleCounterpoint, CoupleSpotlight, CouplingModeCount };
QString couplingModeName(int mode);

/** What the audience surfaces show at all. */
enum VisualOutput
{
    OutBlack = 0,       //!< show off, blackout, cut
    OutIdle,            //!< calm card between songs
    OutShow,
    OutPunt             //!< "something is wrong": a static dark gradient
};
QString visualOutputName(int output);

/*****************************************************************************
 * Settings (23)
 *****************************************************************************/

struct VisualSettings
{
    VisualSettings();

    /** Change one value by its name in the concept ("scene_prepare_ahead"). */
    bool set(const QString &name, const QJsonValue &value);

    double aplCaps[6];              //!< average picture level E0..E5, 0..1
    double aplPeakCaps[6];          //!< for one beat
    double scenePrepareBars;        //!< the next scene is announced this early
    double clockCorrectionMs;
    double flashLuminance;          //!< change of brightness that counts as a flash, 0..1
    double flashArea;               //!< on this part of the surface
    double flashSequenceSec;
    double patternAreaStatic, patternAreaMoving;
    double yawMax[2], rollMax[2], shakeMax[2];      //!< strict, normal
    double qualityStepDownHeadroom;
    double qualityStepUpBars;
    double frozenFrameBeats;
    bool stoppedIdleCard;           //!< stopped: idle card instead of black
    bool idleWithoutShow;           //!< no planned show: idle card instead of black
    bool followLightBlackout;
    bool safeMode;
    double master;                  //!< 0..1
    SceneMask families;             //!< the worlds the user allows
    int screenLatencyMs;            //!< slowest surface, set by the output manager
};

/** Limits of a venue for the screens (17). */
struct VisualVenue
{
    double aplFactor;
    double maxOutput;               //!< LED walls and TVs
    double cutFactor;
    bool strictComfort;
};
VisualVenue visualVenue(int venue);

/** What a genre prefers on the screens (16). */
struct VisualGenre
{
    QVector<int> families;
    double cameraSpeed;
    double cutRate;
};
const VisualGenre &visualGenre(int genre);
/** The profile that counts: a light style stands in for an unknown genre (25.9). */
int visualGenreFor(int genre, double confidence, int style);

/*****************************************************************************
 * Snapshot of the show, taken after every frame of the lights (25.3)
 *****************************************************************************/

struct VisualSnapshot
{
    VisualSnapshot() : serial(0), show(true), output(false), lightsOn(true), genre(GenreUniversal), genreConfidence(0), venue(VenueClub),
        layoutLevel(LayoutL0), lights(0), headLight(1), holdLook(false), freeze(false), djSpot(false),
        strobeHeld(false), blinderHeld(false), variety(false)
    {
        for (double &c : controls)
            c = 0.5;
    }

    quint32 serial;             //!< counts up with every frame of the engine
    bool show;                  //!< false: no planned show runs (no widget, classic engine)
    bool output;                //!< the screens may show something
    bool lightsOn;              //!< the lamps follow the show as well: without them a screen never flashes
    MusicalState state;
    ShowPlan plan;
    LiveFeatures live;          //!< what is audible now
    QList<FixtureOutput> fixtures;
    int genre;                  //!< chosen by hand or from the song
    double genreConfidence;
    int venue;
    int layoutLevel;
    int lights;                 //!< fixtures in the rig
    double headLight;
    bool holdLook, freeze, djSpot, strobeHeld, blinderHeld;     //!< operator
    bool variety;
    double controls[CtlCount];  //!< live controls: the values that count now
    QList<Flash> flashes;       //!< of the last seconds

    qint64 nowMs() const { return state.nowMs; }
    /** Mean level of all lights, 0..1. */
    double lightLevel() const;
};

/*****************************************************************************
 * Clock between two snapshots (25.3)
 *****************************************************************************/

class VisualClock
{
public:
    VisualClock();
    void reset();

    /** Take over the clock of a snapshot. Small differences are spread over
     *  \a correctionMs, a jump is taken at once. Returns true on a jump. */
    bool sync(double beat, double bpm, bool running, bool jumped, qint64 nowMs, double correctionMs = 100.0);
    /** Beat at a time after the last snapshot. Never runs backwards, except on a jump. */
    double beatAt(double ms);
    double bpm() const { return m_bpm; }
    bool running() const { return m_running; }
    bool isValid() const { return m_valid; }

private:
    double raw(double ms) const;
    bool m_valid, m_running;
    double m_beat, m_bpm;       //!< at m_ms
    double m_error;             //!< of the prediction, fades out
    double m_correctionMs;
    double m_ms;
    double m_last;              //!< highest beat handed out
};

/*****************************************************************************
 * Plan for the renderer of the screens
 *****************************************************************************/

/** One world with everything that makes it look the way it does. */
struct SceneCard
{
    SceneCard() : family(SceneVoid), variant(0), seed(0), speed(1), density(0.5), complexity(0.5), symmetry(0),
        glow(0.3), beatDepth(0), camera(CamDrift), cameraBeats(16) { }
    int family, variant;
    quint32 seed;
    double speed;               //!< 0.5, 1 or 2 in feel tempo, times the genre
    double density, complexity, symmetry, glow;     //!< 0..1
    double beatDepth;           //!< how deep the beat goes into the picture
    int camera;
    double cameraBeats;         //!< beats per segment of the flight or per turn
    bool sameWorld(const SceneCard &o) const { return family == o.family && variant == o.variant && seed == o.seed; }
};

struct VisualAccent
{
    VisualAccent() : hook(HookPulse), beat(0), ms(0), strength(1), beats(1), envelope(EnvPunch), flash(false), opens(false) { }
    int hook;
    double beat;                //!< start on the clock of the song
    qint64 ms;                  //!< the same as time
    double strength;
    double beats;
    int envelope;
    bool flash;                 //!< the ledger has a place for it: large areas may jump in brightness
    bool opens;                 //!< a planned part starts here: its world (VisualPlan::next) appears with this accent
    QString name;
};

struct VisualPlan
{
    VisualPlan();

    quint32 serial;
    qint64 nowMs;
    // clock
    double beat, bpm, feelBpm;
    int beatsPerBar;
    bool running;               //!< the song plays and has a clock that can be trusted
    bool jumped;                //!< other song, seek, hot cue: no way from the old position to the new one
    // what is on
    int output;
    double fadeSec;             //!< time to get to this output
    double timeScale;           //!< speed of the scene, 0 = stands still
    SceneCard scene;
    bool sceneChanged;
    int transition;
    double transitionBeats;
    bool hasNext;               //!< a planned section follows: prepare its world
    SceneCard next;
    double nextInBeats;
    int coupling;
    QList<VisualAccent> accents;    //!< new in this frame
    // light
    Palette palette;
    int rainbowStep;
    double mainMix;             //!< main subject: 0 = first colour of the palette .. 1 = second one
    double warm;                //!< bulbs glow: warmer picture
    int energyBand;
    double aplCap, aplPeak;     //!< 0..1, already with venue, darkness and master
    double level;               //!< 0..1 on the whole picture
    double flashCapHz;
    bool strictComfort;
    bool safeMode;
    // modifiers from the music
    double tension, underwater, stutterBeats;
    double buildProgress;       //!< -1 = no build
    double pulse;               //!< live control
    double darkness;
    QString label;

    QJsonObject toJson() const;
};

} // namespace MusicMode

Q_DECLARE_METATYPE(MusicMode::VisualSnapshot)
Q_DECLARE_METATYPE(MusicMode::VisualPlan)

#endif // MMVISUAL_H
