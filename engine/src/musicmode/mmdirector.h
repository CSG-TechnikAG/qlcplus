/*
  Q Light Controller Plus
  mmdirector.h

  Music Mode: Show Director (concept Sections 10-18, 20, 21).
  Turns the Musical State Model into a ShowPlan: base look per role
  (look cards of the section playbook), movement and spatial layer,
  accents fired this frame, atmosphere, and operator overrides. Applies
  energy band tool unlocks, genre and venue profiles, escalation levels,
  the variation engine, peak tool budgets and freshness memory.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMDIRECTOR_H
#define MMDIRECTOR_H

#include <QJsonObject>
#include <QJsonValue>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include "mmpixels.h"
#include "mmanim.h"
#include "mmcontrols.h"
#include "mmpaths.h"
#include "mmprofiles.h"
#include "mmrig.h"
#include "mmstyles.h"
#include "mmstate.h"
#include "mmtypes.h"

namespace MusicMode
{

enum SplitMode { SplitNone = 0, SplitSide, SplitAlternate, SplitFrontBack, SplitRoleSecond };

/** Base look of one role (L4 base + L3 rhythm + spatial parameters). */
struct RoleCard
{
    RoleCard();
    double intensity;       //!< base intensity 0..1
    int slot;               //!< palette slot
    int slot2;              //!< second slot (split / gradient), -1 none
    int split;              //!< SplitMode
    double satMul;          //!< saturation multiplier
    bool white;             //!< render as white
    int cct;                //!< Kelvin when white
    double pulseDepth;      //!< rhythm layer depth
    int pulseEnv;           //!< Envelope
    int pulseOn;            //!< EvKick, EvSnare, EvHat, EvBeat (grid) or -1 off
    double pulseDiv;        //!< grid pulses every n beats (EvBeat)
    int alternation;        //!< Alternation
    double snareBoost;      //!< PUNCH added on snares
    double bassFollow;      //!< 0..1: intensity follows the bass envelope
    double melodyFollow;    //!< 0..1: intensity follows the melody / chords stem
    int pixel;              //!< PixelEffect
    double pixelBeats;      //!< pixel effect cycle / step length in beats
    double pixelMix;        //!< 0..1: how deep the effect cuts into the light
    double pixelParam;      //!< effect parameter (fill level, density)
    int field;              //!< intensity field
    double fieldBeats;
    double fieldDepth;
    double breathBars;      //!< BREATH period in bars (0 off)
    double breathDepth;
    double strobeHz;        //!< software strobe rate (0 off), capped later
    double sparkle;         //!< sparkle density on hats (0 off)
    bool dimToWarm;         //!< tungsten emulation
    bool fixedColor;        //!< use `color` instead of palette slots
    LightColor color;
};

struct MoveCard
{
    MoveCard();
    int path;               //!< StagePath, used instead of preset and shape
    int zone;               //!< StageZone of the path
    bool ramp;              //!< the speed changes all the time (builds)
    int preset;             //!< PositionPreset
    int shape;              //!< Shape
    int formation;          //!< Formation
    double cycleBeats;      //!< feel-tempo beats per cycle
    double phaseShift;      //!< cycles, set by the renderer: the speed may change, the position must not jump
    double size;            //!< 0..1
    double spread;          //!< phase spread (0 unison .. 1)
    bool mirror;
    bool reverse;
    QList<int> steps;       //!< STEP presets
    double stepBeats;
    int gobo;               //!< GoboCategory
    bool goboRotate;
    bool prism;
    double zoom;            //!< 0 narrow .. 1 wide
    double tiltBias;        //!< -1..1 lowers / raises beams
    int goboUse = GoboNoUse;    //!< GoboSurface or GoboAir: pick a picture that suits it
    int goboMood = 0;           //!< GoboSoft, GoboEdgy, GoboFlames
    double goboSpeed = 0.2;     //!< 0..1 of the rotating wheel
    quint32 goboPick = 0;       //!< which of the suitable ones
    bool goboPairs = false;     //!< neighbours show different pictures
    bool freeze;
    bool surface;           //!< no atmosphere: aim at surfaces, not into the air
};

enum AccentKind
{
    AccFlash = 0,       //!< ACC / colour flash with envelope
    AccBlinder,         //!< BLINDER_HIT (white bar, blinder role, warm W+A)
    AccStrobe,          //!< strobe HIT / BURST (software, capped)
    AccDim,             //!< inhale / tease dip
    AccChase,           //!< sequential chase (fills)
    AccCount
};

struct Accent
{
    Accent();
    int kind;
    RoleMask roles;
    double startBeat;       //!< in MusicalState::beat units
    qint64 startMs;
    double strength;
    int envelope;
    bool useColor;
    LightColor color;
    double durationBeats;
    double strobeHz;
    bool delayByDistance;   //!< shockwave from the DJ point
    double traverseBeats;
    int side;               //!< 0 all, -1 left, +1 right
    QString name;
};

/** The hook of the song on the lamps: every note lights its own pair. */
struct HookCard
{
    HookCard() : depth(0), slot(SlotAcc), vocals(false) { }
    double depth;           //!< 0 = off .. 1 = the other lamps step far back
    int slot;               //!< colour of the notes
    bool vocals;
};

/** Pictures for real bulbs: always slow. */
enum BulbPattern { BulbGlow = 0, BulbWander, BulbTurns, BulbMelody, BulbRise, BulbPatternCount };

struct DirectorSettings
{
    DirectorSettings();
    int venue;
    int genreOverride;          //!< -1 auto
    bool harmonic;              //!< the key of the song has a say in its colours
    bool expertFlash;           //!< expert unlock (CLUB/STAGE only)
    double expertFlashHz;       //!< <= 10
    bool riserFlashLimit;       //!< off: the strobe of a riser follows its kicks, up to 10 Hz (CLUB/STAGE only)
    bool atmosphereAvailable;
    bool allowFog;              //!< off: no automatic fog in any venue
    bool fogEnabled;            //!< operator allows fog (venue decides default)
    double excitement;          //!< 0..1 (0.5 default)
    int energyBias;             //!< -2..+2
    QString paletteLock;
    double grandMaster;
    double movementSize;
    double headSpeed;           //!< fastest movement of the heads in degrees per second
    double fogLatencySec;
    double fogHeatupSec;
    double hazeIntervalSec;
    double hazeBurstSec;
    bool fullBlackout;          //!< BLACKOUT also kills the ambient floor
    bool allowStrobe;           //!< strobe hits and bursts in builds and drops
    double maxStrobeSec;        //!< longest continuous strobe (the venue may allow less)
    bool variety;               //!< variety mode (palette not fixed per track)
    double controls[CtlCount];  //!< live controls set by the operator, -1 = automatic
};

/** Why the moving heads leave the picture and gather around the DJ. */
enum DjMoment
{
    DjNone = 0,
    DjGather,           //!< the last bars before a big drop
    DjEntry,            //!< a new song takes over
    DjCrown,            //!< in the middle of the final drop
    DjButton            //!< the operator wants it
};
QString djMomentName(int moment);

/** One head shows a gobo while somebody looks for its sharp focus value. */
struct FocusTest
{
    FocusTest() : on(false), fixture(0), wheel(1), spot(0), value(127) { }
    bool on;
    quint32 fixture;
    int wheel;
    int spot;           //!< index of Rig::focusSpots()
    int value;
};

struct ShowPlan
{
    ShowPlan();
    FocusTest focusTest;
    int look;
    int variant;                //!< DROP_HIT variant 0..3 (A..D) of the last hit
    int escalation;             //!< 1..3
    int energyBand;             //!< effective band (with bias)
    Palette palette;
    int rainbowStep;
    RoleCard roles[RoleCount];
    MoveCard move;
    AnimCard lampAnim;          //!< runs through all lamps that do not move
    AnimCard headAnim;          //!< runs through the moving heads
    AnimCard pixelAnim;         //!< runs through the segments of small bars and panels
    PixelCard pixelShow;        //!< effect of the LED rows and matrices
    PixelCard pixelFrom;        //!< the effect before, while it fades out
    double pixelBlend;          //!< 0 = pixelFrom .. 1 = pixelShow
    PixelCard panelShow, panelFrom;     //!< the same for small matrices (segments of the strobes)
    double panelBlend = 1.0;
    int djMoment = DjNone;      //!< the heads are with the DJ now
    double pixelAttack, pixelDecay; //!< seconds an LED of a row takes to follow its picture
    double pixelWhite;          //!< how much of the white tips of the pictures is left
    double rowPulse;            //!< how much the LED rows take part in the pulse
    double groupLevel[LightGroupCount];     //!< 0 = this kind of light rests
    HookCard hook;
    double bulbs = 0.0;         //!< level of the bulbs on dimmers, 0 = they rest
    int bulbPattern = BulbGlow;
    int style = StylePop;       //!< LightStyle
    double headSpeed;           //!< fastest movement in degrees per second
    bool headTest;              //!< moving heads swing at exactly this speed
    double blendBeats;          //!< crossfade time of the base look
    bool lookChanged;
    bool paletteChanged;
    bool reverse;               //!< direction of pixel effects / fields
    int focusTarget;            //!< -1, PosDj or PosFloor: FOCUS fixtures aim there
    QList<Accent> accents;      //!< accents fired in this frame

    // global modifiers
    double grandMaster;
    double maxIntensity;
    double ambientFloor;        //!< when all other lights are out
    double restFloor;           //!< while the show runs
    double flashCapHz;
    double maxBlackoutSec;
    bool blackout;
    bool fullBlackout;
    bool houseLights;
    bool punt;
    bool safeMode;
    bool beatCoupled;           //!< clock confident enough for beat coupling
    double extentMeters;        //!< energy to extent (<= 0: no limit)
    double radialIn;            //!< build contraction progress (-1 off)
    double heightRise;          //!< HEIGHT_RISE level (-1 off)
    bool stutter;
    double stutterBeats;
    double tension;             //!< HPF response 0..1
    double underwater;          //!< LPF response 0..1
    double afterglowMul;        //!< echo: longer decays
    double brake;               //!< brake progress 0..1
    double fog;                 //!< fog machine output now 0..1
    double haze;                //!< hazer output now 0..1
    bool audienceNarrowAllowed;
    double audienceSweepMax;
    int moment;
    QString lookLabel;
    QStringList notes;
};

/** The genre that counts: chosen by hand, by the moment, or from the song. */
int effectiveGenre(const DirectorSettings &st, const MusicalState &s, int moment, double *confidence);

class ShowDirector
{
public:
    ShowDirector();

    void reset();
    void setSettings(const DirectorSettings &settings);
    DirectorSettings settings() const { return m_settings; }

    /** Operator control (API `control` message or local UI). Returns true
     *  when the action is known. */
    bool applyControl(const QString &action, const QJsonValue &value, StateBuilder *builder);

    const ShowPlan &update(const MusicalState &state, const Rig &rig);
    const ShowPlan &plan() const { return m_plan; }

    /** Payload of the `show.state` message. */
    QJsonObject showStateJson(const MusicalState &state) const;

    // live controls
    double control(int control) const;          //!< value that counts now
    double controlAuto(int control) const;      //!< what the software would choose
    double controlMax(int control) const;       //!< 1, flashes per second: what the safety settings allow
    bool controlManual(int control) const;
    /** A number, or "auto" / null to give the control back to the software. */
    bool setControl(int control, const QJsonValue &value);

    // operator state for the UI
    bool blackout() const { return m_blackout; }
    bool houseLights() const { return m_houseLights; }
    bool holdLook() const { return m_holdLook; }
    bool safeMode() const { return m_safeMode; }
    bool movementFreeze() const { return m_freeze; }
    bool djSpot() const { return m_djSpot; }
    bool djButton() const { return m_djButton; }
    const FocusTest &focusTest() const { return m_focusTest; }
    bool m_headTest;
    double m_riserHitBeat;              //!< drop the flashes were planned for
    double m_riserPlanCap;
    QVector<double> m_riserFlashes;     //!< beats of the flashes still to come
    qint64 m_riserCapUntilMs;
    int m_pickBump;             //!< the operator asked for another variation
    double m_moveSpeedMul, m_moveSizeMul;   //!< genre and venue
    bool headTest() const { return m_headTest; }
    bool autoMode() const { return m_auto; }
    int moment() const { return m_moment; }
    bool strobeHeld() const { return m_strobeHeld; }
    bool blinderHeld() const { return m_blinderHeld; }
    bool fogHeld() const { return m_fogHeld; }

private:
    struct Budget
    {
        Budget() : lastBlinderBeat(-1e9), lastBlinderMs(-1), lastFogMs(-1), fogUntilMs(-1),
                   strobeRunMs(0), strobePauseUntilMs(-1), lastStormBeat(-1e9),
                   stormsThisTrack(0), dropsSinceD(99), lastAudienceSweepBeat(-1e9) { }
        double lastBlinderBeat;
        qint64 lastBlinderMs;
        QList<qint64> blinderTimes;
        qint64 lastFogMs;
        qint64 fogUntilMs;
        QList<QPair<qint64, qint64> > strobeSpans;  //!< [start, end] in ms
        qint64 strobeRunMs;
        qint64 strobePauseUntilMs;
        QList<QPair<qint64, double> > whiteSamples; //!< (ms, seconds of white)
        double lastStormBeat;
        int stormsThisTrack;
        int dropsSinceD;
        double lastAudienceSweepBeat;
    };

    struct VarState
    {
        VarState() : reverse(false), mirror(false), altIdx(0), prism(false), pixelStepMul(1.0),
                     stepFamily(false), posFamily(0), splitSwap(false), pixelAlt(0), goboIdx(0) { }
        bool reverse;
        bool mirror;
        int altIdx;
        bool prism;
        double pixelStepMul;
        bool stepFamily;
        int posFamily;
        bool splitSwap;
        int pixelAlt;
        int goboIdx;
    };

    /** What a pattern of the song looked like the first time. */
    struct PatternMemory
    {
        PatternMemory() : bigCount(0), dropVariant(-1)
        {
            for (int g = 0; g < LightGroupCount; g++) { key[g] = 0; offset[g] = 0.0; }
        }
        VarState var;
        int bigCount;
        int dropVariant;
        quint32 key[LightGroupCount];
        double offset[LightGroupCount];     //!< bars
    };
    struct GroupKey
    {
        GroupKey() : key(0), startBeat(0) { }
        quint32 key;
        double startBeat;
    };

    double baseFlashCap() const;
    void updateControls(const MusicalState &s, int genre, double confidence);
    double showEnergy() const;
    int patternBars(int bars) const;
    int patternPool(int size) const;
    void updatePatterns(const MusicalState &s);
    bool hasPattern(const MusicalState &s) const;
    double groupBars(const MusicalState &s, int group) const;
    void applyColourVariance(const MusicalState &s);
    void applyContrast(const MusicalState &s);
    void applyPulse();
    void applyRests(const MusicalState &s, const Rig &rig);

    void onTrackChange(const MusicalState &s);
    int chooseLook(const MusicalState &s, const Rig &rig);
    void buildCard(int look, const MusicalState &s, const Rig &rig);
    void applyGenreVenue(const MusicalState &s);
    void applyBandLimits(const MusicalState &s);
    void applyVariation(const MusicalState &s);
    void applyDjFx(const MusicalState &s);
    void applyDynamics(const MusicalState &s);
    void adaptToRig(const Rig &rig);
    void routeAccents(const Rig &rig);
    /** The last bars before a drop: 0..1, -1 = not there (yet). They end one
     *  beat before the drop, that beat belongs to the darkness. */
    double finale(const MusicalState &s) const;
    double riserBeats(const MusicalState &s, int bars) const;
    /** Flash cap of the riser strobe. */
    double riserCap() const;
    /** Strobe hits on the kicks and snares of a riser, if the song plays one. */
    void strobeOnKicks(const MusicalState &s);
    void planRiser(const MusicalState &s, double start, double hitBeat, double cap);
    void applyAnimations(const MusicalState &s, const Rig &rig);
    /** Choose the effect of the LED rows: another one every few bars. */
    void applyPixelShow(const MusicalState &s, const Rig &rig);
    void applyStagePaths(const MusicalState &s, const Rig &rig);
    /** The pictures of the small matrices. */
    void applyPanelShow(const MusicalState &s, const Rig &rig);
    /** Is this the time for the heads to show the DJ? */
    int chooseDjMoment(const MusicalState &s, const Rig &rig, double *progress) const;
    void applyDjMoment(int moment, double progress, const MusicalState &s, const Rig &rig);
    /** Which gobos suit the song and the place the beams go to. */
    void applyGobos(const MusicalState &s, const Rig &rig);
    /** The repeating melody or voice takes over the lamps for a while. */
    void applyHook(const MusicalState &s, const Rig &rig);
    void applyBulbs(const MusicalState &s, const Rig &rig);
    int styleOf(const MusicalState &s) const;
    quint32 styleMaskOf(const MusicalState &s) const;
    /** This drop or chorus holds back for a bigger one. */
    bool reserved(const MusicalState &s) const;
    /** Which of the effects \a ids runs now: another one every \a bars, the one
     *  that has not been seen for the longest time. Music that comes back gets
     *  the same effect again. */
    int choose(const MusicalState &s, int kind, const QVector<int> &ids, int bars, int group);
    int slotOf(const MusicalState &s, int bars, int group) const;
    void applySpatial(const MusicalState &s, const Rig &rig);
    void handleEvents(const MusicalState &s, const Rig &rig);
    void handleOverrides(const MusicalState &s, const Rig &rig);
    void handleAtmosphere(const MusicalState &s, const Rig &rig);
    void updateVariationCounters(const MusicalState &s);

    void fireDropHit(const MusicalState &s, const Rig &rig, double strength);
    void fireChorusHit(const MusicalState &s, const Rig &rig);
    void fireImpact(const MusicalState &s, const Rig &rig, double strength);
    bool fireBlinder(const MusicalState &s, double strength, bool impactPair);
    bool fireStrobe(const MusicalState &s, double strength, double beats, double hz, RoleMask roles);
    bool canFog(const MusicalState &s) const;
    void startFog(const MusicalState &s, double seconds);
    bool strobeAllowed(const MusicalState &s) const;
    bool whiteAllowed(const MusicalState &s) const;
    void noteWhite(const MusicalState &s, double seconds);
    double strobeSecondsLastMinute(qint64 nowMs) const;
    bool accentSlot(const MusicalState &s, int priority);
    Accent makeAccent(int kind, RoleMask roles, const MusicalState &s, double strength,
                      int env, double beats) const;
    double flashCap() const;
    VenueProfile venue() const;

    DirectorSettings m_settings;
    ShowPlan m_plan;
    Budget m_budget;

    // track
    QString m_trackId;
    quint32 m_seed;
    int m_paletteIndex;
    Palette m_trackPalette;
    QVector<Palette> m_schemes;     //!< colours of every kind of section
    int m_schemeSection;            //!< the one that shows now
    PixelCard m_show, m_showBefore;
    quint32 m_showKey;
    double m_showSinceBeat, m_showFade;
    QHash<int, int> m_showUsed;     //!< when an effect ran last
    int m_showCount;
    QHash<quint32, PixelCard> m_showMemory;     //!< pictures this song has already seen
    /** The running picture of the small matrices. */
    struct PanelState
    {
        PanelState() : key(0), sinceBeat(0), fade(0), count(0) { }
        PixelCard now, before;
        quint32 key;
        double sinceBeat, fade;
        int count;
        QHash<int, int> used;
        QHash<quint32, PixelCard> memory;
    };
    PanelState m_panel;
    double m_trackSinceBeat = 0.0;  //!< beat on which this song took over
    bool m_djButton = false;
    FocusTest m_focusTest;
    enum ChoiceKind { ChooseLamps = 0, ChooseHeads, ChooseMoves, ChoiceKindCount };
    struct Choice
    {
        Choice() : key(0), id(-1), count(0) { }
        quint32 key;
        int id;
        int count;
        QHash<int, int> used;           //!< when an effect ran last
        QHash<quint32, int> memory;     //!< what this song has already seen
    };
    Choice m_choices[ChoiceKindCount];

    // live controls and patterns
    double m_autoControls[CtlCount];
    int m_controlSection;
    double m_groupLevel[LightGroupCount];
    int m_patternIndex;
    int m_patternSteps;
    QHash<quint32, PatternMemory> m_patternMemory;
    GroupKey m_groupKeys[LightGroupCount];
    QStringList m_recentPalettes;
    QList<int> m_recentVariants;    //!< first drop variant of the last tracks
    QList<int> m_trackVariants;     //!< variants used in this track
    int m_lastLook;
    qint64 m_lookSinceMs;
    double m_lookSinceBeat;
    int m_lastSection;
    double m_sectionStartBeat;
    int m_tunnelUntilBar;
    int m_lastTunnelBar;
    int m_stormUntilBar;
    int m_celebrationUntilBar;
    bool m_deferredDrop;
    int m_deferredHitType;
    int m_accentBar;
    int m_accentCount;
    double m_hueShift;
    bool m_wasTension;
    bool m_wasEqKill;
    bool m_wasLoop;
    int m_prevBand;

    // variation engine
    int m_smallCount;
    int m_bigCount;
    int m_lastSmallBar;
    int m_lastBigBar;
    int m_forcedSmall;
    int m_forcedBig;
    VarState m_var;
    int m_stillUntilBar;
    double m_hitMoveUntilBeat;
    int m_hitMovePreset;
    bool m_fogPrefired;
    bool m_inhaleDone;
    int m_dropCount;
    int m_trackTier;
    double m_brake;
    bool m_entrancePending;
    double m_countdownSec;
    int m_lastPhraseAccentBar;
    double m_lastLightningBeat;
    qint64 m_strobeAccentUntilMs;
    int m_firstDropVariant;
    int m_prevSectionForTease;
    int m_prevSectionForEsc;

    // operator
    bool m_auto;
    bool m_blackout;
    bool m_houseLights;
    bool m_holdLook;
    bool m_freeze;
    bool m_safeMode;
    bool m_colorLock;
    bool m_djSpot;
    bool m_punt;
    int m_moment;
    qint64 m_momentSinceMs;
    double m_momentStartBeat;
    bool m_strobeHeld;
    qint64 m_strobeHeldSinceMs;
    qint64 m_strobeLockUntilMs;
    bool m_blinderHeld;
    qint64 m_blinderHeldSinceMs;
    bool m_blinderReleased;
    bool m_fogHeld;
    qint64 m_fogHeldSinceMs;
    int m_heldLook;
    RoleCard m_heldRoles[RoleCount];
    MoveCard m_heldMove;
    qint64 m_engineStartMs;
    qint64 m_lastHazeMs;
    qint64 m_hazeUntilMs;
};

} // namespace MusicMode

#endif // MMDIRECTOR_H
