/*
  Q Light Controller Plus
  mmrig.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmrig.h"

#include <QVector3D>
#include <algorithm>
#include <functional>
#include <cmath>

#include "doc.h"
#include "fixture.h"
#include "monitorproperties.h"
#include "qlccapability.h"
#include "qlcchannel.h"
#include "qlcfixturedef.h"
#include "qlcfixturemode.h"
#include "qlcphysical.h"

namespace MusicMode
{

RigFixture::RigFixture()
    : id(0), fixture(NULL), model(ModelGeneric), fixtureClass(ClassUnknown), role(RoleWash)
    , roles(0), wheelOffValue(0), gobo1Open(0), gobo2Open(0), prismOff(0), prismOn(-1)
    , hasMasterDimmer(false), hasColorMix(false), hasWhite(false), hasAmber(false), hasUv(false)
    , isMover(false), isPixel(false), isTungsten(false), isSmartBulb(false), bulbs(false), bulbIndex(0)
    , noDimmerChannel(false), panMax(540), tiltMax(270), beamDeg(25), latencyMs(10)
    , moveSpeedDegPerSec(360), visualWeight(0.6), yaw(0), pitch(0), mounting(MountStanding)
    , mirrorPartner(0), cluster(0), calibrated(false), panK(0), panT(0), tiltK(0), tiltT(0)
    , focusPick(false), moverIndex(-1), lampIndex(-1), placed(false), width(0), height(0)
    , headColumns(1), headRows(1), joined(false)
{
}

Rig::Rig()
{
    clear();
}

void Rig::clear()
{
    m_fixtures.clear();
    m_layoutLevel = LayoutL0;
    m_roles = 0;
    m_originX = 0;
    m_originY = 0;
    m_sign = 1.0;
    m_djPoint = Vec3(0, -0.85, 1.7);
    m_booth = Vec3();
    m_floorCenter = Vec3(0, 3.0, 0);
    m_roomMin = Vec3(-4, -2, 0);
    m_roomMax = Vec3(4, 8, 4);
    m_eyeLow = 1.2;
    m_eyeHigh = 2.0;
    m_extent = 6.0;
    m_warnings.clear();
    m_stageWidth = m_stageDepth = 0.0;
    m_moverCount = m_lampCount = 0;
    m_fields.clear();
}

QList<int> Rig::fixturesWithRole(int role) const
{
    QList<int> out;
    for (int i = 0; i < m_fixtures.size(); i++)
    {
        if (m_fixtures.at(i).hasRole(role))
            out << i;
    }
    return out;
}

RoleMask Rig::renderedRoles() const
{
    RoleMask mask = 0;
    for (const RigFixture &rf : m_fixtures)
        mask |= roleBit(rf.headRole()) | (rf.role == RoleStrobe ? roleBit(RoleStrobe) : 0u);
    return mask;
}

int Rig::emitterCount(int role) const
{
    int n = 0;
    for (const RigFixture &rf : m_fixtures)
    {
        if (rf.headRole() == role)
            n += rf.emitterCount();
        else if (rf.role == role)
            n++;
    }
    return n;
}

bool Rig::onBothSides(int role) const
{
    bool left = false, right = false;
    for (const RigFixture &rf : m_fixtures)
    {
        if (rf.headRole() != role)
            continue;
        left = left || rf.emitter.side < 0;
        right = right || rf.emitter.side > 0;
    }
    return left && right;
}

bool Rig::hasPanels() const
{
    for (const PixelField &f : m_fields)
        if (f.panel)
            return true;
    return false;
}

bool Rig::hasRows() const
{
    for (const PixelField &f : m_fields)
        if (f.panel == false)
            return true;
    return false;
}

double Rig::throwDistance(const Vec3 &from, const Vec3 &dirIn) const
{
    const double length = dirIn.length();
    if (length < 1e-6)
        return 5.0;
    const Vec3 dir = dirIn * (1.0 / length);
    double best = 50.0;
    auto wall = [&](double p, double d, double low, double high)
    {
        if (qAbs(d) > 1e-6)
            best = qMin(best, qMax(0.3, ((d > 0.0 ? high : low) - p) / d));
    };
    wall(from.x, dir.x, m_roomMin.x, m_roomMax.x);
    wall(from.y, dir.y, m_roomMin.y, m_roomMax.y);
    wall(from.z, dir.z, qMin(0.0, m_roomMin.z), m_roomMax.z);
    // the stage lies above the floor of the room
    if (dir.z < -1e-6 && from.z > 0.0)
    {
        const double t = -from.z / dir.z;
        const Vec3 hit = from + dir * t;
        if (qAbs(hit.x) <= m_stageWidth / 2.0 && hit.y <= 0.0 && hit.y >= -m_stageDepth)
            best = qMin(best, qMax(0.3, t));
    }
    return best;
}

QVector<Vec3> Rig::focusSpots(const RigFixture &rf) const
{
    const Vec3 P = rf.emitter.pos;
    const double side = P.x > 0.0 ? -1.0 : 1.0;
    const double halfStage = qMax(1.0, m_stageWidth / 2.0), depth = qMax(1.0, m_stageDepth);
    const double wall = side > 0.0 ? m_roomMax.x : m_roomMin.x;
    const QList<Vec3> places = QList<Vec3>()
            << Vec3(P.x + 0.4 * side, P.y - 0.2, 0.0)                               // the floor below it
            << Vec3(side * 0.85 * halfStage, P.y < -0.5 * depth ? -0.15 * depth : -0.85 * depth, 0.0)   // across the stage
            << Vec3(wall, P.y + 1.0, 1.4)                                           // the opposite wall
            << Vec3(0.3 * m_roomMax.x * side, m_roomMax.y, 2.0);                    // the far end of the room
    QVector<QPair<double, Vec3> > found;
    for (const Vec3 &place : places)
    {
        const double distance = throwDistance(P, place - P);
        bool fresh = distance > 0.8;
        for (const QPair<double, Vec3> &other : found)
            fresh = fresh && qAbs(other.first - distance) > 0.6;
        if (fresh)
            found << qMakePair(distance, place);
    }
    std::sort(found.begin(), found.end(), [](const QPair<double, Vec3> &a, const QPair<double, Vec3> &b) { return a.first < b.first; });
    QVector<Vec3> spots;
    for (const QPair<double, Vec3> &f : found)
        spots << f.second;
    return spots;
}

Vec3 Rig::toWorld(const Vec3 &c) const
{
    return Vec3(c.x + m_originX, c.y * m_sign + m_originY, c.z);
}

Vec3 Rig::toConcept(const Vec3 &w) const
{
    return Vec3(w.x - m_originX, (w.y - m_originY) * m_sign, w.z);
}

/*****************************************************************************
 * Model and class detection
 *****************************************************************************/

int Rig::detectModel(const QString &manufacturer, const QString &model)
{
    const QString m = (manufacturer + " " + model).toLower();
    if (m.contains("mh-100") || m.contains("mh100")) return ModelMH100;
    if (m.contains("hero spot")) return ModelHeroSpot;
    if (m.contains("mh-110") || m.contains("mh110")) return ModelMH110;
    if (m.contains("nervestrobe") || m.contains("nerve strobe")) return ModelNerveStrobe;
    if (m.contains("show bar tri") || m.contains("showbar tri")) return ModelShowBar;
    if (m.contains("cls-9") || m.contains("cls9")) return ModelCLS9;
    if (m.contains("cameo") && m.contains("64")) return ModelCameoPar64;
    if (m.contains("typhoon")) return ModelTyphoon;
    if (m.contains("lixada") && m.contains("par")) return ModelLixada;
    if (m.contains("derby")) return ModelDerby;
    if (m.contains("af-150") || m.contains("af150")) return ModelAF150;
    return ModelGeneric;
}

int Rig::autoClass(const Fixture *fixture, const RigFixture &rf)
{
    switch (rf.model)
    {
    case ModelMH100: return ClassMoverBeam;
    case ModelHeroSpot: return ClassMoverSpot;
    case ModelMH110: return ClassMoverWash;
    case ModelNerveStrobe: return ClassStrobe;
    case ModelShowBar: return ClassLedBarPixel;
    case ModelCLS9: return ClassLedPar;
    case ModelCameoPar64:
    case ModelTyphoon:
    case ModelLixada: return ClassLedPar;
    case ModelDerby: return ClassEffect;
    case ModelAF150: return ClassFogger;
    default: break;
    }
    if (fixture == NULL)
        return ClassUnknown;

    const QString name = (rf.manufacturer + " " + rf.modelName + " " + rf.name).toLower();
    const int colourHeads = [&rf]()
    {
        int n = 0;
        for (const RigHead &h : rf.heads)
            if (h.hasColor()) n++;
        return n;
    }();
    if (name.contains("fazer") || name.contains("hazer") || name.contains("haze "))
        return ClassHazer;
    switch (fixture->type())
    {
    case QLCFixtureDef::MovingHead:
    case QLCFixtureDef::Scanner:
        if (name.contains("beam") && name.contains("wash") == false)
            return ClassMoverBeam;
        if (name.contains("wash"))
            return ClassMoverWash;
        if (rf.gobo1.isEmpty() == false || rf.gobo2.isEmpty() == false || name.contains("spot"))
            return rf.hasColorMix && rf.prism.isEmpty() == false ? ClassMoverHybrid : ClassMoverSpot;
        if (rf.beamDeg > 0 && rf.beamDeg <= 10)
            return ClassMoverBeam;
        return ClassMoverWash;
    case QLCFixtureDef::LEDBarPixels:
        return ClassLedBarPixel;
    case QLCFixtureDef::LEDBarBeams:
        return colourHeads >= 3 ? ClassLedBarPixel : ClassLedBar;
    case QLCFixtureDef::Dimmer:
        return ClassTungsten;
    case QLCFixtureDef::Strobe:
        return ClassStrobe;
    case QLCFixtureDef::Smoke:
        return ClassFogger;
    case QLCFixtureDef::Hazer:
        return ClassHazer;
    case QLCFixtureDef::Effect:
    case QLCFixtureDef::Flower:
    case QLCFixtureDef::Laser:
        return ClassEffect;
    case QLCFixtureDef::ColorChanger:
        if (name.contains("blinder") || name.contains("molefay"))
            return ClassBlinder;
        if (name.contains("bulb") || name.contains("hue") || name.contains("wiz"))
            return ClassSmartBulb;
        if (name.contains("flood") || name.contains("wall") || name.contains("batten"))
            return ClassLedFlood;
        if (colourHeads >= 3)
            return ClassLedBarPixel;
        if (name.contains("bar"))
            return ClassLedBar;
        return ClassLedPar;
    default:
        break;
    }
    if (rf.pan.isEmpty() == false && rf.tilt.isEmpty() == false)
        return ClassMoverSpot;
    if (rf.hasColorMix)
        return colourHeads >= 3 ? ClassLedBarPixel : ClassLedPar;
    if (rf.heads.isEmpty() == false && rf.hasColorMix == false && rf.hasMasterDimmer)
        return ClassTungsten;
    return ClassUnknown;
}

RoleMask Rig::secondaryRoles(const RigFixture &rf)
{
    RoleMask m = 0;
    switch (rf.model)
    {
    case ModelHeroSpot: m |= roleBit(RoleFocus); break;
    case ModelMH110: m |= roleBit(RoleAir); break;
    case ModelNerveStrobe: m |= roleBit(RoleBlinder) | roleBit(RolePixel); break;
    case ModelTyphoon: m |= roleBit(RoleBlinder); break;
    case ModelCameoPar64: m |= roleBit(RoleWarm); break;
    case ModelCLS9: m |= roleBit(RoleFocus); break;
    default: break;
    }
    if (rf.model == ModelGeneric)
    {
        if (rf.fixtureClass == ClassMoverSpot || rf.fixtureClass == ClassMoverHybrid)
            m |= roleBit(RoleFocus);
        if (rf.fixtureClass == ClassStrobe)
        {
            if (rf.whiteBarDimmer.isEmpty() == false)
                m |= roleBit(RoleBlinder);
            int colourHeads = 0;
            for (const RigHead &h : rf.heads)
                if (h.hasColor()) colourHeads++;
            if (colourHeads >= 3)
                m |= roleBit(RolePixel);
        }
    }
    return m;
}

int Rig::autoRole(const RigFixture &rf, int layoutLevel)
{
    const bool pos = layoutLevel >= LayoutL1;
    const double y = rf.emitter.pos.y;
    switch (rf.model)
    {
    case ModelMH100: return RoleAir;
    case ModelHeroSpot: return RoleAir;
    case ModelMH110: return pos && y < 0 ? RoleBack : RoleWash;
    case ModelNerveStrobe: return RoleStrobe;
    case ModelShowBar: return RolePixel;
    case ModelCLS9: return RoleBack;
    case ModelCameoPar64: return rf.mounting == MountFloorUp ? RoleAmbient : RoleWash;
    case ModelTyphoon: return RoleWash; // RGBWA+UV: far too bright and colourful for warm white only
    case ModelLixada: return RoleAmbient;
    case ModelDerby: return RoleFx;
    case ModelAF150: return RoleAtmos;
    default: break;
    }
    switch (rf.fixtureClass)
    {
    case ClassMoverBeam:
    case ClassMoverSpot:
    case ClassMoverHybrid:
        return RoleAir;
    case ClassMoverWash:
        return pos && y < 0 ? RoleBack : RoleWash;
    case ClassLedPar:
    case ClassLedFlood:
        if (rf.mounting == MountFloorUp)
            return RoleAmbient;
        if (pos && y < 0)
            return RoleBack;
        return rf.fixtureClass == ClassLedFlood ? RoleAmbient : RoleWash;
    case ClassLedBar:
        return pos && y < 0.5 ? RoleBack : RolePixel;
    case ClassLedBarPixel:
        return RolePixel;
    case ClassSmartBulb:
        return RoleAmbient;
    case ClassTungsten:
        return RoleWarm;
    case ClassBlinder:
        return RoleBlinder;
    case ClassStrobe:
        return RoleStrobe;
    case ClassHazer:
    case ClassFogger:
        return RoleAtmos;
    case ClassEffect:
        return RoleFx;
    default:
        return RoleWash;
    }
}

/*****************************************************************************
 * Channel classification and policy (Section 24.2)
 *****************************************************************************/

static bool capNameContains(const QLCCapability *cap, const QStringList &needles)
{
    const QString n = cap->name().toLower();
    for (const QString &s : needles)
    {
        if (n.contains(s))
            return true;
    }
    return false;
}

/** Value of the "no function / off / inactive" range of a control channel. */
static int inactiveValue(const QLCChannel *ch)
{
    if (ch == NULL)
        return 0;
    const QStringList needles = QStringList() << "no function" << "no func" << "nothing"
                                              << "none" << "off" << "inactive" << "dmx"
                                              << "manual" << "standard" << "normal"
                                              << "blackout" << "all leds off" << "open";
    for (QLCCapability *cap : ch->capabilities())
    {
        const QString n = cap->name().trimmed().toLower();
        if (n == "no" || n.startsWith("no "))
            return cap->min();
        if (capNameContains(cap, needles))
            return cap->min();
    }
    const QList<QLCCapability *> caps = ch->capabilities();
    return caps.isEmpty() ? 0 : caps.first()->min();
}

static int fastestSpeedValue(const QLCChannel *ch)
{
    if (ch == NULL)
        return 0;
    switch (ch->preset())
    {
    case QLCChannel::SpeedPanSlowFast:
    case QLCChannel::SpeedTiltSlowFast:
    case QLCChannel::SpeedPanTiltSlowFast:
        return 255;
    case QLCChannel::SpeedPanFastSlow:
    case QLCChannel::SpeedTiltFastSlow:
    case QLCChannel::SpeedPanTiltFastSlow:
        return 0;
    default:
        break;
    }
    for (QLCCapability *cap : ch->capabilities())
    {
        const QString n = cap->name().toLower();
        if (n.contains("slow to fast") || n.contains("slow-fast") || n.contains("slow - fast"))
            return cap->max();
        if (n.contains("fast to slow") || n.contains("fast-slow") || n.contains("fast - slow")
                || n.contains("max speed") || n.contains("fastest"))
            return cap->min();
    }
    return 0;
}

static bool isProgramChannel(const QLCChannel *ch)
{
    const QString n = ch->name().toLower();
    if (n.contains("program") || n.contains("auto") || n.contains("sound")
            || n.contains("music") || n.contains("pattern") || n.contains("show")
            || n.contains("macro") || n.contains("mode") || n.contains("function")
            || n.contains("control") || n.contains("special") || n.contains("reset"))
        return true;
    for (QLCCapability *cap : ch->capabilities())
    {
        const QString c = cap->name().toLower();
        if (c.contains("sound") || c.contains("auto") || c.contains("program")
                || c.contains("reset") || c.contains("music"))
            return true;
    }
    return false;
}

static LightColor lightColorFromQColor(const QColor &c, const QString &name)
{
    const QString n = name.toLower();
    if (n.contains("uv") || n.contains("black light"))
        return LightColor::uvColor();
    if (c.saturationF() < 0.15)
    {
        int k = 6500;
        if (n.contains("warm") || n.contains("3200") || n.contains("cto")) k = 3200;
        else if (n.contains("5600")) k = 5600;
        return LightColor::white(k);
    }
    double h = c.hsvHueF() * 360.0;
    if (h < 0) h = 0;
    return LightColor(h, c.hsvSaturationF());
}

void Rig::classifyChannels(RigFixture &rf)
{
    Fixture *fx = rf.fixture;
    QLCFixtureMode *mode = fx->fixtureMode();
    const bool smokeFixture = fx->type() == QLCFixtureDef::Smoke || fx->type() == QLCFixtureDef::Hazer;

    int headCount = qMax(1, fx->heads());
    for (int h = 0; h < headCount; h++)
    {
        RigHead head;
        head.index = h;
        rf.heads.append(head);
    }

    for (quint32 i = 0; i < fx->channels(); i++)
    {
        const QLCChannel *ch = fx->channel(i);
        if (ch == NULL)
            continue;
        int hi = mode != NULL ? mode->headForChannel(i) : -1;
        RigHead *head = (hi >= 0 && hi < rf.heads.size()) ? &rf.heads[hi] : NULL;
        const QString name = ch->name().toLower();
        const bool fine = ch->controlByte() == QLCChannel::LSB;

        if (name.contains("white bar") || name.contains("whitebar"))
        {
            if (name.contains("pulse") || name.contains("constant"))
                rf.whiteBarPulse << i;
            else if (name.contains("strobe") || name.contains("shutter"))
                rf.whiteBarStrobe << i;
            else
                rf.whiteBarDimmer << i;
            continue;
        }
        if (name.contains("dimmer curve") || name.contains("dimming curve")
                || name.contains("dimmer mode"))
        {
            rf.dimmerCurve << i;
            continue;
        }

        switch (ch->group())
        {
        case QLCChannel::Pan:
            (fine ? rf.panFine : rf.pan) << i;
            continue;
        case QLCChannel::Tilt:
            (fine ? rf.tiltFine : rf.tilt) << i;
            continue;
        case QLCChannel::Speed:
            if (rf.isMover || fx->type() == QLCFixtureDef::MovingHead
                    || fx->type() == QLCFixtureDef::Scanner
                    || name.contains("pan") || name.contains("tilt") || name.contains("mov"))
                rf.fixed << qMakePair(i, fastestSpeedValue(ch));
            else if (name.contains("motor") || name.contains("rotation"))
                rf.motor << i;
            else
                rf.fixed << qMakePair(i, inactiveValue(ch));
            continue;
        case QLCChannel::Maintenance:
            rf.fixed << qMakePair(i, inactiveValue(ch));
            continue;
        default:
            break;
        }

        switch (ch->preset())
        {
        case QLCChannel::ColorWheel:
        case QLCChannel::ColorWheelFine:
        case QLCChannel::ColorMacro:
            rf.colorWheel << i;
            continue;
        case QLCChannel::GoboWheel:
        case QLCChannel::GoboWheelFine:
        case QLCChannel::GoboIndex:
        case QLCChannel::GoboIndexFine:
            (rf.gobo1.isEmpty() ? rf.gobo1 : rf.gobo2) << i;
            continue;
        case QLCChannel::PrismRotationSlowFast:
        case QLCChannel::PrismRotationFastSlow:
            rf.prismRotation << i;
            continue;
        case QLCChannel::ShutterStrobeSlowFast:
        case QLCChannel::ShutterStrobeFastSlow:
            rf.strobe << i;
            continue;
        case QLCChannel::BeamZoomSmallBig:
        case QLCChannel::BeamZoomBigSmall:
        case QLCChannel::BeamZoomFine:
            rf.zoom << i;
            continue;
        case QLCChannel::BeamFocusNearFar:
        case QLCChannel::BeamFocusFarNear:
        case QLCChannel::BeamFocusFine:
            rf.focus << i;
            continue;
        default:
            break;
        }

        auto colour = [&](QLCChannel::PrimaryColour c) -> bool
        {
            RigHead *hd = head;
            if (hd == NULL && rf.heads.isEmpty() == false)
                hd = &rf.heads[0];
            if (hd == NULL)
                return false;
            switch (c)
            {
            case QLCChannel::Red: hd->red << i; break;
            case QLCChannel::Green: hd->green << i; break;
            case QLCChannel::Blue: hd->blue << i; break;
            case QLCChannel::Cyan: hd->cyan << i; break;
            case QLCChannel::Magenta: hd->magenta << i; break;
            case QLCChannel::Yellow: hd->yellow << i; break;
            case QLCChannel::White: hd->white << i; rf.hasWhite = true; break;
            case QLCChannel::Amber: hd->amber << i; rf.hasAmber = true; break;
            case QLCChannel::UV: hd->uv << i; rf.hasUv = true; break;
            default: return false;
            }
            return true;
        };

        switch (ch->group())
        {
        case QLCChannel::Colour:
            if (ch->colour() == QLCChannel::NoColour || colour(ch->colour()) == false)
            {
                if (name.contains("cto") || name.contains("ct ") || name.contains("temperature")
                        || name.contains("white"))
                    rf.fixed << qMakePair(i, inactiveValue(ch));
                else
                    rf.colorWheel << i;
            }
            continue;
        case QLCChannel::Gobo:
        {
            bool rotation = name.contains("rotation") || name.contains("rotate") || name.contains("spin");
            for (QLCCapability *cap : ch->capabilities())
            {
                if (cap->preset() == QLCCapability::RotationStop
                        || cap->preset() == QLCCapability::RotationClockwiseSlowToFast
                        || cap->preset() == QLCCapability::RotationClockwiseFastToSlow
                        || cap->preset() == QLCCapability::RotationCounterClockwiseSlowToFast
                        || cap->preset() == QLCCapability::RotationCounterClockwiseFastToSlow)
                    rotation = true;
            }
            // a wheel that can also scroll through its pictures is still a wheel
            int pictures = 0;
            for (QLCCapability *cap : ch->capabilities())
                pictures += cap->preset() == QLCCapability::GoboMacro ? 1 : 0;
            if (pictures >= 2)
                rotation = false;
            if (rotation)
                rf.goboRotation << i;
            else
                (rf.gobo1.isEmpty() ? rf.gobo1 : rf.gobo2) << i;
            continue;
        }
        case QLCChannel::Prism:
            if (name.contains("rotation") || name.contains("rotate"))
                rf.prismRotation << i;
            else
                rf.prism << i;
            continue;
        case QLCChannel::Shutter:
        {
            bool isStrobe = name.contains("strobe");
            for (QLCCapability *cap : ch->capabilities())
            {
                if (cap->preset() == QLCCapability::StrobeSlowToFast
                        || cap->preset() == QLCCapability::StrobeFastToSlow
                        || cap->preset() == QLCCapability::StrobeFrequency
                        || cap->preset() == QLCCapability::StrobeFreqRange)
                    isStrobe = true;
            }
            if (name.contains("iris"))
                rf.focus << i;
            else
                (isStrobe ? rf.strobe : rf.shutter) << i;
            continue;
        }
        case QLCChannel::Beam:
            if (name.contains("zoom"))
                rf.zoom << i;
            else if (name.contains("focus") || name.contains("iris"))
                rf.focus << i;
            else
                rf.fixed << qMakePair(i, inactiveValue(ch));
            continue;
        case QLCChannel::Effect:
            if (smokeFixture || name.contains("smoke") || name.contains("fog") || name.contains("pump"))
            {
                rf.smoke << i;
                continue;
            }
            if (name.contains("motor") || (name.contains("rotation") && isProgramChannel(ch) == false)
                    || name.contains("index"))
                rf.motor << i;
            else
                rf.fixed << qMakePair(i, inactiveValue(ch));
            continue;
        case QLCChannel::Intensity:
        {
            if (ch->colour() != QLCChannel::NoColour)
            {
                colour(ch->colour());
                continue;
            }
            if (smokeFixture)
            {
                rf.smoke << i;
                continue;
            }
            bool lamp = false;
            for (QLCCapability *cap : ch->capabilities())
            {
                if (cap->preset() == QLCCapability::LampOn || cap->preset() == QLCCapability::LampOff)
                    lamp = true;
            }
            if (lamp)
            {
                (head != NULL ? head->lamp : rf.lamp) << i;
                continue;
            }
            if (head != NULL && headCount > 1)
            {
                (fine ? head->dimmerFine : head->dimmer) << i;
                head->hasDimmer = true;
            }
            else
            {
                (fine ? rf.dimmerFine : rf.dimmer) << i;
                rf.hasMasterDimmer = true;
            }
            continue;
        }
        case QLCChannel::Nothing:
            continue;
        default:
            if (isProgramChannel(ch))
                rf.fixed << qMakePair(i, inactiveValue(ch));
            continue;
        }
    }

    for (const RigHead &h : rf.heads)
    {
        if (h.hasColor())
            rf.hasColorMix = true;
    }

    // colour macro channels on fixtures with direct colour channels stay
    // in their inactive range (24.2 rule 3)
    if (rf.hasColorMix && rf.colorWheel.isEmpty() == false)
    {
        for (quint32 c : rf.colorWheel)
            rf.fixed << qMakePair(c, inactiveValue(fx->channel(c)));
        rf.colorWheel.clear();
    }

    // colour wheel slots
    for (quint32 c : rf.colorWheel)
    {
        const QLCChannel *ch = fx->channel(c);
        if (ch == NULL || ch->controlByte() == QLCChannel::LSB)
            continue;
        rf.wheelOffValue = inactiveValue(ch);
        for (QLCCapability *cap : ch->capabilities())
        {
            const QString n = cap->name().toLower();
            if (n.contains("rotat") || n.contains("rainbow") || n.contains("auto")
                    || n.contains("scroll") || n.contains("random") || n.contains("sound"))
                continue;
            const bool combo = n.contains("/") || n.contains("+") || n.contains("&")
                    || n.contains(" and ") || n.contains("half");
            if (combo && rf.fixtureClass != ClassEffect && rf.model != ModelDerby)
                continue;
            const QColor qc = LiveMusic::LiveMusicEngine::colorFromCapability(ch, cap);
            if (qc.isValid() == false)
                continue;
            rf.wheelSlots << WheelSlot(cap->middle(), lightColorFromQColor(qc, n), cap->name());
        }
        break; // one wheel is enough
    }

    // gobo slots
    auto goboSlots = [fx](const QList<quint32> &chs, QList<GoboSlot> &slotList, int &openValue, bool rotating)
    {
        for (quint32 c : chs)
        {
            const QLCChannel *ch = fx->channel(c);
            if (ch == NULL || ch->controlByte() == QLCChannel::LSB)
                continue;
            int idx = 0;
            for (QLCCapability *cap : ch->capabilities())
            {
                const QString n = cap->name().toLower();
                if (n.contains("shake") || n.contains("rotat") || n.contains("scroll")
                        || n.contains("auto") || n.contains("rainbow"))
                    continue;
                if (n.contains("open") || n.contains("no gobo") || n == "white")
                {
                    openValue = cap->middle();
                    continue;
                }
                int cat = GoboGeometric;
                if (rotating)
                    cat = GoboRotating;
                else if (n.contains("break") || n.contains("leaf") || n.contains("cloud")
                         || n.contains("flame") || n.contains("water") || n.contains("noise")
                         || n.contains("texture") || n.contains("fire"))
                    cat = GoboBreakup;
                else if (n.contains("dot") || n.contains("line") || n.contains("star")
                         || n.contains("circle") || n.contains("triangle") || n.contains("square")
                         || n.contains("ring") || n.contains("spiral"))
                    cat = GoboGeometric;
                else
                    cat = (idx % 2) == 0 ? GoboBreakup : GoboGeometric;
                slotList << GoboSlot(cap->middle(), cat);
                idx++;
            }
            break;
        }
    };
    goboSlots(rf.gobo1, rf.gobo1Slots, rf.gobo1Open, false);
    goboSlots(rf.gobo2, rf.gobo2Slots, rf.gobo2Open, rf.goboRotation.isEmpty() == false);

    // prism values
    for (quint32 c : rf.prism)
    {
        const QLCChannel *ch = fx->channel(c);
        if (ch == NULL)
            continue;
        rf.prismOff = inactiveValue(ch);
        for (QLCCapability *cap : ch->capabilities())
        {
            const QString n = cap->name().toLower();
            if ((n.contains("prism") || n.contains("on") || n.contains("facet"))
                    && n.contains("off") == false && n.contains("rotat") == false
                    && n.contains("no ") == false)
            {
                rf.prismOn = cap->middle();
                break;
            }
        }
        if (rf.prismOn < 0)
            rf.prismOn = 128;
        break;
    }

    if (rf.pan.isEmpty() == false && rf.tilt.isEmpty() == false)
        rf.isMover = true;
    rf.noDimmerChannel = rf.hasMasterDimmer == false;
    for (const RigHead &h : rf.heads)
    {
        if (h.hasDimmer)
            rf.noDimmerChannel = false;
    }
    int colourHeads = 0;
    for (const RigHead &h : rf.heads)
        if (h.hasColor()) colourHeads++;
    rf.isPixel = colourHeads >= 3;
}

void Rig::applyModelPolicy(RigFixture &rf)
{
    Fixture *fx = rf.fixture;
    auto setFixed = [&rf](quint32 ch, int value)
    {
        for (int i = 0; i < rf.fixed.size(); i++)
        {
            if (rf.fixed.at(i).first == ch)
            {
                rf.fixed[i].second = value;
                return;
            }
        }
        rf.fixed << qMakePair(ch, value);
    };
    auto byName = [fx](const QString &needle) -> int
    {
        for (quint32 i = 0; i < fx->channels(); i++)
        {
            const QLCChannel *ch = fx->channel(i);
            if (ch != NULL && ch->name().toLower().contains(needle))
                return int(i);
        }
        return -1;
    };

    switch (rf.model)
    {
    case ModelMH100:
    case ModelMH110:
    {
        // 5 = 0 (fastest), 13 = 0 (open/no function)
        const int sp = byName("speed");
        if (sp >= 0) setFixed(quint32(sp), 0);
        rf.moveSpeedDegPerSec = 330;
        rf.latencyMs = 20;
        break;
    }
    case ModelHeroSpot:
    {
        const int sp = byName("speed");
        // manual, 16 channel mode: "fast (0) to slow (255)"
        if (sp >= 0) setFixed(quint32(sp), 0);
        rf.shutter.clear();
        const int sh = byName("shutter");
        if (sh >= 0)
        {
            rf.shutter << quint32(sh);
            rf.strobe.removeAll(quint32(sh));
        }
        // 24.8 slot values
        rf.wheelSlots.clear();
        rf.wheelSlots << WheelSlot(2, LightColor::white(6500), "White")
                      << WheelSlot(18, LightColor(0, 1.0), "Red")
                      << WheelSlot(36, LightColor(25, 1.0), "Orange")
                      << WheelSlot(54, LightColor(120, 1.0), "Green")
                      << WheelSlot(72, LightColor(230, 1.0), "Blue")
                      << WheelSlot(90, LightColor(55, 1.0), "Yellow")
                      << WheelSlot(108, LightColor(195, 0.6), "Light Blue")
                      << WheelSlot(126, LightColor(275, 1.0), "Violet");
        rf.wheelOffValue = 135; // Open
        rf.gobo1Slots.clear();
        rf.gobo2Slots.clear();
        rf.gobo1Open = 2;
        rf.gobo2Open = 3;
        // what the pictures really show
        rf.gobo1Slots << GoboSlot(13, GoboGeometric, GoboSurface | GoboEdgy)                // swirl of dashes
                      << GoboSlot(29, GoboBreakup, GoboSurface | GoboSoft | GoboFlames)     // flames
                      << GoboSlot(45, GoboGeometric, GoboSurface | GoboAir | GoboEdgy)      // star with sharp rays
                      << GoboSlot(61, GoboBreakup, GoboSurface | GoboAir | GoboSoft)        // bubbles
                      << GoboSlot(77, GoboGeometric, GoboSurface | GoboEdgy)                // twisted pentagons
                      << GoboSlot(93, GoboBreakup, GoboSurface | GoboSoft)                  // flower
                      << GoboSlot(109, GoboGeometric, GoboAir | GoboEdgy)                   // fine rays
                      << GoboSlot(125, GoboGeometric, GoboSurface | GoboAir | GoboEdgy);    // triangle
        rf.gobo2Slots << GoboSlot(18, GoboRotating, GoboAir | GoboEdgy)                     // three dots: three beams
                      << GoboSlot(39, GoboRotating, GoboAir | GoboSurface | GoboSoft)       // ring of dots
                      << GoboSlot(60, GoboRotating, GoboAir | GoboSurface | GoboSoft)       // propeller
                      << GoboSlot(81, GoboRotating, GoboSurface | GoboSoft | GoboEdgy)      // star
                      << GoboSlot(102, GoboRotating, GoboSurface | GoboAir | GoboEdgy)      // three arcs of lines
                      << GoboSlot(123, GoboRotating, GoboAir | GoboSurface | GoboEdgy);     // triangle
        rf.prismOff = 3;
        rf.prismOn = 70;
        rf.moveSpeedDegPerSec = 300;
        rf.latencyMs = 25;
        rf.beamDeg = 15;
        break;
    }
    case ModelNerveStrobe:
        rf.latencyMs = 5;
        rf.beamDeg = 120;
        break;
    case ModelShowBar:
        rf.beamDeg = 23;
        rf.noDimmerChannel = true;
        break;
    case ModelCLS9:
        rf.beamDeg = 12;
        break;
    case ModelCameoPar64:
        rf.beamDeg = 25;
        break;
    case ModelTyphoon:
        rf.beamDeg = 15;
        break;
    case ModelLixada:
        rf.visualWeight = 0.15;
        break;
    case ModelDerby:
    {
        rf.wheelSlots.clear();
        struct M { int v; double h; double s; bool white; const char *n; };
        const M macros[] = {
            { 13, 0, 1, false, "Red" }, { 28, 120, 1, false, "Green" }, { 43, 235, 1, false, "Blue" },
            { 58, 0, 0, true, "White" }, { 73, 55, 1, false, "R+G" }, { 88, 300, 1, false, "R+B" },
            { 103, 0, 0.5, false, "R+W" }, { 118, 185, 1, false, "G+B" }, { 133, 120, 0.5, false, "G+W" },
            { 148, 230, 0.45, false, "B+W" }, { 163, 0, 0.0, true, "RGB" }
        };
        for (const M &m : macros)
            rf.wheelSlots << WheelSlot(m.v, m.white ? LightColor::white(6500) : LightColor(m.h, m.s), m.n);
        rf.wheelOffValue = 0;
        rf.visualWeight = 0.5;
        break;
    }
    case ModelAF150:
        rf.latencyMs = 1000;
        break;
    default:
        break;
    }
}

/*****************************************************************************
 * Spatial model (Section 8.3)
 *****************************************************************************/

void Rig::buildSpatial(Doc *doc, const QList<LayoutInput> &layout, const RoomInput &room)
{
    QHash<quint32, LayoutInput> lay;
    for (const LayoutInput &l : layout)
        lay.insert(l.fixtureId, l);

    MonitorProperties *monitor = doc != NULL ? doc->monitorProperties() : NULL;

    // the picture is built around the middle of the front edge of the stage,
    // that is where the audience stands. The booth has a place of its own
    if (room.valid)
    {
        m_originX = room.stageWidth / 2.0;
        m_sign = room.audienceSign >= 0 ? 1.0 : -1.0;
        m_originY = m_sign > 0 ? room.stageDepth : 0.0;
        m_stageWidth = room.stageWidth;
        m_stageDepth = room.stageDepth;
        m_eyeLow = room.eyeLow;
        m_eyeHigh = room.eyeHigh;
    }

    int withPos = 0;
    int withHeight = 0;
    int movers = 0;
    int calibratedMovers = 0;
    for (RigFixture &rf : m_fixtures)
    {
        const LayoutInput li = lay.value(rf.id);
        bool has = false;
        Vec3 world;
        if (li.hasPosition)
        {
            world = Vec3(li.x, li.y, li.z);
            has = true;
            rf.yaw = li.yaw;
            rf.pitch = li.pitch;
            if (li.hasHeight)
                withHeight++;
            if (li.beamDeg > 0)
                rf.beamDeg = li.beamDeg;
        }
        else if (monitor != NULL && monitor->containsItem(rf.id, 0, 0))
        {
            const QVector3D p = monitor->fixturePosition(rf.id, 0, 0);
            const double minX = room.valid ? room.minX : 0.0;
            const double maxY = room.valid ? room.maxY : 0.0;
            world = Vec3(p.x() / 1000.0 + minX, maxY - p.y() / 1000.0, rf.isMover ? 2.5 : 1.2);
            rf.yaw = -monitor->fixtureRotation(rf.id, 0, 0).y();
            has = true;
        }
        if (li.calibrated)
        {
            rf.calibrated = true;
            rf.panK = li.panK;
            rf.panT = li.panT;
            rf.tiltK = li.tiltK;
            rf.tiltT = li.tiltT;
            world = Vec3(li.x, li.y, li.z);
            has = true;
        }
        if (rf.isMover)
        {
            movers++;
            if (rf.calibrated)
                calibratedMovers++;
        }
        rf.placed = has;
        if (has)
        {
            withPos++;
            rf.worldPos = world;
            rf.emitter.pos = toConcept(world);
        }
        // mounting from pitch / height
        if (rf.pitch > 45.0 && rf.emitter.pos.z < 1.0)
            rf.mounting = MountFloorUp;
        else if (rf.pitch < -45.0 || rf.emitter.pos.z > 2.6)
            rf.mounting = MountHanging;
        else
            rf.mounting = MountStanding;
    }

    if (withPos == 0)
        m_layoutLevel = LayoutL0;
    else if (withHeight == 0)
        m_layoutLevel = LayoutL1;
    else if (movers > 0 && calibratedMovers == movers)
        m_layoutLevel = LayoutL3;
    else
        m_layoutLevel = LayoutL2;

    // L0: pseudo positions evenly along x, ordered by fixture id
    if (m_layoutLevel == LayoutL0)
    {
        const int n = m_fixtures.size();
        for (int i = 0; i < n; i++)
        {
            RigFixture &rf = m_fixtures[i];
            const double t = n > 1 ? double(i) / (n - 1) : 0.5;
            rf.emitter.pos = Vec3((t - 0.5) * 6.0, 0.0, rf.isMover ? 2.5 : 1.2);
        }
    }
    else if (withPos < m_fixtures.size())
    {
        // fixtures without position: park them behind the DJ, spread on x
        int k = 0;
        for (RigFixture &rf : m_fixtures)
        {
            if (lay.value(rf.id).hasPosition || rf.calibrated
                    || (monitor != NULL && monitor->containsItem(rf.id, 0, 0)))
                continue;
            rf.emitter.pos = Vec3((k % 2 == 0 ? -1.0 : 1.0) * (0.5 + 0.5 * (k / 2)), -0.5, 1.5);
            k++;
        }
    }

    // L1: heights from the role (20.3) when only 2D positions exist
    if (m_layoutLevel <= LayoutL1)
    {
        for (RigFixture &rf : m_fixtures)
        {
            if (rf.isMover) rf.emitter.pos.z = 2.6;
            else if (rf.role == RoleAmbient || rf.role == RoleWash) rf.emitter.pos.z = 0.6;
            else rf.emitter.pos.z = 1.6;
        }
    }

    // room bounds (concept)
    Vec3 mn(1e9, 1e9, 1e9), mx(-1e9, -1e9, -1e9);
    for (const RigFixture &rf : m_fixtures)
    {
        const Vec3 &p = rf.emitter.pos;
        mn = Vec3(qMin(mn.x, p.x), qMin(mn.y, p.y), qMin(mn.z, p.z));
        mx = Vec3(qMax(mx.x, p.x), qMax(mx.y, p.y), qMax(mx.z, p.z));
    }
    if (m_fixtures.isEmpty())
    {
        mn = Vec3(-3, -1, 0);
        mx = Vec3(3, 4, 3);
    }
    if (room.valid)
    {
        const Vec3 a = toConcept(Vec3(room.minX, room.minY, room.minZ));
        const Vec3 b = toConcept(Vec3(room.maxX, room.maxY, room.maxZ));
        m_roomMin = Vec3(qMin(a.x, b.x), qMin(a.y, b.y), qMin(a.z, b.z));
        m_roomMax = Vec3(qMax(a.x, b.x), qMax(a.y, b.y), qMax(a.z, b.z));
    }
    else
    {
        m_roomMin = Vec3(mn.x - 1, mn.y - 1, 0);
        m_roomMax = Vec3(mx.x + 1, qMax(mx.y + 4.0, 4.0), qMax(mx.z + 0.5, 3.0));
    }
    m_floorCenter = Vec3(0.0, qMax(1.5, (qMax(m_roomMax.y, 2.0)) * 0.45), 0.0);
    m_booth = Vec3();
    if (room.valid && room.djX > -1e8 && room.djY > -1e8)
    {
        m_booth = toConcept(Vec3(room.djX, room.djY, 0.0));
        // next to the stage it stands on the floor of the room
        const bool onStage = qAbs(m_booth.x) <= m_stageWidth / 2.0 + 0.3 && m_booth.y <= 0.3
                && m_booth.y >= -m_stageDepth - 0.3;
        m_booth.z = onStage ? 0.0 : qMin(0.0, m_roomMin.z);
    }
    m_djPoint = m_booth + Vec3(0.0, -0.85, 1.7);     // a table 0.7 m deep in front of the DJ

    // head positions (bars / segments) along the fixture's local x axis
    for (RigFixture &rf : m_fixtures)
    {
        const int hc = rf.heads.size();
        // bars are about a metre long when their definition does not tell
        double width = hc >= 8 ? 1.0 : 0.3, height = 0.0;
        rf.headColumns = qMax(1, hc);
        rf.headRows = 1;
        QLCFixtureMode *mode = rf.fixture != NULL ? rf.fixture->fixtureMode() : NULL;
        if (mode != NULL && mode->physical().width() > 0)
            width = mode->physical().width() / 1000.0;
        if (mode != NULL)
        {
            // panels: the heads run line by line from the top left
            const QSize cells = mode->physical().layoutSize();
            int rows = cells.height();
            // older definitions of the NerveStrobe name one of its two lines only
            if (rf.model == ModelNerveStrobe && rows == 1 && cells.width() > 1 && hc == 2 * cells.width())
                rows = 2;
            if (rows > 1 && cells.width() > 1 && cells.width() * rows == hc)
            {
                rf.headColumns = cells.width();
                rf.headRows = rows;
                height = mode->physical().height() > 0 ? mode->physical().height() / 1000.0
                                                       : width * rows / cells.width();
            }
        }
        rf.width = width;
        rf.height = height;
        const double yawRad = qDegreesToRadians(rf.yaw);
        for (int h = 0; h < hc; h++)
        {
            double lx = hc > 1 ? ((h % rf.headColumns + 0.5) / rf.headColumns - 0.5) * width : 0.0;
            const double lz = height * (0.5 - (h / rf.headColumns + 0.5) / rf.headRows);
            // segment order of fixtures mounted backwards follows the layout
            // (world direction), so rotate by the fixture yaw
            const double rx = lx * std::cos(yawRad);
            const double ry = lx * std::sin(yawRad) * m_sign;
            rf.heads[h].emitter.pos = Vec3(rf.emitter.pos.x + rx, rf.emitter.pos.y + ry,
                                           rf.emitter.pos.z + lz);
        }
    }

    // derived attributes
    double maxAbsX = 0.5, minY = 1e9, maxY = -1e9, minZ = 1e9, maxZ = -1e9;
    auto collect = [&](const Emitter &e)
    {
        maxAbsX = qMax(maxAbsX, qAbs(e.pos.x));
        minY = qMin(minY, e.pos.y);
        maxY = qMax(maxY, e.pos.y);
        minZ = qMin(minZ, e.pos.z);
        maxZ = qMax(maxZ, e.pos.z);
    };
    for (const RigFixture &rf : m_fixtures)
    {
        collect(rf.emitter);
        for (const RigHead &h : rf.heads)
            collect(h.emitter);
    }
    const double spanY = qMax(0.5, maxY - minY);
    const double spanZ = qMax(0.5, maxZ - minZ);
    double maxR = 0.5;
    auto derive = [&](Emitter &e)
    {
        e.xn = qBound(-1.0, e.pos.x / maxAbsX, 1.0);
        e.yn = clamp01((e.pos.y - minY) / spanY);
        e.zn = clamp01((e.pos.z - minZ) / spanZ);
        const double dx = e.pos.x - m_djPoint.x;
        const double dy = e.pos.y - m_djPoint.y;
        e.azimuth = std::atan2(dx, dy);
        e.radiusDj = std::sqrt(dx * dx + dy * dy);
        maxR = qMax(maxR, e.radiusDj);
        e.heightLayer = e.pos.z < 1.0 ? HeightLow : (e.pos.z <= 2.5 ? HeightMid : HeightHigh);
        e.side = e.pos.x < -0.5 ? -1 : (e.pos.x > 0.5 ? 1 : 0);
        e.checker = (int(std::floor(e.pos.x / 0.6)) + int(std::floor(e.pos.y / 0.6))) & 1;
    };
    for (RigFixture &rf : m_fixtures)
    {
        derive(rf.emitter);
        for (RigHead &h : rf.heads)
            derive(h.emitter);
    }
    m_extent = maxR;

    // order (L0 fallback and chases): by x then y
    QList<QPair<double, int> > ord;
    for (int i = 0; i < m_fixtures.size(); i++)
        ord << qMakePair(m_fixtures.at(i).emitter.pos.x * 100.0 + m_fixtures.at(i).emitter.pos.y, i);
    std::sort(ord.begin(), ord.end());
    for (int k = 0; k < ord.size(); k++)
    {
        RigFixture &rf = m_fixtures[ord.at(k).second];
        rf.emitter.order = ord.size() > 1 ? double(k) / (ord.size() - 1) : 0.5;
        const int hc = rf.heads.size();
        for (int h = 0; h < hc; h++)
        {
            const double step = ord.size() > 1 ? 1.0 / (ord.size() - 1) : 0.0;
            rf.heads[h].emitter.order = rf.emitter.order + (hc > 1 ? ((h + 0.5) / hc - 0.5) * step : 0.0);
        }
    }

    // mirror partners (same model, mirrored about x = 0) and clusters
    for (int i = 0; i < m_fixtures.size(); i++)
    {
        RigFixture &a = m_fixtures[i];
        a.mirrorPartner = 0;
        for (int j = 0; j < m_fixtures.size(); j++)
        {
            if (i == j)
                continue;
            const RigFixture &b = m_fixtures.at(j);
            if (a.modelName != b.modelName || a.manufacturer != b.manufacturer)
                continue;
            if (qAbs(a.emitter.pos.x + b.emitter.pos.x) <= 0.5
                    && qAbs(a.emitter.pos.y - b.emitter.pos.y) <= 0.5
                    && a.emitter.pos.x * b.emitter.pos.x < 0)
            {
                a.mirrorPartner = b.id;
                break;
            }
        }
    }
    QVector<int> parent(m_fixtures.size());
    for (int i = 0; i < parent.size(); i++)
        parent[i] = i;
    std::function<int(int)> find = [&](int x) { return parent[x] == x ? x : (parent[x] = find(parent[x])); };
    for (int i = 0; i < m_fixtures.size(); i++)
        for (int j = i + 1; j < m_fixtures.size(); j++)
            if ((m_fixtures.at(i).emitter.pos - m_fixtures.at(j).emitter.pos).length() <= 1.0)
                parent[find(i)] = find(j);
    for (int i = 0; i < m_fixtures.size(); i++)
        m_fixtures[i].cluster = find(i);
}

/*****************************************************************************
 * Roles for this rig
 *****************************************************************************/

void Rig::balanceRoles(const QHash<quint32, int> &fixedRoles)
{
    // no colour washes at all: the lights meant for the room glow take over
    bool colour = false;
    for (const RigFixture &rf : m_fixtures)
        colour = colour || rf.role == RoleWash || rf.role == RoleBack;
    for (RigFixture &rf : m_fixtures)
    {
        if (colour || rf.role != RoleAmbient || rf.isMover || rf.isSmartBulb || rf.hasColorMix == false
                || fixedRoles.value(rf.id, RoleAuto) >= 0)
            continue;
        rf.roles = (rf.roles & ~roleBit(RoleAmbient)) | roleBit(RoleWash);
        rf.role = RoleWash;
    }

    // Colour washes carry the show. When a rig has only one kind of them, all
    // would do the same thing at the same time: split them into WASH and BACK,
    // which play different colours and different parts of the rhythm.
    QList<int> pool;
    bool hasWash = false, hasBack = false;
    for (int i = 0; i < m_fixtures.size(); i++)
    {
        const RigFixture &rf = m_fixtures.at(i);
        const bool automatic = fixedRoles.value(rf.id, RoleAuto) < 0;
        if (automatic && rf.isMover == false && rf.hasColorMix
                && (rf.role == RoleWash || rf.role == RoleBack))
            pool << i;
        else
        {
            hasWash = hasWash || rf.role == RoleWash;
            hasBack = hasBack || rf.role == RoleBack;
        }
    }
    int wash = 0, back = 0;
    for (int i : pool)
        (m_fixtures.at(i).role == RoleWash ? wash : back)++;
    hasWash = hasWash || wash > 0;
    hasBack = hasBack || back > 0;
    if (pool.size() < 4 || (hasWash && hasBack))
        return;

    // every second row from the back to the front, left and right separately,
    // so the split stays mirror symmetric
    auto depthOrder = [this](int a, int b)
    {
        const Vec3 &pa = m_fixtures.at(a).emitter.pos;
        const Vec3 &pb = m_fixtures.at(b).emitter.pos;
        if (qAbs(pa.y - pb.y) > 0.15)
            return pa.y < pb.y;
        return qAbs(pa.x) < qAbs(pb.x);
    };
    QList<int> sides[3];
    for (int i : pool)
        sides[m_fixtures.at(i).emitter.side + 1] << i;
    int split[2] = { 0, 0 };
    for (int s : { 0, 2, 1 })   // left, right, then the centre evens it out
    {
        QList<int> &side = sides[s];
        std::stable_sort(side.begin(), side.end(), depthOrder);
        for (int k = 0; k < side.size(); k++)
        {
            RigFixture &rf = m_fixtures[side.at(k)];
            const int half = s == 1 ? (split[0] <= split[1] ? 0 : 1) : k % 2;
            split[half]++;
            rf.roles &= ~roleBit(rf.role);
            rf.role = half == 0 ? RoleWash : RoleBack;
            rf.roles |= roleBit(rf.role);
        }
    }
}

void Rig::pickFocus(const QHash<quint32, int> &fixedRoles)
{
    // fixtures set to FOCUS by the user do this job
    QList<int> spots;
    int movers = 0;
    for (int i = 0; i < m_fixtures.size(); i++)
    {
        RigFixture &rf = m_fixtures[i];
        rf.focusPick = rf.role == RoleFocus;
        if (rf.focusPick)
            return;
        if (rf.isMover == false)
            continue;
        movers++;
        if (rf.hasRole(RoleFocus) && fixedRoles.value(rf.id, RoleAuto) < 0)
            spots << i;
    }
    // the others go on with the show: never take the only moving head
    if (movers < 2 || spots.isEmpty())
        return;
    std::stable_sort(spots.begin(), spots.end(), [this](int a, int b)
    {
        return qAbs(m_fixtures.at(a).emitter.pos.x) < qAbs(m_fixtures.at(b).emitter.pos.x);
    });
    RigFixture &first = m_fixtures[spots.first()];
    first.focusPick = true;
    if (movers < 4 || spots.size() < 2)
        return;
    int second = spots.at(1);
    for (int i : spots)
    {
        if (first.mirrorPartner != 0 && m_fixtures.at(i).id == first.mirrorPartner)
            second = i;
    }
    m_fixtures[second].focusPick = true;
}

void Rig::joinBars()
{
    m_fields.clear();
    QList<int> bars;
    for (int i = 0; i < m_fixtures.size(); i++)
    {
        RigFixture &rf = m_fixtures[i];
        rf.joined = false;
        int colours = 0;
        for (RigHead &h : rf.heads)
        {
            h.emitter.field = -1;
            colours += h.hasColor() ? 1 : 0;
        }
        const int role = rf.headRole();
        if (rf.isMover == false && colours >= 4 && colours == rf.heads.size()
                && (role == RolePixel || role == RoleWash || role == RoleBack || role == RoleAmbient || role == RoleFx))
            bars << i;
    }

    // which bars touch each other?
    const double turn = 0.96;   // about 15 degrees
    auto axis = [this](int i)
    {
        const double yaw = qDegreesToRadians(m_fixtures.at(i).yaw);
        return Vec3(std::cos(yaw), std::sin(yaw) * m_sign, 0.0);
    };
    auto dot = [](const Vec3 &a, const Vec3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
    auto touching = [&](int i, int j)
    {
        const RigFixture &a = m_fixtures.at(i), &b = m_fixtures.at(j);
        if (a.placed == false || b.placed == false || qAbs(dot(axis(i), axis(j))) < turn)
            return false;
        const Vec3 way = b.emitter.pos - a.emitter.pos;
        const double along = qAbs(dot(way, axis(i)));
        const double off = (way - axis(i) * dot(way, axis(i))).length();
        const double shorter = qMin(a.width, b.width);
        // end to end: small gaps and roughly drawn positions are fine
        const double gap = along - 0.5 * (a.width + b.width);
        if (off <= 0.15 && gap >= -0.4 * shorter && gap <= qMax(0.12, 0.3 * shorter))
            return true;
        // one above the other
        return along <= 0.3 * shorter && shorter >= 0.6 * qMax(a.width, b.width)
                && off > 0.02 && off <= 0.5 * (a.height + b.height) + 0.5;
    };
    QMap<int, int> parent;
    for (int i : bars)
        parent.insert(i, i);
    std::function<int(int)> root = [&](int i) { return parent.value(i) == i ? i : root(parent.value(i)); };
    for (int a = 0; a < bars.size(); a++)
        for (int b = a + 1; b < bars.size(); b++)
            if (touching(bars.at(a), bars.at(b)))
                parent[root(bars.at(b))] = root(bars.at(a));
    QMap<int, QList<int> > groups;
    for (int i : bars)
        groups[root(i)] << i;

    struct Cell { Emitter *e; double along; };
    for (QList<int> group : groups)
    {
        PixelField field;
        Vec3 dir = axis(group.first());
        if (dir.x < -0.05 || (qAbs(dir.x) <= 0.05 && dir.y < 0.0))
            dir = dir * -1.0;
        auto across = [&](int i)
        {
            const Vec3 &p = m_fixtures.at(i).emitter.pos;
            return Vec3(p.z, dir.x * p.y - dir.y * p.x, 0.0);   // height, then depth
        };
        // the bars in lines from the bottom to the top (from the back to the front)
        std::stable_sort(group.begin(), group.end(), [&](int a, int b)
        {
            const Vec3 d = across(a) - across(b);
            return qAbs(d.x) > 0.15 ? d.x < 0.0 : (qAbs(d.y) > 0.15 ? d.y < 0.0 : false);
        });
        QList<QVector<Cell> > lines;
        int base = 0, rows = 0;
        for (int k = 0; k < group.size(); k++)
        {
            RigFixture &rf = m_fixtures[group.at(k)];
            if (k > 0)
            {
                const Vec3 d = across(group.at(k)) - across(group.at(k - 1));
                if (qAbs(d.x) > 0.15 || qAbs(d.y) > 0.15)
                {
                    base += rows;
                    rows = 0;
                }
            }
            rows = qMax(rows, rf.headRows);
            while (lines.size() < base + rows)
                lines << QVector<Cell>();
            for (int h = 0; h < rf.heads.size(); h++)
            {
                Emitter *e = &rf.heads[h].emitter;
                lines[base + rf.headRows - 1 - h / rf.headColumns] << Cell{ e, dot(e->pos, dir) };
            }
        }
        double from = 1e9, to = -1e9;
        for (QVector<Cell> &line : lines)
        {
            std::stable_sort(line.begin(), line.end(), [](const Cell &a, const Cell &b) { return a.along < b.along; });
            field.cells = qMax(field.cells, int(line.size()));
            from = qMin(from, line.first().along);
            to = qMax(to, line.last().along);
        }
        field.lines = lines.size();
        if (field.cells < 6 && field.cells * field.lines < 12)
            continue;
        const double pitch = (to - from) / qMax(1, field.cells - 1);
        for (int l = 0; l < lines.size(); l++)
        {
            const QVector<Cell> &line = lines.at(l);
            // a line of full length is spaced evenly: effects never stop at a gap
            const bool full = line.last().along - line.first().along > 0.9 * (to - from);
            for (int c = 0; c < line.size(); c++)
            {
                Emitter &e = *line.at(c).e;
                e.field = m_fields.size();
                e.cell = c;
                e.cells = line.size();
                e.line = l;
                e.lines = lines.size();
                e.fx = full ? (c + 0.5) / line.size()
                            : (line.at(c).along - from + 0.5 * pitch) / (to - from + pitch);
                e.fy = (l + 0.5) / lines.size();
            }
        }
        std::stable_sort(group.begin(), group.end(), [&](int a, int b)
        {
            return dot(m_fixtures.at(a).emitter.pos, dir) < dot(m_fixtures.at(b).emitter.pos, dir) - 0.02;
        });
        for (int i : group)
        {
            m_fixtures[i].joined = group.size() > 1;
            field.centerX += m_fixtures.at(i).emitter.pos.x / group.size();
        }
        field.bars = group;
        field.panel = group.size() == 1 && field.lines > 1 && field.cells <= 16;
        for (int i : group)
            for (RigHead &h : m_fixtures[i].heads)
                h.emitter.panel = field.panel;
        m_fields << field;
    }

    // twins left and right of the stage mirror each other
    for (int a = 0; a < m_fields.size(); a++)
        for (int b = 0; b < m_fields.size() && m_layoutLevel > LayoutL0; b++)
            if (m_fields.at(a).centerX > 0.3 && qAbs(m_fields.at(a).centerX + m_fields.at(b).centerX) < 0.5
                    && m_fields.at(a).cells == m_fields.at(b).cells)
                m_fields[a].flip = true;
    // two strobes always show a mirrored picture, also when they do not stand symmetrically
    for (PixelField &a : m_fields)
        for (const PixelField &b : m_fields)
            if (a.panel && b.panel && a.centerX > b.centerX + 0.5 && a.centerX > 0.0 && b.centerX < 0.0
                    && m_fixtures.at(a.bars.first()).modelName == m_fixtures.at(b.bars.first()).modelName)
                a.flip = true;
    for (RigFixture &rf : m_fixtures)
        for (RigHead &h : rf.heads)
            if (h.emitter.field >= 0 && m_fields.at(h.emitter.field).flip)
                h.emitter.fx = 1.0 - h.emitter.fx;
}

void Rig::numberLamps()
{
    QList<int> heads, lamps;
    for (int i = 0; i < m_fixtures.size(); i++)
    {
        RigFixture &rf = m_fixtures[i];
        rf.moverIndex = rf.lampIndex = -1;
        if (rf.isMover)
            heads << i;
        else if (rf.joined || (rf.heads.isEmpty() == false && rf.heads.first().emitter.panel))
            continue;           // these bars and panels show pictures of their own
        else if (rf.role != RoleAtmos && rf.role != RoleWarm && rf.role != RoleBlinder && rf.role != RoleFx
                 && rf.role != RoleFocus && (rf.role != RoleStrobe || rf.headRole() == RolePixel))
            lamps << i;
    }
    auto pos = [this](int i) { return m_fixtures.at(i).emitter.pos; };
    std::stable_sort(heads.begin(), heads.end(), [&](int a, int b)
    {
        return qAbs(pos(a).x - pos(b).x) > 0.02 ? pos(a).x < pos(b).x : pos(a).y < pos(b).y;
    });
    for (int i = 0; i < heads.size(); i++)
        m_fixtures[heads.at(i)].moverIndex = i;
    m_moverCount = heads.size();
    m_bulbCount = 0;
    for (RigFixture &rf : m_fixtures)
    {
        rf.bulbIndex = m_bulbCount;
        if (rf.bulbs)
            m_bulbCount += int(rf.heads.size());
    }
    m_lampCount = lamps.size();
    if (lamps.isEmpty())
        return;

    double minX = 1e9, maxX = -1e9, minY = 1e9, maxY = -1e9;
    for (int i : lamps)
    {
        minX = qMin(minX, pos(i).x); maxX = qMax(maxX, pos(i).x);
        minY = qMin(minY, pos(i).y); maxY = qMax(maxY, pos(i).y);
    }
    const double spanX = maxX - minX, spanY = maxY - minY;
    if (qMin(spanX, spanY) < 0.3 * qMax(spanX, spanY) || lamps.size() < 4)
    {
        // a row
        const bool across = spanX >= spanY;
        std::stable_sort(lamps.begin(), lamps.end(), [&](int a, int b)
        {
            return across ? pos(a).x < pos(b).x : pos(a).y < pos(b).y;
        });
    }
    else
    {
        // round the stage: front left, along the left side, the back and the right side to the front
        const double cx = (minX + maxX) / 2.0, cy = (minY + maxY) / 2.0;
        auto angle = [&](int i)
        {
            const double a = std::atan2(-(pos(i).x - cx) / spanX, (pos(i).y - cy) / spanY);
            return a < 0.0 ? a + 2.0 * M_PI : a;
        };
        std::stable_sort(lamps.begin(), lamps.end(), [&](int a, int b) { return angle(a) < angle(b); });
    }
    for (int i = 0; i < lamps.size(); i++)
        m_fixtures[lamps.at(i)].lampIndex = i;
}

void Rig::rankEmitters()
{
    for (int role = 0; role < RoleCount; role++)
    {
        QList<Emitter *> list;
        for (RigFixture &rf : m_fixtures)
        {
            if (rf.headRole() != role)
                continue;
            for (RigHead &h : rf.heads)
                list << &h.emitter;
        }
        std::stable_sort(list.begin(), list.end(), [](const Emitter *a, const Emitter *b)
        {
            if (qAbs(a->pos.x - b->pos.x) > 0.02)
                return a->pos.x < b->pos.x;
            return a->pos.y < b->pos.y;
        });
        for (int i = 0; i < list.size(); i++)
        {
            list[i]->rank = i;
            list[i]->count = list.size();
            list[i]->u = (i + 0.5) / list.size();
        }
    }
    // two strobes do the same, mirrored: neither of them is "the left one"
    for (RigFixture &rf : m_fixtures)
    {
        for (RigHead &h : rf.heads)
        {
            if (h.emitter.panel == false)
                continue;
            h.emitter.u = h.emitter.fx;
            h.emitter.side = 0;
        }
    }
    for (RigFixture &rf : m_fixtures)
    {
        if (rf.heads.isEmpty())
            continue;
        rf.emitter.rank = rf.heads.at(rf.heads.size() / 2).emitter.rank;
        rf.emitter.count = rf.heads.at(rf.heads.size() / 2).emitter.count;
        rf.emitter.u = rf.heads.at(rf.heads.size() / 2).emitter.u;
    }
}

/** Fixtures whose definition is missing are plain dimmer channels as well. Their
 *  name tells that a moving head or an LED lamp is no pack of dimmers. */
static bool looksLikeDimmers(const RigFixture &rf)
{
    if (rf.model != ModelGeneric)
        return false;
    const QString name = rf.name.toLower();
    for (const char *word : { "led", "spot", "wash", "beam", "moving", "head", "strobe", "derby", "laser", "rgb", "fog", "haz", "scan" })
        if (name.contains(QLatin1String(word)))
            return false;
    return name.startsWith("mh ") == false && rf.fixture->channels() <= 48;
}

/*****************************************************************************
 * Build
 *****************************************************************************/

void Rig::build(Doc *doc, const QList<RigFixtureConfig> &configs,
                const QList<LayoutInput> &layout, const RoomInput &room)
{
    clear();
    if (doc == NULL)
        return;

    QList<RigFixtureConfig> sorted = configs;
    std::sort(sorted.begin(), sorted.end(), [](const RigFixtureConfig &a, const RigFixtureConfig &b)
    {
        return a.config.fixtureId < b.config.fixtureId;
    });

    for (const RigFixtureConfig &cfg : sorted)
    {
        Fixture *fx = doc->fixture(cfg.config.fixtureId);
        if (fx == NULL)
            continue;
        RigFixture rf;
        rf.id = fx->id();
        rf.fixture = fx;
        rf.config = cfg.config;
        rf.focusCurve = cfg.focus;
        rf.name = fx->name();
        if (fx->fixtureDef() != NULL)
        {
            rf.manufacturer = fx->fixtureDef()->manufacturer();
            rf.modelName = fx->fixtureDef()->model();
        }
        rf.model = detectModel(rf.manufacturer, rf.modelName);
        if (rf.model == ModelGeneric)
            rf.model = detectModel(QString(), rf.name);
        QLCFixtureMode *mode = fx->fixtureMode();
        if (mode != NULL)
        {
            const QLCPhysical ph = mode->physical();
            rf.panMax = ph.focusPanMax() > 0 ? ph.focusPanMax() : 540;
            rf.tiltMax = ph.focusTiltMax() > 0 ? ph.focusTiltMax() : 270;
            if (ph.lensDegreesMax() > 0)
                rf.beamDeg = ph.lensDegreesMax();
            const QString bulb = ph.bulbType().toLower();
            if (bulb.contains("halogen") || bulb.contains("tungsten") || bulb.contains("incandescent")
                    || bulb.contains("par64") || bulb.contains("gx") || bulb.contains("e27"))
                rf.isTungsten = true;
        }
        rf.isMover = fx->type() == QLCFixtureDef::MovingHead || fx->type() == QLCFixtureDef::Scanner;

        classifyChannels(rf);
        applyModelPolicy(rf);
        // a dimmer the user keeps for himself: the colours carry the rhythm instead
        if (rf.hasMasterDimmer && rf.mayUseAny(rf.dimmer.isEmpty() ? rf.dimmerFine : rf.dimmer) == false)
        {
            rf.hasMasterDimmer = false;
            rf.noDimmerChannel = true;
        }
        for (RigHead &head : rf.heads)
        {
            if (head.hasDimmer && rf.mayUseAny(head.dimmer.isEmpty() ? head.dimmerFine : head.dimmer) == false)
                head.hasDimmer = false;
        }

        rf.fixtureClass = cfg.fixtureClass >= 0 ? cfg.fixtureClass : autoClass(fx, rf);
        if (rf.fixtureClass == ClassTungsten)
            rf.isTungsten = true;
        if (rf.fixtureClass == ClassSmartBulb)
            rf.isSmartBulb = true;
        if (rf.isTungsten)
            rf.latencyMs = 200;
        // a dimmer pack: every channel has a lamp of its own
        rf.bulbs = fx->type() == QLCFixtureDef::Dimmer && rf.fixtureClass == ClassTungsten
                && (cfg.role == RoleAuto || cfg.role == RoleWarm) && looksLikeDimmers(rf);
        if (rf.bulbs)
        {
            QList<quint32> channels = rf.dimmer;
            for (const RigHead &head : rf.heads)
                channels << head.dimmer;
            std::sort(channels.begin(), channels.end());
            rf.heads.clear();
            rf.dimmer.clear();
            for (quint32 ch : channels)
            {
                if (rf.mayUse(ch) == false)
                    continue;
                RigHead head;
                head.index = int(rf.heads.size());
                head.dimmer << ch;
                head.hasDimmer = true;
                rf.heads << head;
            }
            rf.hasMasterDimmer = false;
            rf.noDimmerChannel = false;
        }
        if (rf.isSmartBulb)
            rf.latencyMs = 300;

        switch (rf.fixtureClass)
        {
        case ClassMoverBeam: rf.visualWeight = 0.9; break;
        case ClassMoverSpot: rf.visualWeight = 0.8; break;
        case ClassMoverWash: rf.visualWeight = 1.0; break;
        case ClassLedBarPixel: rf.visualWeight = 0.8; break;
        case ClassStrobe: rf.visualWeight = 1.5; break;
        case ClassBlinder: rf.visualWeight = 1.5; break;
        case ClassLedFlood: rf.visualWeight = 0.9; break;
        case ClassTungsten: rf.visualWeight = 0.8; break;
        case ClassHazer:
        case ClassFogger: rf.visualWeight = 0.0; break;
        default: break;
        }
        m_fixtures.append(rf);
    }

    buildSpatial(doc, layout, room);

    // roles (auto suggestion 8.3.6, or the operator's choice)
    QHash<quint32, int> fixedRoles;
    for (const RigFixtureConfig &cfg : configs)
        fixedRoles.insert(cfg.config.fixtureId, cfg.role);
    for (RigFixture &rf : m_fixtures)
    {
        const int fixedRole = fixedRoles.value(rf.id, RoleAuto);
        rf.role = fixedRole >= 0 ? fixedRole : autoRole(rf, m_layoutLevel);
        rf.roles = roleBit(rf.role) | (fixedRole >= 0 ? RoleMask(0) : secondaryRoles(rf));
    }
    balanceRoles(fixedRoles);
    for (RigFixture &rf : m_fixtures)
    {
        m_roles |= rf.roles;
        if (rf.role == RoleWarm && rf.isTungsten == false)
            rf.latencyMs = qMax(rf.latencyMs, 120.0); // tungsten emulation (24.4)
    }

    // heights for L0/L1 depend on the role; refresh derived attributes
    if (m_layoutLevel <= LayoutL1)
        buildSpatial(doc, layout, room);
    rankEmitters();
    joinBars();
    numberLamps();
    pickFocus(fixedRoles);

    // warnings for the operator (8.3.4: tell what is unavailable)
    if (m_layoutLevel == LayoutL0)
        m_warnings << QStringLiteral("Layout L0: no fixture positions - order-based effects only");
    else if (m_layoutLevel == LayoutL1)
        m_warnings << QStringLiteral("Layout L1: no heights (3D view) - height mapping by role");
    for (const RigFixture &rf : m_fixtures)
    {
        if (rf.isMover && rf.calibrated == false)
            m_warnings << QStringLiteral("%1: not calibrated in Stage Geometry - preset aiming only").arg(rf.name);
    }
    if (hasRole(RoleAtmos) == false)
        m_warnings << QStringLiteral("No fog/haze fixture: beam looks get a lower weight");
}

QStringList Rig::summary() const
{
    QStringList out;
    out << QStringLiteral("Layout level: L%1").arg(m_layoutLevel);
    for (const PixelField &field : m_fields)
    {
        if (field.bars.size() < 2)
            continue;
        QStringList names;
        for (int i : field.bars)
            names << m_fixtures.at(i).name;
        out << (field.lines > 1 ? QStringLiteral("LED matrix: %1 bars = %2 x %3 LEDs (%4)")
                                  .arg(field.bars.size()).arg(field.cells).arg(field.lines).arg(names.join(", "))
                                : QStringLiteral("LED row: %1 bars = %2 LEDs (%3)")
                                  .arg(field.bars.size()).arg(field.cells).arg(names.join(", ")));
    }
    QMap<int, QStringList> byRole;
    for (const RigFixture &rf : m_fixtures)
        byRole[rf.role] << rf.name;
    for (QMap<int, QStringList>::const_iterator it = byRole.constBegin(); it != byRole.constEnd(); ++it)
        out << QStringLiteral("%1: %2").arg(roleName(it.key()), it.value().join(", "));
    return out;
}

} // namespace MusicMode
