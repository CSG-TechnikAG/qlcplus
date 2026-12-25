/*
  Q Light Controller Plus
  mmrig.h

  Music Mode: rig model and spatial model (concept Section 8, 24).
  Classifies every fixture (class, role, channel policy), derives spatial
  attributes from the 2D Fixture Monitor, the 3D preview heights and the
  Stage Geometry calibration (layout levels L0..L3), and knows the focus rig
  specifics (wheel slot values, macros, speed polarity).

  Coordinates follow the concept (8.3.1): metres, origin in the middle of the
  front edge of the stage, +x right, +y into the audience, +z up. The DJ booth
  may stand anywhere.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMRIG_H
#define MMRIG_H

#include <algorithm>
#include <QHash>
#include <QList>
#include <QMap>
#include <QPair>
#include <QSet>
#include <QString>
#include <cmath>

#include "livemusicengine.h"
#include "mmfocus.h"
#include "mmtypes.h"

class Doc;
class Fixture;
class QLCChannel;

namespace MusicMode
{

enum FixtureModelId
{
    ModelGeneric = 0,
    ModelMH100,
    ModelHeroSpot,
    ModelMH110,
    ModelNerveStrobe,
    ModelShowBar,
    ModelCLS9,
    ModelCameoPar64,
    ModelTyphoon,
    ModelLixada,
    ModelDerby,
    ModelAF150
};

/** Per fixture configuration from the Live Music preset. */
struct RigFixtureConfig
{
    RigFixtureConfig() : role(RoleAuto), fixtureClass(-1) { }
    LiveMusic::FixtureConfig config;
    int role;           //!< RoleAuto or a fixed role
    int fixtureClass;   //!< -1 auto
    FocusCurve focus;   //!< measured focus values, empty = never measured
};

/** Position data of one fixture as provided by the UI (3D preview, Fixture
 *  Monitor, Stage Geometry). World = Stage Geometry metres. */
struct LayoutInput
{
    LayoutInput() : fixtureId(0), hasPosition(false), hasHeight(false), x(0), y(0), z(0),
                    yaw(0), pitch(0), beamDeg(-1), calibrated(false), panK(0), panT(0),
                    tiltK(0), tiltT(0) { }
    quint32 fixtureId;
    bool hasPosition;
    bool hasHeight;
    double x, y, z;
    double yaw;         //!< degrees
    double pitch;       //!< degrees, +90 = up
    double beamDeg;     //!< -1 = from definition
    bool calibrated;
    double panK, panT, tiltK, tiltT;
};

/** Room / stage description in Stage Geometry world metres. */
struct RoomInput
{
    RoomInput() : valid(false), stageWidth(4), stageDepth(3), minX(0), maxX(4), minY(0),
                  maxY(8), minZ(0), maxZ(4), djX(-1e9), djY(-1e9), audienceSign(1.0),
                  eyeLow(1.2), eyeHigh(2.0) { }
    bool valid;
    double stageWidth, stageDepth;
    double minX, maxX, minY, maxY, minZ, maxZ;
    double djX, djY;            //!< middle of the booth's front edge (world); -1e9 = stage front centre
    double audienceSign;        //!< +1: audience at +y of the world, -1: at -y
    double eyeLow, eyeHigh;
};

struct WheelSlot
{
    WheelSlot() : value(0) { }
    WheelSlot(int v, const LightColor &c, const QString &n) : value(v), color(c), name(n) { }
    int value;
    LightColor color;
    QString name;
};

struct GoboSlot
{
    GoboSlot() : value(0), category(GoboOpen), use(GoboSurface | GoboAir | GoboSoft | GoboEdgy) { }
    GoboSlot(int v, int c, int u = GoboSurface | GoboAir | GoboSoft | GoboEdgy) : value(v), category(c), use(u) { }
    int value;
    int category;
    int use;                    //!< mask of GoboUse
};

struct Vec3
{
    Vec3() : x(0), y(0), z(0) { }
    Vec3(double px, double py, double pz) : x(px), y(py), z(pz) { }
    double x, y, z;
    Vec3 operator+(const Vec3 &o) const { return Vec3(x + o.x, y + o.y, z + o.z); }
    Vec3 operator-(const Vec3 &o) const { return Vec3(x - o.x, y - o.y, z - o.z); }
    Vec3 operator*(double f) const { return Vec3(x * f, y * f, z * f); }
    double length() const { return std::sqrt(x * x + y * y + z * z); }
    double planar() const { return std::sqrt(x * x + y * y); }
};

/** Spatial sample of one emitter (fixture or head). */
struct Emitter
{
    Emitter() : xn(0), yn(0.5), zn(0.5), azimuth(0), radiusDj(0), heightLayer(HeightMid),
                side(0), order(0.5), checker(0), rank(0), count(1), u(0.5), field(-1),
                cell(0), cells(1), line(0), lines(1), fx(0.5), fy(0.5), panel(false) { }
    Vec3 pos;           //!< concept coordinates (m)
    double xn;          //!< -1..1 across the rig
    double yn;          //!< 0 back .. 1 front
    double zn;          //!< 0 floor .. 1 top of rig
    double azimuth;     //!< radians around the DJ point
    double radiusDj;    //!< metres from the DJ point (plane)
    int heightLayer;
    int side;           //!< -1 left, 0 centre, +1 right
    double order;       //!< 0..1 order fallback (L0)
    int checker;        //!< 0/1 spatial checkerboard parity
    int rank;           //!< position within the emitters of the same role, left to right
    int count;          //!< number of emitters of the same role
    double u;           //!< rank as 0..1, evenly spaced: effects never run through gaps
    int field;          //!< LED row or matrix this light belongs to, -1 = none
    int cell, cells;    //!< place in its line of the row / matrix, left to right
    int line, lines;    //!< line of a matrix, bottom to top
    double fx, fy;      //!< the same as 0..1
    bool panel;         //!< the field is a single small matrix with pictures of its own
};

/** LED bars that hang next to each other (or above each other) work as one. */
struct PixelField
{
    PixelField() : cells(0), lines(1), centerX(0), flip(false), panel(false) { }
    QList<int> bars;    //!< fixture indices, left to right
    int cells;          //!< LEDs of the longest line
    int lines;
    double centerX;
    bool flip;          //!< mirrors a twin on the other side of the stage
    bool panel;         //!< a single lamp with several lines, like the segments of a strobe
};

struct RigHead
{
    RigHead() : index(0), hasDimmer(false) { }
    int index;
    QList<quint32> dimmer, dimmerFine, lamp;
    QList<quint32> red, green, blue, white, amber, uv, cyan, magenta, yellow;
    bool hasDimmer;
    Emitter emitter;
    bool hasColor() const { return red.isEmpty() == false || green.isEmpty() == false
                || blue.isEmpty() == false || cyan.isEmpty() == false; }
    bool hasAnyEmitter() const { return hasColor() || white.isEmpty() == false
                || amber.isEmpty() == false || uv.isEmpty() == false || dimmer.isEmpty() == false; }
};

struct RigFixture
{
    RigFixture();

    /** False for the channels the user keeps away from the show. */
    bool mayUse(quint32 channel) const
    { return config.allChannels || config.allowedChannels.contains(channel); }
    bool mayUseAny(const QList<quint32> &channels) const
    { return std::any_of(channels.begin(), channels.end(), [this](quint32 ch) { return mayUse(ch); }); }
    /** A head whose position belongs to the show. */
    bool steered() const { return pan.isEmpty() == false && (mayUseAny(pan) || mayUseAny(tilt)); }

    quint32 id;
    Fixture *fixture;
    QString name;
    QString manufacturer;
    QString modelName;
    int model;              //!< FixtureModelId
    int fixtureClass;
    int role;
    RoleMask roles;         //!< primary + secondary roles
    LiveMusic::FixtureConfig config;

    QList<RigHead> heads;
    QList<quint32> dimmer, dimmerFine, lamp;
    QList<quint32> pan, panFine, tilt, tiltFine;
    QList<quint32> shutter, strobe;
    QList<quint32> colorWheel;
    QList<WheelSlot> wheelSlots;
    int wheelOffValue;
    QList<quint32> gobo1, gobo2, goboRotation;
    QList<GoboSlot> gobo1Slots, gobo2Slots;
    int gobo1Open, gobo2Open;
    QList<quint32> prism, prismRotation;
    int prismOff, prismOn;
    QList<quint32> focus, zoom;
    FocusCurve focusCurve;  //!< measured at the real stage
    QList<quint32> motor;
    QList<quint32> smoke;
    QList<quint32> whiteBarDimmer, whiteBarStrobe, whiteBarPulse;
    QList<quint32> dimmerCurve;     //!< Typhoon dimmer curve
    QList<QPair<quint32, int> > fixed; //!< channel policy: fixed safe values

    bool hasMasterDimmer;
    bool hasColorMix;
    bool hasWhite, hasAmber, hasUv;
    bool isMover;
    bool isPixel;
    bool isTungsten;
    bool isSmartBulb;
    bool bulbs;             //!< real bulbs on dimmers: one head for every channel
    int bulbIndex;          //!< of its first bulb
    bool noDimmerChannel;   //!< dimmed by scaling colour channels (8% floor)
    int panMax, tiltMax;
    double beamDeg;
    double latencyMs;
    double moveSpeedDegPerSec;
    double visualWeight;

    // spatial
    Emitter emitter;        //!< fixture centre
    Vec3 worldPos;          //!< Stage Geometry world (for aiming)
    double yaw, pitch;
    int mounting;
    quint32 mirrorPartner;
    int cluster;
    bool calibrated;
    double panK, panT, tiltK, tiltT;
    bool focusPick;         //!< lights the performer during vocals and solos
    int moverIndex;         //!< place among all moving heads, left to right (-1: no head)
    int lampIndex;          //!< place in the row of all other lamps (-1: none)
    bool placed;            //!< has a real position
    double width, height;   //!< size of the area with the lights in metres
    int headColumns, headRows;
    bool joined;            //!< part of a row or matrix of several bars
    /** Real degrees per DMX step, from the calibration if there is one. */
    double panDegrees() const { return calibrated ? qAbs(panK) * 180.0 / M_PI : qMax(90, panMax) / 255.0; }
    double tiltDegrees() const { return calibrated ? qAbs(tiltK) * 180.0 / M_PI : qMax(90, tiltMax) / 255.0; }

    bool hasRole(int r) const { return (roles & roleBit(r)) != 0; }
    /** Role the heads render: the segments of strobe hybrids are PIXEL, only
     *  their white bar is the strobe. */
    int headRole() const { return role == RoleStrobe && hasRole(RolePixel) && heads.size() > 1
                ? int(RolePixel) : role; }
    int emitterCount() const { return heads.isEmpty() ? 1 : heads.size(); }
};

class Rig
{
public:
    Rig();

    void build(Doc *doc, const QList<RigFixtureConfig> &configs,
               const QList<LayoutInput> &layout, const RoomInput &room);
    void clear();

    const QList<RigFixture> &fixtures() const { return m_fixtures; }
    QList<RigFixture> &fixtures() { return m_fixtures; }
    int layoutLevel() const { return m_layoutLevel; }
    bool hasRole(int role) const { return (m_roles & roleBit(role)) != 0; }
    RoleMask roles() const { return m_roles; }
    QList<int> fixturesWithRole(int role) const;
    /** Roles that are really rendered by a fixture of this rig. */
    RoleMask renderedRoles() const;
    /** Number of lights (heads) that render a role. */
    int emitterCount(int role) const;
    /** True if a role has lights on the left and on the right. */
    bool onBothSides(int role) const;
    int count() const { return m_fixtures.size(); }
    int moverCount() const { return m_moverCount; }
    /** Real bulbs on dimmers. */
    int bulbCount() const { return m_bulbCount; }
    int lampCount() const { return m_lampCount; }
    /** Rows and matrices of LED bars, the largest first. */
    const QList<PixelField> &pixelFields() const { return m_fields; }
    /** True if there are small matrices / rows and big matrices. */
    bool hasPanels() const;
    bool hasRows() const;
    /** Footprint of the stage in metres (0 = unknown); it lies behind y = 0. */
    double stageWidth() const { return m_stageWidth; }
    double stageDepth() const { return m_stageDepth; }

    /** Concept point <-> Stage Geometry world. */
    Vec3 toWorld(const Vec3 &conceptPoint) const;
    Vec3 toConcept(const Vec3 &world) const;

    /** Named focus points (concept coordinates). */
    Vec3 djPoint() const { return m_djPoint; }          //!< the face of the DJ
    /** Middle of the front edge of the booth, on the floor it stands on. */
    Vec3 boothPoint() const { return m_booth; }
    /** Metres a beam travels from \a from towards \a dir until it meets the
     *  stage, the floor, a wall or the ceiling. */
    double throwDistance(const Vec3 &from, const Vec3 &dir) const;
    /** Up to four places at different distances where a head can show a sharp gobo, the nearest first. */
    QVector<Vec3> focusSpots(const RigFixture &rf) const;
    Vec3 danceFloorCenter() const { return m_floorCenter; }
    double roomDepth() const { return m_roomMax.y - m_roomMin.y; }
    Vec3 roomMin() const { return m_roomMin; }
    Vec3 roomMax() const { return m_roomMax; }
    double eyeLow() const { return m_eyeLow; }
    double eyeHigh() const { return m_eyeHigh; }
    double extent() const { return m_extent; }

    /** Human readable summary for the UI (level, roles, warnings). */
    QStringList summary() const;
    QStringList warnings() const { return m_warnings; }

    static int detectModel(const QString &manufacturer, const QString &model);
    static int autoClass(const Fixture *fixture, const RigFixture &rf);
    static int autoRole(const RigFixture &rf, int layoutLevel);
    static RoleMask secondaryRoles(const RigFixture &rf);

private:
    void classifyChannels(RigFixture &rf);
    void applyModelPolicy(RigFixture &rf);
    /** Spread the automatic roles over the fixtures that are really there. */
    void balanceRoles(const QHash<quint32, int> &fixedRoles);
    /** Choose the one or two moving heads for the performer. */
    void pickFocus(const QHash<quint32, int> &fixedRoles);
    /** Number the emitters of every role from left to right. */
    void rankEmitters();
    /** Number the heads from left to right and the lamps along the rig. */
    void numberLamps();
    /** Join LED bars that hang end to end or above each other. */
    void joinBars();
    void buildSpatial(Doc *doc, const QList<LayoutInput> &layout, const RoomInput &room);

    QList<RigFixture> m_fixtures;
    int m_layoutLevel;
    RoleMask m_roles;
    double m_originX, m_originY, m_sign;    //!< world place of the concept origin: front centre of the stage
    Vec3 m_djPoint, m_booth;
    Vec3 m_floorCenter;
    Vec3 m_roomMin, m_roomMax;
    double m_eyeLow, m_eyeHigh;
    double m_extent;
    double m_stageWidth, m_stageDepth;
    int m_moverCount, m_lampCount;
    int m_bulbCount = 0;
    QList<PixelField> m_fields;
    QStringList m_warnings;
};

} // namespace MusicMode

#endif // MMRIG_H
