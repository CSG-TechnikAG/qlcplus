/*
  Q Light Controller Plus
  mmtypes.h

  Music Mode (concept engine): shared enums, small value types and helpers.
  Implements the vocabulary of the "Music Mode - Lighting Concept
  Specification v1.1" (sections, roles, fixture classes, genre families,
  venue profiles, events, envelopes, movement shapes, pixel effects,
  spatial fields).

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMTYPES_H
#define MMTYPES_H

#include <QColor>
#include <QString>
#include <QStringList>
#include <QtMath>

namespace MusicMode
{

/*****************************************************************************
 * Math helpers
 *****************************************************************************/

inline double clamp01(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }
inline double lerp(double a, double b, double t) { return a + (b - a) * t; }
inline double frac(double v) { return v - std::floor(v); }
inline double smooth01(double t) { t = clamp01(t); return t * t * (3.0 - 2.0 * t); }
inline double wrapHue(double h) { h = std::fmod(h, 360.0); return h < 0 ? h + 360.0 : h; }
/** Shortest signed hue distance a -> b in degrees (-180..180). */
inline double hueDelta(double a, double b)
{
    double d = std::fmod(b - a + 540.0, 360.0) - 180.0;
    return d;
}
quint32 hashString(const QString &text);
quint32 hashMix(quint32 h, quint32 v);
/** Deterministic pseudo random 0..1 from a seed. */
double hashUnit(quint32 seed);

/*****************************************************************************
 * Musical structure
 *****************************************************************************/

enum Section
{
    SecSilence = 0,
    SecIntro,
    SecVerse,
    SecPreChorus,
    SecBuild,
    SecDrop,
    SecChorus,
    SecGroove,
    SecBreakdown,
    SecBridge,
    SecSolo,
    SecOutro,
    SecUnknown,
    SecCount
};

QString sectionName(int section);
/** Parse the section enum and the analyzer labels of Appendix B. Returns
 *  SecUnknown if nothing matches. */
int sectionFromLabel(const QString &label);
/** True for the peak sections DROP and CHORUS. */
inline bool isPeakSection(int s) { return s == SecDrop || s == SecChorus; }

/** What a drop (or chorus) means for the song. */
enum DropRole
{
    DropFake = 0,       //!< breaks off again, the real one follows
    DropMain,           //!< a full drop, but not the last word
    DropFinal           //!< the biggest moment of the song
};
/** "FAKE", "FIRST", "MAIN", "FINAL"; -1 if nothing matches. */
int dropRoleFromName(const QString &name);

/** Looks (Section 11 + 21 + moments). The base look of the show. */
enum Look
{
    LookIdle = 0,
    LookIntro,
    LookVerse,
    LookPreChorus,
    LookBuild,
    LookPredropSuck,
    LookDrop,
    LookChorus,
    LookGroove,
    LookBreakdown,
    LookBridge,
    LookSolo,
    LookOutro,
    LookTechnoTunnel,
    LookStrobeStorm,
    LookLightning,
    LookSingalong,
    LookVocalFocus,
    LookRetroDisco,
    LookCelebration,
    LookPunt,
    LookHouseLights,
    LookCutBlack,
    LookSpeech,
    LookFirstDance,
    LookCake,
    LookCountdown,
    LookEntrance,
    LookStopped,    //!< nothing plays: everything dark
    LookPaused,     //!< song paused: calm static look
    LookCount
};

QString lookName(int look);
int lookForSection(int section);

enum EventType
{
    EvBeat = 0,
    EvDownbeat,
    EvPhraseStart,
    EvKick,
    EvSnare,
    EvHat,
    EvPerc,
    EvBassHit,
    EvImpact,
    EvRiser,
    EvDownlifter,
    EvFill,
    EvCut,
    EvCutEnd,
    EvDropHit,
    EvChorusHit,
    EvVocalIn,
    EvVocalOut,
    EvKeyChange,
    EvDjFx,
    EvTrackStart,
    EvTrackEnd,
    EvSilence,
    EvBuild,
    EvBreakdown,
    EvSolo,
    EvCount
};

QString eventName(int type);
int eventFromName(const QString &name);

enum DjFxType
{
    FxNone = 0,
    FxHighPass,
    FxLowPass,
    FxEcho,
    FxLoopRoll,
    FxBrake,
    FxSpinBack,
    FxEqLowKill,
    FxEqLowBack,
    FxReverb,
    FxScratch,
    FxGate,
    FxOther,
    FxFlanger,      //!< also phaser
    FxPitch,
    FxNoise,
    FxCrush
};
int djFxFromName(const QString &name);

enum Tier { T0 = 0, T1, T2, T3, T4 };

/** Playback state the lights follow. */
enum Transport { TransportStopped = 0, TransportPaused, TransportPlaying };

enum TransitionState { TransNone = 0, TransBlending, TransCutting };

/*****************************************************************************
 * Rig vocabulary
 *****************************************************************************/

enum FixtureClass
{
    ClassUnknown = 0,
    ClassMoverBeam,
    ClassMoverSpot,
    ClassMoverWash,
    ClassMoverHybrid,
    ClassLedPar,
    ClassLedBar,
    ClassLedBarPixel,
    ClassLedFlood,
    ClassSmartBulb,
    ClassTungsten,
    ClassBlinder,
    ClassStrobe,
    ClassHazer,
    ClassFogger,
    ClassEffect,
    ClassCount
};
QString fixtureClassName(int c);
int fixtureClassFromName(const QString &name);
inline bool isMoverClass(int c)
{
    return c == ClassMoverBeam || c == ClassMoverSpot || c == ClassMoverWash
            || c == ClassMoverHybrid;
}

enum Role
{
    RoleAuto = -1,
    RoleAir = 0,
    RoleWash,
    RoleBack,
    RolePixel,
    RoleAmbient,
    RoleWarm,
    RoleBlinder,
    RoleStrobe,
    RoleFocus,
    RoleAtmos,
    RoleFx,
    RoleCount
};
QString roleName(int role);
int roleFromName(const QString &name);
typedef quint32 RoleMask;
inline RoleMask roleBit(int role) { return role >= 0 ? (1u << role) : 0u; }

enum LayoutLevel { LayoutL0 = 0, LayoutL1, LayoutL2, LayoutL3 };

enum HeightLayer { HeightLow = 0, HeightMid, HeightHigh };

enum Mounting { MountStanding = 0, MountHanging, MountWall, MountFloorUp };

/*****************************************************************************
 * Profiles
 *****************************************************************************/

enum Genre
{
    GenreUniversal = 0,
    GenreHouse,
    GenreTechno,
    GenreTrance,
    GenreEdm,
    GenreBass,
    GenreDnb,
    GenreHard,
    GenreHipHop,
    GenreRnbSoul,
    GenrePop,
    GenreRock,
    GenreLatinAfro,
    GenreParty,
    GenreBallad,
    GenreAmbient,
    GenreOrchestral,
    GenreCount
};
QString genreName(int genre);
/** Parse a family id or a free text genre/tag (keyword mapping). Sets
 *  metal = true for metal sub styles. Returns -1 if nothing matches. */
int genreFromText(const QString &text, bool *metal = NULL);

enum Venue { VenueHome = 0, VenueEvent, VenueClub, VenueStage, VenueCount };
QString venueName(int venue);
int venueFromName(const QString &name);

enum Moment
{
    MomentNone = 0,
    MomentSpeech,
    MomentFirstDance,
    MomentEntrance,
    MomentCake,
    MomentCountdown,
    MomentLastSong,
    MomentSlowSong,
    MomentCount
};
QString momentName(int moment);
int momentFromName(const QString &name);

/*****************************************************************************
 * Visual vocabulary
 *****************************************************************************/

enum Envelope { EnvSnap = 0, EnvPulse, EnvPunch, EnvAfterglow, EnvSwell, EnvBreath, EnvRamp };

/** Envelope value 0..1 for a trigger that happened `beatsSince` beats ago.
 *  beatSeconds is the length of one beat (ms clamps of Section 4.4). */
double envelopeValue(int env, double beatsSince, double beatSeconds);
/** Length of an envelope in beats (after which it is 0). */
double envelopeLengthBeats(int env, double beatSeconds);

enum Shape
{
    ShapeStatic = 0,
    ShapePanSweep,
    ShapeTiltSweep,
    ShapeCircle,
    ShapeFigure8,
    ShapeBallyhoo,
    ShapeLissajous,
    ShapeStep,
    ShapeFanBreath,
    ShapeCount
};
QString shapeName(int shape);

enum Formation
{
    FormNone = 0,
    FormConverge,
    FormCrossfire,
    FormParallel,
    FormFan,
    FormSharedShape,
    FormFollowTarget,
    FormZoneSweep,
    FormCount
};
QString formationName(int f);

enum PositionPreset
{
    PosHome = 0,
    PosSky,
    PosCrowdCenter,
    PosCrowdLeft,
    PosCrowdRight,
    PosFanOut,
    PosFanIn,
    PosDj,
    PosFloor,
    PosWalls,
    PosAudienceSweep,
    PosCeiling,
    PosCount
};
QString positionName(int p);

enum PixelEffect
{
    PixNone = 0,
    PixStatic,
    PixGradientRoll,
    PixBreath,
    PixChase,
    PixComet,
    PixBounce,
    PixWave,
    PixCenterOut,
    PixOutCenter,
    PixSparkle,
    PixVuMeter,
    PixFillProgress,
    PixSegmentStrobe,
    PixAlternate,
    PixSplitColor,
    PixStutter,
    PixCount
};
QString pixelEffectName(int e);

enum Alternation
{
    AltUnison = 0,
    AltOddEven,
    AltLeftRight,
    AltSequential,
    AltCenterOut,
    AltRandomNr,
    AltCount
};
QString alternationName(int a);

enum Field
{
    FieldNone = 0,
    FieldPlaneWave,
    FieldRadialWaveOut,
    FieldRadialWaveIn,
    FieldRotarySweep,
    FieldHeightRise,
    FieldGradient,
    FieldSplit,
    FieldZoneHighlight,
    FieldNoise,
    FieldScatter,
    FieldPathChase,
    FieldCount
};
QString fieldName(int f);

enum GoboCategory { GoboOpen = 0, GoboBreakup, GoboGeometric, GoboRotating, GoboCount };

/** What a gobo picture is good for (bit mask). */
enum GoboUse
{
    GoboNoUse = 0,
    GoboSurface = 1,        //!< a clear picture on the floor, a wall or the ceiling
    GoboAir = 2,            //!< splits the beam into several ones in the haze
    GoboSoft = 4,           //!< organic: calm and warm songs
    GoboEdgy = 8,           //!< hard lines and shapes
    GoboFlames = 16
};

enum PaletteSlot { SlotP1 = 0, SlotP2, SlotP3, SlotAcc, SlotFloor, SlotWarmWhite, SlotCount };

/** A light colour in the concept's terms: hue/saturation or a white with a
 *  colour temperature, optional UV. Brightness is carried separately. */
struct LightColor
{
    LightColor() : hue(0.0), sat(0.0), cct(5600), uv(false) { }
    LightColor(double h, double s, int k = 5600, bool u = false)
        : hue(wrapHue(h)), sat(clamp01(s)), cct(k), uv(u) { }

    static LightColor white(int kelvin) { return LightColor(0.0, 0.0, kelvin, false); }
    static LightColor uvColor() { return LightColor(265.0, 1.0, 5600, true); }

    bool isWhite() const { return sat < 0.08 && uv == false; }
    /** RGB representation (white points approximate the CCT). */
    QColor toRgb() const;
    /** Blend with the short way around the hue circle; complementary pairs
     *  pass a desaturated midpoint (Section 9.2.5 rule 7). */
    static LightColor mix(const LightColor &a, const LightColor &b, double t);

    double hue;   //!< degrees 0..360
    double sat;   //!< 0..1
    int cct;      //!< Kelvin for whites
    bool uv;
};

/** Kelvin to RGB approximation (Tanner Helland). */
QColor kelvinToRgb(int kelvin);

} // namespace MusicMode

#endif // MMTYPES_H
