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
    , isMover(false), isPixel(false), isTungsten(false), isSmartBulb(false)
    , noDimmerChannel(false), panMax(540), tiltMax(270), beamDeg(25), latencyMs(10)
    , moveSpeedDegPerSec(360), visualWeight(0.6), yaw(0), pitch(0), mounting(MountStanding)
    , mirrorPartner(0), cluster(0), calibrated(false), panK(0), panT(0), tiltK(0), tiltT(0)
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
    m_djWorldX = 0;
    m_djWorldY = 0;
    m_sign = 1.0;
    m_djPoint = Vec3(0, -0.5, 1.7);
    m_floorCenter = Vec3(0, 3.0, 0);
    m_roomMin = Vec3(-4, -2, 0);
    m_roomMax = Vec3(4, 8, 4);
    m_eyeLow = 1.2;
    m_eyeHigh = 2.0;
    m_extent = 6.0;
    m_warnings.clear();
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

Vec3 Rig::toWorld(const Vec3 &c) const
{
    return Vec3(c.x + m_djWorldX, c.y * m_sign + m_djWorldY, c.z);
}

Vec3 Rig::toConcept(const Vec3 &w) const
{
    return Vec3(w.x - m_djWorldX, (w.y - m_djWorldY) * m_sign, w.z);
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
    case ModelTyphoon: m |= roleBit(RoleAmbient) | roleBit(RoleBlinder); break;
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
    case ModelTyphoon: return RoleWarm;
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
        if (sp >= 0) setFixed(quint32(sp), 255); // 255 = fastest on the Hero Spot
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
        const int g1[] = { 13, 29, 45, 61, 77, 93, 109, 125 };
        for (int i = 0; i < 8; i++)
            rf.gobo1Slots << GoboSlot(g1[i], (i % 2) == 0 ? GoboBreakup : GoboGeometric);
        const int g2[] = { 18, 39, 60, 81, 102, 123 };
        for (int i = 0; i < 6; i++)
            rf.gobo2Slots << GoboSlot(g2[i], GoboRotating);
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

    // world placement of the DJ (booth front edge)
    if (room.valid)
    {
        m_djWorldX = room.djX > -1e8 ? room.djX : room.stageWidth / 2.0;
        m_djWorldY = room.djY > -1e8 ? room.djY : room.stageDepth;
        m_sign = room.audienceSign >= 0 ? 1.0 : -1.0;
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
    m_djPoint = Vec3(0.0, -0.5, 1.7);

    // head positions (bars / segments) along the fixture's local x axis
    for (RigFixture &rf : m_fixtures)
    {
        const int hc = rf.heads.size();
        double width = 0.3;
        QLCFixtureMode *mode = rf.fixture != NULL ? rf.fixture->fixtureMode() : NULL;
        if (mode != NULL && mode->physical().width() > 0)
            width = mode->physical().width() / 1000.0;
        const double yawRad = qDegreesToRadians(rf.yaw);
        for (int h = 0; h < hc; h++)
        {
            double lx = hc > 1 ? ((h + 0.5) / hc - 0.5) * width : 0.0;
            // segment order of fixtures mounted backwards follows the layout
            // (world direction), so rotate by the fixture yaw
            const double rx = lx * std::cos(yawRad);
            const double ry = lx * std::sin(yawRad) * m_sign;
            rf.heads[h].emitter.pos = Vec3(rf.emitter.pos.x + rx, rf.emitter.pos.y + ry,
                                           rf.emitter.pos.z);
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

        rf.fixtureClass = cfg.fixtureClass >= 0 ? cfg.fixtureClass : autoClass(fx, rf);
        if (rf.fixtureClass == ClassTungsten)
            rf.isTungsten = true;
        if (rf.fixtureClass == ClassSmartBulb)
            rf.isSmartBulb = true;
        if (rf.isTungsten)
            rf.latencyMs = 200;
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
        m_roles |= rf.roles;
        if (rf.role == RoleWarm && rf.isTungsten == false)
            rf.latencyMs = qMax(rf.latencyMs, 120.0); // tungsten emulation (24.4)
    }

    // heights for L0/L1 depend on the role; refresh derived attributes
    if (m_layoutLevel <= LayoutL1)
        buildSpatial(doc, layout, room);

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
    QMap<int, QStringList> byRole;
    for (const RigFixture &rf : m_fixtures)
        byRole[rf.role] << rf.name;
    for (QMap<int, QStringList>::const_iterator it = byRole.constBegin(); it != byRole.constEnd(); ++it)
        out << QStringLiteral("%1: %2").arg(roleName(it.key()), it.value().join(", "));
    return out;
}

} // namespace MusicMode
