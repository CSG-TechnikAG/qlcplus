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
    SceneFractal, SceneLiquid, SceneOrganic, SceneGlitch, SceneSpectrum, SceneRigEcho, SceneTypo,
    // Visual Options Catalog 4
    SceneBokeh, SceneEmbers, SceneRain, SceneUnderwater, SceneHorizon, SceneMonolith, SceneCubeField, SceneCrystal,
    SceneVoronoi, SceneCircuit, SceneOrbitals, SceneSpiral, SceneWarp, SceneCityFly, SceneCanyon, SceneFireworks,
    SceneLightningArc, ScenePlasma, SceneFire, SceneDiscoBall, SceneLaserSim, SceneAscii, SceneDataStream, SceneSynthwave,
    SceneDanceFloor, SceneOilLights, SceneWaveform, SceneRidgeline, ScenePadGrid, ScenePianoRoll, SceneStemOrbs,
    SceneOscilloscope, SceneBeamCathedral, SceneLogo, ScenePoster, SceneFamilyCount
};
QString sceneFamilyName(int family);
int sceneFamilyFromName(const QString &name);
typedef quint64 SceneMask;
inline SceneMask sceneBit(int family) { return SceneMask(1) << family; }
/** Pictures made of words. They need texts, which the screens do not show yet. */
SceneMask wordScenes();
inline SceneMask allScenes() { return (SceneMask(1) << SceneFamilyCount) - 1; }

/** What a scene does when the music accents something (7.2). */
enum AccentHook
{
    HookPulse = 0, HookHit, HookShockwave, HookSparkle, HookFreeze,
    HookBurst, HookZoomPunch, HookBounce, HookColorPop, HookSlice, HookEdgeFlash, HookRipple, HookSplit, HookGap, HookStamp,
    AccentHookCount
};
QString accentHookName(int hook);

enum CameraMode
{
    CamStatic = 0, CamDrift, CamDolly, CamOrbit, CamCrane, CamPushIn, CamPullBack,
    CamSnap, CamShake, CamTrack, CamArc, CamTilt, CamZoom2D, CamBreathe, CamBeatStep, CamHandheld, CamFollow, CamFlyThrough,
    CamRevealRise, CamDollyZoom, CamRackFocus, CamTopDown, CamSpiralIn, CamRoll, CamWhipPan, CameraModeCount
};
QString cameraModeName(int mode);

/** How one picture turns into the next one (7.5). */
enum VisualTransition
{
    TransitionCut = 0, TransitionDissolve, TransitionBlackDip, TransitionFlashCut, TransitionWipeField, TransitionZoomThrough,
    TransitionMorph, TransitionGlitchCut,
    TransitionLumaWipe, TransitionIrisWipe, TransitionPush, TransitionDisintegrate, TransitionInkReveal, TransitionLightSweep,
    TransitionEchoFade, TransitionSlide, TransitionShatter, TransitionPixelDissolve, TransitionMatchCut, TransitionFreezeCut,
    TransitionBeatSwap, TransitionWhip, TransitionBlinds, TransitionSpin, TransitionFadeWhite, VisualTransitionCount
};
QString visualTransitionName(int transition);

/** Image effects (7.4, catalog 7). */
enum VisualEffect
{
    FxGrade = 0, FxBloom, FxFeedback, FxChroma, FxMirror, FxPixelate, FxGrain, FxVignette, FxZoomBlur, FxEdge, FxDefocus, FxThin,
    FxStutter, FxTimeStretch, FxInvert, FxPosterize, FxDuotone, FxKaleido, FxPolarWarp, FxWaveWarp, FxLightLeak, FxGodRays,
    FxMotionBlur, FxColorCycle, FxLetterbox, FxIris, FxHalftone, FxDither, FxScanlines, FxCrt, FxVhs, FxSlitScan, FxDatamosh,
    FxPixelSort, FxFisheye, FxHeatHaze, FxLensFlare, FxDepthBlur, FxTile, FxSolarize, VisualEffectCount
};
QString visualEffectName(int effect);

/** How the frame is arranged (catalog 9). */
enum Composition
{
    CompCenter = 0, CompFullBleed, CompHorizon, CompSymmetry2, CompSymmetryN, CompThirds, CompLowerField, CompDiptych,
    CompTriptych, CompFrameInFrame, CompositionCount
};
QString compositionName(int composition);

/** Which slots of the palette are used, and how (catalog 10). */
enum ColorTreatment
{
    TreatFull = 0, TreatMono, TreatDuo, TreatAccentOnBlack, TreatWarm, TreatCold, TreatLightMatch, TreatHarmonic, TreatRainbow,
    TreatBlackWhite, TreatPastel, TreatArtwork, ColorTreatmentCount
};
QString colorTreatmentName(int treatment);

/** Which part of the music moves what (catalog 11). */
enum MotionBinding
{
    BindKickPump = 0, BindSnareSnap, BindHatShimmer, BindOffbeatBounce, BindBassSwell, BindSubRumble, BindVocalGlow,
    BindMelodyTrace, BindGrooveSway, BindHalfTime, BindDoubleTime, BindPhraseEvolve, BindBuildAccel, BindArousalBreath,
    BindLoudnessScale, BindStemZones, BindPercScatter, MotionBindingCount
};
QString motionBindingName(int binding);

/** How the image spreads over several screens (6.3, catalog 12). */
enum Distribution
{
    DistClone = 0, DistSpan, DistRoleSplit, DistMirror, DistSpatial, DistDeckSplit, DistHero, DistChase, DistDistanceDelay,
    DistMultiCamera, DistributionCount
};
QString distributionName(int distribution);

/** Text (13.4, catalog 13): lyrics, title cards, event texts, logos. */
enum TextStyle
{
    TextLine = 0, TextKinetic, TextHook, TextSubtle, TextKaraoke, TextBigWord, TextStack, TextScatter, TextTypewriter, TextWave,
    TextOutline, TextSpatial, TextCallResponse, TextEchoWords,
    TextMinimalLower, TextCenterCard, TextBoldStamp, TextSplitFlap, TextNeonSign, TextVinylLabel,
    TextNameCard, TextMessageCard, TextTicker, TextCountdown, TextClock, TextSchedule, TextRequest, TextRequestInvite,
    TextLogoIdle, TextLogoBug, TextLogoSting, TextLogoBuild, TextLogoParticles, TextStyleCount
};
QString textStyleName(int style);

/** Ready-made combinations for special situations (22, catalog 14). */
enum VisualLook
{
    VLookNone = -1,
    VLookTechnoTunnel = 0, VLookStrobeStorm, VLookTease, VLookCelebration, VLookSingalong, VLookVocalFocus, VLookPunt,
    VLookIdleCard, VLookLightning, VLookRetroDisco, VLookHouseLights, VLookCutBlack, VLookStopped, VLookPaused, VLookGather,
    VLookEntry, VLookCrown,
    VLookWarmup, VLookPeakTime, VLookAfterhours, VLookSunrise, VLookClosing, VLookKeyChange, VLookDoubleDrop, VLookSoloSpot,
    VLookRapVerse, VLookBassWobble, VLookHardKick, VLookCathedral, VLookAcidLines, VLookLatinSway, VLookKaraoke, VLookSlowDance,
    VLookRockStage, VLookLounge, VLookVintageFilm, VLookEighties, VLookY2k, VLookBirthday, VLookWedding, VLookNewYear,
    VisualLookCount
};
QString visualLookName(int look);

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
    int surfaces;                   //!< screens in use, set by the output manager
    bool surfacesMixed = false;     //!< main and side screens: they may show different layers
    bool surfacesPlaced;            //!< they have a place in the room
    // the night (catalog 14.2), chosen by the operator
    enum Night { NightOff = 0, NightWarmup, NightPeak, NightAfterhours, NightClosing, NightCount };
    enum Event { EventNone = 0, EventBirthday, EventWedding, EventNewYear, EventCount };
    int night, event;
    bool karaoke;
    bool logo = false;              //!< the operator has given a logo
    bool cover = false;             //!< main colour of the cover of this song is known
    double coverHue = 0.0, coverSat = 0.0;
    quint64 textInfo;               //!< InfoMask: lyrics, word timing, texts and logos that are there
};

/** "OFF", "WARMUP", ...; -1 = no such name. */
QString visualNightName(int night);
int visualNightFromName(const QString &name);
QString visualEventName(int event);
int visualEventFromName(const QString &name);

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

/** A lamp as the screens see it: place in the room (0..1 from left to right, from the
 *  audience to the back, from the floor up), direction of its beam, colour and level. */
struct LightRay
{
    double x = 0.5, y = 0.5, z = 0.5;
    double dx = 0, dy = 0, dz = -1;
    double r = 0, g = 0, b = 0, level = 0;
    bool beam = false;
};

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
    QVector<LightRay> rays;     //!< the lamps in the room (15.6)
    double djX = 0.5;           //!< where the DJ stands, 0 left .. 1 right of the stage
    bool haze = false;          //!< there is haze in the room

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
        glow(0.3), beatDepth(0), camera(CamDrift), cameraBeats(16), angle(0), flow(1), swap(false), composition(CompCenter),
        treatment(TreatFull), bindings(0), effects{ -1, -1 } { }
    int family, variant;
    quint32 seed;
    double speed;               //!< 0.5, 1 or 2 in feel tempo, times the genre
    double density, complexity, symmetry, glow;     //!< 0..1
    double beatDepth;           //!< how deep the beat goes into the picture
    int camera;                 //!< CameraMode that runs now
    int cameraWish = CamDrift;  //!< the one chosen for this world
    double cameraBeats;         //!< beats per segment of the flight or per turn
    int angle;                  //!< counts up with every cut to another view of the same world
    int flow;                   //!< +1 or -1: direction of everything that flows
    bool swap;                  //!< the first two colours have changed places
    int composition, treatment;
    quint32 bindings;           //!< mask of MotionBinding, four at most
    int effects[2];             //!< VisualEffect besides GRADE, -1 = none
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
    int effect = -1;            //!< VisualEffect that flares up with it
    QString name;
};

/** The music as the pictures use it. Filled with what is known; the stage makes
 *  a beat out of the clock when nobody hears the drums. */
struct VisualPulse
{
    double ms = -1e12;
    double strength = 0.0;
};
struct VisualMods
{
    bool drums = false;         //!< the hits are real, not counted
    VisualPulse kick, snare, hat, perc;
    double sub = 0, low = 0, mid = 0, high = 0, loud = 0;
    double energy = 0, vocal = 0, arousal = 0.5, valence = 0.5, aggressive = 0.3, dance = 0.5;
    int major = 0;              //!< +1 major, -1 minor, 0 unknown
    double stems[4] = { 0, 0, 0, 0 };   //!< drums, bass, vocals, other
    bool stemsKnown = false;
    double riser = 0, downlifter = 0;
    bool haze = false;          //!< there is haze in the room
    double coverHue = 0, coverSat = 0;  //!< main colour of the cover, for ARTWORK_TINT
    double hookPlace = 0.5, hookStrength = 0, hookSince = 99;   //!< note that sounds now
    double waveBeat = 0;        //!< beat of the first value of the waveform
    QVector<float> wave;        //!< low, mid, high, energy per beat; empty = unknown
    QVector<float> notes;       //!< beat, length, place, strength of the notes around now
    QVector<LightRay> rays;
    double djX = 0.5;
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
    int cameraMove = -1;        //!< CamSnap, CamWhipPan or CamShake: a moment of this frame, the camera of the scene goes on
    double transitionDrive;     //!< 0..1: moved by the crossfader, -1 = by the time
    bool hasNext;               //!< a planned section follows: prepare its world
    SceneCard next;
    double nextInBeats;
    int nextTransition;         //!< how a drop opens it
    double nextTransitionBeats;
    int look;                   //!< VisualLook, -1 = none
    int part;                   //!< CatalogPart
    int distribution;
    QVector<double> effects;    //!< by VisualEffect, 0..1
    VisualMods mods;
    double effectBeats;         //!< length of the DJ effect that runs, 0 = none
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
