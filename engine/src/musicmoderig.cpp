/*
  Q Light Controller Plus
  musicmoderig.cpp

  Licensed under the Apache License, Version 2.0
*/

#include <QRegularExpression>
#include <QVector2D>
#include <QSet>
#include <QtMath>

#include <algorithm>
#include <functional>

#include "musicmoderig.h"
#include "livemusicengine.h"
#include "qlcfixturemode.h"
#include "qlcfixturedef.h"
#include "qlccapability.h"
#include "qlcchannel.h"
#include "qlcphysical.h"
#include "fixture.h"
#include "doc.h"

namespace MusicMode
{

static double clamp01(double v)
{
    return qBound(0.0, v, 1.0);
}

QString focusModelName(FocusModel model)
{
    switch (model)
    {
    case FocusModel::MH100: return QStringLiteral("Stairville MH-100 Beam");
    case FocusModel::MH110: return QStringLiteral("Stairville MH-110 Wash");
    case FocusModel::HeroSpot: return QStringLiteral("Varytec Hero Spot 90");
    case FocusModel::NerveStrobe: return QStringLiteral("Varytec NerveStrobe HP");
    case FocusModel::ShowBar: return QStringLiteral("Stairville Show Bar Tri");
    case FocusModel::Cls9: return QStringLiteral("Eurolite CLS-9 QCL");
    case FocusModel::CameoPar64: return QStringLiteral("Cameo Studio PAR 64");
    case FocusModel::Typhoon: return QStringLiteral("Varytec Typhoon PAR");
    case FocusModel::LixadaPar: return QStringLiteral("Lixada 12 RGBW PAR");
    case FocusModel::Derby: return QStringLiteral("Varytec Derby ST");
    case FocusModel::AF150: return QStringLiteral("Stairville AF-150");
    case FocusModel::Generic:
    default: return QStringLiteral("Generic");
    }
}

bool RigChannel::isForbidden(int value) const
{
    for (const ValueRange &r : forbidden)
        if (value >= r.min && value <= r.max)
            return true;
    return false;
}

RigFixture::RigFixture()
    : id(0), fixture(NULL), cls(FixtureClass::Unknown), model(FocusModel::Generic),
      role(Role::None), roleMask(0), autoRole(true), intensityLimit(1.0),
      whiteEmitter(-1), masterDimmer(-1), masterDimmerFine(-1), hasDimmer(false),
      colorWheel(-1), gobo1(-1), gobo2(-1), goboRotation(-1), prism(-1),
      prismOff(0), prismOn(0), prismRotation(-1), focus(-1), zoom(-1),
      zoomInverted(false), motor(-1), dimmerCurve(-1), fog(-1), beamDeg(25),
      narrow(false), weight(1.0), latencyMs(5), hasPosition(false), has3D(false),
      aimDir(0, 0, -1), mounting(Mounting::Unknown), mirror(-1), order(0)
{
}

/*****************************************************************************
 * Rig
 *****************************************************************************/

Rig::Rig()
    : m_level(LayoutLevel::L0)
    , m_totalWeight(0)
    , m_extentMax(1)
    , m_halfWidth(1)
    , m_minY(0)
    , m_maxY(1)
    , m_maxZ(3)
    , m_eyeLow(1.2)
    , m_eyeHigh(2.0)
    , m_audienceCos(0)
    , m_audienceSin(1)
    , m_violations(0)
{
    for (int i = 0; i < RoleCount; i++)
    {
        m_roleEmitters[i] = 0;
        m_roleWeight[i] = 0.0;
    }
}

void Rig::clear()
{
    m_fixtures.clear();
    m_emitters.clear();
    m_notes.clear();
    for (int i = 0; i < RoleCount; i++)
    {
        m_roleEmitters[i] = 0;
        m_roleWeight[i] = 0.0;
    }
    m_totalWeight = 0.0;
    m_level = LayoutLevel::L0;
}

RigFixture *Rig::fixtureById(quint32 id)
{
    for (RigFixture &f : m_fixtures)
        if (f.id == id)
            return &f;
    return NULL;
}

FocusModel Rig::detectModel(const QString &manufacturer, const QString &model)
{
    const QString m = (manufacturer + " " + model).toLower();
    if (m.contains("mh-100") || m.contains("mh 100")) return FocusModel::MH100;
    if (m.contains("mh-110") || m.contains("mh 110")) return FocusModel::MH110;
    if (m.contains("hero spot 90")) return FocusModel::HeroSpot;
    if (m.contains("nervestrobe")) return FocusModel::NerveStrobe;
    if (m.contains("show bar tri")) return FocusModel::ShowBar;
    if (m.contains("cls-9")) return FocusModel::Cls9;
    if (m.contains("cameo") && m.contains("par 64")) return FocusModel::CameoPar64;
    if (m.contains("typhoon")) return FocusModel::Typhoon;
    if (m.contains("lixada") && m.contains("12 rgbw")) return FocusModel::LixadaPar;
    if (m.contains("derby st")) return FocusModel::Derby;
    if (m.contains("af-150") || m.contains("af 150")) return FocusModel::AF150;
    return FocusModel::Generic;
}

bool Rig::forbiddenName(const QString &capabilityName)
{
    static const char *tokens[] = {
        "auto", "show", "program", "sound", "music", "reset", "pattern", "demo",
        "random", "chang", "fade", "jump", "chase", "test", "sensitiv", "address",
        "factory", "calibrat", "microphone", "mic ", "strobe", "pulse", "impulse",
        "burst", "rainbow", "slave", "dmx mode", "lightning", "flash", "effect speed",
        "scene", "macro run", "self"
    };
    const QString n = capabilityName.toLower();
    for (const char *t : tokens)
        if (n.contains(QLatin1String(t)))
            return true;
    return false;
}

static bool safeName(const QString &name)
{
    const QString n = name.trimmed().toLower();
    return n.contains("no function") || n == "nothing" || n.startsWith("nothing")
            || n.contains("without function") || n == "off" || n == "none" || n == "no"
            || n.startsWith("no ") || n.contains("blackout") || n.contains("leds off")
            || n.contains("all leds off") || n.contains("standard") || n == "open"
            || n.contains("inactive") || n.contains("disabled");
}

static bool presetIsStrobeLike(QLCCapability::Preset p)
{
    switch (p)
    {
    case QLCCapability::StrobeSlowToFast:
    case QLCCapability::StrobeFastToSlow:
    case QLCCapability::StrobeRandom:
    case QLCCapability::StrobeRandomSlowToFast:
    case QLCCapability::StrobeRandomFastToSlow:
    case QLCCapability::StrobeFrequency:
    case QLCCapability::StrobeFreqRange:
    case QLCCapability::PulseSlowToFast:
    case QLCCapability::PulseFastToSlow:
    case QLCCapability::PulseFrequency:
    case QLCCapability::PulseFreqRange:
    case QLCCapability::RampUpSlowToFast:
    case QLCCapability::RampUpFastToSlow:
    case QLCCapability::RampDownSlowToFast:
    case QLCCapability::RampDownFastToSlow:
    case QLCCapability::RampUpFrequency:
    case QLCCapability::RampUpFreqRange:
    case QLCCapability::RampDownFrequency:
    case QLCCapability::RampDownFreqRange:
        return true;
    default:
        return false;
    }
}

static bool presetIsReset(QLCCapability::Preset p)
{
    return p >= QLCCapability::ResetAll && p <= QLCCapability::ResetZoom;
}

static bool presetIsRotation(QLCCapability::Preset p)
{
    return p == QLCCapability::RotationClockwise
            || p == QLCCapability::RotationClockwiseSlowToFast
            || p == QLCCapability::RotationClockwiseFastToSlow
            || p == QLCCapability::RotationCounterClockwise
            || p == QLCCapability::RotationCounterClockwiseSlowToFast
            || p == QLCCapability::RotationCounterClockwiseFastToSlow;
}

/** Fill forbidden ranges. @a keepOnlySafe forbids every capability that is
 *  not the inactive one (macro channels). */
static void computePolicy(RigChannel &rc, bool keepOnlySafe, bool allowStrobeNames)
{
    rc.forbidden.clear();
    const QLCChannel *ch = rc.channel;
    if (ch == NULL)
        return;
    const QList<QLCCapability *> caps = ch->capabilities();
    int safeMin = -1;
    int safeMid = -1;
    QVector<bool> allowed(256, true);
    bool anyAllowed = false;
    for (QLCCapability *cap : caps)
    {
        const QString name = cap->name();
        bool forbid = presetIsReset(cap->preset()) || Rig::forbiddenName(name);
        if (allowStrobeNames == false && presetIsStrobeLike(cap->preset()))
            forbid = true;
        if (allowStrobeNames && presetIsStrobeLike(cap->preset()) == false
                && Rig::forbiddenName(name) && name.toLower().contains("strobe")
                && name.toLower().contains("pattern") == false
                && name.toLower().contains("auto") == false)
            forbid = false;
        const bool isSafe = safeName(name) || cap->preset() == QLCCapability::ShutterOpen
                || cap->preset() == QLCCapability::PrismEffectOff
                || cap->preset() == QLCCapability::RotationStop;
        if (keepOnlySafe && isSafe == false)
            forbid = true;
        if (isSafe && forbid == false && safeMin < 0)
        {
            safeMin = cap->min();
            safeMid = cap->middle();
        }
        for (int v = cap->min(); v <= cap->max() && v < 256; v++)
            allowed[v] = !forbid;
        if (forbid == false)
            anyAllowed = true;
    }
    if (caps.isEmpty())
        anyAllowed = true;

    if (anyAllowed == false)
    {
        // Pure parameter channel (strobe speed, pulse width): hold 0.
        rc.forbidden.append(ValueRange(1, 255));
        rc.safeValue = 0;
        return;
    }
    int start = -1;
    for (int v = 0; v <= 256; v++)
    {
        const bool f = (v < 256) ? !allowed[v] : false;
        if (f && start < 0)
            start = v;
        else if (!f && start >= 0)
        {
            rc.forbidden.append(ValueRange(start, v - 1));
            start = -1;
        }
    }
    if (safeMid >= 0)
        rc.safeValue = uchar(safeMid);
    else
    {
        // first allowed value
        for (int v = 0; v < 256; v++)
            if (allowed[v])
            {
                rc.safeValue = uchar(v);
                break;
            }
    }
    Q_UNUSED(safeMin)
}

void Rig::classifyChannels(RigFixture &f)
{
    Fixture *fx = f.fixture;
    QLCFixtureMode *mode = fx->fixtureMode();
    const QLCFixtureDef::FixtureType type = fx->type();
    const bool smoke = (type == QLCFixtureDef::Smoke || type == QLCFixtureDef::Hazer);

    bool hasRgb = false;
    for (quint32 i = 0; i < fx->channels(); i++)
    {
        const QLCChannel *ch = fx->channel(i);
        if (ch != NULL && ch->group() == QLCChannel::Intensity
                && (ch->colour() == QLCChannel::Red || ch->colour() == QLCChannel::Green
                    || ch->colour() == QLCChannel::Blue || ch->colour() == QLCChannel::Cyan))
            hasRgb = true;
    }
    bool hasPanTilt = false;
    for (quint32 i = 0; i < fx->channels(); i++)
    {
        const QLCChannel *ch = fx->channel(i);
        if (ch != NULL && (ch->group() == QLCChannel::Pan || ch->group() == QLCChannel::Tilt))
            hasPanTilt = true;
    }

    int gobosSeen = 0;
    for (quint32 i = 0; i < fx->channels(); i++)
    {
        const QLCChannel *ch = fx->channel(i);
        if (ch == NULL)
            continue;
        RigChannel rc;
        rc.index = i;
        rc.channel = ch;
        rc.name = ch->name();
        rc.head = mode != NULL ? mode->headForChannel(i) : -1;
        rc.fine = ch->controlByte() == QLCChannel::LSB;
        const QString name = ch->name().toLower();
        const QLCChannel::Preset preset = ch->preset();

        switch (ch->group())
        {
        case QLCChannel::Pan:
            rc.kind = rc.fine ? ChannelKind::PanFine : ChannelKind::Pan;
            rc.dynamic = true;
            break;
        case QLCChannel::Tilt:
            rc.kind = rc.fine ? ChannelKind::TiltFine : ChannelKind::Tilt;
            rc.dynamic = true;
            break;
        case QLCChannel::Intensity:
        {
            if (smoke)
            {
                rc.kind = f.fog < 0 ? ChannelKind::Fog : ChannelKind::Fixed;
                rc.dynamic = rc.kind == ChannelKind::Fog;
                break;
            }
            if (preset == QLCChannel::IntensityHue || preset == QLCChannel::IntensityHueFine
                    || preset == QLCChannel::IntensitySaturation
                    || preset == QLCChannel::IntensitySaturationFine)
            {
                rc.kind = ChannelKind::Fixed;
                break;
            }
            switch (ch->colour())
            {
            case QLCChannel::Red: rc.kind = ChannelKind::Red; break;
            case QLCChannel::Green: rc.kind = ChannelKind::Green; break;
            case QLCChannel::Blue: rc.kind = ChannelKind::Blue; break;
            case QLCChannel::White: rc.kind = ChannelKind::White; break;
            case QLCChannel::Amber: rc.kind = ChannelKind::Amber; break;
            case QLCChannel::UV: rc.kind = ChannelKind::UV; break;
            case QLCChannel::Cyan: rc.kind = ChannelKind::Cyan; break;
            case QLCChannel::Magenta: rc.kind = ChannelKind::Magenta; break;
            case QLCChannel::Yellow: rc.kind = ChannelKind::Yellow; break;
            case QLCChannel::Lime: rc.kind = ChannelKind::Lime; break;
            case QLCChannel::Indigo: rc.kind = ChannelKind::Indigo; break;
            default:
            {
                bool lamp = false;
                for (QLCCapability *cap : ch->capabilities())
                    if (cap->preset() == QLCCapability::LampOn || cap->preset() == QLCCapability::LampOff)
                        lamp = true;
                if (lamp)
                {
                    rc.kind = ChannelKind::Fixed;
                    for (QLCCapability *cap : ch->capabilities())
                        if (cap->preset() == QLCCapability::LampOn)
                            rc.safeValue = uchar(cap->middle());
                    break;
                }
                if (name.contains("white bar") || name.contains("whitebar")
                        || name.contains("white strobe") || name.contains("strobe dimmer")
                        || name.contains("flash"))
                    rc.kind = ChannelKind::WhiteDimmer;
                else
                    rc.kind = rc.fine ? ChannelKind::DimmerFine : ChannelKind::Dimmer;
                // Dimmer sub-range (e.g. CLS-18 dimmer controller)
                const QList<QLCCapability *> caps = ch->capabilities();
                for (QLCCapability *cap : caps)
                {
                    const QString cn = cap->name().toLower();
                    if (cn.contains("dimmer") || cn.contains("intensity") || cn.contains("brightness"))
                    {
                        rc.levelMin = cap->min();
                        rc.levelMax = cap->max();
                        break;
                    }
                }
                if (caps.size() > 1 && rc.levelMin == 0 && rc.levelMax == 255)
                {
                    rc.levelMin = caps.first()->min();
                    rc.levelMax = caps.first()->max();
                }
                break;
            }
            }
            if (rc.kind == ChannelKind::Fixed)
                break;
            rc.dynamic = true;
            if (rc.levelMin != 0 || rc.levelMax != 255)
            {
                computePolicy(rc, false, false);
                // the dimming range itself is always allowed
                QVector<ValueRange> keep;
                for (const ValueRange &r : rc.forbidden)
                    if (r.max < rc.levelMin || r.min > rc.levelMax)
                        keep.append(r);
                rc.forbidden = keep;
            }
            rc.safeValue = uchar(rc.levelMin);
            break;
        }
        case QLCChannel::Colour:
        {
            QString all;
            for (QLCCapability *cap : ch->capabilities())
                all += cap->name().toLower() + ";";
            static const QRegularExpression kelvin("\\d{4,5}\\s*k");
            const bool isCt = preset == QLCChannel::ColorCTOMixer || preset == QLCChannel::ColorCTCMixer
                    || preset == QLCChannel::ColorCTBMixer || name.contains("cto")
                    || name.contains("temperature") || kelvin.match(all).hasMatch();
            const bool wheelFixture = (hasRgb == false)
                    && (hasPanTilt || type == QLCFixtureDef::Effect || type == QLCFixtureDef::Flower
                        || type == QLCFixtureDef::Scanner || type == QLCFixtureDef::MovingHead);
            if (wheelFixture && isCt == false && preset != QLCChannel::ColorWheelFine)
            {
                rc.kind = ChannelKind::ColorWheel;
                rc.dynamic = true;
                computePolicy(rc, false, false);
            }
            else if (isCt)
            {
                rc.kind = ChannelKind::ColorTemp;
                computePolicy(rc, true, false);
            }
            else
            {
                rc.kind = ChannelKind::ColorMacro;
                computePolicy(rc, true, false);
            }
            break;
        }
        case QLCChannel::Gobo:
        {
            bool rotation = name.contains("rotation") || name.contains("rotate") || name.contains("spin");
            if (rotation == false)
            {
                int rotCaps = 0;
                int caps = 0;
                for (QLCCapability *cap : ch->capabilities())
                {
                    caps++;
                    if (presetIsRotation(cap->preset()) || cap->preset() == QLCCapability::RotationStop)
                        rotCaps++;
                }
                rotation = caps > 0 && rotCaps * 2 >= caps;
            }
            rc.kind = rotation ? ChannelKind::GoboRotation : ChannelKind::Gobo;
            rc.dynamic = true;
            computePolicy(rc, false, false);
            if (rc.kind == ChannelKind::Gobo)
                gobosSeen++;
            break;
        }
        case QLCChannel::Prism:
            rc.kind = (preset == QLCChannel::PrismRotationSlowFast || preset == QLCChannel::PrismRotationFastSlow)
                    ? ChannelKind::PrismRotation : ChannelKind::Prism;
            rc.dynamic = true;
            computePolicy(rc, false, false);
            break;
        case QLCChannel::Beam:
            if (preset == QLCChannel::BeamZoomSmallBig || preset == QLCChannel::BeamZoomBigSmall
                    || name.contains("zoom"))
                rc.kind = rc.fine ? ChannelKind::Fixed : ChannelKind::Zoom;
            else if (preset == QLCChannel::BeamFocusNearFar || preset == QLCChannel::BeamFocusFarNear
                     || name.contains("focus"))
                rc.kind = rc.fine ? ChannelKind::Fixed : ChannelKind::Focus;
            else if (preset == QLCChannel::ShutterIrisMinToMax || preset == QLCChannel::ShutterIrisMaxToMin
                     || name.contains("iris"))
                rc.kind = rc.fine ? ChannelKind::Fixed : ChannelKind::Iris;
            else
                rc.kind = ChannelKind::Fixed;
            rc.dynamic = rc.kind != ChannelKind::Fixed;
            computePolicy(rc, false, false);
            if (rc.kind == ChannelKind::Fixed)
                rc.safeValue = 0;
            break;
        case QLCChannel::Shutter:
        {
            bool hasOpen = false;
            for (QLCCapability *cap : ch->capabilities())
                if (cap->preset() == QLCCapability::ShutterOpen)
                    hasOpen = true;
            if (preset == QLCChannel::ShutterIrisMinToMax || preset == QLCChannel::ShutterIrisMaxToMin)
            {
                rc.kind = ChannelKind::Iris;
                rc.dynamic = true;
                break;
            }
            rc.kind = (hasOpen && name.contains("strobe") == false) ? ChannelKind::Shutter
                                                                    : ChannelKind::Strobe;
            if (hasOpen && rc.kind == ChannelKind::Strobe)
                rc.kind = ChannelKind::Shutter;
            computePolicy(rc, false, false);
            for (QLCCapability *cap : ch->capabilities())
            {
                if (cap->preset() == QLCCapability::ShutterOpen)
                {
                    rc.safeValue = uchar(cap->middle());
                    break;
                }
            }
            break;
        }
        case QLCChannel::Speed:
        {
            const bool panTilt = (preset >= QLCChannel::SpeedPanSlowFast && preset <= QLCChannel::SpeedPanTiltFastSlow)
                    || name.contains("pan") || name.contains("tilt") || name.contains("moving")
                    || name.contains("movement");
            if (panTilt && hasPanTilt)
            {
                rc.kind = ChannelKind::SpeedPanTilt;
                bool slowFast = preset == QLCChannel::SpeedPanSlowFast || preset == QLCChannel::SpeedTiltSlowFast
                        || preset == QLCChannel::SpeedPanTiltSlowFast;
                if (preset == QLCChannel::Custom)
                {
                    for (QLCCapability *cap : ch->capabilities())
                    {
                        const QString cn = cap->name().toLower();
                        if (cn.contains("slow") && cn.indexOf("slow") < qMax(0, cn.indexOf("fast")))
                            slowFast = true;
                    }
                }
                computePolicy(rc, false, false);
                rc.safeValue = slowFast ? 255 : 0;
                if (rc.isForbidden(rc.safeValue))
                    rc.forbidden.clear();
            }
            else
            {
                rc.kind = ChannelKind::Speed;
                computePolicy(rc, false, false);
                rc.safeValue = 0;
                if (rc.isForbidden(0))
                    rc.forbidden.clear();
            }
            break;
        }
        case QLCChannel::Effect:
            if (smoke)
            {
                rc.kind = (f.fog < 0 && (name.contains("pump") || name.contains("fog")
                                         || name.contains("smoke") || name.contains("haze")
                                         || name.contains("output")))
                        ? ChannelKind::Fog : ChannelKind::Fixed;
                rc.dynamic = rc.kind == ChannelKind::Fog;
                if (rc.kind == ChannelKind::Fixed)
                    computePolicy(rc, false, false);
                break;
            }
            if (name.contains("curve"))
            {
                rc.kind = ChannelKind::DimmerCurve;
                rc.dynamic = true;
                computePolicy(rc, false, false);
                break;
            }
            if (name.contains("motor") || name.contains("rotation") || name.contains("index"))
            {
                rc.kind = ChannelKind::Motor;
                rc.dynamic = true;
                computePolicy(rc, false, false);
                break;
            }
            rc.kind = ChannelKind::Fixed;
            computePolicy(rc, true, false);
            break;
        case QLCChannel::Maintenance:
        case QLCChannel::Nothing:
        default:
            rc.kind = ChannelKind::Fixed;
            computePolicy(rc, true, false);
            break;
        }

        const int slot = f.channels.size();
        f.channels.append(rc);
        f.channelIndex.insert(i, slot);
        if (rc.kind == ChannelKind::Fog && f.fog < 0)
            f.fog = slot;
    }
    Q_UNUSED(gobosSeen)

    // Fixture level slots
    int gobos = 0;
    for (int s = 0; s < f.channels.size(); s++)
    {
        const RigChannel &rc = f.channels.at(s);
        switch (rc.kind)
        {
        case ChannelKind::Pan: if (f.mover.pan < 0) f.mover.pan = s; break;
        case ChannelKind::PanFine: if (f.mover.panFine < 0) f.mover.panFine = s; break;
        case ChannelKind::Tilt: if (f.mover.tilt < 0) f.mover.tilt = s; break;
        case ChannelKind::TiltFine: if (f.mover.tiltFine < 0) f.mover.tiltFine = s; break;
        case ChannelKind::SpeedPanTilt: if (f.mover.speed < 0) f.mover.speed = s; break;
        case ChannelKind::ColorWheel: if (f.colorWheel < 0) f.colorWheel = s; break;
        case ChannelKind::Gobo:
            if (gobos == 0) f.gobo1 = s;
            else if (gobos == 1) f.gobo2 = s;
            gobos++;
            break;
        case ChannelKind::GoboRotation: if (f.goboRotation < 0) f.goboRotation = s; break;
        case ChannelKind::Prism: if (f.prism < 0) f.prism = s; break;
        case ChannelKind::PrismRotation: if (f.prismRotation < 0) f.prismRotation = s; break;
        case ChannelKind::Focus: if (f.focus < 0) f.focus = s; break;
        case ChannelKind::Zoom:
            if (f.zoom < 0)
            {
                f.zoom = s;
                f.zoomInverted = rc.channel != NULL && rc.channel->preset() == QLCChannel::BeamZoomBigSmall;
            }
            break;
        case ChannelKind::Motor: if (f.motor < 0) f.motor = s; break;
        case ChannelKind::DimmerCurve: if (f.dimmerCurve < 0) f.dimmerCurve = s; break;
        case ChannelKind::Dimmer:
            if (rc.head < 0 && f.masterDimmer < 0) f.masterDimmer = s;
            f.hasDimmer = true;
            break;
        case ChannelKind::DimmerFine:
            if (rc.head < 0 && f.masterDimmerFine < 0) f.masterDimmerFine = s;
            break;
        default:
            break;
        }
    }
    f.mover.valid = f.mover.pan >= 0 && f.mover.tilt >= 0;

    // Prism values
    if (f.prism >= 0)
    {
        const QLCChannel *ch = f.channels.at(f.prism).channel;
        f.prismOff = f.channels.at(f.prism).safeValue;
        f.prismOn = f.prismOff;
        for (QLCCapability *cap : ch->capabilities())
        {
            if (cap->preset() == QLCCapability::PrismEffectOff)
                f.prismOff = uchar(cap->middle());
            else if (cap->preset() == QLCCapability::PrismEffectOn && f.prismOn == f.prismOff)
                f.prismOn = uchar(cap->middle());
        }
        if (f.prismOn == f.prismOff)
        {
            for (QLCCapability *cap : ch->capabilities())
            {
                const QString n = cap->name().toLower();
                if (n.contains("prism") && presetIsRotation(cap->preset()) == false
                        && f.channels.at(f.prism).isForbidden(cap->middle()) == false)
                {
                    f.prismOn = uchar(cap->middle());
                    break;
                }
            }
        }
    }
}

static GoboCategory goboCategoryFor(const QLCCapability *cap, int index)
{
    QString text = cap->name().toLower();
    const QVariantList res = cap->resources();
    if (res.isEmpty() == false)
        text += " " + res.first().toString().toLower();
    static const char *breakup[] = { "break", "leaf", "leaves", "cloud", "water", "flame", "fire",
                                     "swirl", "ice", "texture", "bubble", "organic", "foliage", "galaxy" };
    static const char *geometric[] = { "dot", "line", "circle", "ring", "triangle", "square", "star",
                                       "bar", "cross", "grid", "spiral", "flower", "radial", "beam" };
    for (const char *t : breakup)
        if (text.contains(QLatin1String(t)))
            return GoboCategory::Breakup;
    for (const char *t : geometric)
        if (text.contains(QLatin1String(t)))
            return GoboCategory::Geometric;
    return (index % 2 == 0) ? GoboCategory::Geometric : GoboCategory::Breakup;
}

static QVector<WheelSlot> goboSlots(const RigChannel &rc, const FixtureSetup &setup, bool rotating)
{
    QVector<WheelSlot> result;
    if (rc.channel == NULL)
        return result;
    int index = 0;
    for (QLCCapability *cap : rc.channel->capabilities())
    {
        if (rc.isForbidden(cap->middle()) || presetIsRotation(cap->preset()))
            continue;
        const QString n = cap->name().toLower();
        WheelSlot s;
        s.value = uchar(cap->middle());
        s.name = cap->name();
        s.open = n.contains("open") || n == "no gobo";
        if (s.open == false && cap->preset() != QLCCapability::GoboMacro && n.contains("gobo") == false)
            continue;
        if (cap->preset() == QLCCapability::GoboShakeMacro || n.contains("shake"))
            continue;
        s.index = index++;
        if (s.open)
            s.category = GoboCategory::Open;
        else if (setup.goboCategories.contains(int(s.value)))
            s.category = GoboCategory(setup.goboCategories.value(int(s.value)));
        else if (rotating)
            s.category = GoboCategory::Rotating;
        else
            s.category = goboCategoryFor(cap, s.index);
        result.append(s);
    }
    return result;
}

void Rig::buildWheels(RigFixture &f, const FixtureSetup &setup)
{
    if (f.colorWheel >= 0)
    {
        const RigChannel &rc = f.channels.at(f.colorWheel);
        const bool effect = f.cls == FixtureClass::Effect;
        int index = 0;
        for (QLCCapability *cap : rc.channel->capabilities())
        {
            if (rc.isForbidden(cap->middle()))
                continue;
            const QString n = cap->name().toLower();
            const bool doubleMacro = cap->preset() == QLCCapability::ColorDoubleMacro
                    || n.contains("/") || n.contains("+");
            if (doubleMacro && effect == false)
                continue;
            if (safeName(cap->name()) && n.contains("open") == false)
                continue;
            if (presetIsRotation(cap->preset()) || n.contains("rotat") || n.contains("scroll"))
                continue;
            const QColor c = LiveMusic::LiveMusicEngine::colorFromCapability(rc.channel, cap);
            if (c.isValid() == false)
                continue;
            WheelSlot s;
            s.value = uchar(cap->middle());
            s.color = c;
            s.name = cap->name();
            s.combined = doubleMacro;
            s.open = n.contains("open");
            const double h = c.hsvHueF();
            s.hue = h < 0 ? 0.0 : h * 360.0;
            s.sat = c.hsvSaturationF();
            s.white = s.sat < 0.2 || n.contains("white") || s.open;
            s.index = index++;
            f.colorSlots.append(s);
        }
    }
    const bool twoWheels = f.gobo1 >= 0 && f.gobo2 >= 0;
    if (f.gobo1 >= 0)
        f.gobo1Slots = goboSlots(f.channels.at(f.gobo1), setup, false);
    if (f.gobo2 >= 0)
        f.gobo2Slots = goboSlots(f.channels.at(f.gobo2), setup, twoWheels && f.goboRotation >= 0);
    else if (f.gobo1 >= 0 && f.goboRotation >= 0)
    {
        for (WheelSlot &s : f.gobo1Slots)
            if (s.open == false && setup.goboCategories.contains(int(s.value)) == false)
                s.category = (s.index % 3 == 2) ? GoboCategory::Rotating : s.category;
    }
}

static QVector3D dirFromYawPitch(double yawDeg, double pitchDeg)
{
    const double y = qDegreesToRadians(yawDeg);
    const double p = qDegreesToRadians(pitchDeg);
    return QVector3D(float(-qSin(y) * qCos(p)), float(qCos(y) * qCos(p)), float(qSin(p)));
}

/** Rotate a local fixture offset (x along the body, z up) into the world. */
static QVector3D rotateLocal(const QVector3D &local, double yawDeg, double pitchDeg)
{
    const double y = qDegreesToRadians(yawDeg);
    const double p = qDegreesToRadians(pitchDeg);
    // Rx(pitch)
    const double x1 = local.x();
    const double y1 = local.y() * qCos(p) - local.z() * qSin(p);
    const double z1 = local.y() * qSin(p) + local.z() * qCos(p);
    // Rz(yaw)
    return QVector3D(float(x1 * qCos(y) - y1 * qSin(y)), float(x1 * qSin(y) + y1 * qCos(y)), float(z1));
}

QVector3D Rig::worldToConcept(const QVector3D &w) const
{
    const double dx = w.x() - m_room.djPoint.x();
    const double dy = w.y() - m_room.djPoint.y();
    const double ax = m_audienceCos;
    const double ay = m_audienceSin;
    return QVector3D(float(dx * -ay + dy * ax), float(dx * ax + dy * ay),
                     float(w.z() - m_room.floorZ));
}

QVector3D Rig::conceptToWorld(const QVector3D &c) const
{
    const double ax = m_audienceCos;
    const double ay = m_audienceSin;
    return QVector3D(float(m_room.djPoint.x() + c.x() * -ay + c.y() * ax),
                     float(m_room.djPoint.y() + c.x() * ax + c.y() * ay),
                     float(c.z() + m_room.floorZ));
}

QVector3D Rig::conceptDirToWorld(const QVector3D &d) const
{
    const double ax = m_audienceCos;
    const double ay = m_audienceSin;
    return QVector3D(float(d.x() * -ay + d.y() * ax), float(d.x() * ax + d.y() * ay), d.z());
}

QVector3D Rig::djHead() const
{
    return QVector3D(0.0f, -0.5f, float(m_room.djPoint.z() - m_room.floorZ + 1.7));
}

double Rig::ceilingHeight() const
{
    return qMax(2.2, m_room.ceilingZ - m_room.floorZ);
}

QVector3D Rig::danceFloorCenter() const
{
    double front = 6.0;
    if (m_room.valid)
    {
        front = 0.0;
        const double xs[2] = { m_room.minX, m_room.maxX };
        const double ys[2] = { m_room.minY, m_room.maxY };
        for (double x : xs)
            for (double y : ys)
                front = qMax(front, double(worldToConcept(QVector3D(float(x), float(y), 0)).y()));
    }
    return QVector3D(0.0f, float(qBound(1.5, front * 0.5, 10.0)), 0.0f);
}

void Rig::buildFixture(Doc *doc, const FixtureSetup &setup, const FixtureLayout *layout, int order)
{
    Fixture *fx = doc->fixture(setup.id);
    if (fx == NULL)
        return;
    RigFixture f;
    f.id = setup.id;
    f.fixture = fx;
    f.name = fx->name();
    f.order = order;
    f.intensityLimit = clamp01(setup.intensityLimit);
    const QLCFixtureDef *def = fx->fixtureDef();
    if (def != NULL)
    {
        f.definition = def->manufacturer() + " " + def->model();
        f.model = detectModel(def->manufacturer(), def->model());
    }
    classifyChannels(f);

    // Class
    const QString defName = f.definition.toLower();
    int colourHeads = 0;
    QSet<int> heads;
    for (const RigChannel &rc : f.channels)
        if (rc.head >= 0 && (rc.kind == ChannelKind::Red || rc.kind == ChannelKind::Dimmer))
            heads.insert(rc.head);
    colourHeads = heads.size();
    bool whiteBar = false;
    for (const RigChannel &rc : f.channels)
        if (rc.kind == ChannelKind::WhiteDimmer)
            whiteBar = true;

    switch (fx->type())
    {
    case QLCFixtureDef::MovingHead:
    case QLCFixtureDef::Scanner:
        if (defName.contains("beam")) f.cls = FixtureClass::MoverBeam;
        else if (defName.contains("wash")) f.cls = FixtureClass::MoverWash;
        else if (defName.contains("spot") || defName.contains("profile")) f.cls = FixtureClass::MoverSpot;
        else if (f.colorWheel >= 0 || f.gobo1 >= 0) f.cls = FixtureClass::MoverSpot;
        else f.cls = FixtureClass::MoverWash;
        if (defName.contains("hybrid")) f.cls = FixtureClass::MoverHybrid;
        break;
    case QLCFixtureDef::LEDBarPixels:
        f.cls = whiteBar || defName.contains("strobe") ? FixtureClass::Strobe : FixtureClass::LedBarPixel;
        break;
    case QLCFixtureDef::LEDBarBeams:
        f.cls = colourHeads >= 4 ? FixtureClass::LedBarPixel : FixtureClass::LedBar;
        break;
    case QLCFixtureDef::ColorChanger:
        if (defName.contains("flood") || defName.contains("wall")) f.cls = FixtureClass::LedFlood;
        else if (defName.contains("bulb") || defName.contains("lamp")) f.cls = FixtureClass::SmartBulb;
        else if (defName.contains("blinder")) f.cls = FixtureClass::Blinder;
        else if (colourHeads >= 6) f.cls = FixtureClass::LedBarPixel;
        else f.cls = FixtureClass::LedPar;
        break;
    case QLCFixtureDef::Strobe:
        f.cls = defName.contains("blinder") ? FixtureClass::Blinder : FixtureClass::Strobe;
        break;
    case QLCFixtureDef::Dimmer:
        f.cls = FixtureClass::Tungsten;
        break;
    case QLCFixtureDef::Effect:
    case QLCFixtureDef::Flower:
        f.cls = FixtureClass::Effect;
        break;
    case QLCFixtureDef::Smoke:
        f.cls = FixtureClass::Fogger;
        break;
    case QLCFixtureDef::Hazer:
        f.cls = FixtureClass::Hazer;
        break;
    default:
        f.cls = FixtureClass::Unknown;
        if (def != NULL && def->manufacturer().toLower() == "generic" && def->model().toLower() == "generic")
            f.cls = FixtureClass::Tungsten;
        break;
    }
    if (f.cls == FixtureClass::Effect && f.colorWheel < 0)
    {
        // Effect fixtures without colour source and without dimmer cannot
        // be rendered meaningfully (lasers etc.): leave them out.
        if (f.hasDimmer == false)
            f.cls = FixtureClass::Unknown;
    }
    buildWheels(f, setup);

    // Beam and weight
    QLCFixtureMode *mode = fx->fixtureMode();
    if (mode != NULL)
    {
        const QLCPhysical phys = mode->physical();
        if (phys.lensDegreesMax() > 0)
            f.beamDeg = phys.lensDegreesMax();
        if (phys.focusPanMax() > 0)
            f.mover.panRangeDeg = phys.focusPanMax();
        if (phys.focusTiltMax() > 0)
            f.mover.tiltRangeDeg = phys.focusTiltMax();
    }
    if (layout != NULL && layout->beamDeg > 0.5)
        f.beamDeg = layout->beamDeg;
    switch (f.model)
    {
    case FocusModel::MH100: f.beamDeg = 8; break;
    case FocusModel::Cls9: f.beamDeg = 12; break;
    case FocusModel::HeroSpot:
    case FocusModel::MH110:
    case FocusModel::Typhoon: f.beamDeg = 15; break;
    case FocusModel::ShowBar: f.beamDeg = 23; break;
    case FocusModel::CameoPar64: f.beamDeg = 25; break;
    case FocusModel::NerveStrobe: f.beamDeg = 120; break;
    default: break;
    }
    f.narrow = f.beamDeg <= 15.5 && f.cls != FixtureClass::Fogger && f.cls != FixtureClass::Hazer;

    switch (f.cls)
    {
    case FixtureClass::MoverBeam: f.weight = 1.0; f.latencyMs = 20; break;
    case FixtureClass::MoverSpot: f.weight = 0.8; f.latencyMs = 20; break;
    case FixtureClass::MoverWash:
    case FixtureClass::MoverHybrid: f.weight = 1.2; f.latencyMs = 20; break;
    case FixtureClass::LedPar: f.weight = 0.9; break;
    case FixtureClass::LedFlood: f.weight = 1.2; break;
    case FixtureClass::LedBar: f.weight = 0.8; break;
    case FixtureClass::LedBarPixel: f.weight = 0.8; break;
    case FixtureClass::SmartBulb: f.weight = 0.3; f.latencyMs = 300; break;
    case FixtureClass::Tungsten: f.weight = 1.0; f.latencyMs = 200; break;
    case FixtureClass::Blinder: f.weight = 2.5; break;
    case FixtureClass::Strobe: f.weight = 1.0; break;
    case FixtureClass::Effect: f.weight = 0.6; break;
    default: f.weight = 0.0; break;
    }
    if (f.model == FocusModel::LixadaPar)
        f.weight = 0.25;
    if (f.model == FocusModel::CameoPar64 || f.model == FocusModel::Typhoon)
        f.weight = 1.0;

    // Position (world -> concept frame)
    if (layout != NULL && layout->hasPosition)
    {
        f.hasPosition = true;
        f.has3D = layout->has3D;
        f.world = layout->pos;
        f.pos = worldToConcept(layout->pos);
        if (f.has3D)
        {
            const QVector3D wd = dirFromYawPitch(layout->yaw, layout->pitch);
            f.aimDir = conceptDirToWorld(wd).normalized(); // matrix is self-inverse
            const double pitch = layout->pitch;
            const double z = f.pos.z();
            if (f.isMover())
                f.mounting = (z > 2.2 || pitch < -30.0) ? Mounting::Hanging : Mounting::Standing;
            else if (pitch > 45.0 && z < 1.0)
                f.mounting = Mounting::FloorUp;
            else if (pitch < -45.0)
                f.mounting = Mounting::Hanging;
            else
                f.mounting = Mounting::Standing;
        }
        if (layout->calibrated && f.isMover())
        {
            f.mover.calibrated = true;
            f.mover.panK = layout->panK;
            f.mover.panT = layout->panT;
            f.mover.tiltK = layout->tiltK;
            f.mover.tiltT = layout->tiltT;
            f.mover.world = layout->calibratedPos;
        }
    }
    if (f.isMover())
    {
        // Mover speed limit (concept 24.8): measured values are unknown,
        // use conservative defaults for small LED movers.
        f.mover.maxDegPerSec = f.cls == FixtureClass::MoverBeam ? 300.0 : 220.0;
    }
    m_fixtures.append(f);
}

Role Rig::suggestRole(const RigFixture &f, LayoutLevel level)
{
    const bool positioned = level >= LayoutLevel::L1 && f.hasPosition;
    const double y = f.pos.y();
    switch (f.model)
    {
    case FocusModel::MH100: return Role::Air;
    case FocusModel::HeroSpot: return Role::Air;
    case FocusModel::MH110: return (positioned && y < 0.0) ? Role::Back : Role::Wash;
    case FocusModel::NerveStrobe: return Role::Strobe;
    case FocusModel::ShowBar: return Role::Pixel;
    case FocusModel::Cls9: return Role::Back;
    case FocusModel::CameoPar64:
        return (f.mounting == Mounting::FloorUp) ? Role::Ambient
                                                 : ((positioned && y < 0.0) ? Role::Back : Role::Wash);
    case FocusModel::Typhoon: return Role::Warm;
    case FocusModel::LixadaPar: return Role::Ambient;
    case FocusModel::Derby: return Role::Fx;
    case FocusModel::AF150: return Role::Atmos;
    default: break;
    }
    switch (f.cls)
    {
    case FixtureClass::MoverBeam:
    case FixtureClass::MoverSpot:
    case FixtureClass::MoverHybrid:
        return Role::Air;
    case FixtureClass::MoverWash:
        return (positioned && y < 0.0) ? Role::Back : Role::Wash;
    case FixtureClass::LedPar:
        if (f.mounting == Mounting::FloorUp)
            return Role::Ambient;
        if (positioned && y < 0.0)
            return Role::Back;
        return Role::Wash;
    case FixtureClass::LedFlood:
        return (positioned && y > 1.0 && f.mounting != Mounting::FloorUp) ? Role::Wash : Role::Ambient;
    case FixtureClass::SmartBulb: return Role::Ambient;
    case FixtureClass::LedBarPixel: return Role::Pixel;
    case FixtureClass::LedBar: return Role::Back;
    case FixtureClass::Strobe: return Role::Strobe;
    case FixtureClass::Blinder: return Role::Blinder;
    case FixtureClass::Tungsten: return Role::Warm;
    case FixtureClass::Effect: return Role::Fx;
    case FixtureClass::Hazer:
    case FixtureClass::Fogger: return Role::Atmos;
    default: return Role::None;
    }
}

static quint32 bit(Role r)
{
    return 1u << quint32(r);
}

void Rig::assignRoles(const QList<FixtureSetup> &setups)
{
    for (RigFixture &f : m_fixtures)
    {
        Role configured = Role::Auto;
        for (const FixtureSetup &s : setups)
            if (s.id == f.id)
                configured = s.role;
        f.autoRole = configured == Role::Auto;
        f.role = f.autoRole ? suggestRole(f, m_level) : configured;
        f.roleMask = (f.role == Role::None || int(f.role) >= RoleCount) ? 0u : bit(f.role);
        if (f.role == Role::None)
            continue;
        // Secondary roles (8.3.6, 24.1)
        switch (f.cls)
        {
        case FixtureClass::MoverSpot:
            f.roleMask |= bit(Role::Focus);
            break;
        case FixtureClass::MoverWash:
            if (f.role == Role::Wash)
                f.roleMask |= bit(Role::Air);
            break;
        case FixtureClass::Strobe:
        {
            bool white = false;
            bool colour = false;
            for (const RigChannel &rc : f.channels)
            {
                if (rc.kind == ChannelKind::WhiteDimmer) white = true;
                if (rc.kind == ChannelKind::Red && rc.head >= 0) colour = true;
            }
            if (white) f.roleMask |= bit(Role::Blinder);
            if (colour) f.roleMask |= bit(Role::Pixel);
            break;
        }
        default:
            break;
        }
        if (f.model == FocusModel::Cls9)
            f.roleMask |= bit(Role::Focus);
        if (f.model == FocusModel::Typhoon)
            f.roleMask |= bit(Role::Ambient) | bit(Role::Blinder);
        if (f.model == FocusModel::CameoPar64)
            f.roleMask |= bit(Role::Warm);
    }
}

void Rig::buildEmitters(RigFixture &f, int fixtureIndex, const FixtureLayout *layout)
{
    if (f.role == Role::None && f.roleMask == 0)
        return;
    Fixture *fx = f.fixture;
    QLCFixtureMode *mode = fx->fixtureMode();

    // Group channel slots per head
    QMap<int, QVector<int> > byHead;
    for (int s = 0; s < f.channels.size(); s++)
        byHead[f.channels.at(s).head].append(s);

    auto fillColour = [&f](Emitter &e, const QVector<int> &slotList)
    {
        for (int s : slotList)
        {
            switch (f.channels.at(s).kind)
            {
            case ChannelKind::Red: if (e.red < 0) e.red = s; break;
            case ChannelKind::Green: if (e.green < 0) e.green = s; break;
            case ChannelKind::Blue: if (e.blue < 0) e.blue = s; break;
            case ChannelKind::White: if (e.white < 0) e.white = s; break;
            case ChannelKind::Amber: if (e.amber < 0) e.amber = s; break;
            case ChannelKind::UV: if (e.uv < 0) e.uv = s; break;
            case ChannelKind::Cyan: if (e.cyan < 0) e.cyan = s; break;
            case ChannelKind::Magenta: if (e.magenta < 0) e.magenta = s; break;
            case ChannelKind::Yellow: if (e.yellow < 0) e.yellow = s; break;
            case ChannelKind::Lime: if (e.lime < 0) e.lime = s; break;
            case ChannelKind::Dimmer: if (e.dimmer < 0) e.dimmer = s; break;
            case ChannelKind::DimmerFine: if (e.dimmerFine < 0) e.dimmerFine = s; break;
            default: break;
            }
        }
    };

    QVector<Emitter> created;
    const int headCount = fx->heads();
    for (int h = 0; h < headCount; h++)
    {
        if (byHead.contains(h) == false)
            continue;
        Emitter e;
        e.fixture = fixtureIndex;
        e.head = h;
        fillColour(e, byHead.value(h));
        if (e.hasColor() == false && e.dimmer < 0)
            continue;
        created.append(e);
    }
    // Fixture-level colour channels (fixtures without head definitions, or
    // colour channels outside the heads)
    {
        Emitter e;
        e.fixture = fixtureIndex;
        e.head = -1;
        fillColour(e, byHead.value(-1));
        if (e.dimmer == f.masterDimmer && created.isEmpty() == false)
        {
            e.dimmer = -1;
            e.dimmerFine = -1;
        }
        if (created.isEmpty())
        {
            if (e.hasColor() || e.dimmer >= 0 || f.colorWheel >= 0)
            {
                if (e.dimmer == f.masterDimmer)
                {
                    e.dimmer = -1;
                    e.dimmerFine = -1;
                }
                created.append(e);
            }
        }
        else if (e.hasColor())
            created.append(e);
    }
    // White emitter of strobe hybrids
    for (int s = 0; s < f.channels.size(); s++)
    {
        if (f.channels.at(s).kind == ChannelKind::WhiteDimmer)
        {
            Emitter e;
            e.fixture = fixtureIndex;
            e.head = -1;
            e.kind = EmitterKind::White;
            e.dimmer = s;
            f.whiteEmitter = m_emitters.size() + created.size();
            created.append(e);
            break;
        }
    }
    if (f.fog >= 0 && created.isEmpty())
    {
        Emitter e;
        e.fixture = fixtureIndex;
        e.kind = EmitterKind::Fog;
        e.dimmer = f.fog;
        created.append(e);
    }

    // Positions of heads: along the body x axis, DMX order = local +x
    int cols = 1;
    int rows = 1;
    if (mode != NULL)
    {
        const QSize ls = mode->physical().layoutSize();
        cols = qMax(1, ls.width());
        rows = qMax(1, ls.height());
    }
    int colourEmitters = 0;
    for (const Emitter &e : created)
        if (e.kind == EmitterKind::Color && e.head >= 0)
            colourEmitters++;
    if (cols * rows != colourEmitters)
    {
        cols = qMax(1, colourEmitters);
        rows = 1;
    }
    double length = 0.3;
    double depth = 0.1;
    if (layout != NULL && layout->size.x() > 0.01f)
    {
        length = layout->size.x();
        depth = qMax(0.05f, layout->size.z());
    }
    else if (mode != NULL && mode->physical().width() > 0)
    {
        length = mode->physical().width() / 1000.0;
        depth = qMax(0.05, mode->physical().height() / 1000.0);
    }
    const double yaw = layout != NULL ? layout->yaw : 0.0;
    const double pitch = (layout != NULL && layout->has3D) ? layout->pitch : 0.0;

    int headOrdinal = 0;
    for (Emitter &e : created)
    {
        QVector3D localOffset;
        if (e.kind == EmitterKind::Color && e.head >= 0 && colourEmitters > 1)
        {
            const int col = headOrdinal % cols;
            const int row = headOrdinal / cols;
            const double lx = -length * 0.5 + length / cols * (col + 0.5);
            const double lz = rows > 1 ? (depth * 0.5 - depth / rows * (row + 0.5)) : 0.0;
            localOffset = QVector3D(float(lx), 0.0f, float(lz));
            headOrdinal++;
        }
        const QVector3D worldOffset = rotateLocal(localOffset, yaw, pitch);
        const QVector3D world = f.world + worldOffset;
        e.source = f.hasPosition ? worldToConcept(world) : QVector3D();
    }

    const double colourWeight = f.weight;
    int nColour = 0;
    for (const Emitter &e : created)
        if (e.kind == EmitterKind::Color)
            nColour++;
    for (Emitter &e : created)
    {
        if (e.kind == EmitterKind::White)
            e.weight = 2.5;
        else if (e.kind == EmitterKind::Fog)
            e.weight = 0.0;
        else
            e.weight = colourWeight / qMax(1, nColour);
        f.emitters.append(m_emitters.size());
        m_emitters.append(e);
    }
    if (f.whiteEmitter >= 0 && f.whiteEmitter >= m_emitters.size())
        f.whiteEmitter = -1;
}

void Rig::assignEmitterRoles()
{
    for (RigFixture &f : m_fixtures)
    {
        for (int ei : f.emitters)
        {
            Emitter &e = m_emitters[ei];
            if (e.kind == EmitterKind::Fog)
                e.role = Role::Atmos;
            else if (e.kind == EmitterKind::White)
                e.role = f.hasRole(Role::Strobe) ? Role::Strobe
                                                 : (f.role == Role::None ? Role::None : f.role);
            else if (f.cls == FixtureClass::Strobe && f.whiteEmitter >= 0)
                e.role = f.hasRole(Role::Pixel) ? Role::Pixel : f.role;
            else
                e.role = f.role;
            switch (e.role)
            {
            case Role::Pixel:
            case Role::Back:
            case Role::Strobe:
            case Role::Blinder:
                e.sample = SamplePoint::Source;
                break;
            case Role::Ambient:
            case Role::Wash:
            case Role::Warm:
                e.sample = f.has3D && f.isMover() == false ? SamplePoint::Footprint : SamplePoint::Source;
                break;
            case Role::Air:
            case Role::Focus:
                e.sample = SamplePoint::Target;
                break;
            default:
                e.sample = SamplePoint::Source;
                break;
            }
        }
    }
}

static double defaultHeight(Role role)
{
    switch (role)
    {
    case Role::Air: return 2.6;
    case Role::Wash: return 2.5;
    case Role::Back: return 1.4;
    case Role::Pixel: return 1.1;
    case Role::Ambient: return 0.2;
    case Role::Warm: return 1.6;
    case Role::Strobe:
    case Role::Blinder: return 2.2;
    case Role::Focus: return 2.6;
    case Role::Fx: return 1.0;
    default: return 1.5;
    }
}

static double defaultDepth(Role role)
{
    switch (role)
    {
    case Role::Back: return -0.8;
    case Role::Pixel: return 0.1;
    case Role::Strobe:
    case Role::Blinder: return -0.6;
    case Role::Air: return -0.3;
    case Role::Wash: return 2.0;
    case Role::Ambient: return 4.0;
    case Role::Warm: return -0.4;
    case Role::Fx: return 0.5;
    default: return 1.0;
    }
}

void Rig::deriveSpatial(const Parameters &params)
{
    m_eyeLow = params.eyeLevelLow;
    m_eyeHigh = params.eyeLevelHigh;

    // L0 / missing positions: pseudo positions evenly along x per role.
    QMap<int, QList<int> > perRole;
    for (int fi = 0; fi < m_fixtures.size(); fi++)
        if (m_fixtures.at(fi).hasPosition == false || m_level == LayoutLevel::L0)
            perRole[int(m_fixtures.at(fi).role)].append(fi);
    for (auto it = perRole.constBegin(); it != perRole.constEnd(); ++it)
    {
        const QList<int> &list = it.value();
        const int n = list.size();
        for (int i = 0; i < n; i++)
        {
            RigFixture &f = m_fixtures[list.at(i)];
            const double x = (i - (n - 1) * 0.5) * 1.2;
            f.pos = QVector3D(float(x), float(defaultDepth(f.role)), float(defaultHeight(f.role)));
            f.world = conceptToWorld(f.pos);
            f.mounting = f.role == Role::Ambient ? Mounting::FloorUp : Mounting::Unknown;
            f.aimDir = f.role == Role::Ambient ? QVector3D(0, 0, 1) : QVector3D(0, 1, -0.3).normalized();
            int segCount = 0;
            for (int ei : f.emitters)
                if (m_emitters.at(ei).kind == EmitterKind::Color)
                    segCount++;
            int k = 0;
            for (int ei : f.emitters)
            {
                Emitter &e = m_emitters[ei];
                double ox = 0.0;
                if (e.kind == EmitterKind::Color && segCount > 1)
                    ox = (k++ - (segCount - 1) * 0.5) * (1.0 / segCount);
                e.source = f.pos + QVector3D(float(ox), 0, 0);
            }
        }
    }
    // L1 without height: height class by role
    for (RigFixture &f : m_fixtures)
    {
        if (f.hasPosition && f.has3D == false && m_level != LayoutLevel::L0)
        {
            const double z = defaultHeight(f.role);
            f.pos.setZ(float(z));
            for (int ei : f.emitters)
                m_emitters[ei].source.setZ(float(z));
        }
    }

    // Footprints
    const double ceil = ceilingHeight();
    for (RigFixture &f : m_fixtures)
    {
        for (int ei : f.emitters)
        {
            Emitter &e = m_emitters[ei];
            e.footprint = e.source;
            if (f.isMover() || f.has3D == false)
                continue;
            const QVector3D d = f.aimDir;
            double best = 15.0;
            if (d.z() < -0.05f) best = qMin(best, -double(e.source.z()) / d.z());
            if (d.z() > 0.05f) best = qMin(best, (ceil - e.source.z()) / d.z());
            if (m_room.valid)
            {
                const QVector3D ws = conceptToWorld(e.source);
                const QVector3D wd = conceptDirToWorld(d);
                if (wd.x() > 0.05f) best = qMin(best, (m_room.maxX - ws.x()) / wd.x());
                if (wd.x() < -0.05f) best = qMin(best, (m_room.minX - ws.x()) / wd.x());
                if (wd.y() > 0.05f) best = qMin(best, (m_room.maxY - ws.y()) / wd.y());
                if (wd.y() < -0.05f) best = qMin(best, (m_room.minY - ws.y()) / wd.y());
            }
            best = qMax(0.0, best);
            e.footprint = e.source + d * float(best);
        }
    }

    // Bounds and normalisation
    m_halfWidth = 0.5;
    m_minY = 1e9;
    m_maxY = -1e9;
    double minZ = 1e9;
    m_maxZ = 0.5;
    for (const Emitter &e : m_emitters)
    {
        const QVector3D p = e.sample == SamplePoint::Footprint ? e.footprint : e.source;
        m_halfWidth = qMax(m_halfWidth, double(qAbs(p.x())));
        m_minY = qMin(m_minY, double(p.y()));
        m_maxY = qMax(m_maxY, double(p.y()));
        minZ = qMin(minZ, double(p.z()));
        m_maxZ = qMax(m_maxZ, double(p.z()));
    }
    if (m_emitters.isEmpty())
    {
        m_minY = 0;
        m_maxY = 1;
        minZ = 0;
    }
    const double spanY = qMax(0.5, m_maxY - m_minY);
    const double spanZ = qMax(0.5, m_maxZ - minZ);
    const QVector3D head = djHead();
    m_extentMax = 1.0;
    for (Emitter &e : m_emitters)
    {
        const QVector3D p = e.sample == SamplePoint::Footprint ? e.footprint : e.source;
        e.norm = QVector3D(float(p.x() / m_halfWidth), float((p.y() - m_minY) / spanY),
                           float((p.z() - minZ) / spanZ));
        e.azimuth = qAtan2(double(p.x()), double(p.y() - head.y()));
        if (m_level >= LayoutLevel::L2)
            e.radiusDj = (p - head).length();
        else
            e.radiusDj = QVector2D(p.x() - head.x(), p.y() - head.y()).length();
        m_extentMax = qMax(m_extentMax, e.radiusDj);
        const double z = e.source.z();
        e.height = z < params.heightLow ? HeightLayer::Low
                 : (z > params.heightHigh ? HeightLayer::High : HeightLayer::Mid);
        e.side = qAbs(p.x()) <= 0.5 ? Side::Center : (p.x() < 0 ? Side::Left : Side::Right);
    }

    // Orders
    QVector<int> idx(m_emitters.size());
    for (int i = 0; i < idx.size(); i++)
        idx[i] = i;
    std::sort(idx.begin(), idx.end(), [this](int a, int b)
    {
        const Emitter &ea = m_emitters.at(a);
        const Emitter &eb = m_emitters.at(b);
        if (qAbs(ea.source.x() - eb.source.x()) > 0.02f)
            return ea.source.x() < eb.source.x();
        if (qAbs(ea.source.y() - eb.source.y()) > 0.02f)
            return ea.source.y() < eb.source.y();
        return a < b;
    });
    QMap<int, int> roleCounter;
    for (int i = 0; i < idx.size(); i++)
    {
        Emitter &e = m_emitters[idx.at(i)];
        e.order = i;
        e.roleOrder = roleCounter[int(e.role)]++;
    }
    for (Emitter &e : m_emitters)
        e.roleCount = qMax(1, roleCounter.value(int(e.role)));

    // Segment order within each fixture (world left to right)
    for (RigFixture &f : m_fixtures)
    {
        QVector<int> seg;
        for (int ei : f.emitters)
            if (m_emitters.at(ei).kind == EmitterKind::Color)
                seg.append(ei);
        std::sort(seg.begin(), seg.end(), [this](int a, int b)
        { return m_emitters.at(a).order < m_emitters.at(b).order; });
        for (int i = 0; i < seg.size(); i++)
        {
            m_emitters[seg.at(i)].segmentIndex = i;
            m_emitters[seg.at(i)].segmentCount = seg.size();
        }
    }

    // Clusters (fixture positions)
    QVector<int> parent(m_fixtures.size());
    for (int i = 0; i < parent.size(); i++)
        parent[i] = i;
    std::function<int(int)> findRoot = [&parent, &findRoot](int i) -> int
    { return parent[i] == i ? i : (parent[i] = findRoot(parent[i])); };
    for (int a = 0; a < m_fixtures.size(); a++)
        for (int b = a + 1; b < m_fixtures.size(); b++)
            if ((m_fixtures.at(a).pos - m_fixtures.at(b).pos).length() <= params.clusterRadius
                    && m_fixtures.at(a).role == m_fixtures.at(b).role)
                parent[findRoot(a)] = findRoot(b);
    for (int fi = 0; fi < m_fixtures.size(); fi++)
        for (int ei : m_fixtures.at(fi).emitters)
            m_emitters[ei].cluster = findRoot(fi);

    // Mirror partners (fixtures): same definition, mirrored about x = 0
    const double tol = params.mirrorTolerance;
    for (int a = 0; a < m_fixtures.size(); a++)
    {
        RigFixture &fa = m_fixtures[a];
        if (fa.mirror >= 0)
            continue;
        double bestD = 1e9;
        int best = -1;
        for (int b = 0; b < m_fixtures.size(); b++)
        {
            if (b == a || m_fixtures.at(b).mirror >= 0)
                continue;
            const RigFixture &fb = m_fixtures.at(b);
            if (fb.definition != fa.definition || fb.role != fa.role)
                continue;
            if (fa.pos.x() * fb.pos.x() >= 0.0f)
                continue;
            const double dx = qAbs(fa.pos.x() + fb.pos.x());
            const double dy = qAbs(fa.pos.y() - fb.pos.y());
            if (dx <= tol && dy <= tol * 2.0 && dx + dy < bestD)
            {
                bestD = dx + dy;
                best = b;
            }
        }
        if (best >= 0)
        {
            fa.mirror = best;
            m_fixtures[best].mirror = a;
        }
    }
    // Emitter mirror partners
    for (int a = 0; a < m_emitters.size(); a++)
    {
        Emitter &ea = m_emitters[a];
        double bestD = 1e9;
        int best = -1;
        for (int b = 0; b < m_emitters.size(); b++)
        {
            if (b == a)
                continue;
            const Emitter &eb = m_emitters.at(b);
            if (eb.role != ea.role || eb.kind != ea.kind)
                continue;
            const double dx = qAbs(ea.source.x() + eb.source.x());
            const double dy = qAbs(ea.source.y() - eb.source.y());
            if (ea.source.x() * eb.source.x() < 0.0f && dx <= tol && dy <= tol * 2.0 && dx + dy < bestD)
            {
                bestD = dx + dy;
                best = b;
            }
        }
        ea.mirror = best;
    }

    // Role statistics
    for (int i = 0; i < RoleCount; i++)
    {
        m_roleEmitters[i] = 0;
        m_roleWeight[i] = 0.0;
    }
    m_totalWeight = 0.0;
    for (const Emitter &e : m_emitters)
    {
        if (int(e.role) >= RoleCount)
            continue;
        m_roleEmitters[int(e.role)]++;
        m_roleWeight[int(e.role)] += e.weight;
        m_totalWeight += e.weight;
    }
    // Secondary roles count as present for redistribution decisions
    for (const RigFixture &f : m_fixtures)
    {
        for (int r = 0; r < RoleCount; r++)
            if (f.hasRole(Role(r)) && m_roleEmitters[r] == 0 && f.role != Role(r))
                m_roleEmitters[r] = -1; // marker: available as secondary
    }
    for (int r = 0; r < RoleCount; r++)
        if (m_roleEmitters[r] < 0)
            m_roleEmitters[r] = 0;
}

void Rig::build(Doc *doc, const QList<FixtureSetup> &setups,
                const QList<FixtureLayout> &layouts, const RoomLayout &room,
                const Parameters &params)
{
    clear();
    m_room = room;
    const double a = qDegreesToRadians(room.audienceDirDeg);
    m_audienceCos = qCos(a);
    m_audienceSin = qSin(a);
    if (doc == NULL)
        return;

    QMap<quint32, const FixtureLayout *> layoutById;
    for (const FixtureLayout &l : layouts)
        layoutById.insert(l.id, &l);

    int order = 0;
    for (const FixtureSetup &s : setups)
        buildFixture(doc, s, layoutById.value(s.id, NULL), order++);

    // Layout level (8.3.4)
    int lights = 0;
    int positioned = 0;
    int with3D = 0;
    int movers = 0;
    int calibrated = 0;
    for (const RigFixture &f : m_fixtures)
    {
        if (f.cls == FixtureClass::Fogger || f.cls == FixtureClass::Hazer || f.cls == FixtureClass::Unknown)
            continue;
        lights++;
        if (f.hasPosition) positioned++;
        if (f.has3D) with3D++;
        if (f.isMover())
        {
            movers++;
            if (f.mover.calibrated) calibrated++;
        }
    }
    m_level = LayoutLevel::L0;
    if (lights > 0 && positioned * 2 >= lights)
        m_level = LayoutLevel::L1;
    if (m_level == LayoutLevel::L1 && with3D * 2 >= lights)
        m_level = LayoutLevel::L2;
    if (m_level == LayoutLevel::L2 && room.valid && movers > 0 && calibrated == movers)
        m_level = LayoutLevel::L3;

    assignRoles(setups);
    for (int fi = 0; fi < m_fixtures.size(); fi++)
        buildEmitters(m_fixtures[fi], fi, layoutById.value(m_fixtures.at(fi).id, NULL));
    assignEmitterRoles();
    deriveSpatial(params);

    // Notes for the operator (8.3.4: tell which features are unavailable)
    if (m_level == LayoutLevel::L0)
        m_notes << QStringLiteral("Layout L0: no fixture positions, chases and waves follow the fixture order.");
    if (m_level <= LayoutLevel::L1)
        m_notes << QStringLiteral("No 3D data: height mapping uses role defaults, no footprint sampling.");
    if (movers > calibrated)
        m_notes << QStringLiteral("%1 of %2 moving heads are not calibrated in Stage Geometry: "
                                  "they use fixture-relative presets instead of world-space formations.")
                   .arg(movers - calibrated).arg(movers);
    if (m_level < LayoutLevel::L3)
        m_notes << QStringLiteral("Beam safety uses the upward-only fallback for narrow beams (no geometric no-go check).");
    m_notes << QStringLiteral("Segment order of pixel fixtures is taken from the fixture definition (segment walk not yet verified).");
}

void Rig::put(DmxFrame &frame, const RigFixture &f, int slot, int value) const
{
    if (slot < 0 || slot >= f.channels.size())
        return;
    const RigChannel &rc = f.channels.at(slot);
    value = qBound(0, value, 255);
    if (rc.isForbidden(value))
    {
        m_violations++;
        if (m_policyLog.size() < 200)
            m_policyLog << QStringLiteral("%1 ch%2 '%3': value %4 blocked, %5 sent")
                           .arg(f.name).arg(rc.index + 1).arg(rc.name).arg(value).arg(rc.safeValue);
        value = rc.safeValue;
    }
    frame.insert(qMakePair(f.id, rc.index), uchar(value));
}

void Rig::putLevel(DmxFrame &frame, const RigFixture &f, int slot, int fineSlot, double level) const
{
    if (slot < 0 || slot >= f.channels.size())
        return;
    const RigChannel &rc = f.channels.at(slot);
    const double v = rc.levelMin + clamp01(level) * (rc.levelMax - rc.levelMin);
    const int coarse = int(std::floor(v));
    put(frame, f, slot, coarse);
    if (fineSlot >= 0)
        put(frame, f, fineSlot, int((v - coarse) * 255.0));
}

void Rig::putFixedValues(DmxFrame &frame) const
{
    for (const RigFixture &f : m_fixtures)
    {
        if (f.role == Role::None && f.roleMask == 0)
            continue;
        for (int s = 0; s < f.channels.size(); s++)
        {
            const RigChannel &rc = f.channels.at(s);
            if (rc.dynamic == false)
                put(frame, f, s, rc.safeValue);
        }
    }
}

void Rig::resetPolicyLog()
{
    m_violations = 0;
    m_policyLog.clear();
}

QStringList Rig::policySummary() const
{
    QStringList out;
    for (const RigFixture &f : m_fixtures)
    {
        QStringList fixed;
        QStringList never;
        for (const RigChannel &rc : f.channels)
        {
            if (rc.dynamic == false)
                fixed << QStringLiteral("%1=%2").arg(rc.index + 1).arg(rc.safeValue);
            for (const ValueRange &r : rc.forbidden)
                never << QStringLiteral("%1:%2-%3").arg(rc.index + 1).arg(r.min).arg(r.max);
        }
        out << QStringLiteral("%1 [%2, %3, %4] fixed {%5} never {%6}")
               .arg(f.name, fixtureClassName(f.cls), roleName(f.role), focusModelName(f.model),
                    fixed.join(", "), never.join(", "));
    }
    return out;
}

} // namespace MusicMode
