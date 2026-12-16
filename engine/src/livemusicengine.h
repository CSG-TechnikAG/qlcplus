/*
  Q Light Controller Plus
  livemusicengine.h

  Beat/drop synchronised automatic light show generator driven by
  SongRequest playback data.

  Licensed under the Apache License, Version 2.0
*/

#ifndef LIVEMUSICENGINE_H
#define LIVEMUSICENGINE_H

#include <QColor>
#include <QList>
#include <QMap>
#include <QPair>
#include <QSet>
#include <QString>
#include <QVector>

#include "qlcchannel.h"
#include "qlccapability.h"

class QLCCapability;
class Fixture;
class Doc;

/** @addtogroup engine Engine
 * @{
 */

namespace LiveMusic
{

enum Style
{
    StyleAuto = 0,
    StyleParty,
    StyleEDM,
    StyleRock,
    StylePop,
    StyleHipHop,
    StyleMetal,
    StyleJazz,
    StyleReggae,
    StyleAcoustic,
    StyleUnknown
};

enum ColorMode
{
    ColorAuto = 0,
    ColorRainbow,
    ColorDuotone,
    ColorWarm,
    ColorCool,
    ColorSingle,
    ColorFiery,
    ColorElectric,
    ColorNature,
    ColorNeon,
    ColorSunset,
    ColorOcean
};

enum MovementStyle
{
    MoveAuto = 0,
    MoveSweep,
    MoveCircle,
    MoveFan,
    MoveFigure8,
    MoveBallyhoo,
    MoveStatic,
    MovePath
};

enum Section
{
    SectionUnknown = 0,
    SectionIntro,
    SectionVerse,
    SectionBuild,
    SectionChorus,
    SectionDrop,
    SectionBreakdown,
    SectionBridge,
    SectionOutro
};

enum Scene
{
    ScenePulse = 0,
    SceneColorChase,
    SceneRainbowSweep,
    SceneDualTone,
    SceneStrobeDrop,
    SceneGoboSpin,
    ScenePrismRush,
    SceneFanWave,
    SceneFigureEight,
    SceneSmokeBreak,
    SceneBuild,
    SceneWhiteOut,
    SceneBallyhoo,
    SceneMarquee,
    SceneAlternating,
    SceneColorWave,
    SceneRipple,
    SceneSparkle,
    SceneTwinkle,
    SceneComet,
    SceneScannerSweep,
    SceneColorWipe,
    ScenePinwheel,
    SceneSplitChase,
    SceneStrobeChase,
    SceneBreathe,
    SceneHeartbeat,
    SceneBlink,
    SceneChecker,
    SceneVULevels,
    SceneFireflies,
    SceneAmbientGlow,
    SceneColorFade,
    SceneSoftChase,
    SceneMoonlight,
    SceneSunrise,
    SceneDrift,
    SceneRoomWash,
    SceneLeftRightBeats,
    SceneCount
};

struct Drop
{
    Drop() : time(0), confidence(0) { }
    double time;
    double confidence;
    QString type;
    QString label;
};

struct Part
{
    Part() : start(0), end(0), energyDb(-60), energy(0), lowEnergy(0),
             brightness(0), bpm(0), noteRate(0), fastNoteRate(0), speed(0),
             beatStrength(0), beatRegularity(0), hasConstantBeat(false),
             isolatedBeats(0) { }
    double start;
    double end;
    QString type;
    QString label;
    double energyDb;
    double energy;
    double lowEnergy;
    double brightness;
    double bpm;
    double noteRate;
    double fastNoteRate;
    double speed;
    double beatStrength;
    double beatRegularity;
    bool hasConstantBeat;
    int isolatedBeats;
};

struct TimelinePoint
{
    TimelinePoint() : time(0), rmsDb(-60), low(0), mid(0), high(0), novelty(0),
                      beatStrength(0), noteRate(0), fastNoteRate(0) { }
    double time;
    double rmsDb;
    double low;
    double mid;
    double high;
    double novelty;
    double beatStrength;
    double noteRate;
    double fastNoteRate;
};

struct BeatEvent
{
    BeatEvent() : time(0), strength(0), confidence(0), isolated(false) { }
    double time;
    double strength;
    double confidence;
    bool isolated;
};

struct BpmSegment
{
    BpmSegment() : start(0), end(0), bpm(0), confidence(0) { }
    double start;
    double end;
    double bpm;
    double confidence;
};

struct Riser
{
    Riser() : start(0), peak(0), end(0), startBpm(0), peakBpm(0),
              endBpm(0), confidence(0) { }
    double start;
    double peak;
    double end;
    double startBpm;
    double peakBpm;
    double endBpm;
    double confidence;
};

struct Song
{
    Song() : duration(0), bpm(0), beatOffset(0), bpmConfidence(0.5),
             lowConfidence(true), loudness(-14), dynamicRange(10),
             energy(0), noteRate(0), fastNoteRate(0), speed(0),
             beatStrength(0), beatRegularity(0), hasConstantBeat(false),
             hasBeatAnalysis(false) { }

    QString id;
    QString title;
    QString artist;
    QString album;
    QString genre;
    double duration;
    double bpm;
    double beatOffset;
    double bpmConfidence;
    bool lowConfidence;
    double loudness;
    double dynamicRange;
    QList<Drop> drops;
    QList<Part> parts;
    QVector<TimelinePoint> timeline;
    QList<BpmSegment> bpmSegments;
    QList<Riser> risers;
    QList<BeatEvent> beats;
    double energy;
    double noteRate;
    double fastNoteRate;
    double speed;
    double beatStrength;
    double beatRegularity;
    bool hasConstantBeat;
    bool hasBeatAnalysis;

    bool hasAnalysis() const { return bpm > 20.0; }
};

/** One calibrated moving head, expressed in Stage Geometry world units
 *  (metres, stage origin at 0,0,0, room relative to the stage origin). */
struct CalibratedMovingHead
{
    CalibratedMovingHead() : fixtureId(0), x(0), y(0), z(0),
        panK(0), panT(0), tiltK(0), tiltT(0) { }

    quint32 fixtureId;
    double x;
    double y;
    double z;
    double panK;
    double panT;
    double tiltK;
    double tiltT;
};

/** Stage/room footprint and calibrated moving heads used for world-space
 *  movement. Populated by the Live Music widget from the Stage Geometry tab.
 *  Fixtures without an entry keep the legacy raw pan/tilt behaviour. */
struct StageCalibration
{
    StageCalibration() : stageWidth(4.0), stageDepth(3.0),
        roomMinX(0.0), roomMaxX(4.0), roomMinY(0.0), roomMaxY(3.0),
        roomMinZ(0.0), roomMaxZ(4.0) { }

    bool isValid() const
    {
        return stageWidth > 0.01 && stageDepth > 0.01
                && roomMaxX > roomMinX && roomMaxY > roomMinY
                && roomMaxZ > roomMinZ;
    }

    const CalibratedMovingHead *head(quint32 fixtureId) const
    {
        QMap<quint32, CalibratedMovingHead>::const_iterator it =
                heads.constFind(fixtureId);
        return it == heads.constEnd() ? NULL : &it.value();
    }

    double stageWidth;
    double stageDepth;
    double roomMinX;
    double roomMaxX;
    double roomMinY;
    double roomMaxY;
    double roomMinZ;
    double roomMaxZ;
    QMap<quint32, CalibratedMovingHead> heads;
};

struct Playback
{
    Playback() : playing(false), active(false), position(0), duration(0),
                 volume(1.0), canControlVolume(true), repeatEnabled(false),
                 queueCount(0), playlistQueueCount(0) { }
    bool playing;
    bool active;
    double position;
    double duration;
    QString id;
    QString title;
    QString artist;
    QString album;
    QString genre;
    QString songPath;
    QString fileType;
    QString qualityText;
    QString thumbnailUrl;
    QString thumbnailPath;
    double volume;
    bool canControlVolume;
    bool repeatEnabled;
    int queueCount;
    int playlistQueueCount;
};

struct FixtureConfig
{
    FixtureConfig() : fixtureId(0), allChannels(true), intensityLimit(100),
                      movementRange(100), invertPan(false), invertTilt(false) { }

    quint32 fixtureId;
    /** When true every supported show channel of the fixture may be driven.
     *  When false only the channels listed in allowedChannels are touched. */
    bool allChannels;
    QSet<quint32> allowedChannels;
    int intensityLimit;   //!< 0..100
    int movementRange;    //!< 0..100
    bool invertPan;
    bool invertTilt;
};

struct ShowSettings
{
    ShowSettings() : style(StyleAuto), colorMode(ColorAuto), movementStyle(MoveAuto),
                     energy(65), intensityLimit(100), movementRange(100),
                     allowColor(true), allowMovement(true), allowStrobe(true),
                     allowGobo(true), allowPrism(true), allowBeam(true),
                     allowSmoke(true), changeBars(4),
                     maxStrobeSeconds(3.0), maxFogSeconds(3.0) { }

    int style;
    int colorMode;
    int movementStyle;
    int energy;           //!< 0..100
    int intensityLimit;   //!< 0..100
    int movementRange;    //!< 0..100
    bool allowColor;
    bool allowMovement;
    bool allowStrobe;
    bool allowGobo;
    bool allowPrism;
    bool allowBeam;
    bool allowSmoke;
    int changeBars;       //!< bars between scene changes (2, 4, 8, 16)
    double maxStrobeSeconds; //!< hard limit per scene rendition
    double maxFogSeconds;    //!< hard limit of total fog/haze time per song
    QColor primaryColor;
    QColor secondaryColor;
};

struct ChannelInfo
{
    ChannelInfo() : index(0), group(QLCChannel::NoGroup), preset(QLCChannel::Custom),
                    colour(QLCChannel::NoColour), controlByte(QLCChannel::MSB) { }
    quint32 index;
    QLCChannel::Group group;
    QLCChannel::Preset preset;
    QLCChannel::PrimaryColour colour;
    QLCChannel::ControlByte controlByte;
    QString name;
};

struct FrameInfo
{
    FrameInfo() : position(0), bpm(0), beat(0), bar(0), phrase(0),
                  beatPhase(0), barPhase(0), energy(0), drop(0),
                  low(0.0), mid(0.0), high(0.0), stableEnergy(0.5),
                  stableLow(0.0), stableMid(0.0), stableHigh(0.0),
                  stableNovelty(0.0), noteRate(0.0), fastNoteRate(0.0),
                  speed(0.0), beatStrength(0.0), beatRegularity(0.0),
                  hasConstantBeat(true), hasBeatAnalysis(false), tempoStable(true),
                  section(SectionUnknown), style(StyleUnknown), scene(ScenePulse),
                  sceneSlot(0), sceneStart(0), sceneEnd(0), sectionOccurrence(0),
                  renditionIndex(0), riserVariant(0), playing(false),
                  activeFixtures(0), outputChannels(0) { }

    double position;
    double bpm;
    int beat;
    int bar;
    int phrase;
    double beatPhase;
    double barPhase;
    double energy;
    double drop;
    double low;
    double mid;
    double high;
    double stableEnergy; //!< stable energy average for the current rendition
    double stableLow;    //!< stable low-band average for the rendition
    double stableMid;
    double stableHigh;
    double stableNovelty; //!< average transient novelty for the rendition
    double noteRate;       //!< notes/onsets per second for this part/frame
    double fastNoteRate;   //!< fast/high-frequency note activity
    double speed;          //!< perceived speed rating (0..1)
    double beatStrength;   //!< beat pulse strength (0..1)
    double beatRegularity; //!< beat regularity rating (0..1)
    bool hasConstantBeat;
    bool hasBeatAnalysis;
    bool tempoStable;
    int section;
    int style;
    int scene;
    int sceneSlot;
    double sceneStart;
    double sceneEnd;
    int sectionOccurrence;
    int renditionIndex; //!< sequential normal rendition number in this part
    int riserVariant; //!< stable build/riser variation for this riser rendition
    QString sceneName;
    bool playing;
    int activeFixtures;
    int outputChannels;
};

QString styleName(int style);
QString sectionName(int section);
QString sceneName(int scene);
QString colorModeName(int mode);
QString movementStyleName(int style);

/** Convert a SongRequest analysis object (already parsed into a Song) into
 *  a deterministic, beat/drop aware DMX frame. The engine never touches
 *  channels that are not part of a fixture's configured allowance. */
class LiveMusicEngine
{
public:
    explicit LiveMusicEngine(Doc *doc = NULL);

    void setDoc(Doc *doc);
    Doc *doc() const;

    void setFixtures(const QList<FixtureConfig> &fixtures);
    QList<FixtureConfig> fixtures() const;
    void setSettings(const ShowSettings &settings);
    ShowSettings settings() const;

    void setSong(const Song &song);
    Song song() const;
    void setPlayback(const Playback &playback);
    Playback playback() const;

    /** Calibrated Stage Geometry data for world-space moving head aiming. */
    void setStageCalibration(const StageCalibration &calibration);
    StageCalibration stageCalibration() const;

    /** Drop cached fixture profiles (e.g. after the workspace changed). */
    void invalidate();

    /** Render a complete DMX frame for the given song position in seconds.
     *  info (if not NULL) receives the current beat/section/scene state. */
    QMap<QPair<quint32, quint32>, uchar> render(double position,
                                                FrameInfo *info = NULL);

    /** Calculate display information without generating a frame. */
    FrameInfo frameInfo(double position) const;

    /** Return every channel of a fixture with its QLC+ classification.
     *  Used by the widget's settings dialog to build the channel tree. */
    QList<ChannelInfo> channelInfos(quint32 fixtureId) const;

    /** Return the channels the engine considers usable for a full show,
     *  grouped by role name ("intensity", "color", "pan", ...). */
    QMap<QString, QList<quint32> > defaultRoles(quint32 fixtureId) const;

    static int detectStyle(const Song &song);
    static QColor colorFromCapability(const QLCChannel *channel,
                                      const QLCCapability *capability);

private:
    struct ProfileChannel
    {
        ChannelInfo info;
        QLCChannel::Group group;
        QLCChannel::PrimaryColour colour;
        QLCChannel::Preset preset;
    };

    struct ProfileHead
    {
        ProfileHead() : index(0), x(0.5), y(0.5), hasDimmer(false) { }

        int index;
        double x;                 //!< Normalised stage position (0..1)
        double y;                 //!< Normalised stage position (0..1)
        QList<quint32> dimmer;
        QList<quint32> dimmerFine;
        QList<quint32> lamp;
        QList<quint32> red;
        QList<quint32> green;
        QList<quint32> blue;
        QList<quint32> cyan;
        QList<quint32> magenta;
        QList<quint32> yellow;
        QList<quint32> white;
        QList<quint32> amber;
        QList<quint32> uv;
        bool hasDimmer;
    };

    struct Profile
    {
        Profile() : fixture(NULL), isSmoke(false), isHazer(false),
                    isEffectFixture(false), isIncandescentDimmer(false),
                    panMax(540), tiltMax(270),
                    index(0), count(1), hasDimmer(false), hasWhiteBar(false) { }

        Fixture *fixture;
        FixtureConfig config;
        QList<ProfileChannel> channels;
        QList<ProfileHead> heads;
        QList<quint32> dimmer;      //!< Fixture-level / master dimmer channels
        QList<quint32> dimmerFine;
        QList<quint32> lamp;        //!< Fixture-level lamp on/off channels
        QList<quint32> pan;
        QList<quint32> panFine;
        QList<quint32> tilt;
        QList<quint32> tiltFine;
        QList<quint32> colorWheel;
        QList<quint32> gobo;
        QList<quint32> goboRotation;
        QList<quint32> prism;
        QList<quint32> prismRotation;
        QList<quint32> shutter;
        QList<quint32> strobe;
        QList<quint32> beamZoom;
        QList<quint32> beamFocus;
        QList<quint32> motor;
        QList<quint32> effectMode;
        QList<quint32> smoke;
        QList<quint32> whiteBarDimmer; //!< dedicated white bar intensity
        QList<quint32> whiteBarStrobe; //!< white bar strobe / shutter
        QList<quint32> whiteBarPulse;  //!< white bar strobe pulse width
        bool isSmoke;
        bool isHazer;
        bool isEffectFixture;
        bool isIncandescentDimmer;
        int panMax;
        int tiltMax;
        int index;
        int count;
        bool hasDimmer;
        bool hasWhiteBar;
    };

    struct HeadLook
    {
        HeadLook() : level(0.0) { }
        double level;
        QColor color;
    };

    enum WhiteBarMode
    {
        WhiteBarOff = 0,
        WhiteBarPulse,
        WhiteBarStrobe,
        WhiteBarDoublePulse,
        WhiteBarStrobeBursts,
        WhiteBarAlternate
    };

    struct WhiteBarLook
    {
        WhiteBarLook() : level(0.0), strobe(false), strobeHz(8.0) { }
        double level;
        bool strobe;
        double strobeHz;
    };

    struct StagePoint
    {
        StagePoint() : x(0), y(0), z(0) { }
        StagePoint(double px, double py, double pz) : x(px), y(py), z(pz) { }
        double x;
        double y;
        double z;
    };

    void rebuildProfiles();
    void classifyChannel(Profile &profile, int headIndex, quint32 index) const;
    bool channelAllowed(const Profile &profile, quint32 channel) const;
    void put(QMap<QPair<quint32, quint32>, uchar> &frame, const Profile &profile,
             quint32 channel, int value) const;
    void putList(QMap<QPair<quint32, quint32>, uchar> &frame, const Profile &profile,
                 const QList<quint32> &channels, int value) const;
    int dimmerValue(const QLCChannel *channel, double level) const;
    void addLampState(QMap<QPair<quint32, quint32>, uchar> &frame,
                      const Profile &profile, const QList<quint32> &channels,
                      bool on) const;
    int capabilityValueFor(const QLCChannel *channel,
                           QLCCapability::Preset preset, int fallback) const;

    double timelineEnergy(const Song &song, double position) const;
    void timelineBands(const Song &song, double position,
                       double &low, double &mid, double &high) const;
    int sectionAt(const Song &song, double position) const;
    double dropStrength(const Song &song, double position) const;
    double buildStrength(const Song &song, double position) const;
    int sceneAt(const FrameInfo &info) const;
    int riserVariantAt(double position, int section) const;
    const Part *partAt(double position) const;
    double beatEventAccentAt(double position) const;
    double songCalmness(const FrameInfo &info) const;
    int movementForScene(int scene, int style, int section) const;
    int calibratedRouteFor(const FrameInfo &info, int movementPattern,
                           double calmness) const;
    StagePoint calibratedTargetFor(const FrameInfo &info, double beatPos,
                                   int movementPattern, int route,
                                   double calmness,
                                   const CalibratedMovingHead &head,
                                   int ordinal, int count,
                                   double configRange) const;
    bool aimCalibratedHead(const CalibratedMovingHead &head,
                           const StagePoint &target,
                           double previousPan, double previousTilt,
                           double &panValue, double &tiltValue) const;
    bool movementFitsSong(const FrameInfo &info, double calmness) const;
    bool movementActiveFor(const Profile &profile, const FrameInfo &info,
                           double calmness) const;
    bool fixtureFitsSong(const Profile &profile, const FrameInfo &info,
                         double calmness) const;
    QList<QColor> scenePalette(const FrameInfo &info) const;
    QColor colorAt(const FrameInfo &info, int fixtureIndex, int fixtureCount,
                   int colorSlot) const;
    HeadLook sampleEffect(const FrameInfo &info, double position, int scene,
                          double u, double v, int ordinal, int headCount,
                          const QList<QColor> &palette, quint32 seed,
                          bool strobeAllowed, double calmness) const;
    void rebuildFogSchedule();
    double fogLevelAt(double position) const;
    bool strobeAllowedAt(const FrameInfo &info, double position,
                         double &windowStart) const;
    bool whiteBarStrobeAllowedAt(const FrameInfo &info, double position,
                                 double &windowStart) const;
    WhiteBarLook whiteBarLook(const FrameInfo &info, double position,
                              const Profile &profile,
                              double fixtureScale) const;
    double bpmAt(const Song &song, double position) const;
    double effectiveSegmentBpm(const BpmSegment &segment, double fallback,
                               double globalConfidence) const;
    bool segmentReliable(const BpmSegment &segment, double fallback,
                         double globalConfidence) const;
    bool tempoStableAt(const Song &song, double position) const;
    double beatPositionAt(const Song &song, double position, double bpm,
                          double *localBpm = NULL) const;
    double timeAtBeat(const Song &song, double targetBeat, double lo,
                      double hi, double bpm) const;

    Doc *m_doc;
    QList<FixtureConfig> m_fixtures;
    ShowSettings m_settings;
    Song m_song;
    Playback m_playback;
    QList<Profile> m_profiles;
    StageCalibration m_calibration;
    QMap<quint32, QPair<double, double> > m_lastStageAim;
    QList<QPair<double, double> > m_fogIntervals;
    bool m_dirty;
    bool m_fogDirty;
};

} // namespace LiveMusic

Q_DECLARE_METATYPE(LiveMusic::Song)
Q_DECLARE_METATYPE(LiveMusic::Playback)

/** @} */

#endif // LIVEMUSICENGINE_H
