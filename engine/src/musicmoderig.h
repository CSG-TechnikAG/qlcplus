/*
  Q Light Controller Plus
  musicmoderig.h

  Rig and spatial model of the concept-based Music Mode (concept
  sections 8 and 24): fixture classes, roles (incl. automatic role
  suggestion), emitters (heads/segments) with positions taken from the
  3D view / Stage Geometry, derived spatial attributes, layout levels and
  the generic channel policy that keeps built-in programs, sound modes,
  pattern and reset ranges from ever being sent.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MUSICMODERIG_H
#define MUSICMODERIG_H

#include <QColor>
#include <QList>
#include <QMap>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QVector3D>

#include "musicmodetypes.h"

class Doc;
class Fixture;
class QLCChannel;

/** @addtogroup engine Engine
 * @{
 */

namespace MusicMode
{

typedef QMap<QPair<quint32, quint32>, uchar> DmxFrame;

/** Fixture models of the focus rig (concept 24) that get model-specific
 *  rendering details. Everything else is Generic and handled purely by
 *  capabilities. */
enum class FocusModel
{
    Generic = 0,
    MH100,
    MH110,
    HeroSpot,
    NerveStrobe,
    ShowBar,
    Cls9,
    CameoPar64,
    Typhoon,
    LixadaPar,
    Derby,
    AF150
};

QString focusModelName(FocusModel model);

enum class ChannelKind
{
    Unused = 0,
    Pan, PanFine, Tilt, TiltFine,
    Dimmer, DimmerFine,
    Red, Green, Blue, White, Amber, UV, Cyan, Magenta, Yellow, Lime, Indigo,
    ColorWheel,     //!< discrete colour wheel / derby macro used as colour source
    ColorMacro,     //!< held at its inactive value
    ColorTemp,      //!< CT/CTO macro, held at its inactive value
    Shutter,        //!< held open
    Strobe,         //!< held at "no strobe"
    SpeedPanTilt,   //!< held at fastest
    Speed,          //!< other speed channels, held at their lowest value
    Gobo,
    GoboRotation,
    Prism,
    PrismRotation,
    Focus,
    Zoom,
    Iris,
    Motor,
    DimmerCurve,
    Fog,
    WhiteDimmer,    //!< strobe/blinder white emitter dimmer (NerveStrobe)
    Fixed           //!< effect / maintenance / unknown: held at a safe value
};

struct ValueRange
{
    ValueRange() : min(0), max(255) { }
    ValueRange(int a, int b) : min(a), max(b) { }
    int min;
    int max;
};

struct RigChannel
{
    RigChannel() : index(0), kind(ChannelKind::Unused), head(-1), channel(NULL),
        safeValue(0), dynamic(false), fine(false), levelMin(0), levelMax(255) { }
    quint32 index;
    ChannelKind kind;
    int head;
    const QLCChannel *channel;
    uchar safeValue;              //!< value held when not driven
    bool dynamic;                 //!< driven by the renderer
    bool fine;
    int levelMin;                 //!< DMX range used for 0..1 levels
    int levelMax;
    QString name;
    QVector<ValueRange> forbidden;

    bool isForbidden(int value) const;
};

/** One discrete position of a colour/gobo wheel or a colour macro. */
struct WheelSlot
{
    WheelSlot() : value(0), hue(0), sat(0), white(false), open(false), index(0),
        category(GoboCategory::Open), combined(false) { }
    uchar value;
    QColor color;
    double hue;
    double sat;
    bool white;
    bool open;
    int index;
    GoboCategory category;
    bool combined;                //!< half position / double macro
    QString name;
};

enum class EmitterKind { Color = 0, White, Fog };
enum class SamplePoint { Source = 0, Footprint, Target };
enum class Mounting { Unknown = 0, Standing, Hanging, Wall, FloorUp };

/** One independently controllable light source: a head / pixel segment,
 *  a single-head fixture, or the white emitter of a strobe hybrid. */
struct Emitter
{
    Emitter() : fixture(-1), head(-1), kind(EmitterKind::Color), role(Role::None),
        dimmer(-1), dimmerFine(-1), red(-1), green(-1), blue(-1), white(-1),
        amber(-1), uv(-1), cyan(-1), magenta(-1), yellow(-1), lime(-1),
        azimuth(0), radiusDj(0), height(HeightLayer::Mid), side(Side::Center),
        order(0), roleOrder(0), roleCount(1), cluster(-1), mirror(-1), weight(1.0),
        sample(SamplePoint::Source), segmentIndex(0), segmentCount(1) { }

    bool hasColor() const { return red >= 0 || green >= 0 || blue >= 0 || white >= 0
                || amber >= 0 || uv >= 0 || cyan >= 0; }

    int fixture;                  //!< index into Rig::fixtures()
    int head;                     //!< fixture head, -1 fixture level
    EmitterKind kind;
    Role role;
    // channel slots (indices into RigFixture::channels, -1 none)
    int dimmer;
    int dimmerFine;
    int red, green, blue, white, amber, uv, cyan, magenta, yellow, lime;

    // spatial (concept frame, metres)
    QVector3D source;             //!< light exit
    QVector3D footprint;          //!< where the light lands
    QVector3D norm;               //!< x -1..1 (0 = centre line), y 0..1, z 0..1
    double azimuth;               //!< radians around the DJ point
    double radiusDj;              //!< metres from the DJ point
    HeightLayer height;
    Side side;
    int order;                    //!< global left-to-right order
    int roleOrder;                //!< order within its role (left to right)
    int roleCount;
    int cluster;
    int mirror;                   //!< mirror partner emitter, -1 none
    double weight;                //!< visual weight (share of rig output)
    SamplePoint sample;
    int segmentIndex;             //!< world-ordered index within the fixture
    int segmentCount;
};

/** Pan/tilt data of a moving head. Angles in radians, DMX in 0..255
 *  (fractional values are sent through the fine channels). */
struct MoverInfo
{
    MoverInfo() : valid(false), pan(-1), panFine(-1), tilt(-1), tiltFine(-1),
        speed(-1), panRangeDeg(540), tiltRangeDeg(270), calibrated(false),
        panK(0), panT(0), tiltK(0), tiltT(0), maxDegPerSec(240) { }
    bool valid;
    int pan, panFine, tilt, tiltFine, speed;
    double panRangeDeg;
    double tiltRangeDeg;
    bool calibrated;              //!< Stage Geometry calibration available
    double panK, panT, tiltK, tiltT;
    QVector3D world;              //!< Stage Geometry position (metres)
    double maxDegPerSec;          //!< speed limit for shapes/steps
};

struct RigFixture
{
    RigFixture();

    quint32 id;
    Fixture *fixture;
    QString name;
    QString definition;           //!< "Manufacturer Model"
    FixtureClass cls;
    FocusModel model;
    Role role;                    //!< primary role
    quint32 roleMask;             //!< primary + secondary roles (1 << int(Role))
    bool autoRole;
    double intensityLimit;
    QVector<RigChannel> channels;
    QMap<quint32, int> channelIndex;
    QVector<int> emitters;        //!< indices into Rig::emitters()
    int whiteEmitter;

    int masterDimmer;
    int masterDimmerFine;
    bool hasDimmer;               //!< any dimmer (master or per head)
    MoverInfo mover;

    int colorWheel;               //!< channel slot or -1
    QVector<WheelSlot> colorSlots;
    int gobo1;
    QVector<WheelSlot> gobo1Slots;
    int gobo2;
    QVector<WheelSlot> gobo2Slots;
    int goboRotation;
    int prism;
    uchar prismOff;
    uchar prismOn;
    int prismRotation;
    int focus;
    int zoom;
    bool zoomInverted;
    int motor;
    int dimmerCurve;
    int fog;

    double beamDeg;
    bool narrow;
    double weight;                //!< visual weight of the whole fixture
    double latencyMs;
    bool hasPosition;
    bool has3D;
    QVector3D world;
    QVector3D pos;                //!< concept frame
    QVector3D aimDir;             //!< concept frame unit vector (static fixtures)
    Mounting mounting;
    int mirror;                   //!< mirror partner fixture, -1 none
    int order;

    bool isMover() const { return mover.valid; }
    bool hasRole(Role r) const { return (roleMask & (1u << quint32(r))) != 0; }
    const RigChannel *channelAt(int slot) const
    { return (slot >= 0 && slot < channels.size()) ? &channels.at(slot) : NULL; }
};

/** Operator configuration of one fixture. */
struct FixtureSetup
{
    FixtureSetup() : id(0), role(Role::Auto), intensityLimit(1.0) { }
    quint32 id;
    Role role;                    //!< Auto, None or a fixed role
    double intensityLimit;        //!< 0..1
    QMap<int, int> goboCategories; //!< gobo slot value -> GoboCategory
};

/** Position data delivered by the UI from the 3D view / Stage Geometry. */
struct FixtureLayout
{
    FixtureLayout() : id(0), hasPosition(false), has3D(false), yaw(0), pitch(0),
        beamDeg(0), calibrated(false), panK(0), panT(0), tiltK(0), tiltT(0) { }
    quint32 id;
    bool hasPosition;             //!< placed in the Fixture Monitor
    bool has3D;                   //!< 3D height / orientation known
    QVector3D pos;                //!< world metres (Stage Geometry frame)
    double yaw;                   //!< degrees
    double pitch;                 //!< degrees (0 = horizontal, +90 = up)
    QVector3D size;               //!< metres
    double beamDeg;
    bool calibrated;
    QVector3D calibratedPos;
    double panK, panT, tiltK, tiltT;
};

/** Room and DJ point (Stage Geometry frame, metres). */
struct RoomLayout
{
    RoomLayout() : valid(false), minX(0), maxX(8), minY(-2), maxY(8), floorZ(0),
        ceilingZ(3.5), djPoint(4, 0, 0), audienceDirDeg(90), stageWidth(4), stageDepth(3) { }
    bool valid;
    double minX, maxX, minY, maxY;
    double floorZ;                //!< audience floor height
    double ceilingZ;
    QVector3D djPoint;            //!< booth front edge centre, at the DJ's floor level
    double audienceDirDeg;        //!< direction DJ -> audience in the floor plane (deg, 90 = +y)
    double stageWidth;
    double stageDepth;
};

class Rig
{
public:
    Rig();

    void build(Doc *doc, const QList<FixtureSetup> &setups,
               const QList<FixtureLayout> &layouts, const RoomLayout &room,
               const Parameters &params);
    void clear();

    const QVector<RigFixture> &fixtures() const { return m_fixtures; }
    const QVector<Emitter> &emitters() const { return m_emitters; }
    RigFixture *fixtureById(quint32 id);
    LayoutLevel layoutLevel() const { return m_level; }
    const RoomLayout &room() const { return m_room; }
    QStringList layoutNotes() const { return m_notes; }

    bool hasRole(Role role) const { return m_roleEmitters[int(role)] > 0; }
    int roleEmitterCount(Role role) const { return m_roleEmitters[int(role)]; }
    double roleWeight(Role role) const { return m_roleWeight[int(role)]; }
    double totalWeight() const { return m_totalWeight; }

    /** Concept frame helpers. */
    QVector3D worldToConcept(const QVector3D &world) const;
    QVector3D conceptToWorld(const QVector3D &c) const;
    QVector3D conceptDirToWorld(const QVector3D &dir) const;
    QVector3D djHead() const;          //!< DJ's head (concept frame)
    QVector3D danceFloorCenter() const; //!< concept frame, floor level
    double extentMax() const { return m_extentMax; }
    double rigHalfWidth() const { return m_halfWidth; }
    double rigMinY() const { return m_minY; }
    double rigMaxY() const { return m_maxY; }
    double rigMaxZ() const { return m_maxZ; }
    double ceilingHeight() const;
    double eyeLevelLow() const { return m_eyeLow; }
    double eyeLevelHigh() const { return m_eyeHigh; }

    /** Write a value through the channel policy. Values inside forbidden
     *  ranges are replaced by the channel's safe value and logged. */
    void put(DmxFrame &frame, const RigFixture &fixture, int slot, int value) const;
    void putLevel(DmxFrame &frame, const RigFixture &fixture, int slot, int fineSlot,
                  double level) const;
    /** Hold every non-dynamic channel at its policy value. */
    void putFixedValues(DmxFrame &frame) const;
    int policyViolations() const { return m_violations; }
    QStringList policyLog() const { return m_policyLog; }
    void resetPolicyLog();

    /** Channel policy summary (debug / settings dialog). */
    QStringList policySummary() const;

    /** Classification helpers (exposed for tests and the settings UI). */
    static FocusModel detectModel(const QString &manufacturer, const QString &model);
    static Role suggestRole(const RigFixture &fixture, LayoutLevel level);
    static bool forbiddenName(const QString &capabilityName);

private:
    void buildFixture(Doc *doc, const FixtureSetup &setup, const FixtureLayout *layout,
                      int order);
    void classifyChannels(RigFixture &f);
    void buildWheels(RigFixture &f, const FixtureSetup &setup);
    void buildEmitters(RigFixture &f, int fixtureIndex, const FixtureLayout *layout);
    void assignRoles(const QList<FixtureSetup> &setups);
    void deriveSpatial(const Parameters &params);
    void assignEmitterRoles();

    QVector<RigFixture> m_fixtures;
    QVector<Emitter> m_emitters;
    RoomLayout m_room;
    LayoutLevel m_level;
    QStringList m_notes;
    int m_roleEmitters[RoleCount];
    double m_roleWeight[RoleCount];
    double m_totalWeight;
    double m_extentMax;
    double m_halfWidth;
    double m_minY;
    double m_maxY;
    double m_maxZ;
    double m_eyeLow;
    double m_eyeHigh;
    double m_audienceCos;
    double m_audienceSin;
    mutable int m_violations;
    mutable QStringList m_policyLog;
};

} // namespace MusicMode

/** @} */

#endif // MUSICMODERIG_H
