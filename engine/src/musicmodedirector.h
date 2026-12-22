/*
  Q Light Controller Plus
  musicmodedirector.h

  Stage [B] of the Music Mode pipeline: the Show Director decides WHAT is
  shown (concept sections 10-18, 20, 21): look per section with the
  section playbook, palette, escalation, peak-tool budgets and cooldowns,
  the phrase variation engine, genre and venue profiles, DJ transitions,
  operator overrides and moments. Its output is a ShowIntent that the
  Look/Layer engine and Fixture Renderer turn into DMX.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MUSICMODEDIRECTOR_H
#define MUSICMODEDIRECTOR_H

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QVector3D>

#include "musicmodestate.h"

/** @addtogroup engine Engine
 * @{
 */

namespace MusicMode
{

class Rig;

enum class SplitMode { None = 0, Side, OddEven, Front };
enum class StrobeMode { Off = 0, Hit, Burst, Rate, Lightning };
enum class WaveDir { LeftToRight = 0, RightToLeft, CenterOut, OutCenter, FrontToBack, BackToFront, BottomToTop };

/** Base look (layer L4) plus rhythm coupling (L3) of one role. */
struct RoleLook
{
    RoleLook();

    bool active;
    double intensity;        //!< base intensity 0..1
    Slot slot;
    Slot slot2;              //!< second colour (split / tint target)
    SplitMode split;
    double tint;             //!< 0..1 blend from slot toward slot2
    double satScale;
    double breathDepth;      //!< BREATH modulation depth
    double breathBars;
    double ramp;             //!< 0..1 progress of a RAMP (intensity already applied)

    // rhythm layer
    double kickDepth;
    Envelope kickEnv;
    AltPattern kickPattern;
    bool kickHalf;           //!< every second beat (tungsten / high BPM)
    double snareAccent;      //!< PUNCH added on snares (0 = none)
    bool snareAlternate;     //!< L/R alternation by real x
    double hatSparkle;       //!< sparkle density 0..1
    double bassFollow;       //!< intensity follows the low band
    bool downbeatBump;

    // movement (movers)
    MoveShape shape;
    Formation formation;
    PositionPreset preset;
    double cycleBeats;       //!< feel-tempo beats per cycle
    double size;             //!< 0..1 of the allowed range
    double phaseSpread;      //!< 0 unison .. 1 wave across the group
    bool mirror;
    QList<PositionPreset> steps;
    double stepBeats;

    // pixel / beam
    PixelEffect pixel;
    double pixelBeats;       //!< period / step length in beats
    double fill;             //!< FILL_PROGRESS level
    GoboCategory gobo;
    bool goboRotate;
    bool prism;
    bool narrow;
    bool softFocus;
    int motor;               //!< derby motor: 0 stop, 1 slow, 2 medium, 3 fast
    double whiteMix;         //!< 0..1 toward ACC white (colour collapse, white looks)
};

struct FieldSpec
{
    FieldSpec();
    FieldType type;
    WaveDir dir;
    double traverseBeats;
    double width;
    double depth;            //!< modulation depth 0..1
    double level;            //!< HEIGHT_RISE level / radial progress 0..1
    double turnBars;
    int arms;
    bool quantize;
    Slot slotA;
    Slot slotB;
    int axis;                //!< gradient axis 0 x, 1 y, 2 z
    QVector3D origin;        //!< radial origin (concept frame)
    bool inward;             //!< RADIAL IN
    quint32 roleMask;        //!< MASK modifier (0 = all)
};

struct Accent
{
    Accent();
    double startMs;
    Envelope env;
    double level;
    quint32 roleMask;
    Slot slot;
    bool white;
    double cct;
    bool delayByDistance;
    double traverseBeats;
    QVector3D origin;
    AltPattern pattern;      //!< spatial selection
    int patternStep;
    EventType source;
    bool flash;              //!< counts as a large-area flash candidate
    bool pixelBurst;         //!< CENTER_OUT burst on pixel emitters
};

struct StrobeIntent
{
    StrobeIntent() : mode(StrobeMode::Off), noteBeats(0.25), level(1.0), startMs(0),
        untilMs(0), count(0), manual(false), useWashFallback(false) { }
    StrobeMode mode;
    double noteBeats;        //!< rate note value in beats (1 = quarter notes)
    double level;
    double startMs;
    double untilMs;
    int count;               //!< burst flashes
    bool manual;
    bool useWashFallback;    //!< no STROBE role: flash WASH/PIXEL (same caps)
};

/** Everything the renderer needs for one frame. */
struct ShowIntent
{
    ShowIntent();

    Look look;
    quint32 lookSerial;
    double fadeSec;
    Palette palette;
    Palette incomingPalette;
    double hueShift;         //!< mode/major-minor and final chorus shift (deg)
    int escalation;          //!< 1..3
    RoleLook roles[RoleCount];
    FieldSpec intensityField;
    FieldSpec colorField;
    double extent;           //!< energy-to-extent radius 0..1 of the rig extent
    double buildProgress;
    int buildPhase;          //!< 0 none, 1 A, 2 B, 3 C (suck)
    AltPattern pattern;
    WaveDir waveDir;
    QList<Accent> accents;   //!< accents started during this decision
    StrobeIntent strobe;
    bool blinderHold;
    double blinderLevel;
    double fogBurstSec;      //!< start a fog burst of this length now
    bool fogHold;
    double hazeLevel;        //!< hazer output 0..1

    bool freeRunning;
    bool rhythmOff;
    bool freezeMovement;
    double movementScale;
    double speedScale;
    bool suck;
    bool cutBlack;
    bool houseLights;
    bool blackout;
    bool fullBlackout;
    bool punt;
    bool moveInDark;
    bool djSpot;
    double grandMaster;
    double maxIntensity;     //!< venue grand limit
    double ambientFloor;
    double flashCapHz;
    double redFlashCapHz;
    double maxBlackoutSec;
    bool safeMode;
    bool blindersAllowed;
    double blinderMax;
    bool audienceBeams;      //!< narrow beams may sweep the audience (above heads)
    double audienceSweepMax;
    bool atmosphere;         //!< beams are visible (haze/fog available)
    double movementSizeLimit;
    double energy;
    int band;
    double accentDensity;    //!< accents per bar cap
    VenueProfile venue;
    GenreFamily genre;
    double genreConfidence;
    GenreParams genreParams;
    double arousal;
    double valence;
    bool transitionSplit;
    double splitProgress;
    QVector3D focusPoint;    //!< concept frame target for CONVERGE / ZONE_HIGHLIGHT
    bool tungstenEmulation;
    double envelopeScale;    //!< >1 longer decays (echo, reverb), <1 sharper
    bool stutter;            //!< DJ loop roll: pixel STUTTER
    double stutterBeats;
    double tiltBias;         //!< -1..1 lowers/raises AIR beams (riser, HPF, brake)
    bool wideBeams;          //!< reverb / breakdown: wide zoom
    bool freqToHeight;       //!< kick -> LOW, snare -> MID, hats -> HIGH emitters (E2+)
    double sectionBars;      //!< bars since the section start
    QString reason;
};

/** Operator override state (concept 18.1). */
struct OverrideState
{
    OverrideState();
    bool autoOn;
    double grandMaster;
    bool blackout;
    bool fullBlackout;
    bool houseLights;
    bool strobe;
    double strobeSinceMs;
    double strobePauseUntilMs;
    bool blinder;
    double blinderSinceMs;
    bool fog;
    double fogSinceMs;
    QString colorLock;
    bool colorLockActive;
    bool holdLook;
    int energyBias;
    double excitement;       //!< 0..1
    double forceBuildBars;
    double forceBuildStartBeat;
    bool armDrop;
    int nextVariation;       //!< -1 none, 0 small, 1 big
    bool djSpot;
    bool movementFreeze;
    double movementSize;     //!< 0..1
    bool safeMode;
    bool genreOverride;
    GenreFamily genre;
    VenueProfile venue;
    bool expertUnlock;
    double expertFlashHz;
    bool atmosphereAvailable;
    bool harmonicColor;
    Moment moment;
    double momentStartMs;
    double momentLengthSec;
    int nightPhase;          //!< -1 auto, 0 warm-up, 1 peak, 2 closing
};

class Director
{
public:
    Director();

    void setParameters(const Parameters &p) { m_params = p; }
    const Parameters &parameters() const { return m_params; }
    void setRig(const Rig *rig) { m_rig = rig; }

    /** Apply an operator control (concept 18.1). Returns false if unknown. */
    bool control(const ControlCommand &cmd, double nowMs, QString *error = NULL);
    const OverrideState &overrides() const { return m_ov; }
    OverrideState &overridesRef() { return m_ov; }

    /** Decide the show for this frame. */
    ShowIntent decide(const MusicState &state, double nowMs);
    const ShowIntent &intent() const { return m_intent; }
    void reset();

    /** Status for the UI / API. */
    QJsonObject status() const;
    QStringList recentDecisions() const { return m_log; }

private:
    struct TrackMemory
    {
        QString palette;
        QList<int> dropVariants;
        QStringList signatures;
    };

    void onTrackChange(const MusicState &s, double nowMs);
    Palette choosePalette(const MusicState &s, const QString &trackKey) const;
    Look lookForState(const MusicState &s, int band, bool &reduced);
    void buildLook(ShowIntent &in, Look look, const MusicState &s, int band, bool reduced);
    void applyGenre(ShowIntent &in, const MusicState &s);
    void applyBandLimits(ShowIntent &in, int band);
    void applySpatialLayer(ShowIntent &in, Look look, const MusicState &s);
    void applyVariation(ShowIntent &in, const MusicState &s);
    void applyDjFx(ShowIntent &in, const MusicState &s);
    void handleEvents(ShowIntent &in, const MusicState &s, int band, double nowMs);
    void handleBuild(ShowIntent &in, const MusicState &s, double nowMs);
    void handleStrobe(ShowIntent &in, const MusicState &s, int band, double nowMs);
    void handleAtmosphere(ShowIntent &in, const MusicState &s, double nowMs);
    void applyMoment(ShowIntent &in, const MusicState &s, double nowMs);
    void applyOverrides(ShowIntent &in, const MusicState &s, double nowMs);
    void fireDropHit(ShowIntent &in, const MusicState &s, double atMs, bool chorus, double strength);
    void fireImpact(ShowIntent &in, const MusicState &s, double atMs, double level);
    bool blinderAvailable(const MusicState &s, double nowMs, bool impactPair) const;
    void useBlinder(double nowMs, const MusicState &s);
    bool strobeAvailable(double seconds, double nowMs, int band, const MusicState &s) const;
    void useStrobe(double startMs, double seconds);
    bool fogAvailable(double nowMs) const;
    double budgetFactor(const MusicState &s, int band) const;
    double variationRandom();
    void logDecision(const QString &text, double nowMs);
    double beatMs(const MusicState &s) const { return s.clock.beatSec() * 1000.0; }

    Parameters m_params;
    const Rig *m_rig;
    OverrideState m_ov;
    ShowIntent m_intent;

    // look state
    Look m_look;
    quint32 m_lookSerial;
    double m_lookStartMs;
    double m_lookStartBeat;
    SectionType m_section;
    int m_sectionOccurrence;
    double m_sectionStartBeat;
    double m_sectionStartMs;
    QString m_trackKey;
    double m_trackStartMs;
    double m_trackStartBeat;
    Palette m_palette;
    QString m_paletteId;
    int m_escalation;
    bool m_bridgeBeforeChorus;
    int m_peakCount;          //!< drops/choruses seen in this track (T0/T1 escalation)
    int m_lastDropVariant;
    int m_dropsSinceVariantD;
    Look m_signature;
    double m_signatureUntilBeat;
    double m_lastTunnelBeat;
    double m_lastStormBeat;
    bool m_stormThisTrack;
    double m_lastSignalMs;
    bool m_idle;
    double m_firstSignalMs;
    double m_lastDecisionMs;
    double m_buildStartBeat;
    bool m_riserConfirmed;
    double m_lastRiserMs;
    bool m_inCut;
    double m_cutStartMs;
    double m_pendingDropAtBeat;   //!< next-downbeat rule (beat number), -1 none
    double m_plannedHitMs;        //!< scheduled (lookahead) drop hit, -1 none
    double m_lastHitMs;
    double m_suckUntilMs;
    double m_lastBarCounted;
    int m_accentsThisBar;
    double m_lastFullWhiteBeat;
    double m_lastAudienceSweepBeat;
    double m_trackEnergyPeak;

    // variation engine
    quint32 m_rng;
    double m_lastSmallVarBar;
    double m_lastBigVarBar;
    int m_varDir;
    bool m_varMirrorSwap;
    int m_varPattern;
    double m_varStepScale;
    bool m_varPrism;
    double m_varSparkle;
    bool m_varStepMode;
    int m_varPosFamily;
    bool m_varSplitSwap;
    int m_varPixelFamily;
    bool m_varStill;
    double m_varStillUntilBar;
    int m_varGobo;
    int m_varShape;
    double m_phraseBigUsed;

    // budgets
    QList<double> m_blinderHits;
    double m_lastBlinderMs;
    double m_lastBlinderPhrase;
    QList<QPair<double, double> > m_strobeIntervals;
    double m_strobePauseUntilMs;
    double m_lastFogMs;
    double m_fogUntilMs;
    double m_lastHazeBurstMs;
    double m_engineStartMs;
    QList<QPair<double, double> > m_fullWhite;

    // freshness
    QList<TrackMemory> m_memory;

    // transitions
    QString m_lastMaster;
    double m_lastTransitionMs;

    QStringList m_log;
};

} // namespace MusicMode

/** @} */

#endif // MUSICMODEDIRECTOR_H
