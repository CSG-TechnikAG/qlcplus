/*
  Q Light Controller Plus
  musicmodetypes.h

  Shared vocabulary of the concept-based Music Mode (Music Mode Lighting
  Concept v1.1): enums, name tables, palette library, genre and venue
  profiles, envelopes and the tunable parameter set (concept section 22).

  Licensed under the Apache License, Version 2.0
*/

#ifndef MUSICMODETYPES_H
#define MUSICMODETYPES_H

#include <QColor>
#include <QList>
#include <QString>
#include <QStringList>

/** @addtogroup engine Engine
 * @{
 */

namespace MusicMode
{

/*****************************************************************************
 * Musical vocabulary (concept sections 6.2, 6.4, 15)
 *****************************************************************************/

enum class SectionType
{
    Silence = 0,
    Intro,
    Verse,
    PreChorus,
    Build,
    Drop,
    Chorus,
    Groove,
    Breakdown,
    Bridge,
    Solo,
    Outro,
    Unknown
};

enum class EventType
{
    Beat = 0,
    Downbeat,
    PhraseStart,
    Kick,
    Snare,
    Hat,
    Perc,
    BassHit,
    Impact,
    Riser,
    Downlifter,
    Fill,
    Cut,
    DropHit,
    VocalIn,
    VocalOut,
    KeyChange,
    DjFx,
    Unknown
};

enum class DjFxType
{
    None = 0,
    HighPass,
    LowPass,
    Echo,
    LoopRoll,
    Loop,
    Brake,
    EqLowKill,
    Reverb,
    Scratch
};

enum class GenreFamily
{
    House = 0,
    Techno,
    Trance,
    Edm,
    Bass,
    Dnb,
    Hard,
    HipHop,
    RnbSoul,
    Pop,
    Rock,
    LatinAfro,
    Party,
    Ballad,
    Ambient,
    Orchestral,
    Universal,
    Count
};

enum class TransitionState
{
    None = 0,
    Blending,
    Cutting
};

/*****************************************************************************
 * Rig vocabulary (concept section 8)
 *****************************************************************************/

enum class FixtureClass
{
    MoverBeam = 0,
    MoverSpot,
    MoverWash,
    MoverHybrid,
    LedPar,
    LedBar,
    LedBarPixel,
    LedFlood,
    SmartBulb,
    Tungsten,
    Blinder,
    Strobe,
    Hazer,
    Fogger,
    Effect,
    Unknown
};

enum class Role
{
    Air = 0,
    Wash,
    Back,
    Pixel,
    Ambient,
    Warm,
    Blinder,
    Strobe,
    Focus,
    Atmos,
    Fx,
    Count,
    Auto = 100,     //!< configuration value: suggest from class and position
    None = 101      //!< configuration value: fixture excluded from the show
};

static const int RoleCount = int(Role::Count);

enum class HeightLayer { Low = 0, Mid, High };
enum class Side { Left = 0, Center, Right };
enum class LayoutLevel { L0 = 0, L1, L2, L3 };

enum class VenueProfile { Home = 0, Event, Club, Stage };

/*****************************************************************************
 * Visual vocabulary (concept section 9)
 *****************************************************************************/

enum class Envelope { Snap = 0, Pulse, Punch, Afterglow, Swell, Breath, Ramp };

enum class MoveShape
{
    Static = 0,
    PanSweep,
    TiltSweep,
    Circle,
    Figure8,
    Ballyhoo,
    Lissajous,
    Step,
    FanBreath
};

enum class Formation
{
    None = 0,      //!< fixture-relative shape around a preset
    Converge,
    Crossfire,
    Parallel,
    Fan,
    SharedShape,
    FollowTarget,
    ZoneSweep,
    Home
};

enum class PositionPreset
{
    Home = 0,
    Sky,
    CrowdCenter,
    CrowdLeft,
    CrowdRight,
    FanOut,
    FanIn,
    Dj,
    Floor,
    Walls,
    AudienceSweep
};

enum class PixelEffect
{
    Static = 0,
    GradientRoll,
    Breath,
    Chase,
    Comet,
    Bounce,
    Wave,
    CenterOut,
    OutCenter,
    Sparkle,
    VuMeter,
    FillProgress,
    SegmentStrobe,
    Alternate,
    SplitColor,
    Stutter
};

enum class FieldType
{
    None = 0,
    PlaneWave,
    RadialWave,
    RotarySweep,
    HeightRise,
    Gradient,
    Split,
    ZoneHighlight,
    Noise,
    Scatter,
    PathChase
};

enum class AltPattern { Unison = 0, OddEven, LeftRight, Sequential, CenterOut, RandomNR };

enum class GoboCategory { Open = 0, Breakup, Geometric, Rotating };

enum class Slot { P1 = 0, P2, P3, Acc, Floor, WarmWhite, NeutralWhite };

/** Looks of the section playbook, additional looks and moments. */
enum class Look
{
    Idle = 0,
    Intro,
    Verse,
    PreChorus,
    Build,
    PredropSuck,
    DropDrive,
    Chorus,
    Groove,
    Breakdown,
    Bridge,
    Solo,
    Outro,
    CutBlack,
    Punt,
    HouseLights,
    Speech,
    FirstDance,
    Entrance,
    Cake,
    Countdown,
    Celebration,
    Singalong,
    VocalFocus,
    TechnoTunnel,
    StrobeStorm,
    Lightning,
    RetroDisco,
    Count
};

enum class Moment
{
    None = 0,
    Speech,
    FirstDance,
    Entrance,
    Cake,
    Countdown,
    LastSong,
    SlowSong
};

/*****************************************************************************
 * Name tables
 *****************************************************************************/

QString sectionTypeName(SectionType type);
SectionType sectionTypeFromString(const QString &text);
QString eventTypeName(EventType type);
EventType eventTypeFromString(const QString &text);
QString djFxName(DjFxType type);
DjFxType djFxFromString(const QString &text);
QString genreName(GenreFamily family);
GenreFamily genreFromString(const QString &text);
/** Map free genre/style text (library genre, tags) to a family. Returns
 *  Universal with confidence 0 when nothing matches. */
GenreFamily genreFromText(const QString &text, double *confidence = NULL);
QString fixtureClassName(FixtureClass cls);
QString roleName(Role role);
Role roleFromString(const QString &text);
QString lookName(Look look);
QString venueName(VenueProfile venue);
VenueProfile venueFromString(const QString &text);
QString momentName(Moment moment);
Moment momentFromString(const QString &text);
QString layoutLevelName(LayoutLevel level);

/*****************************************************************************
 * Colour: palette library (concept section 9.2.2)
 *****************************************************************************/

/** One palette slot colour. Brightness comes from intensity, never from
 *  the colour: hue/saturation plus an optional white (CCT) or UV flag. */
struct SlotColor
{
    SlotColor() : hue(0), sat(0), cct(0), uv(false) { }
    SlotColor(double h, double s) : hue(h), sat(s), cct(0), uv(false) { }
    static SlotColor white(double kelvin)
    {
        SlotColor c;
        c.cct = kelvin;
        return c;
    }
    static SlotColor ultraViolet()
    {
        SlotColor c(265, 1.0);
        c.uv = true;
        return c;
    }
    bool isWhite() const { return cct > 0.0; }
    /** Approximate RGB preview (full brightness). */
    QColor toColor() const;

    double hue;   //!< degrees 0..360
    double sat;   //!< 0..1
    double cct;   //!< Kelvin when the slot is a white, else 0
    bool uv;
};

struct Palette
{
    Palette() : valence(0.5), arousal(0.5), rotating(false) { }

    QString id;
    SlotColor p1;
    SlotColor p2;
    SlotColor p3;
    SlotColor acc;
    double valence;
    double arousal;
    QList<GenreFamily> affinity;
    bool rotating; //!< RAINBOW_PARTY: P1 hue rotates per phrase

    SlotColor slot(Slot s) const;
};

/** The built-in palette library (16 palettes). */
const QList<Palette> &paletteLibrary();
const Palette *paletteById(const QString &id);
/** rekordbox lighting bank hint (Appendix A.3) -> preferred palette ids. */
QStringList paletteIdsForBank(int bank);
/** Harmonic colour mode (9.2.4): palette derived from a Camelot key. */
Palette harmonicPalette(const QString &camelot, const Palette &moodPalette);

/*****************************************************************************
 * Genre profiles (concept section 15.2)
 *****************************************************************************/

struct GenreParams
{
    GenreParams() : moveSpeed(0.8), moveSize(0.8), pulseDepth(0.8),
        accentDensity(0.8), strobe(0.4), maxHues(2), white(0.4),
        cadence(1.0), haze(0.5), warm(0.4), halfTime(false) { }

    double moveSpeed;
    double moveSize;
    double pulseDepth;
    double accentDensity;
    double strobe;
    int maxHues;
    double white;
    double cadence;
    double haze;
    double warm;
    bool halfTime;
    QStringList palettes; //!< preferred palette ids
};

GenreParams genreParams(GenreFamily family);
/** value = universal + confidence * (family - universal) (15.4). */
GenreParams blendGenre(GenreFamily family, double confidence);

/*****************************************************************************
 * Venue profiles (concept section 16)
 *****************************************************************************/

struct VenueParams
{
    double maxIntensity;        //!< grand limit 0..1
    double flashCapHz;          //!< default large-area flash cap
    double expertFlashCapHz;    //!< max when expert unlock is on (0 = none)
    double maxContinuousStrobe; //!< seconds
    double strobeSecondsPerMinute;
    bool blindersDefault;
    double blinderMax;          //!< 0..1
    int blinderHitsPerMinute;
    bool narrowBeamsAudience;   //!< false = never at eye level
    double audienceSweepMax;    //!< intensity cap for AIR audience sweeps
    double hazeBase;            //!< 0..1
    bool fogDefault;
    double ambientFloor;        //!< 0..1
    double maxBlackout;         //!< seconds
    double movementSize;        //!< 0..1
    int nightArc;               //!< 0 off, 1 soft, 2 on
    double budgetFactor;
};

VenueParams venueParams(VenueProfile venue);

/*****************************************************************************
 * Envelopes (concept section 4.4)
 *****************************************************************************/

/** Value 0..1 of a triggered envelope @a dt seconds after the trigger at
 *  a beat length of @a beatSec seconds. Breath/Ramp are continuous and are
 *  computed elsewhere. */
double envelopeValue(Envelope env, double dt, double beatSec);
/** Total visible duration of a triggered envelope. */
double envelopeLength(Envelope env, double beatSec);

/*****************************************************************************
 * Parameters (concept section 22). Every value is configurable.
 *****************************************************************************/

struct Parameters
{
    Parameters();

    int beatsPerBar;
    int phraseBars;
    int sectionMinBars;
    double feelFoldHigh;
    double feelFoldLow;
    double energyAttackBeats;
    double energyReleaseBeats;
    double energyNormWindow;
    double bandUpHoldBeats;
    double bandDownHoldBars;
    double silenceThresholdTime;
    double cutMinBeats;
    double confidenceR1;
    double confidenceR2;
    double confidenceR3;
    double lateHitToleranceBeats;
    double tungstenPreheat;
    double tungstenBumpMaxBpm;
    double tungstenLatency;
    double fogLatency;
    double fogCooldown;
    double fogMaxBurst;
    double blinderCooldownBars;
    double fullWhiteBudget;
    double flashCapHz;
    double redFlashCapHz;
    double largeAreaThreshold;
    double masterSwitchMargin;
    double masterSwitchHoldBeats;
    int freshnessMemory;
    double t0BudgetReserve;
    double strobeOverrideMax;
    double blinderOverrideMax;
    double fogOverrideMax;
    double mirrorTolerance;
    double clusterRadius;
    double heightLow;
    double heightHigh;
    double eyeLevelLow;
    double eyeLevelHigh;
    double waveTraverseMinBeats;
    double shockwaveTraverseBeats;
    double extentSoftEdge;
    double hazeEmulationBurst;
    double hazeEmulationInterval;
    double fogHeatup;
    double minDimmerlessLevel;
    double signalLossSeconds;
};

} // namespace MusicMode

/** @} */

#endif // MUSICMODETYPES_H
