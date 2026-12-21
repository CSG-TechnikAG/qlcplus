/*
  Q Light Controller Plus
  mmrig.h

  Music Mode: rig model and spatial model (concept Section 8, 24).
  Classifies every fixture (class, role, channel policy), derives spatial
  attributes from the 2D Fixture Monitor, the 3D preview heights and the
  Stage Geometry calibration (layout levels L0..L3), and knows the focus rig
  specifics (wheel slot values, macros, speed polarity).

  Coordinates follow the concept (8.3.1): metres, origin at the DJ booth
  front edge, +x right, +y into the audience, +z up.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMRIG_H
#define MMRIG_H

#include <QHash>
#include <QList>
#include <QMap>
#include <QPair>
#include <QSet>
#include <QString>

#include "livemusicengine.h"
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
    double djX, djY;            //!< booth front edge (world); -1e9 = stage front centre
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
    GoboSlot() : value(0), category(GoboOpen) { }
    GoboSlot(int v, int c) : value(v), category(c) { }
    int value;
    int category;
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
                side(0), order(0.5), checker(0) { }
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

    bool hasRole(int r) const { return (roles & roleBit(r)) != 0; }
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
    int count() const { return m_fixtures.size(); }

    /** Concept point <-> Stage Geometry world. */
    Vec3 toWorld(const Vec3 &conceptPoint) const;
    Vec3 toConcept(const Vec3 &world) const;

    /** Named focus points (concept coordinates). */
    Vec3 djPoint() const { return m_djPoint; }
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
    void buildSpatial(Doc *doc, const QList<LayoutInput> &layout, const RoomInput &room);

    QList<RigFixture> m_fixtures;
    int m_layoutLevel;
    RoleMask m_roles;
    double m_djWorldX, m_djWorldY, m_sign;
    Vec3 m_djPoint;
    Vec3 m_floorCenter;
    Vec3 m_roomMin, m_roomMax;
    double m_eyeLow, m_eyeHigh;
    double m_extent;
    QStringList m_warnings;
};

} // namespace MusicMode

#endif // MMRIG_H
