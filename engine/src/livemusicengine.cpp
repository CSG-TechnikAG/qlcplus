/*
  Q Light Controller Plus
  livemusicengine.cpp

  Beat/drop synchronised automatic light show generator driven by
  SongRequest playback data.

  Licensed under the Apache License, Version 2.0
*/

#include <QtMath>
#include <QPointF>
#include <QPolygonF>
#include <QStringList>
#include <climits>

#include <algorithm>
#include <cmath>

#include "livemusicengine.h"
#include "pathfunction.h"
#include "qlccapability.h"
#include "qlcfixturedef.h"
#include "qlcfixturehead.h"
#include "qlcfixturemode.h"
#include "qlcphysical.h"
#include "fixture.h"
#include "monitorproperties.h"
#include "doc.h"

namespace LiveMusic
{

static double clamp01(double value)
{
    return qBound(0.0, value, 1.0);
}

static double frac(double value)
{
    return value - std::floor(value);
}

static double lerp(double a, double b, double t)
{
    return a + (b - a) * t;
}

static double smoothStep(double t)
{
    t = clamp01(t);
    return t * t * (3.0 - 2.0 * t);
}

/** QColor uses float with Qt 6 and double with Qt 5. */
static void hsvOf(const QColor &color, float &h, float &s, float &v, float &a)
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    qreal part[4] = { 0.0, 0.0, 0.0, 1.0 };
#else
    float part[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
#endif
    color.getHsvF(&part[0], &part[1], &part[2], &part[3]);
    h = float(part[0]);
    s = float(part[1]);
    v = float(part[2]);
    a = float(part[3]);
}

static QColor saturatedEffectColor(const QColor &color, int fallbackHue = 0)
{
    if (color.isValid() == false)
        return QColor("#FF2040");

    float h = 0.0f, s = 0.0f, v = 0.0f, a = 1.0f;
    hsvOf(color, h, s, v, a);
    if (v <= 0.01f)
        return color;

    if (h < 0.0f)
    {
        // Neutral/white colours become a deterministic saturated hue so
        // effects never blind the audience with a white stage.
        h = float((fallbackHue % 360 + 360) % 360) / 360.0f;
        v = qMax(v, 0.88f);
    }
    s = qBound(0.80f, s, 1.0f);
    v = qBound(0.55f, v, 1.0f);
    return QColor::fromHsvF(h, s, v, a);
}

static QColor mixColor(const QColor &a, const QColor &b, double t)
{
    t = clamp01(t);
    if (a.isValid() == false)
        return b;
    if (b.isValid() == false)
        return a;
    if (t <= 0.0)
        return a;
    if (t >= 1.0)
        return b;

    float ha = 0.0f, sa = 0.0f, va = 0.0f, aa = 1.0f;
    float hb = 0.0f, sb = 0.0f, vb = 0.0f, ab = 1.0f;
    hsvOf(a, ha, sa, va, aa);
    hsvOf(b, hb, sb, vb, ab);

    const bool aChromatic = ha >= 0.0f;
    const bool bChromatic = hb >= 0.0f;
    if (aChromatic == false && bChromatic == false)
    {
        return QColor::fromRgbF(float(lerp(a.redF(), b.redF(), t)),
                                float(lerp(a.greenF(), b.greenF(), t)),
                                float(lerp(a.blueF(), b.blueF(), t)),
                                float(lerp(aa, ab, t)));
    }

    if (aChromatic == false)
    {
        ha = hb;
        sa = 0.0f;
    }
    if (bChromatic == false)
    {
        hb = ha;
        sb = 0.0f;
    }

    float dh = hb - ha;
    if (dh > 0.5f)
        dh -= 1.0f;
    else if (dh < -0.5f)
        dh += 1.0f;
    float h = ha + dh * float(t);
    h -= std::floor(h);

    // Interpolate hue/value, but never let complementary colours blend into
    // washed-out white/grey. Keep the colour strongly saturated.
    float s = qMax(sa, sb);
    s = qBound(0.78f, qMax(s, float(lerp(sa, sb, t))), 1.0f);
    const float v = qBound(0.35f, float(lerp(va, vb, t)), 1.0f);
    return QColor::fromHsvF(h, s, v, float(lerp(aa, ab, t)));
}

static quint32 hashString(const QString &text)
{
    quint32 h = 2166136261u;
    const QByteArray data = text.toUtf8();
    for (int i = 0; i < data.size(); i++)
    {
        h ^= quint8(data.at(i));
        h *= 16777619u;
    }
    return h;
}

static quint32 hashMix(quint32 h, quint32 value)
{
    value += 0x9e3779b9u;
    h ^= value;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    h ^= h >> 16;
    return h;
}

QString styleName(int style)
{
    switch (style)
    {
    case StyleParty: return QObject::tr("Party");
    case StyleEDM: return QObject::tr("EDM / Dance");
    case StyleRock: return QObject::tr("Rock");
    case StylePop: return QObject::tr("Pop");
    case StyleHipHop: return QObject::tr("Hip Hop");
    case StyleMetal: return QObject::tr("Metal");
    case StyleJazz: return QObject::tr("Jazz / Blues");
    case StyleReggae: return QObject::tr("Reggae");
    case StyleAcoustic: return QObject::tr("Acoustic / Ballad");
    case StyleAuto: return QObject::tr("Auto");
    case StyleUnknown:
    default: return QObject::tr("Unknown");
    }
}

QString sectionName(int section)
{
    switch (section)
    {
    case SectionIntro: return QObject::tr("Intro");
    case SectionVerse: return QObject::tr("Verse");
    case SectionBuild: return QObject::tr("Build");
    case SectionChorus: return QObject::tr("Chorus");
    case SectionDrop: return QObject::tr("Drop");
    case SectionBreakdown: return QObject::tr("Breakdown");
    case SectionBridge: return QObject::tr("Bridge");
    case SectionOutro: return QObject::tr("Outro");
    case SectionUnknown:
    default: return QObject::tr("Music");
    }
}

QString sceneName(int scene)
{
    switch (scene)
    {
    case ScenePulse: return QObject::tr("Pulse");
    case SceneColorChase: return QObject::tr("Colour Chase");
    case SceneRainbowSweep: return QObject::tr("Rainbow Sweep");
    case SceneDualTone: return QObject::tr("Dual Tone");
    case SceneStrobeDrop: return QObject::tr("Strobe Drop");
    case SceneGoboSpin: return QObject::tr("Gobo Spin");
    case ScenePrismRush: return QObject::tr("Prism Rush");
    case SceneFanWave: return QObject::tr("Fan Wave");
    case SceneFigureEight: return QObject::tr("Figure Eight");
    case SceneSmokeBreak: return QObject::tr("Smoke Break");
    case SceneBuild: return QObject::tr("Build Up");
    case SceneWhiteOut: return QObject::tr("White Out");
    case SceneBallyhoo: return QObject::tr("Ballyhoo");
    case SceneMarquee: return QObject::tr("Marquee");
    case SceneAlternating: return QObject::tr("Alternating");
    case SceneColorWave: return QObject::tr("Colour Wave");
    case SceneRipple: return QObject::tr("Ripple");
    case SceneSparkle: return QObject::tr("Sparkle");
    case SceneTwinkle: return QObject::tr("Twinkle");
    case SceneComet: return QObject::tr("Comet");
    case SceneScannerSweep: return QObject::tr("Scanner Sweep");
    case SceneColorWipe: return QObject::tr("Colour Wipe");
    case ScenePinwheel: return QObject::tr("Pinwheel");
    case SceneSplitChase: return QObject::tr("Split Chase");
    case SceneStrobeChase: return QObject::tr("Strobe Chase");
    case SceneBreathe: return QObject::tr("Breathe");
    case SceneHeartbeat: return QObject::tr("Heartbeat");
    case SceneBlink: return QObject::tr("Blink");
    case SceneChecker: return QObject::tr("Checkerboard");
    case SceneVULevels: return QObject::tr("Level Meter");
    case SceneFireflies: return QObject::tr("Fireflies");
    case SceneAmbientGlow: return QObject::tr("Ambient Glow");
    case SceneColorFade: return QObject::tr("Colour Fade");
    case SceneSoftChase: return QObject::tr("Soft Chase");
    case SceneMoonlight: return QObject::tr("Moonlight");
    case SceneSunrise: return QObject::tr("Sunrise");
    case SceneDrift: return QObject::tr("Drift");
    case SceneRoomWash: return QObject::tr("Room Wash");
    case SceneLeftRightBeats: return QObject::tr("Left/Right Beats");
    default: return QObject::tr("Auto");
    }
}

QString colorModeName(int mode)
{
    switch (mode)
    {
    case ColorRainbow: return QObject::tr("Rainbow");
    case ColorDuotone: return QObject::tr("Duotone");
    case ColorWarm: return QObject::tr("Warm");
    case ColorCool: return QObject::tr("Cool");
    case ColorSingle: return QObject::tr("Single colour");
    case ColorFiery: return QObject::tr("Fiery");
    case ColorElectric: return QObject::tr("Electric");
    case ColorNature: return QObject::tr("Nature");
    case ColorNeon: return QObject::tr("Neon");
    case ColorSunset: return QObject::tr("Sunset");
    case ColorOcean: return QObject::tr("Ocean");
    case ColorAuto:
    default: return QObject::tr("Auto");
    }
}

QString movementStyleName(int style)
{
    switch (style)
    {
    case MoveSweep: return QObject::tr("Sweep");
    case MoveCircle: return QObject::tr("Circle");
    case MoveFan: return QObject::tr("Fan");
    case MoveFigure8: return QObject::tr("Figure eight");
    case MoveBallyhoo: return QObject::tr("Ballyhoo");
    case MoveStatic: return QObject::tr("Static");
    case MovePath: return QObject::tr("Stage path");
    case MoveAuto:
    default: return QObject::tr("Auto");
    }
}

/*****************************************************************************
 * Colour palettes
 *****************************************************************************/

// ---- calibrated moving head math (mirrors the Stage Geometry model) ----

static QList<double> angleToDmxValues(double angle, double k, double t)
{
    QList<double> out;
    if (qAbs(k) < 1e-12)
        return out;

    const double nA = (angle - t) / (2.0 * M_PI);
    const double nB = (angle - t - k * 255.0) / (2.0 * M_PI);
    const int nMin = int(qCeil(qMin(nA, nB) - 1e-9));
    const int nMax = int(qFloor(qMax(nA, nB) + 1e-9));
    for (int n = nMin; n <= nMax; n++)
    {
        double value = (angle - t - 2.0 * M_PI * n) / k;
        if (value < -1e-6 || value > 255.0 + 1e-6)
            continue;
        value = qBound(0.0, value, 255.0);
        bool duplicate = false;
        for (int i = 0; i < out.size(); i++)
        {
            if (qAbs(out.at(i) - value) < 1e-4)
            {
                duplicate = true;
                break;
            }
        }
        if (duplicate == false)
            out.append(value);
    }
    std::sort(out.begin(), out.end());
    return out;
}

static bool aimStageTarget(const CalibratedMovingHead &head,
                           double targetX, double targetY, double targetZ,
                           double previousPan, double previousTilt,
                           double &panValue, double &tiltValue)
{
    if (qAbs(head.panK) < 1e-12 || qAbs(head.tiltK) < 1e-12)
        return false;

    const double fallbackZ[] = {
        targetZ,
        qMin(targetZ, head.z),
        head.z - 1.0,
        0.0
    };
    for (int attempt = 0; attempt < 4; attempt++)
    {
        const double pz = fallbackZ[attempt];
        const double r = qSqrt((targetX - head.x) * (targetX - head.x)
                               + (targetY - head.y) * (targetY - head.y));
        const double pan = qAtan2(targetY - head.y, targetX - head.x);
        const double tilt = qAtan2(r, head.z - pz);
        const QPair<double, double> branches[2] = {
            QPair<double, double>(pan, tilt),
            QPair<double, double>(pan + M_PI, -tilt)
        };

        QList<QPair<double, double> > pairs;
        for (int b = 0; b < 2; b++)
        {
            const QList<double> pans = angleToDmxValues(
                        branches[b].first, head.panK, head.panT);
            const QList<double> tilts = angleToDmxValues(
                        branches[b].second, head.tiltK, head.tiltT);
            for (int p = 0; p < pans.size(); p++)
                for (int t = 0; t < tilts.size(); t++)
                    pairs.append(QPair<double, double>(pans.at(p), tilts.at(t)));
        }
        if (pairs.isEmpty())
            continue;

        QPair<double, double> best = pairs.first();
        double bestCost = 1e30;
        for (int i = 0; i < pairs.size(); i++)
        {
            const QPair<double, double> &pair = pairs.at(i);
            double cost = 0.0;
            if (previousPan >= 0.0 && previousTilt >= 0.0)
                cost = qAbs(pair.first - previousPan)
                        + qAbs(pair.second - previousTilt);
            else
                cost = qAbs(pair.first - 127.5) + qAbs(pair.second - 127.5);
            if (cost < bestCost)
            {
                bestCost = cost;
                best = pair;
            }
        }
        panValue = best.first;
        tiltValue = best.second;
        return true;
    }
    return false;
}

static QList<QColor> paletteForStyle(int style)
{
    QList<QColor> palette;
    switch (style)
    {
    case StyleParty:
        palette << QColor("#FF2D8D") << QColor("#00D8FF") << QColor("#FFD000")
                << QColor("#39FF14") << QColor("#FF5A00") << QColor("#8A2BFF");
        break;
    case StyleEDM:
        palette << QColor("#00B8FF") << QColor("#FF00C8") << QColor("#7A00FF")
                << QColor("#00FF7F") << QColor("#FF4D00") << QColor("#FFE000");
        break;
    case StyleRock:
        palette << QColor("#FF1A00") << QColor("#FF6A00") << QColor("#FFB000")
                << QColor("#003CFF") << QColor("#B00020");
        break;
    case StylePop:
        palette << QColor("#FF3DA5") << QColor("#00D4FF") << QColor("#FFD400")
                << QColor("#9B30FF") << QColor("#FF5C00");
        break;
    case StyleHipHop:
        palette << QColor("#00FF66") << QColor("#9B00FF") << QColor("#FFD000")
                << QColor("#FF4D00") << QColor("#00B8FF");
        break;
    case StyleMetal:
        palette << QColor("#FF0000") << QColor("#FF4D00") << QColor("#6A00FF")
                << QColor("#B8003C") << QColor("#FFB000");
        break;
    case StyleJazz:
        palette << QColor("#FF9A00") << QColor("#1F4BFF") << QColor("#00A6A6")
                << QColor("#D0006A") << QColor("#7A4DFF");
        break;
    case StyleReggae:
        palette << QColor("#E60000") << QColor("#FFD700") << QColor("#00A650")
                << QColor("#00C8FF");
        break;
    case StyleAcoustic:
        palette << QColor("#FF9E2C") << QColor("#00808A") << QColor("#FF5C5C")
                << QColor("#6A4C93") << QColor("#C8A165");
        break;
    case StyleUnknown:
    default:
        palette << QColor("#FF2020") << QColor("#20FF50") << QColor("#2050FF")
                << QColor("#FF20C0") << QColor("#FFB000");
        break;
    }
    return palette;
}

static QList<QColor> paletteForMode(int mode)
{
    QList<QColor> palette;
    switch (mode)
    {
    case ColorWarm:
        palette << QColor("#FF2000") << QColor("#FF5A00") << QColor("#FF9500")
                << QColor("#FFD000");
        break;
    case ColorCool:
        palette << QColor("#0040FF") << QColor("#00A8FF") << QColor("#00FFD0")
                << QColor("#6A00FF");
        break;
    case ColorFiery:
        palette << QColor("#FF0000") << QColor("#FF3C00") << QColor("#FF7A00")
                << QColor("#FFB000");
        break;
    case ColorElectric:
        palette << QColor("#00E5FF") << QColor("#0066FF") << QColor("#FF00D4")
                << QColor("#FFE600");
        break;
    case ColorNature:
        palette << QColor("#00A650") << QColor("#39FF14") << QColor("#FFD000")
                << QColor("#FF8A00") << QColor("#00C8A0");
        break;
    case ColorNeon:
        palette << QColor("#FF00E6") << QColor("#00FFFF") << QColor("#7CFF00")
                << QColor("#FFE600") << QColor("#FF0066");
        break;
    case ColorSunset:
        palette << QColor("#FF3D00") << QColor("#FF2D8D") << QColor("#8A2BFF")
                << QColor("#FFB000");
        break;
    case ColorOcean:
        palette << QColor("#003CFF") << QColor("#0090FF") << QColor("#00D8FF")
                << QColor("#00FFD0") << QColor("#1F2A8A");
        break;
    default:
        break;
    }
    return palette;
}

static int capabilityMatchingName(const QLCChannel *channel,
                                  const QStringList &needles, int fallback)
{
    if (channel == NULL)
        return fallback;
    foreach (QLCCapability *cap, channel->capabilities())
    {
        const QString name = cap->name().toLower();
        foreach (const QString &needle, needles)
        {
            if (name.contains(needle))
                return cap->middle();
        }
    }
    return fallback;
}

static int slowRotationValue(const QLCChannel *channel, double strength)
{
    if (channel == NULL)
        return 140;
    foreach (QLCCapability *cap, channel->capabilities())
    {
        const QString name = cap->name().toLower();
        if (name.contains("rotation") || name.contains("rotate"))
        {
            const double t = clamp01(0.10 + 0.18 * clamp01(strength));
            return int(lerp(cap->min(), cap->max(), t));
        }
    }
    return int(lerp(132.0, 155.0, clamp01(strength)));
}

static int shutterOpenValue(const QLCChannel *channel)
{
    if (channel == NULL)
        return 0;
    foreach (QLCCapability *cap, channel->capabilities())
    {
        if (cap->preset() == QLCCapability::ShutterOpen)
            return cap->min();
    }
    const QStringList needles = QStringList() << "open" << "no function"
                                               << "on" << "no";
    foreach (QLCCapability *cap, channel->capabilities())
    {
        const QString name = cap->name().trimmed().toLower();
        foreach (const QString &needle, needles)
        {
            if (name == needle || name.startsWith(needle + " ")
                    || name.contains(needle))
            {
                // A pure strobe channel's neutral value is usually its
                // lowest range (strobe off).
                return cap->min();
            }
        }
    }
    return 0;
}

static int shutterCloseValue(const QLCChannel *channel)
{
    if (channel == NULL)
        return 0;
    foreach (QLCCapability *cap, channel->capabilities())
    {
        if (cap->preset() == QLCCapability::ShutterClose)
            return cap->min();
    }
    foreach (QLCCapability *cap, channel->capabilities())
    {
        const QString name = cap->name().trimmed().toLower();
        if (name.contains("close") || name.contains("off")
                || name.contains("blackout"))
            return cap->min();
    }
    return 0;
}

static int strobeValueForHz(const QLCChannel *channel, double hz)
{
    if (channel == NULL)
        return 0;
    hz = qBound(0.0, hz, 30.0);
    const double t = clamp01(hz / 20.0);

    // Prefer deterministic frequency ranges over random strobe capabilities
    // when a channel exposes both (e.g. Colors NerveStrobe HP white bar).
    foreach (QLCCapability *cap, channel->capabilities())
    {
        if (cap->preset() == QLCCapability::StrobeSlowToFast
                || cap->preset() == QLCCapability::StrobeFrequency
                || cap->preset() == QLCCapability::StrobeFreqRange)
        {
            return int(lerp(cap->min(), cap->max(), t));
        }
        if (cap->preset() == QLCCapability::StrobeFastToSlow)
            return int(lerp(cap->max(), cap->min(), t));
    }
    foreach (QLCCapability *cap, channel->capabilities())
    {
        if (cap->preset() == QLCCapability::StrobeRandom
                || cap->preset() == QLCCapability::StrobeRandomSlowToFast
                || cap->preset() == QLCCapability::StrobeRandomFastToSlow)
        {
            return int(lerp(cap->min(), cap->max(), t));
        }
    }

    // Preset-defined strobe channels often have a single synthetic 0..255
    // capability ("Strobe (Slow to fast)").
    if (channel->preset() == QLCChannel::ShutterStrobeSlowFast
            || channel->preset() == QLCChannel::ShutterStrobeFastSlow)
    {
        const bool fastFirst = channel->preset() == QLCChannel::ShutterStrobeFastSlow;
        const QList<QLCCapability *> caps = channel->capabilities();
        const int minValue = caps.isEmpty() ? 0 : caps.first()->min();
        const int maxValue = caps.isEmpty() ? 255 : caps.first()->max();
        return fastFirst ? int(lerp(maxValue, minValue, t))
                         : int(lerp(minValue, maxValue, t));
    }

    return int(lerp(0.0, 255.0, t));
}

static int goboRotationValue(const QLCChannel *channel, bool rotating)
{
    if (channel == NULL)
        return 0;
    foreach (QLCCapability *cap, channel->capabilities())
    {
        if (cap->preset() == QLCCapability::RotationStop)
            continue;
        if (rotating)
        {
            const QString name = cap->name().toLower();
            const bool clockwise = name.contains("clockwise")
                    && name.contains("counter") == false;
            if (cap->preset() == QLCCapability::RotationClockwiseFastToSlow
                    || (clockwise && name.contains("fast to slow")))
                return int(lerp(cap->min(), cap->max(), 0.80));
            if (cap->preset() == QLCCapability::RotationClockwiseSlowToFast
                    || (clockwise && name.contains("slow to fast")))
                return int(lerp(cap->min(), cap->max(), 0.20));
            if (cap->preset() == QLCCapability::RotationCounterClockwiseSlowToFast
                    || (name.contains("counterclockwise") && name.contains("slow to fast")))
                return int(lerp(cap->min(), cap->max(), 0.20));
            if (cap->preset() == QLCCapability::RotationCounterClockwiseFastToSlow
                    || (name.contains("counterclockwise") && name.contains("fast to slow")))
                return int(lerp(cap->min(), cap->max(), 0.80));
            if (name.contains("rotate") || name.contains("rotation")
                    || name.contains("spin"))
                return cap->middle();
        }
    }
    foreach (QLCCapability *cap, channel->capabilities())
    {
        if (cap->preset() == QLCCapability::RotationStop)
            return cap->middle();
        const QString name = cap->name().trimmed().toLower();
        if (name.contains("stop") || name.contains("off") || name == "no function")
            return cap->middle();
    }
    return 0;
}

static int colorWheelOffValue(const QLCChannel *channel, bool allowWhite)
{
    if (channel == NULL)
        return 0;
    foreach (QLCCapability *cap, channel->capabilities())
    {
        const QString name = cap->name().trimmed().toLower();
        if (name == "no" || name.startsWith("no ")
                || name.contains("no function") || name.contains("off")
                || name.contains("blackout") || name == "none"
                || name.startsWith("none "))
            return cap->middle();
    }
    if (allowWhite)
    {
        foreach (QLCCapability *cap, channel->capabilities())
        {
            const QString name = cap->name().trimmed().toLower();
            if (name.contains("open") || name.contains("white"))
                return cap->middle();
        }
    }
    return 0;
}

static double movementAmplitudeForSection(int section, double calmness,
                                          int energySetting)
{
    double sectionMovement = 0.6;
    switch (section)
    {
    case SectionIntro: sectionMovement = 0.40; break;
    case SectionVerse: sectionMovement = 0.62; break;
    case SectionBuild: sectionMovement = 0.78; break;
    case SectionChorus: sectionMovement = 0.90; break;
    case SectionDrop: sectionMovement = 1.0; break;
    case SectionBreakdown: sectionMovement = 0.32; break;
    case SectionOutro: sectionMovement = 0.40; break;
    default: break;
    }
    return sectionMovement
            * (0.65 + (1.0 - calmness) * 0.35)
            * (0.78 + energySetting / 100.0 * 0.22);
}

static bool styleAvoidsStrobe(int style)
{
    return style == StyleJazz || style == StyleAcoustic;
}

static bool styleLikesGobo(int style)
{
    return style == StyleRock || style == StyleMetal || style == StyleEDM
            || style == StyleHipHop || style == StylePop || style == StyleParty;
}

static bool styleLikesPrism(int style)
{
    return style == StyleEDM || style == StylePop || style == StyleParty;
}

static int sectionBaseEnergy(int section)
{
    switch (section)
    {
    case SectionIntro: return 30;
    case SectionVerse: return 55;
    case SectionBuild: return 70;
    case SectionChorus: return 88;
    case SectionDrop: return 100;
    case SectionBreakdown: return 30;
    case SectionBridge: return 50;
    case SectionOutro: return 35;
    default: return 60;
    }
}

static int sectionFromName(const QString &name)
{
    const QString n = name.toLower();
    if (n.contains("intro")) return SectionIntro;
    if (n.contains("verse")) return SectionVerse;
    if (n.contains("build") || n.contains("rise")) return SectionBuild;
    if (n.contains("chorus") || n.contains("hook")) return SectionChorus;
    if (n.contains("drop")) return SectionDrop;
    if (n.contains("break") || n.contains("bridge")) return SectionBreakdown;
    if (n.contains("outro") || n.contains("end")) return SectionOutro;
    return SectionUnknown;
}

static double dbToEnergy(double db)
{
    return clamp01((db + 45.0) / 42.0);
}

/*****************************************************************************
 * Genre / style detection
 *****************************************************************************/

static QString normaliseStyleText(const QString &text)
{
    QString out = text.toLower();
    out.replace('&', ' ');
    out.replace('/', ' ');
    out.replace('-', ' ');
    out.replace('_', ' ');
    out.replace('\'', ' ');
    QString clean;
    clean.reserve(out.size());
    for (int i = 0; i < out.size(); i++)
    {
        const QChar ch = out.at(i);
        if (ch.isLetterOrNumber())
            clean.append(ch);
        else
            clean.append(' ');
    }
    while (clean.contains("  "))
        clean.replace("  ", " ");
    return clean.trimmed();
}

struct StyleKeyword
{
    int style;
    const char *keyword;
    int weight;
};

static int scoreStyleKeywords(const QString &rawText, int style)
{
    static const StyleKeyword keywords[] = {
        // Metal
        { StyleMetal, "metal", 4 }, { StyleMetal, "metalcore", 5 },
        { StyleMetal, "deathcore", 5 }, { StyleMetal, "grindcore", 5 },
        { StyleMetal, "heavy metal", 5 }, { StyleMetal, "black metal", 5 },
        { StyleMetal, "thrash", 4 }, { StyleMetal, "djent", 4 },
        { StyleMetal, "hardcore", 2 }, { StyleMetal, "scream", 2 },
        { StyleMetal, "nu metal", 4 },
        // Reggae
        { StyleReggae, "reggae", 5 }, { StyleReggae, "dancehall", 4 },
        { StyleReggae, "rocksteady", 5 }, { StyleReggae, "ska", 3 },
        { StyleReggae, "ragga", 4 }, { StyleReggae, "dub", 2 },
        // Jazz / Blues
        { StyleJazz, "jazz", 5 }, { StyleJazz, "blues", 5 },
        { StyleJazz, "swing", 3 }, { StyleJazz, "bebop", 4 },
        { StyleJazz, "big band", 4 }, { StyleJazz, "bossa nova", 4 },
        { StyleJazz, "fusion", 2 }, { StyleJazz, "soul", 2 },
        { StyleJazz, "funk", 2 },
        // Acoustic / Ballad
        { StyleAcoustic, "classical", 5 }, { StyleAcoustic, "acoustic", 5 },
        { StyleAcoustic, "piano", 2 }, { StyleAcoustic, "ballad", 4 },
        { StyleAcoustic, "folk", 4 }, { StyleAcoustic, "folk rock", 5 },
        { StyleAcoustic, "soft rock", 5 }, { StyleAcoustic, "acoustic rock", 5 },
        { StyleAcoustic, "unplugged", 4 },
        { StyleAcoustic, "singer songwriter", 4 }, { StyleAcoustic, "orchestra", 4 },
        { StyleAcoustic, "orchestral", 4 }, { StyleAcoustic, "chamber", 3 },
        { StyleAcoustic, "ambient", 2 }, { StyleAcoustic, "chill", 2 },
        { StyleAcoustic, "akustik", 4 }, { StyleAcoustic, "klassik", 4 },
        { StyleAcoustic, "klassisch", 4 }, { StyleAcoustic, "ballade", 4 },
        // Hip Hop
        { StyleHipHop, "hip hop", 5 }, { StyleHipHop, "hiphop", 5 },
        { StyleHipHop, "rap", 4 }, { StyleHipHop, "trap", 4 },
        { StyleHipHop, "drill", 4 }, { StyleHipHop, "grime", 3 },
        { StyleHipHop, "phonk", 4 }, { StyleHipHop, "boom bap", 5 },
        { StyleHipHop, "deutschrap", 5 }, { StyleHipHop, "crunk", 4 },
        { StyleHipHop, "r b", 3 }, { StyleHipHop, "rnb", 3 },
        // Rock
        { StyleRock, "rock", 4 }, { StyleRock, "punk", 4 },
        { StyleRock, "grunge", 4 }, { StyleRock, "alternative", 2 },
        { StyleRock, "indie", 2 }, { StyleRock, "emo", 3 },
        { StyleRock, "post rock", 5 }, { StyleRock, "rockabilly", 4 },
        { StyleRock, "garage rock", 4 }, { StyleRock, "classic rock", 5 },
        { StyleRock, "hard rock", 5 }, { StyleRock, "pop punk", 5 },
        // EDM
        { StyleEDM, "edm", 5 }, { StyleEDM, "house", 4 },
        { StyleEDM, "techno", 5 }, { StyleEDM, "trance", 5 },
        { StyleEDM, "dubstep", 5 }, { StyleEDM, "electro", 4 },
        { StyleEDM, "electronic", 4 }, { StyleEDM, "hardstyle", 5 },
        { StyleEDM, "hard dance", 4 }, { StyleEDM, "drum and bass", 5 },
        { StyleEDM, "drum n bass", 5 }, { StyleEDM, "dnb", 4 },
        { StyleEDM, "d b", 1 }, { StyleEDM, "jungle", 3 },
        { StyleEDM, "breakbeat", 4 }, { StyleEDM, "bassline", 3 },
        { StyleEDM, "synthwave", 4 }, { StyleEDM, "vaporwave", 3 },
        { StyleEDM, "future bass", 5 }, { StyleEDM, "big room", 5 },
        { StyleEDM, "progressive house", 5 }, { StyleEDM, "deep house", 5 },
        { StyleEDM, "tech house", 5 }, { StyleEDM, "rave", 4 },
        { StyleEDM, "club mix", 4 }, { StyleEDM, "2 unlimited", 4 },
        { StyleEDM, "remix", 1 },
        // Party / Dance / Schlager
        { StyleParty, "party", 4 }, { StyleParty, "dance", 3 },
        { StyleParty, "disco", 4 }, { StyleParty, "eurodance", 5 },
        { StyleParty, "euro", 2 }, { StyleParty, "hampster", 5 },
        { StyleParty, "hampsterdance", 5 }, { StyleParty, "schlager", 4 },
        { StyleParty, "volksmusik", 4 }, { StyleParty, "blasmusik", 4 },
        { StyleParty, "fasching", 4 }, { StyleParty, "karneval", 4 },
        { StyleParty, "ballermann", 5 }, { StyleParty, "apres ski", 5 },
        { StyleParty, "medley", 3 }, { StyleParty, "mashup", 3 },
        { StyleParty, "cover", 1 }, { StyleParty, "tanzmusik", 4 },
        // Pop
        { StylePop, "pop", 4 }, { StylePop, "charts", 4 },
        { StylePop, "chart", 3 }, { StylePop, "radio", 2 },
        { StylePop, "k pop", 5 }, { StylePop, "j pop", 5 },
        { StylePop, "dance pop", 5 }, { StylePop, "synth pop", 5 },
        { StylePop, "top 40", 4 }, { StylePop, "mainstream", 3 },
        { StylePop, "boy band", 3 }, { StylePop, "girl group", 3 }
    };

    int score = 0;
    const QString text = " " + rawText + " ";
    for (size_t i = 0; i < sizeof(keywords) / sizeof(keywords[0]); i++)
    {
        if (keywords[i].style != style)
            continue;
        const QString key = QString::fromLatin1(keywords[i].keyword);
        if (text.contains(" " + key + " ") || text.contains(" " + key + "s "))
            score += keywords[i].weight;
    }
    return score;
}

int LiveMusicEngine::detectStyle(const Song &song)
{
    const QString genre = normaliseStyleText(song.genre);
    const QString title = normaliseStyleText(song.title);
    const QString artist = normaliseStyleText(song.artist);

    // Weighted text score: the genre tag is the strongest signal, followed by
    // the title and finally the artist name.
    int textScores[StyleUnknown];
    for (int i = StyleAuto; i < StyleUnknown; i++)
        textScores[i] = scoreStyleKeywords(genre, i) * 4
                      + scoreStyleKeywords(title, i) * 2
                      + scoreStyleKeywords(artist, i);

    int textBest = StyleUnknown;
    int textBestScore = 0;
    for (int i = StyleParty; i < StyleUnknown; i++)
    {
        if (textScores[i] > textBestScore)
        {
            textBestScore = textScores[i];
            textBest = i;
        }
    }

    if (textBestScore >= 2)
        return textBest;

    // No usable genre tag (very common for YouTube/send-in-list entries).
    // Infer from the audio analysis instead of returning "Unknown".
    const bool hasAudio = song.bpm > 20.0 || song.timeline.isEmpty() == false
            || song.parts.isEmpty() == false || song.drops.isEmpty() == false;
    if (hasAudio == false)
        return textBestScore > 0 ? textBest : StyleUnknown;

    double energy = 0.0;
    double low = 0.0;
    double mid = 0.0;
    double high = 0.0;
    if (song.timeline.isEmpty() == false)
    {
        int count = 0;
        for (int i = 0; i < song.timeline.size(); i += qMax(1, song.timeline.size() / 200))
        {
            const TimelinePoint &p = song.timeline.at(i);
            if (p.rmsDb < -90.0)
                continue;
            energy += dbToEnergy(p.rmsDb);
            low += clamp01(p.low);
            mid += clamp01(p.mid);
            high += clamp01(p.high);
            count++;
        }
        if (count > 0)
        {
            energy /= count;
            low /= count;
            mid /= count;
            high /= count;
        }
    }
    if (energy <= 0.0)
        energy = clamp01((song.loudness + 26.0) / 22.0);

    const double bpm = song.bpm > 20.0 ? song.bpm : 0.0;
    const double lufs = song.loudness;
    const double dynamics = song.dynamicRange;
    const bool compressed = dynamics > 0.0 && dynamics < 8.0;
    const bool loudMaster = lufs > -13.0;
    const bool brightMaster = high > mid && high > 0.25;

    double audioScores[StyleUnknown];
    for (int i = StyleAuto; i < StyleUnknown; i++)
        audioScores[i] = 0.0;

    if (bpm > 0.0)
    {
        // Tempo windows
        auto tempoScore = [bpm](double centre, double spread) -> double
        {
            const double d = (bpm - centre) / spread;
            return std::exp(-0.5 * d * d);
        };
        audioScores[StyleEDM] += tempoScore(128.0, 18.0) * 3.0;
        audioScores[StyleEDM] += tempoScore(150.0, 16.0) * 1.6; // hardstyle / trap-ish fast
        audioScores[StyleParty] += tempoScore(128.0, 22.0) * 2.4;
        audioScores[StylePop] += tempoScore(112.0, 20.0) * 2.0;
        audioScores[StyleRock] += tempoScore(132.0, 26.0) * 2.2;
        audioScores[StyleMetal] += tempoScore(155.0, 32.0) * 2.4;
        audioScores[StyleHipHop] += tempoScore(88.0, 18.0) * 3.2;
        audioScores[StyleHipHop] += tempoScore(142.0, 14.0) * 1.0;
        audioScores[StyleJazz] += tempoScore(105.0, 40.0) * 1.4;
        audioScores[StyleReggae] += tempoScore(78.0, 16.0) * 3.0;
        audioScores[StyleAcoustic] += tempoScore(88.0, 30.0) * 1.2;
    }

    // Energy / density / dynamics fingerprints
    audioScores[StyleEDM] += energy * 1.8 + low * 1.2 + (compressed ? 0.8 : 0.0);
    audioScores[StyleParty] += energy * 1.4 + (compressed ? 0.5 : 0.0);
    audioScores[StylePop] += energy * 1.1 + (brightMaster ? 0.9 : 0.0)
            + (compressed ? 0.5 : 0.0);
    audioScores[StyleRock] += energy * 1.0 + mid * 1.2 + high * 0.6;
    audioScores[StyleMetal] += energy * 1.8 + low * 0.8 + mid * 0.9
            + (loudMaster ? 1.4 : 0.0);
    audioScores[StyleHipHop] += low * 2.2 + energy * 0.8;
    audioScores[StyleJazz] += (dynamics > 9.0 ? 1.6 : 0.0)
            + (energy < 0.60 ? 0.8 : 0.0) + mid * 0.6;
    audioScores[StyleReggae] += low * 1.4 + mid * 0.8 + (bpm > 60.0 && bpm < 100.0 ? 0.8 : 0.0);
    audioScores[StyleAcoustic] += (dynamics > 10.0 ? 2.0 : 0.0)
            + (energy < 0.50 ? 1.4 : 0.0) + (low < 0.45 ? 0.6 : 0.0);

    if (song.drops.size() >= 2 && energy > 0.55)
        audioScores[StyleEDM] += 0.8;
    if (song.drops.size() >= 4)
        audioScores[StyleParty] += 0.6;

    int best = StyleUnknown;
    double bestScore = 0.0;
    for (int i = StyleParty; i < StyleUnknown; i++)
    {
        // Blend in a weak textual hint as a tie breaker.
        audioScores[i] += textScores[i] * 0.25;
        if (audioScores[i] > bestScore)
        {
            bestScore = audioScores[i];
            best = i;
        }
    }

    if (bestScore < 0.35)
        return textBestScore > 0 ? textBest : StyleUnknown;
    return best;
}

/*****************************************************************************
 * LiveMusicEngine basic state
 *****************************************************************************/

LiveMusicEngine::LiveMusicEngine(Doc *doc)
    : m_doc(doc)
    , m_dirty(true)
    , m_fogDirty(true)
{
}

void LiveMusicEngine::setDoc(Doc *doc)
{
    m_doc = doc;
    m_dirty = true;
}

Doc *LiveMusicEngine::doc() const
{
    return m_doc;
}

void LiveMusicEngine::setFixtures(const QList<FixtureConfig> &fixtures)
{
    m_fixtures = fixtures;
    m_lastStageAim.clear();
    m_dirty = true;
}

QList<FixtureConfig> LiveMusicEngine::fixtures() const
{
    return m_fixtures;
}

void LiveMusicEngine::setSettings(const ShowSettings &settings)
{
    m_settings = settings;
    m_fogDirty = true;
}

ShowSettings LiveMusicEngine::settings() const
{
    return m_settings;
}

void LiveMusicEngine::setSong(const Song &song)
{
    m_song = song;
    std::sort(m_song.bpmSegments.begin(), m_song.bpmSegments.end(),
              [](const BpmSegment &a, const BpmSegment &b)
    {
        return a.start < b.start;
    });
    std::sort(m_song.risers.begin(), m_song.risers.end(),
              [](const Riser &a, const Riser &b)
    {
        return a.start < b.start;
    });
    m_dirty = true;
    m_fogDirty = true;
}

Song LiveMusicEngine::song() const
{
    return m_song;
}

void LiveMusicEngine::setPlayback(const Playback &playback)
{
    m_playback = playback;
}

Playback LiveMusicEngine::playback() const
{
    return m_playback;
}

void LiveMusicEngine::setStageCalibration(const StageCalibration &calibration)
{
    auto differs = [](double a, double b) { return qAbs(a - b) > 1e-9; };
    bool changed = differs(m_calibration.stageWidth, calibration.stageWidth)
            || differs(m_calibration.stageDepth, calibration.stageDepth)
            || differs(m_calibration.roomMinX, calibration.roomMinX)
            || differs(m_calibration.roomMaxX, calibration.roomMaxX)
            || differs(m_calibration.roomMinY, calibration.roomMinY)
            || differs(m_calibration.roomMaxY, calibration.roomMaxY)
            || differs(m_calibration.roomMinZ, calibration.roomMinZ)
            || differs(m_calibration.roomMaxZ, calibration.roomMaxZ)
            || m_calibration.heads.size() != calibration.heads.size();
    if (changed == false)
    {
        for (QMap<quint32, CalibratedMovingHead>::const_iterator it =
                     calibration.heads.constBegin();
             it != calibration.heads.constEnd(); ++it)
        {
            const CalibratedMovingHead *old = m_calibration.head(it.key());
            const CalibratedMovingHead &cur = it.value();
            if (old == NULL || differs(old->x, cur.x)
                    || differs(old->y, cur.y) || differs(old->z, cur.z)
                    || differs(old->panK, cur.panK)
                    || differs(old->panT, cur.panT)
                    || differs(old->tiltK, cur.tiltK)
                    || differs(old->tiltT, cur.tiltT))
            {
                changed = true;
                break;
            }
        }
    }
    m_calibration = calibration;
    if (changed)
        m_lastStageAim.clear();
}

StageCalibration LiveMusicEngine::stageCalibration() const
{
    return m_calibration;
}

void LiveMusicEngine::invalidate()
{
    m_dirty = true;
    m_fogDirty = true;
}

/*****************************************************************************
 * Fixture profiles and heads / segments
 *****************************************************************************/

void LiveMusicEngine::classifyChannel(Profile &profile, int headIndex,
                                       quint32 index) const
{
    if (profile.fixture == NULL)
        return;

    const QLCChannel *channel = profile.fixture->channel(index);
    if (channel == NULL)
        return;

    ProfileChannel pc;
    pc.info.index = index;
    pc.info.group = channel->group();
    pc.info.preset = channel->preset();
    pc.info.colour = channel->colour();
    pc.info.controlByte = channel->controlByte();
    pc.info.name = channel->name();
    pc.group = channel->group();
    pc.colour = channel->colour();
    pc.preset = channel->preset();
    profile.channels.append(pc);

    ProfileHead *head = NULL;
    if (headIndex >= 0 && headIndex < profile.heads.size())
        head = &profile.heads[headIndex];

    const QString name = channel->name().toLower();
    const bool isFine = channel->controlByte() == QLCChannel::LSB;

    // Dedicated white bar channels (Varytec Colors NerveStrobe HP and
    // similar blinders) are effect accents, not always-on wash dimmers.
    // Keep them separate so the engine can switch them off, pulse them and
    // strobe them with variation instead of driving them at full output.
    if (name.contains("white bar") || name.contains("whitebar"))
    {
        if (name.contains("pulse") || name.contains("constant"))
            profile.whiteBarPulse.append(index);
        else if (name.contains("strobe") || name.contains("shutter"))
            profile.whiteBarStrobe.append(index);
        else
            profile.whiteBarDimmer.append(index);
        profile.hasWhiteBar = true;
        return;
    }

    if (channel->group() == QLCChannel::Pan)
    {
        if (isFine)
            profile.panFine.append(index);
        else
            profile.pan.append(index);
        return;
    }
    if (channel->group() == QLCChannel::Tilt)
    {
        if (isFine)
            profile.tiltFine.append(index);
        else
            profile.tilt.append(index);
        return;
    }

    switch (channel->preset())
    {
    case QLCChannel::ColorWheel:
    case QLCChannel::ColorWheelFine:
    case QLCChannel::ColorMacro:
        profile.colorWheel.append(index);
        return;
    case QLCChannel::GoboWheel:
    case QLCChannel::GoboWheelFine:
    case QLCChannel::GoboIndex:
    case QLCChannel::GoboIndexFine:
        profile.gobo.append(index);
        return;
    case QLCChannel::PrismRotationSlowFast:
    case QLCChannel::PrismRotationFastSlow:
        profile.prismRotation.append(index);
        return;
    case QLCChannel::ShutterStrobeSlowFast:
    case QLCChannel::ShutterStrobeFastSlow:
        profile.strobe.append(index);
        return;
    case QLCChannel::BeamZoomSmallBig:
    case QLCChannel::BeamZoomBigSmall:
    case QLCChannel::BeamZoomFine:
        profile.beamZoom.append(index);
        return;
    case QLCChannel::BeamFocusNearFar:
    case QLCChannel::BeamFocusFarNear:
    case QLCChannel::BeamFocusFine:
    case QLCChannel::ShutterIrisMinToMax:
    case QLCChannel::ShutterIrisMaxToMin:
    case QLCChannel::ShutterIrisFine:
        profile.beamFocus.append(index);
        return;
    default:
        break;
    }

    auto appendColour = [&head, index](QLCChannel::PrimaryColour colour) -> bool
    {
        if (head == NULL)
            return false;
        switch (colour)
        {
        case QLCChannel::Red: head->red.append(index); break;
        case QLCChannel::Green: head->green.append(index); break;
        case QLCChannel::Blue: head->blue.append(index); break;
        case QLCChannel::Cyan: head->cyan.append(index); break;
        case QLCChannel::Magenta: head->magenta.append(index); break;
        case QLCChannel::Yellow: head->yellow.append(index); break;
        case QLCChannel::White: head->white.append(index); break;
        case QLCChannel::Amber: head->amber.append(index); break;
        case QLCChannel::UV: head->uv.append(index); break;
        default:
            return false;
        }
        return true;
    };

    if (channel->group() == QLCChannel::Colour)
    {
        if (channel->colour() != QLCChannel::NoColour)
        {
            if (appendColour(channel->colour()) == false)
                profile.colorWheel.append(index);
        }
        else
            profile.colorWheel.append(index);
        return;
    }

    if (channel->group() == QLCChannel::Gobo)
    {
        bool rotation = name.contains("rotation") || name.contains("rotate")
                || name.contains("spin");
        foreach (QLCCapability *cap, channel->capabilities())
        {
            if (cap->preset() == QLCCapability::RotationStop
                    || cap->preset() == QLCCapability::RotationClockwiseFastToSlow
                    || cap->preset() == QLCCapability::RotationClockwiseSlowToFast
                    || cap->preset() == QLCCapability::RotationCounterClockwiseFastToSlow
                    || cap->preset() == QLCCapability::RotationCounterClockwiseSlowToFast)
            {
                rotation = true;
                break;
            }
        }
        if (rotation)
            profile.goboRotation.append(index);
        else
            profile.gobo.append(index);
        return;
    }
    if (channel->group() == QLCChannel::Prism)
    {
        if (channel->preset() == QLCChannel::PrismRotationSlowFast
                || channel->preset() == QLCChannel::PrismRotationFastSlow)
            profile.prismRotation.append(index);
        else
            profile.prism.append(index);
        return;
    }
    if (channel->group() == QLCChannel::Shutter)
    {
        bool isStrobe = (channel->preset() == QLCChannel::ShutterStrobeSlowFast
                || channel->preset() == QLCChannel::ShutterStrobeFastSlow);
        if (name.contains("strobe") == true)
            isStrobe = true;
        if (isStrobe == false)
        {
            foreach (QLCCapability *cap, channel->capabilities())
            {
                if (cap->preset() == QLCCapability::StrobeSlowToFast
                        || cap->preset() == QLCCapability::StrobeFastToSlow
                        || cap->preset() == QLCCapability::StrobeRandom
                        || cap->preset() == QLCCapability::StrobeFrequency
                        || cap->preset() == QLCCapability::StrobeFreqRange
                        || cap->preset() == QLCCapability::StrobeRandomSlowToFast
                        || cap->preset() == QLCCapability::StrobeRandomFastToSlow
                        || cap->name().toLower().contains("strobe"))
                {
                    isStrobe = true;
                    break;
                }
            }
        }
        if (isStrobe)
            profile.strobe.append(index);
        else
            profile.shutter.append(index);
        return;
    }
    if (channel->group() == QLCChannel::Beam)
    {
        if (channel->preset() == QLCChannel::BeamZoomSmallBig
                || channel->preset() == QLCChannel::BeamZoomBigSmall
                || channel->preset() == QLCChannel::BeamZoomFine)
            profile.beamZoom.append(index);
        else
            profile.beamFocus.append(index);
        return;
    }

    if (channel->group() == QLCChannel::Effect)
    {
        if (profile.isSmoke || profile.isHazer)
        {
            profile.smoke.append(index);
            return;
        }
        if (name.contains("motor") || name.contains("rotation")
                || name.contains("speed") || name.contains("index"))
            profile.motor.append(index);
        else
            profile.effectMode.append(index);
        return;
    }

    if (channel->group() == QLCChannel::Intensity)
    {
        if (channel->colour() != QLCChannel::NoColour)
        {
            if (appendColour(channel->colour()) == false && head == NULL)
            {
                // Last-resort fallback: attach to the first head.
                if (profile.heads.isEmpty() == false)
                {
                    head = &profile.heads[0];
                    appendColour(channel->colour());
                }
            }
            return;
        }

        bool lampChannel = false;
        foreach (QLCCapability *cap, channel->capabilities())
        {
            if (cap->preset() == QLCCapability::LampOn
                    || cap->preset() == QLCCapability::LampOff)
            {
                lampChannel = true;
                break;
            }
        }

        if (lampChannel)
        {
            if (head != NULL)
                head->lamp.append(index);
            else
                profile.lamp.append(index);
        }
        else
        {
            // Channels not belonging to any fixture head are global/master
            // dimmers (e.g. the 15ch Eurolite CLS-18 dimmer controller).
            if (head != NULL)
            {
                if (isFine)
                    head->dimmerFine.append(index);
                else
                    head->dimmer.append(index);
                head->hasDimmer = true;
            }
            else
            {
                if (isFine)
                    profile.dimmerFine.append(index);
                else
                    profile.dimmer.append(index);
                profile.hasDimmer = true;
            }
        }
        return;
    }

    if (profile.isSmoke || profile.isHazer)
    {
        if (channel->group() == QLCChannel::Effect
                || name.contains("smoke") || name.contains("fog")
                || name.contains("haze") || name.contains("fan")
                || name.contains("pump") || name.contains("heat"))
            profile.smoke.append(index);
    }
}

void LiveMusicEngine::rebuildProfiles()
{
    m_profiles.clear();
    if (m_doc == NULL)
        return;

    // Build profiles in fixture-id order so patterns are deterministic.
    QList<FixtureConfig> sorted = m_fixtures;
    std::sort(sorted.begin(), sorted.end(), [](const FixtureConfig &a, const FixtureConfig &b)
    {
        return a.fixtureId < b.fixtureId;
    });

    int count = 0;
    foreach (const FixtureConfig &config, sorted)
    {
        Fixture *fixture = m_doc->fixture(config.fixtureId);
        if (fixture == NULL)
            continue;
        count++;
    }

    int index = 0;
    MonitorProperties *monitor = m_doc->monitorProperties();
    double fallbackX = 0.0;
    double fallbackY = 0.0;

    foreach (const FixtureConfig &config, sorted)
    {
        Fixture *fixture = m_doc->fixture(config.fixtureId);
        if (fixture == NULL)
            continue;

        Profile profile;
        profile.fixture = fixture;
        profile.config = config;
        profile.index = index++;
        profile.count = qMax(1, count);
        profile.isSmoke = fixture->type() == QLCFixtureDef::Smoke;
        profile.isHazer = fixture->type() == QLCFixtureDef::Hazer;
        const QLCFixtureDef::FixtureType fixtureType = fixture->type();
        profile.isEffectFixture = (fixtureType == QLCFixtureDef::Effect
                || fixtureType == QLCFixtureDef::Laser
                || fixtureType == QLCFixtureDef::Flower
                || fixtureType == QLCFixtureDef::Scanner);
        // Conventional incandescent dimmers (including the built-in
        // Generic / Generic dimmer) look best with slow, warm fades.
        const QLCFixtureDef *fixtureDef = fixture->fixtureDef();
        const QString fixtureManufacturer = fixtureDef != NULL
                ? fixtureDef->manufacturer().toLower() : QString();
        const QString fixtureModel = fixtureDef != NULL
                ? fixtureDef->model().toLower() : QString();
        profile.isIncandescentDimmer = (fixtureType == QLCFixtureDef::Dimmer)
                || (fixtureManufacturer == "generic"
                    && fixtureModel == "generic");

        QLCFixtureMode *mode = fixture->fixtureMode();
        QSize physicalSize(300, 200);
        if (mode != NULL)
        {
            const QLCPhysical physical = mode->physical();
            profile.panMax = physical.focusPanMax() > 0 ? physical.focusPanMax() : 540;
            profile.tiltMax = physical.focusTiltMax() > 0 ? physical.focusTiltMax() : 270;
            if (physical.width() > 0)
                physicalSize.setWidth(physical.width());
            if (physical.height() > 0)
                physicalSize.setHeight(physical.height());
        }

        int headCount = fixture->heads();
        if (headCount <= 0)
            headCount = 1;
        for (int h = 0; h < headCount; h++)
        {
            ProfileHead head;
            head.index = h;
            profile.heads.append(head);
        }

        for (quint32 ch = 0; ch < fixture->channels(); ch++)
        {
            int headIndex = -1;
            if (mode != NULL)
                headIndex = mode->headForChannel(ch);
            classifyChannel(profile, headIndex, ch);
        }

        // If a fixture only has head colour or head dimmer channels, the
        // profile has "dimmer capability" through those heads.
        bool anyHeadDimmer = false;
        foreach (const ProfileHead &head, profile.heads)
        {
            if (head.hasDimmer)
                anyHeadDimmer = true;
        }
        profile.hasDimmer = profile.hasDimmer || anyHeadDimmer;

        // Compute the 2D stage position of the fixture and each of its heads.
        bool hasMonitorPosition = (monitor != NULL && monitor->containsItem(fixture->id(), 0, 0));
        QPointF base(fallbackX, fallbackY);
        QVector3D rotation(0, 0, 0);
        if (hasMonitorPosition)
        {
            const QVector3D p = monitor->fixturePosition(fixture->id(), 0, 0);
            base = QPointF(p.x(), p.y());
            rotation = monitor->fixtureRotation(fixture->id(), 0, 0);
            fallbackX = qMax(fallbackX, base.x() + 500.0);
            if (fallbackX < 500.0)
                fallbackY = base.y();
        }
        else
        {
            fallbackX += 500.0;
        }

        const double rotationRad = qDegreesToRadians(rotation.y());
        const double cosR = std::cos(rotationRad);
        const double sinR = std::sin(rotationRad);

        QSize layout(1, 1);
        if (mode != NULL)
        {
            layout = mode->physical().layoutSize();
            if (layout.width() <= 0) layout.setWidth(1);
            if (layout.height() <= 0) layout.setHeight(1);
        }
        int cols = layout.width();
        int rows = layout.height();
        if (cols * rows != headCount)
        {
            if (cols > 1 && cols <= headCount)
                rows = (headCount + cols - 1) / cols;
            else if (rows > 1 && rows <= headCount)
                cols = (headCount + rows - 1) / rows;
            else
            {
                cols = headCount;
                rows = 1;
            }
        }

        // The physical dimensions tell us whether a linear fixture is a
        // horizontal bar or a vertical strip (e.g. Eurolite CLS-18).
        bool verticalBar = (rows == 1 && cols > 1
                            && physicalSize.height() > physicalSize.width() * 1.2);
        if (verticalBar)
        {
            const int swap = cols;
            cols = rows;
            rows = swap;
        }

        const double width = physicalSize.width();
        const double height = physicalSize.height();
        for (int h = 0; h < headCount; h++)
        {
            double lx = 0.0;
            double ly = 0.0;
            if (headCount > 1)
            {
                const int col = h % cols;
                const int row = h / cols;
                if (verticalBar)
                {
                    lx = (cols > 1 ? ((row + 0.5) / rows - 0.5) : 0.0) * width;
                    ly = (rows > 1 ? ((col + 0.5) / rows - 0.5) : 0.0) * height;
                    // For a true vertical strip the long axis is Y.
                    ly = ((h + 0.5) / headCount - 0.5) * height;
                    lx = 0.0;
                }
                else
                {
                    lx = ((col + 0.5) / cols - 0.5) * width;
                    ly = (rows > 1 ? ((row + 0.5) / rows - 0.5) * height : 0.0);
                }
            }
            const double rx = lx * cosR - ly * sinR;
            const double ry = lx * sinR + ly * cosR;

            // Some fixtures have explicit per-head monitor items.
            QPointF raw = base + QPointF(rx, ry);
            if (monitor != NULL && h > 0 && monitor->containsItem(fixture->id(), h, 0))
            {
                const QVector3D hp = monitor->fixturePosition(fixture->id(), h, 0);
                raw = QPointF(hp.x(), hp.y());
            }
            profile.heads[h].x = raw.x();
            profile.heads[h].y = raw.y();
        }
        m_profiles.append(profile);
    }

    // Normalise all head positions to 0..1 while preserving their 2D spread.
    double minX = 1e30, maxX = -1e30, minY = 1e30, maxY = -1e30;
    int totalHeads = 0;
    foreach (const Profile &profile, m_profiles)
    {
        foreach (const ProfileHead &head, profile.heads)
        {
            minX = qMin(minX, head.x);
            maxX = qMax(maxX, head.x);
            minY = qMin(minY, head.y);
            maxY = qMax(maxY, head.y);
            totalHeads++;
        }
    }

    const double spanX = maxX - minX;
    const double spanY = maxY - minY;
    int ordinal = 0;
    for (int p = 0; p < m_profiles.size(); p++)
    {
        Profile &profile = m_profiles[p];
        for (int h = 0; h < profile.heads.size(); h++)
        {
            ProfileHead &head = profile.heads[h];
            if (spanX > 1.0)
                head.x = (head.x - minX) / spanX;
            else if (totalHeads > 1)
                head.x = double(ordinal) / double(totalHeads - 1);
            else
                head.x = 0.5;

            if (spanY > 1.0)
                head.y = (head.y - minY) / spanY;
            else
                head.y = 0.5;

            head.x = clamp01(head.x);
            head.y = clamp01(head.y);
            ordinal++;
        }
    }

    m_dirty = false;
}

bool LiveMusicEngine::channelAllowed(const Profile &profile, quint32 channel) const
{
    if (profile.config.allChannels)
        return true;
    return profile.config.allowedChannels.contains(channel);
}

void LiveMusicEngine::put(QMap<QPair<quint32, quint32>, uchar> &frame,
                          const Profile &profile, quint32 channel, int value) const
{
    if (profile.fixture == NULL || channelAllowed(profile, channel) == false)
        return;
    frame.insert(QPair<quint32, quint32>(profile.fixture->id(), channel),
                 uchar(qBound(0, value, 255)));
}

void LiveMusicEngine::putList(QMap<QPair<quint32, quint32>, uchar> &frame,
                              const Profile &profile, const QList<quint32> &channels,
                              int value) const
{
    foreach (quint32 channel, channels)
        put(frame, profile, channel, value);
}

int LiveMusicEngine::dimmerValue(const QLCChannel *channel, double level) const
{
    level = clamp01(level);
    if (channel == NULL)
        return int(level * 255.0);

    // Channels like the Eurolite CLS-18 "Dimmer Controller" use only a
    // sub-range for dimming (0..169); the remaining values select speed or
    // sensitivity modes. Find the capability that represents dimming.
    foreach (QLCCapability *cap, channel->capabilities())
    {
        const QString name = cap->name().toLower();
        if (name.contains("dimmer") || name.contains("intensity")
                || cap->preset() == QLCCapability::LampOn)
        {
            return int(lerp(cap->min(), cap->max(), level));
        }
    }

    // Fall back to the first capability range, or the full DMX range.
    QList<QLCCapability *> caps = channel->capabilities();
    if (caps.isEmpty() == false)
    {
        QLCCapability *first = caps.first();
        return int(lerp(first->min(), first->max(), level));
    }
    return int(level * 255.0);
}

void LiveMusicEngine::addLampState(QMap<QPair<quint32, quint32>, uchar> &frame,
                                   const Profile &profile,
                                   const QList<quint32> &channels,
                                   bool on) const
{
    foreach (quint32 channel, channels)
    {
        const QLCChannel *ch = profile.fixture->channel(channel);
        if (ch == NULL)
            continue;

        int onValue = 255;
        int offValue = 0;
        foreach (QLCCapability *cap, ch->capabilities())
        {
            if (cap->preset() == QLCCapability::LampOn)
                onValue = cap->middle();
            else if (cap->preset() == QLCCapability::LampOff)
                offValue = cap->middle();
        }
        put(frame, profile, channel, on ? onValue : offValue);
    }
}

/*****************************************************************************
 * Timeline analysis helpers
 *****************************************************************************/

double LiveMusicEngine::timelineEnergy(const Song &song, double position) const
{
    if (song.timeline.isEmpty())
        return -1.0;

    int lo = 0;
    int hi = song.timeline.size() - 1;
    while (lo < hi)
    {
        const int mid = (lo + hi) / 2;
        if (song.timeline.at(mid).time < position)
            lo = mid + 1;
        else
            hi = mid;
    }
    int i0 = qMax(0, lo - 1);
    int i1 = qMin(song.timeline.size() - 1, lo);
    if (i1 == i0)
        return dbToEnergy(song.timeline.at(i0).rmsDb);

    const TimelinePoint &a = song.timeline.at(i0);
    const TimelinePoint &b = song.timeline.at(i1);
    const double span = qMax(0.001, b.time - a.time);
    const double t = clamp01((position - a.time) / span);
    const double db = lerp(a.rmsDb, b.rmsDb, t);
    const double low = lerp(a.low, b.low, t);
    const double mid = lerp(a.mid, b.mid, t);
    const double high = lerp(a.high, b.high, t);
    const double band = clamp01(low * 0.6 + mid * 0.3 + high * 0.1);
    return clamp01(dbToEnergy(db) * 0.72 + band * 0.28);
}

void LiveMusicEngine::timelineBands(const Song &song, double position,
                                    double &low, double &mid, double &high) const
{
    low = mid = high = 0.0;
    if (song.timeline.isEmpty())
        return;

    int lo = 0;
    int hi = song.timeline.size() - 1;
    while (lo < hi)
    {
        const int m = (lo + hi) / 2;
        if (song.timeline.at(m).time < position)
            lo = m + 1;
        else
            hi = m;
    }
    const int i0 = qMax(0, lo - 1);
    const int i1 = qMin(song.timeline.size() - 1, lo);
    const TimelinePoint &a = song.timeline.at(i0);
    const TimelinePoint &b = song.timeline.at(i1);
    const double span = qMax(0.001, b.time - a.time);
    const double t = clamp01((position - a.time) / span);
    low = clamp01(lerp(a.low, b.low, t));
    mid = clamp01(lerp(a.mid, b.mid, t));
    high = clamp01(lerp(a.high, b.high, t));
}

static double timelineNoveltyAt(const Song &song, double position)
{
    if (song.timeline.isEmpty())
        return 0.0;

    int lo = 0;
    int hi = song.timeline.size() - 1;
    while (lo < hi)
    {
        const int m = (lo + hi) / 2;
        if (song.timeline.at(m).time < position)
            lo = m + 1;
        else
            hi = m;
    }
    const int i0 = qMax(0, lo - 1);
    const int i1 = qMin(song.timeline.size() - 1, lo);
    const TimelinePoint &a = song.timeline.at(i0);
    const TimelinePoint &b = song.timeline.at(i1);
    const double span = qMax(0.001, b.time - a.time);
    const double t = clamp01((position - a.time) / span);
    return clamp01(lerp(a.novelty, b.novelty, t));
}

static void timelineRhythmAt(const Song &song, double position,
                             double &noteRate, double &fastNoteRate,
                             double &beatStrength)
{
    noteRate = fastNoteRate = beatStrength = 0.0;
    if (song.timeline.isEmpty())
        return;

    int lo = 0;
    int hi = song.timeline.size() - 1;
    while (lo < hi)
    {
        const int m = (lo + hi) / 2;
        if (song.timeline.at(m).time < position)
            lo = m + 1;
        else
            hi = m;
    }
    const int i0 = qMax(0, lo - 1);
    const int i1 = qMin(song.timeline.size() - 1, lo);
    const TimelinePoint &a = song.timeline.at(i0);
    const TimelinePoint &b = song.timeline.at(i1);
    const double span = qMax(0.001, b.time - a.time);
    const double t = clamp01((position - a.time) / span);
    noteRate = qMax(0.0, lerp(a.noteRate, b.noteRate, t));
    fastNoteRate = qMax(0.0, lerp(a.fastNoteRate, b.fastNoteRate, t));
    beatStrength = clamp01(lerp(a.beatStrength, b.beatStrength, t));
}

static bool dropIsBuildLike(const Drop &drop)
{
    const QString text = (drop.type + " " + drop.label).toLower();
    return text.contains("build") || text.contains("riser")
            || text.contains("rise") || text.contains("pre-drop")
            || text.contains("tension") || text.contains("uplift")
            || text.contains("prechorus") || text.contains("pre-chorus");
}

static bool dropIsRealDrop(const Drop &drop)
{
    return dropIsBuildLike(drop) == false;
}

static double dropImpactSeconds(double bpm, double confidence)
{
    const double beatDuration = 60.0 / qMax(20.0, bpm);
    const double c = clamp01(confidence);
    // Impact length scales continuously with the detector confidence.
    const double bars = 2.0 + 2.0 * c;
    return qBound(3.0, bars * 4.0 * beatDuration, 9.0);
}

static double nextRealDropAfter(const Song &song, double time, double maxWait)
{
    double best = -1.0;
    foreach (const Drop &drop, song.drops)
    {
        if (dropIsRealDrop(drop) == false || drop.confidence < 0.2)
            continue;
        if (drop.time <= time + 0.05 || drop.time > time + maxWait)
            continue;
        if (best < 0.0 || drop.time < best)
            best = drop.time;
    }
    return best;
}

static const Drop *activeBuildDrop(const Song &song, double position,
                                   double *endTime = NULL)
{
    foreach (const Drop &drop, song.drops)
    {
        if (dropIsBuildLike(drop) == false)
            continue;
        double end = nextRealDropAfter(song, drop.time, 24.0);
        if (end < 0.0)
            end = drop.time + 6.0;
        if (position >= drop.time - 0.25 && position < end)
        {
            if (endTime != NULL)
                *endTime = end;
            return &drop;
        }
    }
    return NULL;
}

static const Riser *activeRiser(const Song &song, double position,
                               double *endTime = NULL)
{
    foreach (const Riser &riser, song.risers)
    {
        if (riser.confidence < 0.20 || riser.end <= riser.start + 0.05)
            continue;
        if (position >= riser.start - 0.25 && position < riser.end)
        {
            if (endTime != NULL)
                *endTime = riser.end;
            return &riser;
        }
    }
    return NULL;
}

static const Drop *activeRealDrop(const Song &song, double position,
                                  double bpm, double *endTime = NULL)
{
    foreach (const Drop &drop, song.drops)
    {
        if (dropIsRealDrop(drop) == false || drop.confidence < 0.2)
            continue;
        const double duration = dropImpactSeconds(bpm, drop.confidence);
        if (position >= drop.time - 0.10 && position < drop.time + duration)
        {
            if (endTime != NULL)
                *endTime = drop.time + duration;
            return &drop;
        }
    }
    return NULL;
}

int LiveMusicEngine::sectionAt(const Song &song, double position) const
{
    const double bpm = qMax(20.0, bpmAt(song, position));

    // Real drops (not build-up markers) own a short impact window of a few
    // bars. After that the underlying song part takes over again so the
    // post-drop groove is matched by the actual following section.
    if (activeRealDrop(song, position, bpm) != NULL)
        return SectionDrop;

    // A riser / build-up marker takes precedence over the coarse song parts
    // and lasts until the drop it leads into.
    if (activeRiser(song, position) != NULL
            || activeBuildDrop(song, position) != NULL)
        return SectionBuild;

    int partSection = SectionUnknown;
    foreach (const Part &part, song.parts)
    {
        if (position >= part.start && position < part.end)
        {
            partSection = sectionFromName(part.type + " " + part.label);
            break;
        }
    }

    // Even without an explicit build-up marker, the last few seconds before
    // a real drop are a riser. Match them with the build look instead of
    // continuing the previous section's scene until the drop hits.
    if (partSection != SectionUnknown && partSection != SectionOutro
            && partSection != SectionBreakdown
            && partSection != SectionBuild
            && buildStrength(song, position) > 0.45
            && nextRealDropAfter(song, position, 8.0) >= 0.0)
        return SectionBuild;
    if (partSection != SectionUnknown)
        return partSection;

    // No useful parts: infer from track progress.
    if (song.duration > 0)
    {
        const double progress = position / song.duration;
        if (progress < 0.08) return SectionIntro;
        if (progress > 0.92) return SectionOutro;
        if (progress < 0.25) return SectionVerse;
        if (progress < 0.72) return SectionChorus;
    }
    return SectionUnknown;
}

double LiveMusicEngine::dropStrength(const Song &song, double position) const
{
    double strength = 0.0;
    foreach (const Drop &drop, song.drops)
    {
        if (dropIsRealDrop(drop) == false || drop.confidence < 0.15)
            continue;
        const double dt = position - drop.time;
        const double confidence = clamp01(drop.confidence);
        const double decayWindow = 1.2 + 2.8 * confidence;
        if (dt < 0.0 || dt > decayWindow)
            continue;
        // Both the flash strength and how long it lingers follow confidence.
        double s = confidence * std::exp(-dt / (0.85 + 0.65 * confidence));
        if (dt < 0.12)
            s = qMax(s, 0.35 + 0.55 * confidence);
        strength = qMax(strength, s);
    }
    return clamp01(strength);
}

double LiveMusicEngine::buildStrength(const Song &song, double position) const
{
    double best = 0.0;

    // Explicit build-up markers: ramp smoothly until the next real drop.
    foreach (const Drop &drop, song.drops)
    {
        if (dropIsBuildLike(drop) == false)
            continue;
        double end = nextRealDropAfter(song, drop.time, 24.0);
        if (end < 0.0)
            end = drop.time + 6.0;
        if (position < drop.time - 0.25 || position >= end)
            continue;
        const double confidence = clamp01(drop.confidence);
        const double span = qMax(1.5, end - drop.time);
        const double progress = clamp01((position - drop.time + 0.25) / span);
        best = qMax(best, smoothStep(progress) * (0.45 + 0.55 * confidence));
    }

    // Normal anticipation before a real drop.
    foreach (const Drop &drop, song.drops)
    {
        if (dropIsRealDrop(drop) == false || drop.confidence < 0.2)
            continue;
        const double dt = drop.time - position;
        if (dt <= 0.0 || dt > 8.0)
            continue;
        const double confidence = clamp01(drop.confidence);
        const double s = (1.0 - smoothStep(dt / 8.0)) * (0.45 + 0.55 * confidence);
        best = qMax(best, s);
    }

    // Detected accelerating risers: climb to the fast peak and hold the
    // build-up energy until the beat returns to normal. Low-confidence
    // risers stay subtler than clearly detected ones.
    foreach (const Riser &riser, song.risers)
    {
        if (riser.confidence < 0.20 || riser.end <= riser.start + 0.05)
            continue;
        if (position < riser.start - 0.25 || position >= riser.end)
            continue;
        const double confidenceScale = 0.50 + 0.50 * clamp01(riser.confidence);
        const double peakTime = qBound(riser.start + 0.15,
                                       riser.peak > riser.start ? riser.peak
                                                                : riser.start + 0.5,
                                       riser.end);
        if (position <= peakTime)
        {
            const double progress = clamp01((position - riser.start + 0.25)
                                            / qMax(0.2, peakTime - riser.start + 0.25));
            best = qMax(best, smoothStep(progress) * confidenceScale);
        }
        else
        {
            best = qMax(best, 0.92 * confidenceScale);
        }
    }

    // Song parts explicitly labelled pre-chorus / build / rise.
    foreach (const Part &part, song.parts)
    {
        if (sectionFromName(part.type + " " + part.label) != SectionBuild)
            continue;
        if (position < part.start || position >= part.end)
            continue;
        const double span = qMax(1.0, part.end - part.start);
        const double progress = clamp01((position - part.start) / span);
        best = qMax(best, clamp01(0.10 + 0.90 * progress));
    }

    return clamp01(best);
}

static const int kRiserVariantCount = 6;

static bool sceneIsStrobeLike(int scene)
{
    return scene == SceneStrobeDrop || scene == SceneWhiteOut
            || scene == SceneStrobeChase;
}

// Full visual cycle of each effect in beats. Effects whose cycle is longer
// than the configured scene interval are allowed to run their complete
// cycle before the next scene switch, unless a structural event interrupts
// them (in which case the selector avoids starting them).
static double sceneCycleBeats(int scene)
{
    switch (scene)
    {
    case ScenePulse: return 1.0;
    case SceneColorChase: return 4.0;
    case SceneRainbowSweep: return 4.0;
    case SceneDualTone: return 4.0;
    case SceneStrobeDrop: return 1.0;
    case SceneGoboSpin: return 3.0;
    case ScenePrismRush: return 2.0;
    case SceneFanWave: return 4.0;
    case SceneFigureEight: return 3.0;
    case SceneSmokeBreak: return 5.0;
    case SceneBuild: return 4.0;
    case SceneWhiteOut: return 8.0;
    case SceneBallyhoo: return 4.0;
    case SceneMarquee: return 8.0;
    case SceneAlternating: return 4.0;
    case SceneColorWave: return 3.5;
    case SceneRipple: return 3.0;
    case SceneSparkle: return 4.0;
    case SceneTwinkle: return 4.0;
    case SceneComet: return 6.0;
    case SceneScannerSweep: return 8.0;
    case SceneColorWipe: return 12.0;
    case ScenePinwheel: return 8.0;
    case SceneSplitChase: return 4.0;
    case SceneStrobeChase: return 1.0;
    case SceneBreathe: return 8.0;
    case SceneHeartbeat: return 1.0;
    case SceneBlink: return 4.0;
    case SceneChecker: return 4.0;
    case SceneVULevels: return 4.0;
    case SceneFireflies: return 4.0;
    case SceneAmbientGlow: return 16.0;
    case SceneColorFade: return 24.0;
    case SceneSoftChase: return 16.0;
    case SceneMoonlight: return 20.0;
    case SceneSunrise: return 32.0;
    case SceneDrift: return 28.0;
    case SceneRoomWash: return 16.0;
    case SceneLeftRightBeats: return 4.0;
    default: return 4.0;
    }
}

// The next structural moment that hands the show to a dedicated effect
// (riser/build, drop impact or the next song part). Long looks must not be
// triggered shortly before one of these moments because they would be cut.
static double nextSpecialStart(const Song &song, double time)
{
    double next = (song.duration > time + 0.001) ? song.duration : 1.0e9;

    foreach (const Part &part, song.parts)
    {
        if (part.start > time + 0.001)
            next = qMin(next, part.start);
        if (part.end > time + 0.001 && part.end < next)
            next = qMin(next, part.end);
    }

    const double preBuildLead = 8.0 * 0.5333829368376322;
    foreach (const Drop &drop, song.drops)
    {
        if (dropIsBuildLike(drop))
        {
            const double start = drop.time - 0.25;
            if (start > time + 0.001)
                next = qMin(next, qMax(0.0, start));
        }
        else if (drop.confidence >= 0.2)
        {
            const double start = drop.time - preBuildLead;
            if (start > time + 0.001)
                next = qMin(next, qMax(0.0, start));
        }
    }

    foreach (const Riser &riser, song.risers)
    {
        if (riser.confidence < 0.20 || riser.end <= riser.start + 0.05)
            continue;
        const double start = riser.start - 0.25;
        if (start > time + 0.001)
            next = qMin(next, qMax(0.0, start));
    }

    return next;
}

static bool sceneIsCalmScene(int scene)
{
    switch (scene)
    {
    case SceneAmbientGlow:
    case SceneColorFade:
    case SceneSoftChase:
    case SceneMoonlight:
    case SceneSunrise:
    case SceneDrift:
    case SceneRoomWash:
    case SceneBreathe:
    case SceneSmokeBreak:
        return true;
    default:
        return false;
    }
}

// Smooth fade/wave looks that read especially well in quiet, beat-light
// passages. They should dominate over sharp rhythmic looks in calm songs.
static bool sceneIsGentleFadeOrWave(int scene)
{
    switch (scene)
    {
    case SceneColorFade:
    case SceneDrift:
    case SceneSoftChase:
    case SceneBreathe:
    case SceneAmbientGlow:
    case SceneMoonlight:
    case SceneRoomWash:
    case SceneSunrise:
        return true;
    default:
        return false;
    }
}

static bool sceneIsFlashyScene(int scene)
{
    switch (scene)
    {
    case SceneStrobeDrop:
    case SceneWhiteOut:
    case SceneStrobeChase:
    case SceneSparkle:
    case SceneBlink:
    case SceneBallyhoo:
    case ScenePrismRush:
    case SceneGoboSpin:
    case ScenePinwheel:
    case SceneChecker:
    case SceneAlternating:
    case SceneHeartbeat:
    case SceneLeftRightBeats:
        return true;
    default:
        return false;
    }
}

static double sceneEnergyScore(int scene)
{
    switch (scene)
    {
    // Ambient / calm looks
    case SceneMoonlight: return 0.24;
    case SceneAmbientGlow: return 0.28;
    case SceneColorFade: return 0.32;
    case SceneDrift: return 0.32;
    case SceneSunrise: return 0.34;
    case SceneRoomWash: return 0.38;
    case SceneTwinkle: return 0.40;
    case SceneSoftChase: return 0.42;
    case SceneFireflies: return 0.42;
    case SceneBreathe: return 0.44;
    case SceneSmokeBreak: return 0.30;
    // Rhythmic / mid-energy looks
    case SceneScannerSweep: return 0.48;
    case SceneDualTone: return 0.55;
    case SceneColorWave: return 0.56;
    case SceneRipple: return 0.56;
    case ScenePulse: return 0.60;
    case SceneVULevels: return 0.62;
    case SceneColorChase: return 0.70;
    case SceneComet: return 0.70;
    case SceneSplitChase: return 0.72;
    case SceneRainbowSweep: return 0.72;
    case SceneColorWipe: return 0.74;
    case SceneFanWave: return 0.74;
    case SceneFigureEight: return 0.76;
    case SceneGoboSpin: return 0.78;
    case SceneBuild: return 0.78;
    case SceneMarquee: return 0.80;
    case SceneChecker: return 0.82;
    case SceneHeartbeat: return 0.84;
    case SceneSparkle: return 0.86;
    case SceneBlink: return 0.86;
    case SceneAlternating: return 0.88;
    case SceneLeftRightBeats: return 0.91;
    case ScenePrismRush: return 0.88;
    case ScenePinwheel: return 0.90;
    case SceneBallyhoo: return 0.92;
    case SceneWhiteOut: return 0.95;
    case SceneStrobeChase: return 0.95;
    case SceneStrobeDrop: return 0.98;
    default: return 0.58;
    }
}

static double sceneBeatSyncScore(int scene)
{
    switch (scene)
    {
    case ScenePulse: return 0.95;
    case SceneColorChase: return 0.90;
    case SceneRainbowSweep: return 0.85;
    case SceneDualTone: return 0.90;
    case SceneStrobeDrop: return 1.00;
    case SceneGoboSpin: return 0.75;
    case ScenePrismRush: return 0.82;
    case SceneFanWave: return 0.88;
    case SceneFigureEight: return 0.90;
    case SceneSmokeBreak: return 0.25;
    case SceneBuild: return 0.95;
    case SceneWhiteOut: return 1.00;
    case SceneBallyhoo: return 1.00;
    case SceneMarquee: return 0.95;
    case SceneAlternating: return 0.98;
    case SceneLeftRightBeats: return 1.00;
    case SceneColorWave: return 0.85;
    case SceneRipple: return 0.88;
    case SceneSparkle: return 0.90;
    case SceneTwinkle: return 0.82;
    case SceneComet: return 0.92;
    case SceneScannerSweep: return 0.80;
    case SceneColorWipe: return 0.90;
    case ScenePinwheel: return 0.92;
    case SceneSplitChase: return 0.92;
    case SceneStrobeChase: return 1.00;
    case SceneBreathe: return 0.45;
    case SceneHeartbeat: return 0.98;
    case SceneBlink: return 0.95;
    case SceneChecker: return 0.98;
    case SceneVULevels: return 0.78;
    case SceneFireflies: return 0.40;
    case SceneAmbientGlow: return 0.32;
    case SceneColorFade: return 0.35;
    case SceneSoftChase: return 0.48;
    case SceneMoonlight: return 0.30;
    case SceneSunrise: return 0.38;
    case SceneDrift: return 0.36;
    case SceneRoomWash: return 0.42;
    default: return 0.55;
    }
}

static int movementFromScene(int scene)
{
    switch (scene)
    {
    case SceneGoboSpin:
    case ScenePrismRush:
    case ScenePinwheel:
    case SceneRipple:
    case SceneSunrise:
        return MoveCircle;
    case SceneFanWave:
    case SceneVULevels:
        return MoveFan;
    case SceneFigureEight:
    case SceneColorWave:
    case SceneColorWipe:
    case SceneDrift:
        return MoveFigure8;
    case SceneBallyhoo:
    case SceneAlternating:
    case SceneLeftRightBeats:
    case SceneChecker:
        return MoveBallyhoo;
    case SceneSmokeBreak:
    case SceneBuild:
    case SceneBreathe:
    case SceneTwinkle:
    case SceneFireflies:
    case SceneAmbientGlow:
    case SceneColorFade:
    case SceneMoonlight:
    case SceneRoomWash:
        return MoveStatic;
    case SceneRainbowSweep:
    case SceneColorChase:
    case SceneMarquee:
    case SceneComet:
    case SceneScannerSweep:
    case SceneSplitChase:
    case SceneSoftChase:
        return MoveSweep;
    default:
        return MoveFigure8;
    }
}

int LiveMusicEngine::movementForScene(int scene, int style, int section) const
{
    if (m_settings.movementStyle != MoveAuto)
        return m_settings.movementStyle;

    if (section == SectionIntro || section == SectionOutro)
        return MoveSweep;
    if (section == SectionBreakdown)
        return (style == StyleJazz || style == StyleAcoustic) ? MoveStatic : MoveCircle;
    if (section == SectionDrop && (style == StyleEDM || style == StyleHipHop))
        return MoveBallyhoo;

    return movementFromScene(scene);
}

int LiveMusicEngine::calibratedRouteFor(const FrameInfo &info,
                                        int movementPattern,
                                        double calmness) const
{
    // 0 = stage-contained shape, 1 = stage edge path with equal spacing,
    // 2 = wild room volume, 3 = room edge path with equal spacing.
    if (m_settings.movementStyle == MovePath || movementPattern == MovePath)
        return 1;
    if (m_settings.movementStyle == MoveStatic || movementPattern == MoveStatic)
        return 0;
    if (m_settings.movementStyle != MoveAuto)
        return 0;

    // Auto rotates through all calibrated behaviours across renditions so a
    // normal section sees stage-contained looks, a stage-edge rendezvous and
    // (when the music is energetic enough) wild sweeps through the whole room.
    const quint32 songSeed = hashString(m_song.id + m_song.title + m_song.artist);
    const int offset = int(hashMix(songSeed, quint32(info.section * 43
                                                      + info.style * 7 + 11)) % 4u);
    const int cycle = ((info.renditionIndex + info.sectionOccurrence * 2 + offset) % 4 + 4) % 4;
    int route = cycle;
    const bool energetic = calmness < 0.66 && info.tempoStable
            && info.section != SectionIntro
            && info.section != SectionBreakdown
            && info.section != SectionOutro;
    if (energetic == false && (route == 2 || route == 3))
        route = 0;
    return route;
}

LiveMusicEngine::StagePoint LiveMusicEngine::calibratedTargetFor(
        const FrameInfo &info, double beatPos, int movementPattern, int route,
        double calmness, const CalibratedMovingHead &head,
        int ordinal, int count, double configRange) const
{
    Q_UNUSED(head);

    const double sx = qMax(0.1, m_calibration.stageWidth);
    const double sy = qMax(0.1, m_calibration.stageDepth);
    const double minX = qMin(m_calibration.roomMinX, m_calibration.roomMaxX);
    const double maxX = qMax(m_calibration.roomMinX, m_calibration.roomMaxX);
    const double minY = qMin(m_calibration.roomMinY, m_calibration.roomMaxY);
    const double maxY = qMax(m_calibration.roomMinY, m_calibration.roomMaxY);
    const double minZ = qMin(m_calibration.roomMinZ, m_calibration.roomMaxZ);
    const double maxZ = qMax(m_calibration.roomMinZ, m_calibration.roomMaxZ);

    const int n = qMax(1, count);
    const int ord = qBound(0, ordinal, n - 1);
    const double headPhase = 2.0 * M_PI * double(ord) / double(n);
    const double phaseA = 2.0 * M_PI * beatPos / 14.0 + headPhase;
    const double phaseB = 2.0 * M_PI * beatPos / 28.0 + double(ord) * 0.37;

    StagePoint target;

    if (route == 1 || movementPattern == MovePath)
    {
        // The calibrated heads patrol the complete stage perimeter using the
        // Path Function arc-length interpolation. Each head receives a
        // distinct 1/n phase offset, so they are always equally spaced along
        // the perimeter regardless of stage dimensions or head count.
        QPolygonF path;
        path << QPointF(0.0, 0.0) << QPointF(sx, 0.0)
             << QPointF(sx, sy) << QPointF(0.0, sy)
             << QPointF(0.0, 0.0);
        double cycleBeats = 16.0;
        if (calmness > 0.62)
            cycleBeats = 24.0;
        if (info.section == SectionDrop)
            cycleBeats = 10.0;
        else if (info.section == SectionChorus)
            cycleBeats = 14.0;
        const double t = frac(beatPos / cycleBeats
                              + double(ord) / double(n)
                              + 0.037 * double(info.sceneSlot % 5));
        const QPointF pt = PathFunction::interpolatePath(path, t);
        target = StagePoint(pt.x(), pt.y(), 0.0);
    }
    else if (route == 2)
    {
        // Wild Lissajous sweeps across the full room footprint and height.
        const double a = 2.0 * M_PI * beatPos / 8.0;
        const double h = double(ord) * 0.9;
        const double nx = 0.5 + 0.46 * std::sin(a * 1.00 + h * 0.7 + 0.4);
        const double ny = 0.5 + 0.46 * std::sin(a * 0.83 + h * 1.1 + 1.7);
        const double nz = 0.5 + 0.46 * std::sin(a * 1.31 + h * 0.5 + 0.9);
        const double zHigh = qBound(minZ, qMin(maxZ, 1.8), maxZ);
        target = StagePoint(minX + nx * (maxX - minX),
                            minY + ny * (maxY - minY),
                            lerp(minZ, zHigh, nz));
    }
    else if (route == 3)
    {
        // Room perimeter patrol with equal spacing and a gentle height sweep.
        QPolygonF path;
        path << QPointF(minX, minY) << QPointF(maxX, minY)
             << QPointF(maxX, maxY) << QPointF(minX, maxY)
             << QPointF(minX, minY);
        const double cycleBeats = calmness > 0.62 ? 20.0 : 12.0;
        const double t = frac(beatPos / cycleBeats + double(ord) / double(n));
        const QPointF pt = PathFunction::interpolatePath(path, t);
        const double zHigh = qBound(minZ, qMin(maxZ, 1.8), maxZ);
        const double zMix = 0.5 + 0.5 * std::sin(
                    2.0 * M_PI * beatPos / 8.0 + double(ord) * 0.7);
        target = StagePoint(pt.x(), pt.y(), lerp(minZ, zHigh, zMix));
    }
    else
    {
        // Stage-contained shapes. Every target stays safely inside the stage
        // footprint (0..sx, 0..sy) regardless of stage size.
        switch (movementPattern)
        {
        case MoveCircle:
            target = StagePoint(sx * (0.5 + 0.36 * std::cos(phaseA)),
                                sy * (0.5 + 0.30 * std::sin(phaseA)), 0.0);
            break;
        case MoveFan:
        {
            const double spread = n > 1
                    ? (double(ord) / double(n - 1) - 0.5) : 0.0;
            target = StagePoint(
                        sx * (0.5 + spread * 0.54
                              + 0.07 * std::sin(phaseB * 1.3)),
                        sy * (0.48 + 0.24 * std::sin(phaseA * 0.7)), 0.0);
            break;
        }
        case MoveFigure8:
            target = StagePoint(sx * (0.5 + 0.34 * std::sin(phaseA)),
                                sy * (0.5 + 0.30 * std::sin(2.0 * phaseA)), 0.0);
            break;
        case MoveBallyhoo:
        {
            const double p = 2.0 * M_PI * beatPos / 14.0
                    + ((ord % 2) == 0 ? 0.0 : M_PI);
            target = StagePoint(sx * (0.5 + 0.36 * std::sin(p)),
                                sy * (0.5 + 0.30 * std::cos(p)), 0.0);
            break;
        }
        case MoveStatic:
            target = StagePoint(sx * (0.5 + 0.05 * std::sin(phaseB)),
                                sy * (0.52 + 0.04 * std::cos(phaseB * 0.8)), 0.0);
            break;
        case MoveSweep:
        default:
            target = StagePoint(
                        sx * (0.5 + 0.38 * std::sin(phaseA)),
                        sy * (0.5 + 0.24 * std::sin(phaseA * 0.5
                                                    + double(ord) * 0.6)), 0.0);
            break;
        }
    }

    // Honour the per-fixture / global movement range around the centre of the
    // active domain. At 100% paths stay exactly on the stage/room edge.
    const double scale = clamp01(configRange);
    if (scale < 0.999)
    {
        const bool roomRoute = (route == 2 || route == 3);
        const double cx = roomRoute ? (minX + maxX) * 0.5 : sx * 0.5;
        const double cy = roomRoute ? (minY + maxY) * 0.5 : sy * 0.5;
        const double cz = roomRoute ? (minZ + maxZ) * 0.5 : 0.0;
        target.x = cx + (target.x - cx) * scale;
        target.y = cy + (target.y - cy) * scale;
        target.z = cz + (target.z - cz) * scale;
    }
    return target;
}

bool LiveMusicEngine::aimCalibratedHead(const CalibratedMovingHead &head,
                                        const StagePoint &target,
                                        double previousPan,
                                        double previousTilt,
                                        double &panValue,
                                        double &tiltValue) const
{
    return aimStageTarget(head, target.x, target.y, target.z,
                          previousPan, previousTilt, panValue, tiltValue);
}

const Part *LiveMusicEngine::partAt(double position) const
{
    for (int i = 0; i < m_song.parts.size(); i++)
    {
        const Part &part = m_song.parts.at(i);
        if (position >= part.start && position < part.end)
            return &part;
    }
    return NULL;
}

double LiveMusicEngine::beatEventAccentAt(double position) const
{
    if (m_song.beats.isEmpty())
        return 0.0;

    // Beats are sorted by time in the analysis, but tolerate unsorted data.
    double accent = 0.0;
    for (int i = 0; i < m_song.beats.size(); i++)
    {
        const BeatEvent &beat = m_song.beats.at(i);
        if (beat.isolated == false)
            continue;
        if (beat.time > position + 0.02)
            continue;
        const double dt = qMax(0.0, position - beat.time);
        if (dt > 0.65)
            continue;
        const double value = clamp01(beat.strength) * std::exp(-dt / 0.17);
        if (value > accent)
            accent = value;
    }
    return clamp01(accent);
}

double LiveMusicEngine::songCalmness(const FrameInfo &info) const
{
    double calm = 0.5;
    switch (info.style)
    {
    case StyleAcoustic:
        calm = 0.62;
        break;
    case StyleJazz:
        calm = 0.58;
        break;
    case StyleReggae:
        calm = 0.54;
        break;
    case StylePop:
        calm = 0.48;
        break;
    case StyleRock:
        calm = 0.46;
        break;
    case StyleParty:
        calm = 0.34;
        break;
    case StyleHipHop:
        calm = 0.34;
        break;
    case StyleEDM:
        calm = 0.30;
        break;
    case StyleMetal:
        calm = 0.24;
        break;
    default:
        break;
    }

    const double bpm = info.bpm > 20.0 ? info.bpm : 120.0;
    if (bpm < 90.0) calm += 0.14;
    else if (bpm < 100.0) calm += 0.09;
    else if (bpm < 110.0) calm += 0.04;
    else if (bpm > 145.0) calm -= 0.10;
    else if (bpm > 125.0) calm -= 0.04;
    if (bpm < 105.0 && m_song.dynamicRange > 12.0)
        calm += 0.05;

    const double measured = info.stableEnergy;
    calm += (0.55 - measured) * 0.50;

    // Quiet masters and very dynamic material are usually ballads/soft songs.
    if (m_song.loudness < -15.0)
        calm += qMin(0.10, (-15.0 - m_song.loudness) * 0.030);
    else if (m_song.loudness > -10.5)
        calm -= qMin(0.05, (m_song.loudness + 10.5) * 0.014);

    if (m_song.dynamicRange > 10.0)
        calm += 0.04 + qMin(0.03, (m_song.dynamicRange - 10.0) * 0.006);

    // Beat-less / gentle passages: weak low-end (few kicks/bass hits) and low
    // transient novelty indicate a soft song even when its genre tag is Pop,
    // Rock or Unknown (e.g. acoustic ballads like "The Sound of Silence").
    const double bandTotal = info.stableLow + info.stableMid + info.stableHigh;
    const bool hasBandMix = bandTotal > 0.001;
    const double lowShare = hasBandMix
            ? info.stableLow / qMax(0.001, bandTotal) : 1.0;
    const double upperAverage = (info.stableMid + info.stableHigh) * 0.5;
    double gentleEvidence = 0.0;
    if (hasBandMix)
    {
        if (info.stableLow < 0.34 && upperAverage > 0.10)
            calm += 0.02 + (0.34 - info.stableLow) * 0.34;
        else if (info.stableLow < 0.46 && lowShare < 0.28)
            calm += 0.06;

        if (info.stableLow > 0.68 && info.stableEnergy > 0.64)
            calm -= 0.05;

        const double lowGentle = clamp01((0.38 - info.stableLow) / 0.30);
        const double shareGentle = clamp01((0.35 - lowShare) / 0.25);
        gentleEvidence = qMax(gentleEvidence,
                              0.70 * lowGentle + 0.30 * shareGentle);
    }
    if (info.stableNovelty > 0.001)
    {
        if (info.stableNovelty < 0.34)
            calm += (0.34 - info.stableNovelty) * 0.24;
        else if (info.stableNovelty > 0.62)
            calm -= qMin(0.07, (info.stableNovelty - 0.62) * 0.25);
        gentleEvidence = qMax(gentleEvidence,
                              clamp01((0.38 - info.stableNovelty) / 0.30)
                              * 0.90);
    }
    if (m_song.timeline.isEmpty() == false && measured < 0.46)
    {
        gentleEvidence = qMax(gentleEvidence,
                              clamp01((0.46 - measured) / 0.26) * 0.80);
    }
    if (gentleEvidence > 0.0)
        calm = qMax(calm, lerp(calm, 0.76, clamp01(gentleEvidence)));

    if ((info.section == SectionVerse || info.section == SectionBridge)
            && measured < 0.42)
        calm += 0.03;

    // Detailed SongRequest section analysis: use relative section energy,
    // actual note speed, beat regularity and isolated hits without unfairly
    // turning a slow, dynamic ballad into an energetic EDM track.
    const Part *part = partAt(info.position);
    if (m_song.hasBeatAnalysis && part != NULL)
    {
        const double songEnergy = m_song.energy > 0.001
                ? clamp01(m_song.energy) : 0.55;
        const double songSpeed = m_song.speed > 0.001
                ? clamp01(m_song.speed) : 0.40;
        const double quieter = clamp01((songEnergy - part->energy) / 0.40);
        const double slower = clamp01((songSpeed - part->speed) / 0.50);
        const double louder = clamp01((part->energy - songEnergy) / 0.45);
        const double faster = clamp01((part->speed - songSpeed) / 0.45);
        calm += quieter * 0.06 + slower * 0.05;
        if (part->hasConstantBeat)
        {
            if (part->beatRegularity >= 0.55 && part->beatStrength >= 0.20)
            {
                calm -= clamp01((part->beatRegularity - 0.50) / 0.40) * 0.04;
                calm -= clamp01((part->beatStrength - 0.18) / 0.50) * 0.05;
            }
        }
        else
        {
            calm += 0.05 + (1.0 - clamp01(part->beatRegularity)) * 0.03;
        }
        if (part->energy < 0.42 && part->speed < 0.38)
            calm += 0.03;
        if (bpm > 112.0)
            calm -= louder * 0.05 + faster * 0.05;
        if (bpm < 100.0 && part->beatStrength < 0.30)
            calm = qMax(calm, lerp(calm, 0.74, 0.35));
    }

    int realDrops = 0;
    foreach (const Drop &drop, m_song.drops)
    {
        if (dropIsRealDrop(drop))
            realDrops++;
    }
    if (realDrops >= 3)
        calm -= 0.04;

    switch (info.section)
    {
    case SectionIntro: calm += 0.05; break;
    case SectionBuild: calm -= 0.05; break;
    case SectionChorus: calm -= 0.04; break;
    case SectionDrop: calm -= 0.06; break;
    case SectionBreakdown: calm += 0.12; break;
    case SectionOutro: calm += 0.10; break;
    default: break;
    }
    // Slow, dynamic material with a non-aggressive pulse (e.g. acoustic /
    // folk-rock ballads like "The Sound of Silence") stays calm even in its
    // louder chorus sections.
    if (bpm < 100.0 && m_song.dynamicRange > 12.0
            && (part == NULL || part->beatStrength < 0.34))
        calm = qMax(calm, 0.72);
    return clamp01(calm);
}

int LiveMusicEngine::sceneAt(const FrameInfo &info) const
{
    double calmness = songCalmness(info);
    const int section = info.section;
    const double build = buildStrength(m_song, info.position);
    const Part *part = partAt(info.position);
    const bool detailedPart = m_song.hasBeatAnalysis && part != NULL;
    const bool gentleMotion = detailedPart && part->energy < 0.62
            && (part->noteRate >= 0.8 || part->fastNoteRate >= 0.25
                || part->speed >= 0.18);
    const bool allowGentleWaves = gentleMotion && part->speed < 0.72;
    const bool noConstantBeat = detailedPart && part->hasConstantBeat == false;
    const bool quietPassage = (info.stableEnergy < 0.30
            || (detailedPart && part->energy < 0.35))
            && section != SectionBuild && section != SectionDrop;
    if (info.tempoStable == false)
        calmness = clamp01(calmness + 0.14);
    if (quietPassage)
        calmness = clamp01(calmness + 0.10);
    if (noConstantBeat)
        calmness = clamp01(calmness + 0.04);
    if (section == SectionBuild)
        return SceneBuild;

    double sectionTarget = 0.56;
    switch (section)
    {
    case SectionIntro: sectionTarget = 0.34; break;
    case SectionVerse: sectionTarget = 0.56; break;
    case SectionBuild: sectionTarget = lerp(0.40, 0.86, clamp01(build)); break;
    case SectionChorus: sectionTarget = 0.82; break;
    case SectionDrop: sectionTarget = 0.95; break;
    case SectionBreakdown: sectionTarget = 0.32; break;
    case SectionOutro: sectionTarget = 0.34; break;
    case SectionBridge: sectionTarget = 0.52; break;
    default: sectionTarget = 0.56; break;
    }

    // Ballads and quiet passages should stay on gentle fade/wave looks even
    // in nominal choruses and bridges instead of jumping to busy beat scenes.
    if (calmness > 0.60 && section != SectionDrop && section != SectionBuild)
    {
        const double calmBlend = clamp01((calmness - 0.60) / 0.25);
        sectionTarget *= lerp(1.0, 0.60, calmBlend);
    }

    // How hard the song/section drives the show right now. This is the main
    // bridge between the audio analysis and the chosen scene energy.
    double drive = 0.55 + 0.45 * (1.0 - calmness)
            + (info.stableEnergy - 0.55) * 0.35
            + (m_settings.energy - 65) / 100.0 * 0.35;
    drive = clamp01(drive);
    double target = clamp01(sectionTarget * drive
                            + (info.stableEnergy - 0.60) * 0.35);
    // Quiet songs that still have musical movement (faster notes, arpeggios)
    // should get gentle waves/fades rather than only near-static ambient looks.
    if (allowGentleWaves && section != SectionBuild && section != SectionDrop)
        target = qMax(target, 0.42);

    // Do not trigger an effect that cannot finish its cycle before the next
    // riser, drop or song part. The scene start is used (not the current
    // playback position) so the selected look stays stable for the whole
    // rendition while the event approaches.
    const double startTime = qMax(0.0, info.sceneStart);
    double availableBeats = 1.0e9;
    const double nextEvent = nextSpecialStart(m_song, startTime);
    if (nextEvent < 1.0e8 && nextEvent > startTime + 0.001)
    {
        const double selectionBpm = qMax(20.0, info.bpm);
        const double b0 = beatPositionAt(m_song, startTime, selectionBpm, NULL);
        const double b1 = beatPositionAt(m_song, nextEvent, selectionBpm, NULL);
        availableBeats = qMax(0.0, b1 - b0);
    }

    QList<QPair<int, int> > pool;
    for (int scene = 0; scene < int(SceneCount); scene++)
    {
        const bool strobe = sceneIsStrobeLike(scene);
        const bool gentleWave = allowGentleWaves
                && (scene == SceneColorWave || scene == SceneRipple);
        const bool calmScene = sceneIsCalmScene(scene) || gentleWave;
        const bool gentleFadeWave = sceneIsGentleFadeOrWave(scene) || gentleWave;
        const bool flashy = sceneIsFlashyScene(scene);

        if (scene == SceneGoboSpin && styleLikesGobo(info.style) == false)
            continue;
        if (scene == ScenePrismRush && styleLikesPrism(info.style) == false)
            continue;
        if (scene == SceneSmokeBreak && m_settings.allowSmoke == false)
            continue;
        if (strobe)
        {
            if (m_settings.allowStrobe == false || styleAvoidsStrobe(info.style)
                    || calmness > 0.68 || info.tempoStable == false
                    || quietPassage || section != SectionDrop)
                continue;
        }
        if ((info.tempoStable == false || quietPassage || noConstantBeat)
                && flashy && section != SectionDrop)
            continue;
        if (section == SectionIntro || section == SectionBreakdown
                || section == SectionOutro)
        {
            if (strobe || flashy)
                continue;
            if (scene == SceneBuild && section != SectionOutro)
                continue;
        }
        if (section == SectionDrop && scene == SceneSmokeBreak)
            continue;

        // A look whose choreography cannot complete before the next special
        // effect must not be triggered now.
        if (sceneCycleBeats(scene) > availableBeats + 0.05)
            continue;

        const double se = sceneEnergyScore(scene);
        double calmCutoff = (calmness > 0.78) ? 0.46 : 0.52;
        if (allowGentleWaves)
            calmCutoff = qMax(calmCutoff, 0.60);
        if (calmness > 0.68 && section != SectionBuild && section != SectionDrop
                && se > calmCutoff)
            continue;
        const double diff = (se - target) / 0.17;
        double weight = 10.0 * std::exp(-0.5 * diff * diff);

        // Prefer looks that visibly lock to the detected beat, especially in
        // rhythmic sections with a stable tempo.
        if (info.tempoStable && calmness < 0.62 && quietPassage == false
                && noConstantBeat == false
                && (section == SectionVerse || section == SectionChorus
                    || section == SectionDrop || section == SectionUnknown))
        {
            const double sync = sceneBeatSyncScore(scene);
            weight *= 0.58 + 0.98 * sync;
        }

        if (flashy)
        {
            if (section == SectionVerse)
                weight *= 0.72;
            else if (section == SectionDrop)
                weight *= 1.08;
            if (calmness > 0.62 && section != SectionChorus && section != SectionDrop)
                weight *= 0.35;
        }
        if (calmScene)
        {
            if (section == SectionDrop)
                weight *= 0.55;
            else if (section == SectionChorus)
                weight *= 0.72;
            else if (calmness > 0.55 || info.tempoStable == false || quietPassage)
                weight *= 1.35 + qMin(0.55, qMax(0.0, calmness - 0.60) * 1.6);
            else if (section == SectionVerse && calmness < 0.35)
                weight *= 0.80;
        }
        else if ((info.tempoStable == false || quietPassage)
                 && section != SectionBuild && section != SectionDrop)
        {
            weight *= 0.55;
        }
        if (calmness > 0.58 && section != SectionBuild && section != SectionDrop)
        {
            const double gentle = clamp01((calmness - 0.58) / 0.25) * 0.45;
            if (gentleFadeWave)
                weight *= 1.55 + gentle * 1.25;
            else if (calmScene)
                weight *= 0.72;
            else if (se > 0.50)
                weight *= 0.72;
        }
        if (section == SectionBuild)
        {
            if (flashy && scene != ScenePrismRush)
                weight *= 0.35;
            if (scene == SceneBuild)
                weight *= 2.5 + 2.5 * clamp01(build);
            if (calmScene && build > 0.25)
                weight *= 0.55;
        }
        if (scene == SceneBuild && section == SectionBuild)
            weight *= 2.4;
        if (strobe && section == SectionDrop)
            weight *= 1.12;
        if (weight > 0.01)
            pool.append(QPair<int, int>(scene, qMax(1, int(weight * 100.0))));
    }

    if (pool.isEmpty())
        pool.append(QPair<int, int>(ScenePulse, 100));

    const quint32 songSeed = hashString(m_song.id + m_song.title + m_song.artist);
    const quint32 roleSeed = hashMix(songSeed, quint32(section * 131 + 17));

    // Pick a recurring scene set for each section role. Repeated verses,
    // choruses, etc. draw from the same set instead of a random scene every
    // time, while the four-scene rotation keeps the show varied.
    const int setCount = (calmness > 0.66) ? (detailedPart ? 4 : 3) : 4;
    QList<int> sceneSet;
    QList<QPair<int, int> > remaining = pool;
    for (int n = 0; n < setCount && remaining.isEmpty() == false; n++)
    {
        int total = 0;
        for (int i = 0; i < remaining.size(); i++)
            total += remaining.at(i).second;
        if (total <= 0)
            break;
        const quint32 pick = hashMix(roleSeed, quint32(n * 53 + 7)) % quint32(total);
        int chosen = -1;
        int acc = 0;
        for (int i = 0; i < remaining.size(); i++)
        {
            acc += remaining.at(i).second;
            if (int(pick) < acc)
            {
                chosen = remaining.at(i).first;
                remaining.removeAt(i);
                break;
            }
        }
        if (chosen < 0)
        {
            chosen = remaining.first().first;
            remaining.removeFirst();
        }
        sceneSet.append(chosen);
    }

    if (sceneSet.isEmpty())
        return SceneAmbientGlow;

    // A riser should always have its dedicated rising scene available.
    if (section == SectionBuild && build > 0.10)
    {
        if (sceneSet.contains(SceneBuild) == false)
        {
            int bestBuild = -1;
            int bestWeight = 0;
            for (int i = 0; i < pool.size(); i++)
            {
                if (pool.at(i).first == SceneBuild && pool.at(i).second > bestWeight)
                {
                    bestWeight = pool.at(i).second;
                    bestBuild = SceneBuild;
                }
            }
            if (bestBuild >= 0)
                sceneSet[sceneSet.size() - 1] = bestBuild;
        }
    }

    // For energetic drops make sure the recurring drop set contains at
    // least one strobe scene, so a drop can deliver its highlight moment
    // when strobe is enabled (still capped by the hard strobe window).
    if (section == SectionDrop && m_settings.allowStrobe
            && styleAvoidsStrobe(info.style) == false && calmness < 0.60
            && info.tempoStable)
    {
        bool hasStrobe = false;
        foreach (int sc, sceneSet)
        {
            if (sceneIsStrobeLike(sc))
            {
                hasStrobe = true;
                break;
            }
        }
        if (hasStrobe == false)
        {
            int bestStrobe = -1;
            int bestWeight = 0;
            for (int i = 0; i < pool.size(); i++)
            {
                if (sceneIsStrobeLike(pool.at(i).first)
                        && pool.at(i).second > bestWeight)
                {
                    bestWeight = pool.at(i).second;
                    bestStrobe = pool.at(i).first;
                }
            }
            if (bestStrobe >= 0)
                sceneSet[sceneSet.size() - 1] = bestStrobe;
        }
    }

    const int consistencyPercent = (detailedPart ? 66 : 72)
            + int(calmness * 18.0);
    const bool consistent = (hashMix(songSeed, quint32(0x51u + section * 29u)) % 100u)
            < quint32(consistencyPercent);

    const int size = sceneSet.size();
    int baseOffset = int(hashMix(songSeed, quint32(section * 43 + 7)) % quint32(size));

    auto slotIndex = [&](int slot, int occurrence) -> int
    {
        if (size <= 1)
            return 0;
        int rotation = 0;
        if (consistent == false)
        {
            rotation = int(hashMix(songSeed, quint32(section * 31
                    + occurrence * 17 + 5)) % quint32(size));
        }
        else if (occurrence > 0)
        {
            const quint32 vary = hashMix(songSeed, quint32(section * 57
                    + occurrence * 13 + slot * 7 + 3));
            int chance = 10 + int((1.0 - calmness) * 22.0);
            if (occurrence >= 2)
                chance += 12;
            if (int(vary % 100u) < chance)
                rotation = 1 + int((vary >> 8) % quint32(size - 1));
        }
        return (baseOffset + slot + rotation) % size;
    };

    int selectedIndex = slotIndex(info.sceneSlot, info.sectionOccurrence);

    // A riser/build should use the dedicated rising build look; its internal
    // sweep and brightness follow buildStrength continuously.
    if (section == SectionBuild && build > 0.12)
    {
        const int buildIndex = sceneSet.indexOf(SceneBuild);
        if (buildIndex >= 0)
            selectedIndex = buildIndex;
    }

    // During the short drop impact window always use the strongest
    // highlight look from the drop set (preferring a strobe scene when
    // strobe is enabled). After the impact window the normal post-drop
    // section rotation takes over.
    if (section == SectionDrop)
    {
        int bestIndex = 0;
        double bestScore = -1.0;
        bool foundStrobe = false;
        for (int i = 0; i < sceneSet.size(); i++)
        {
            const int sc = sceneSet.at(i);
            if (m_settings.allowStrobe && styleAvoidsStrobe(info.style) == false
                    && calmness < 0.68 && info.tempoStable
                    && sceneIsStrobeLike(sc))
            {
                selectedIndex = i;
                foundStrobe = true;
                break;
            }
            const double score = sceneEnergyScore(sc);
            if (score > bestScore)
            {
                bestScore = score;
                bestIndex = i;
            }
        }
        if (foundStrobe == false)
            selectedIndex = bestIndex;
    }
    (void)baseOffset;
    return sceneSet.at(selectedIndex);
}

int LiveMusicEngine::riserVariantAt(double position, int section) const
{
    if (section != SectionBuild)
        return 0;

    const quint32 songSeed = hashString(m_song.id + m_song.title + m_song.artist);

    // Explicit detected risers: the list index gives a deterministic variant
    // that stays identical for the complete duration of one riser while
    // consecutive risers rotate through the available variations.
    for (int i = 0; i < m_song.risers.size(); i++)
    {
        const Riser &riser = m_song.risers.at(i);
        if (riser.confidence < 0.20 || riser.end <= riser.start + 0.05)
            continue;
        if (position >= riser.start - 0.25 && position < riser.end)
            return int((songSeed + quint32(i)) % quint32(kRiserVariantCount));
    }

    // Explicit build-up markers behave like risers leading into a drop.
    for (int i = 0; i < m_song.drops.size(); i++)
    {
        const Drop &drop = m_song.drops.at(i);
        if (dropIsBuildLike(drop) == false)
            continue;
        double end = nextRealDropAfter(m_song, drop.time, 24.0);
        if (end < 0.0)
            end = drop.time + 6.0;
        if (position >= drop.time - 0.25 && position < end)
            return int((songSeed + quint32(i + 11)) % quint32(kRiserVariantCount));
    }

    // Implicit pre-drop build: keep the variant tied to the upcoming drop so
    // the whole build-up uses one consistent effect.
    int nextDropIndex = -1;
    double nextDropTime = 1.0e9;
    for (int i = 0; i < m_song.drops.size(); i++)
    {
        const Drop &drop = m_song.drops.at(i);
        if (dropIsRealDrop(drop) == false || drop.confidence < 0.20)
            continue;
        if (drop.time > position && drop.time < nextDropTime)
        {
            nextDropTime = drop.time;
            nextDropIndex = i;
        }
    }
    if (nextDropIndex >= 0 && nextDropTime - position <= 8.0)
        return int((songSeed + quint32(nextDropIndex + 23)) % quint32(kRiserVariantCount));

    // Last resort: anchor to the containing song part.
    double partStart = 0.0;
    foreach (const Part &part, m_song.parts)
    {
        if (position >= part.start && position < part.end)
        {
            partStart = part.start;
            break;
        }
    }
    return int((songSeed + quint32(qMax(0, qRound(partStart * 10.0))))
               % quint32(kRiserVariantCount));
}

/*****************************************************************************
 * Colour selection
 *****************************************************************************/

QList<QColor> LiveMusicEngine::scenePalette(const FrameInfo &info) const
{
    QList<QColor> base;

    if (m_settings.colorMode == ColorSingle && m_settings.primaryColor.isValid())
    {
        base << m_settings.primaryColor;
    }
    else if (m_settings.colorMode == ColorDuotone)
    {
        if (m_settings.primaryColor.isValid())
            base << m_settings.primaryColor;
        if (m_settings.secondaryColor.isValid())
            base << m_settings.secondaryColor;
        if (base.isEmpty())
            base = paletteForStyle(info.style);
    }
    else if (m_settings.colorMode == ColorAuto
             && m_settings.primaryColor.isValid()
             && m_settings.secondaryColor.isValid())
    {
        base << m_settings.primaryColor << m_settings.secondaryColor;
    }
    else if (m_settings.colorMode == ColorRainbow)
    {
        double hue = std::fmod(info.scene * 41.0 + info.section * 17.0
                               + info.position * 5.0, 360.0);
        if (hue < 0.0)
            hue += 360.0;
        base << QColor::fromHsv(int(hue) % 360, 255, 255)
             << QColor::fromHsv(int(hue + 70.0) % 360, 255, 255)
             << QColor::fromHsv(int(hue + 150.0) % 360, 255, 255);
    }
    else
    {
        QList<QColor> modePalette = paletteForMode(m_settings.colorMode);
        if (modePalette.isEmpty())
            modePalette = paletteForStyle(info.style);
        base = modePalette;
    }

    if (base.isEmpty())
        base = paletteForStyle(StyleUnknown);
    if (base.isEmpty())
        base << QColor("#FF2020") << QColor("#20A0FF");

    // Effects should always look vivid rather than white. Keep user and
    // palette colours saturated, including neutral/white selections.
    const int hueSeed = int(hashString(m_song.id + m_song.title + m_song.artist) % 360u);
    for (int i = 0; i < base.size(); i++)
    {
        base[i] = saturatedEffectColor(base.at(i),
                                       hueSeed + info.scene * 47 + i * 113);
    }

    // Most scenes should deliberately use only one or two colours. Cycling
    // the whole palette across fixtures is what caused the washed-out white
    // centre in the old implementation.
    QList<QColor> result;
    if (base.size() == 1)
    {
        result << base.first();
        return result;
    }

    quint32 h = hashString(m_song.id + m_song.title + m_song.artist);
    h = hashMix(h, quint32(info.scene + 1));
    h = hashMix(h, quint32(info.section + 1));
    const quint32 slotKey = (info.section == SectionBuild)
            ? quint32(info.riserVariant + 1)
            : quint32(info.sceneSlot + 1);
    h = hashMix(h, slotKey);
    const int first = int(h % quint32(base.size()));
    int second = (first + 1 + int((h >> 8) % quint32(base.size() - 1))) % base.size();
    if (second == first)
        second = (first + 1) % base.size();
    result << base.at(first) << base.at(second);
    return result;
}

QColor LiveMusicEngine::colorAt(const FrameInfo &info, int fixtureIndex,
                                int fixtureCount, int colorSlot) const
{
    const QList<QColor> palette = scenePalette(info);
    if (palette.isEmpty())
        return QColor("#FF2020");
    if (palette.size() == 1)
        return palette.first();
    const int paletteIndex = int((quint32(colorSlot)
                                  + quint32(fixtureIndex / qMax(1, fixtureCount))
                                  + quint32(info.scene)) % quint32(palette.size()));
    return palette.at(paletteIndex);
}

/*****************************************************************************
 * Effects engine
 *****************************************************************************/

LiveMusicEngine::HeadLook LiveMusicEngine::sampleEffect(
        const FrameInfo &info, double position, int scene,
        double u, double v, int ordinal, int headCount,
        const QList<QColor> &palette, quint32 seed, bool strobeAllowed,
        double calmness) const
{
    HeadLook look;
    look.color = palette.isEmpty() ? QColor("#FF2020") : palette.first();
    look.level = 0.0;

    const QColor c0 = palette.isEmpty() ? QColor("#FF2020") : palette.value(0);
    const QColor c1 = palette.size() > 1 ? palette.value(1) : c0;
    const double beatPos = qMax(0.0, double(info.beat) + info.beatPhase);
    const double beatPhase = frac(beatPos);
    const double energyScale = clamp01(0.40 + info.energy * 0.60);
    const double sectionScale =
            (info.section == SectionIntro || info.section == SectionOutro) ? 0.78 :
            (info.section == SectionBreakdown) ? 0.65 : 1.0;
    const double drop = info.drop;
    const double build = buildStrength(m_song, position);
    const int hc = qMax(1, headCount);
    const double centreDist = std::sqrt((u - 0.5) * (u - 0.5)
                                        + (v - 0.5) * (v - 0.5)) / 0.7071;
    const double motionScale = info.hasBeatAnalysis
            ? 0.78 + 0.55 * clamp01(info.speed + info.noteRate / 12.0)
            : 1.0;

    auto wave = [](double phase) -> double
    {
        return 0.5 + 0.5 * std::sin(phase * 2.0 * M_PI);
    };
    auto pulse = [beatPhase]() -> double
    {
        return std::pow(1.0 - clamp01(beatPhase), 2.2);
    };
    auto onOff = [](bool on, double onLevel = 1.0) -> double
    {
        return on ? onLevel : 0.0;
    };
    auto quantisedStep = [beatPos](double subdivision) -> int
    {
        return int(std::floor(qMax(0.0, beatPos) * subdivision));
    };

    switch (scene)
    {
    case ScenePulse:
    {
        const double p = pulse();
        look.level = clamp01((0.20 + 0.78 * p) * energyScale * sectionScale);
        look.color = mixColor(c0, c1, clamp01(p * 0.40 + 0.15 * wave(u)));
        break;
    }
    case SceneColorChase:
    {
        const double pass = frac(beatPos / 4.0);
        const double d = frac(u - pass + 1.0);
        const double band = d < 0.44 ? smoothStep(1.0 - d / 0.44) : 0.0;
        const bool first = (int(std::floor(beatPos / 4.0)) % 2 == 0);
        const QColor baseColor = first ? c0 : c1;
        const QColor chaseColor = first ? c1 : c0;
        look.level = clamp01((0.16 + 0.76 * band) * energyScale * sectionScale);
        look.color = mixColor(baseColor, chaseColor, 0.25 + 0.75 * band);
        break;
    }
    case SceneRainbowSweep:
    {
        const double sweep = frac(beatPos / 4.0);
        const double d = frac(u - sweep + 1.0);
        const double band = d < 0.50 ? smoothStep(1.0 - d / 0.50) : 0.0;
        if (m_settings.colorMode == ColorRainbow || m_settings.colorMode == ColorAuto)
        {
            double hue = std::fmod(u * 240.0 + v * 90.0 - position * 55.0, 360.0);
            if (hue < 0.0)
                hue += 360.0;
            look.color = QColor::fromHsv(int(hue) % 360, 255, 255);
        }
        else
        {
            look.color = mixColor(c0, c1, clamp01(0.15 + 0.65 * band));
        }
        look.level = clamp01((0.15 + 0.76 * band)
                             * (0.78 + 0.22 * energyScale) * sectionScale);
        break;
    }
    case SceneDualTone:
    {
        const bool left = u < 0.5;
        look.color = left ? c0 : c1;
        look.level = clamp01((0.40 + 0.58 * pulse() + drop * 0.15)
                             * energyScale * sectionScale);
        break;
    }
    case SceneStrobeDrop:
    {
        const double p = pulse();
        if (strobeAllowed == false)
        {
            // Energetic afterglow once the strobe budget for this rendition
            // is used up (or when strobe is disabled).
            look.level = clamp01((0.30 + 0.40 * p) * energyScale * sectionScale);
            look.color = mixColor(c0, c1, p * 0.35);
            break;
        }
        // The actual strobe flashing is applied coherently in render() via
        // the fixture strobe channels, so the base look stays steady.
        look.level = clamp01((0.88 + 0.12 * p) * energyScale);
        look.color = (info.beat % 2 == 0) ? c0 : c1;
        if (drop > 0.35)
            look.color = mixColor(look.color, c1, 0.30 + 0.25 * p);
        break;
    }
    case SceneGoboSpin:
    {
        const double w = wave(u * 1.5 + v - beatPos / 3.0);
        look.level = clamp01((0.26 + 0.68 * smoothStep(w)) * energyScale * sectionScale);
        look.color = mixColor(c0, c1, w * 0.5);
        break;
    }
    case ScenePrismRush:
    {
        const double w = wave(u * 2.0 - beatPos / 1.8);
        look.level = clamp01((0.22 + 0.78 * smoothStep(w)) * energyScale);
        look.color = mixColor(c0, c1, w);
        break;
    }
    case SceneFanWave:
    {
        const double w = wave(u * 2.2 + v * 0.5 - beatPos / 4.0);
        look.level = clamp01((0.14 + 0.72 * smoothStep(w))
                             * energyScale * sectionScale);
        look.color = mixColor(c0, c1, w);
        break;
    }
    case SceneFigureEight:
    {
        const double w = wave(u * 2.0 + std::sin(v * M_PI * 2.0) * 0.4
                              - beatPos / 3.0);
        look.level = clamp01((0.14 + 0.68 * smoothStep(w))
                             * energyScale * sectionScale);
        look.color = mixColor(c0, c1, w);
        break;
    }
    case SceneSmokeBreak:
    {
        const double w = wave(u * 1.2 + v * 0.8 - beatPos / 5.0);
        look.level = (0.22 + 0.20 * w) * energyScale * sectionScale;
        look.color = mixColor(c0, c1, w * 0.4);
        break;
    }
    case SceneBuild:
    {
        // Whole-stage build-up with several distinct riser variations.
        // Every variant rises smoothly across the whole stage and uses
        // saturated palette colours instead of a blinding white peak.
        // The variant is fixed for the complete riser rendition.
        const double p = clamp01(0.22 + 0.78 * build);
        const double beatPulse = pulse();
        const double speed = qMax(0.25, 1.0 - 0.72 * build);
        const int variant = qBound(0, info.riserVariant,
                                   kRiserVariantCount - 1);
        double shape = 0.0;
        QColor sweepColor = c0;

        switch (variant)
        {
        case 0:
        {
            // Classic alternating sweep across the stage.
            const double phase = frac(beatPos / (4.0 * speed));
            const double sweep = 1.0 - std::fabs(2.0 * phase - 1.0);
            const double d = (u - sweep) / 0.20;
            const double band = std::exp(-0.5 * d * d);
            shape = band;
            sweepColor = mixColor(c0, c1, clamp01(0.15 + 0.70 * sweep));
            break;
        }
        case 1:
        {
            // Two counter-running chases from the stage edges.
            const double phase = frac(beatPos / (2.5 * speed));
            const double dL = frac(phase - u + 1.0);
            const double bL = dL < 0.32 ? smoothStep(1.0 - dL / 0.32) : 0.0;
            const double dR = frac(phase - (1.0 - u) + 1.0);
            const double bR = dR < 0.32 ? smoothStep(1.0 - dR / 0.32) : 0.0;
            shape = qMax(bL, bR);
            const bool flip = (int(std::floor(beatPos / (2.5 * speed))) % 2) == 0;
            sweepColor = mixColor(flip ? c0 : c1, flip ? c1 : c0,
                                  clamp01(0.15 + 0.75 * shape));
            break;
        }
        case 2:
        {
            // Concentric rings expanding from the stage centre.
            const double travel = frac(beatPos / (3.0 * speed));
            const double ring = 0.5 + 0.5 * std::cos(
                        (centreDist * 3.4 - travel) * 2.0 * M_PI);
            shape = smoothStep(ring);
            sweepColor = mixColor(c0, c1, clamp01(0.15 + 0.75 * shape
                                                  + 0.10 * (1.0 - centreDist)));
            break;
        }
        case 3:
        {
            // Rotating spiral arms accelerating with the build.
            const double angle = std::atan2(v - 0.5, u - 0.5)
                    + beatPos / (4.0 * speed) * 2.0 * M_PI;
            const double arms = 0.5 + 0.5 * std::cos(angle * 3.0
                                                     + centreDist * 7.0);
            shape = smoothStep(arms);
            sweepColor = mixColor(c0, c1, clamp01(0.20 + 0.70 * arms));
            break;
        }
        case 4:
        {
            // Climbing level bars with a rhythmic shimmer.
            const double climb = clamp01(0.18 + 0.58 * build
                                         + 0.16 * beatPulse + 0.10 * info.low);
            const double barHeight = clamp01(climb + 0.12 * std::sin(
                        u * M_PI * 6.0 + beatPos / 2.0));
            shape = smoothStep((barHeight * 1.15 - v) * 7.0 + 0.5);
            sweepColor = mixColor(c0, c1, clamp01(0.15 + 0.65 * v
                                                  + 0.20 * barHeight));
            break;
        }
        default:
        {
            // Diagonal pulse waves rushing diagonally across the stage.
            const double travel = frac(beatPos / (1.5 * speed));
            const double wave = 0.5 + 0.5 * std::cos(
                        ((u + v) * 4.0 - travel) * 2.0 * M_PI);
            shape = smoothStep(wave);
            sweepColor = mixColor(c1, c0, clamp01(0.15 + 0.75 * wave));
            break;
        }
        }

        const double base = 0.20 + 0.62 * p;
        double level = base + (0.12 + 0.26 * p) * shape
                + (0.12 + 0.10 * p) * beatPulse;
        level = clamp01(level * (0.72 + 0.28 * energyScale));
        look.level = level;
        look.color = mixColor(sweepColor, c1, clamp01(0.08 + 0.16 * beatPulse));
        break;
    }
    case SceneWhiteOut:
    {
        if (strobeAllowed == false)
        {
            const double w = 0.5 + 0.5 * std::sin(beatPos / 8.0 * 2.0 * M_PI);
            look.level = clamp01((0.38 + 0.34 * w) * energyScale * sectionScale);
            look.color = mixColor(c0, c1, w * 0.50);
            break;
        }
        look.level = clamp01((0.88 + 0.10 * pulse()) * energyScale);
        look.color = mixColor(c1, c0, clamp01(0.25 + 0.60 * beatPhase));
        break;
    }
    case SceneBallyhoo:
    {
        const int group = (ordinal + (info.beat / 2)) % 2;
        const bool on = group == 0;
        look.level = on ? 0.96 : 0.12;
        look.color = on ? c0 : c1;
        break;
    }
    case SceneMarquee:
    {
        // Two opposite marquee waves keep both sides and the front moving
        // over a visible whole-stage base wash instead of leaving most of
        // the stage black for several beats.
        const double pass = frac(beatPos / 8.0);
        const double d1 = frac(u - pass + 1.0);
        const double d2 = frac((1.0 - u) - pass + 1.0);
        const double b1 = d1 < 0.36 ? smoothStep(1.0 - d1 / 0.36) : 0.0;
        const double b2 = d2 < 0.36 ? smoothStep(1.0 - d2 / 0.36) : 0.0;
        const double band = qMax(b1, b2);
        const int step = quantisedStep(1.0);
        const QColor baseColor = ((step / 2) % 2 == 0) ? c0 : c1;
        look.level = clamp01((0.16 + 0.74 * band) * energyScale * sectionScale);
        look.color = mixColor(baseColor, c1, band * 0.35);
        break;
    }
    case SceneAlternating:
    {
        const int group = (ordinal + (info.beat / 2)) % 2;
        const bool on = group == 0;
        look.level = onOff(on, 0.94 * energyScale) + (on ? 0.0 : 0.14 * energyScale);
        look.color = on ? c0 : c1;
        break;
    }
    case SceneLeftRightBeats:
    {
        // Strong-beat variation: left, right, left, right across four beats.
        // At each beat switch the inactive side drops briefly to black before
        // settling into a low afterglow, making the side change unmistakable.
        const int beatInPhrase = ((info.beat % 4) + 4) % 4;
        const bool isLeft = u < 0.5;
        const bool leftActive = (beatInPhrase % 2) == 0;
        const bool active = (isLeft == leftActive);
        const double beatSeconds = 60.0 / qMax(20.0, info.bpm);
        const double blackoutPhase = qBound(
                    0.04, 0.10 / qMax(0.05, beatSeconds), 0.30);
        if (active)
            look.level = clamp01((0.78 + 0.22 * pulse())
                                 * energyScale * sectionScale);
        else if (beatPhase < blackoutPhase)
            look.level = 0.0;
        else
            look.level = clamp01(0.08 * energyScale * sectionScale);
        look.color = isLeft ? c0 : c1;
        break;
    }
    case SceneColorWave:
    {
        const double w = wave(u * 1.4 + v * 1.1 - beatPos / 3.5);
        look.level = clamp01((0.14 + 0.74 * smoothStep(w))
                             * energyScale * sectionScale);
        look.color = mixColor(c0, c1, w);
        break;
    }
    case SceneRipple:
    {
        const double ring = 0.5 + 0.5 * std::cos(
                    (centreDist * 2.2 - beatPos / 3.0) * 2.0 * M_PI);
        look.level = clamp01((0.16 + 0.74 * smoothStep(ring))
                             * energyScale * sectionScale);
        look.color = mixColor(c0, c1, clamp01(0.20 + 0.60 * ring
                                              + 0.12 * std::sin(u * M_PI * 2.0)));
        break;
    }
    case SceneSparkle:
    {
        const int step = quantisedStep(1.0);
        const quint32 r = hashMix(seed, quint32(step * 7919 + 17)) % 100u;
        const bool accent = int(r) < (14 + int(info.energy * 12.0));
        const double p = pulse();
        look.level = clamp01((accent ? 0.40 + 0.45 * p : 0.13)
                             * energyScale * sectionScale);
        look.color = mixColor(c0, c1, 0.42);
        break;
    }
    case SceneTwinkle:
    {
        const int step = quantisedStep(0.5);
        const quint32 r = hashMix(seed, quint32(step + 101)) % 100u;
        const bool accent = int(r) < (16 + int(info.energy * 10.0));
        look.level = clamp01((accent ? 0.42 : 0.13)
                             * energyScale * sectionScale);
        look.color = mixColor(c0, c1, 0.42);
        break;
    }
    case SceneComet:
    {
        const double head = frac(beatPos / 6.0);
        const double d = frac(head - u + 1.0);
        const double comet = d < 0.34 ? std::pow(1.0 - d / 0.34, 1.5) : 0.0;
        look.level = clamp01((0.14 + 0.78 * comet)
                             * energyScale * sectionScale);
        look.color = mixColor(c0, c1, clamp01(0.22 + 0.60 * comet));
        break;
    }
    case SceneScannerSweep:
    {
        const double scanner = 0.5 + 0.42 * std::sin(beatPos / 8.0 * 2.0 * M_PI);
        const double mirror = 1.0 - scanner;
        const double width = 0.24;
        const double d1 = (u - scanner) / width;
        const double d2 = (u - mirror) / width;
        const double b1 = std::exp(-0.5 * d1 * d1);
        const double b2 = std::exp(-0.5 * d2 * d2);
        const double beam = qMax(b1, b2);
        look.level = clamp01((0.16 + 0.70 * beam)
                             * energyScale * sectionScale);
        look.color = mixColor(c0, c1, clamp01(0.25 + 0.55 * b1));
        break;
    }
    case SceneColorWipe:
    {
        // Symmetrical two-way colour wipe over a fully lit stage. The new
        // colour sweeps left->right, then the old colour sweeps right->left;
        // neither direction leaves the opposite side in darkness.
        const double cycle = frac(beatPos / 12.0);
        const bool forward = cycle < 0.5;
        const double p = forward ? smoothStep(cycle / 0.5)
                                 : smoothStep((cycle - 0.5) / 0.5);
        const double coord = forward ? u : (1.0 - u);
        const double edge = smoothStep(clamp01((p - coord) * 5.0 + 0.5));
        const QColor from = forward ? c0 : c1;
        const QColor to = forward ? c1 : c0;
        look.color = mixColor(from, to, edge);
        look.level = clamp01(lerp(0.66, 0.94, edge)
                             * energyScale * sectionScale);
        break;
    }
    case ScenePinwheel:
    {
        const double angle = std::atan2(v - 0.5, u - 0.5)
                + beatPos / 8.0 * 2.0 * M_PI;
        const double wedgePhase = (angle / (2.0 * M_PI) + 0.5) * 6.0;
        const double wedge = 0.5 + 0.5 * std::cos(wedgePhase * 2.0 * M_PI);
        look.level = clamp01((0.20 + 0.68 * smoothStep(wedge))
                             * energyScale * sectionScale);
        look.color = mixColor(c0, c1, wedge * 0.75);
        break;
    }
    case SceneSplitChase:
    {
        const double edgeDist = (u < 0.5) ? u * 2.0 : (1.0 - u) * 2.0;
        const double moving = 0.5 - 0.5 * std::cos(beatPos / 4.0 * 2.0 * M_PI);
        const double d = (edgeDist - moving) / 0.34;
        const double band = std::exp(-0.5 * d * d);
        look.level = clamp01((0.15 + 0.74 * band)
                             * energyScale * sectionScale);
        look.color = mixColor(c0, c1, clamp01(0.18 + 0.55 * edgeDist
                                              + 0.20 * band));
        break;
    }
    case SceneStrobeChase:
    {
        const int step = quantisedStep(1.0);
        const int active = ((step % hc) + hc) % hc;
        const bool on = ordinal == active;
        const double p = pulse();
        if (strobeAllowed == false)
        {
            look.level = on ? clamp01((0.62 + 0.32 * p) * energyScale)
                            : 0.12 * energyScale * sectionScale;
            look.color = ((step / hc) % 2 == 0) ? c0 : c1;
            break;
        }
        look.level = on ? clamp01((0.92 + 0.08 * p) * energyScale) : 0.0;
        look.color = ((step / hc) % 2 == 0) ? c0 : c1;
        break;
    }
    case SceneBreathe:
    {
        const double w = 0.5 - 0.5 * std::cos(beatPos * motionScale / 8.0 * 2.0 * M_PI);
        const double spatial = 0.86 + 0.14 * std::sin((u - 0.5) * M_PI * 2.0
                                                      + beatPos * motionScale / 12.0);
        look.level = clamp01((0.12 + 0.76 * std::pow(clamp01(w), 1.3))
                             * spatial * energyScale * sectionScale);
        look.color = mixColor(c0, c1, clamp01(w * 0.6 + 0.15 * u));
        break;
    }
    case SceneHeartbeat:
    {
        double hit = 0.0;
        if (beatPhase < 0.13)
            hit = 1.0 - beatPhase / 0.13;
        else if (beatPhase >= 0.22 && beatPhase < 0.35)
            hit = 1.0 - (beatPhase - 0.22) / 0.13;
        if (hit > 0.02)
        {
            look.level = (0.36 + 0.62 * hit) * energyScale;
            look.color = mixColor(c0, c1, hit * 0.25);
        }
        else
        {
            look.level = 0.14 * energyScale;
            look.color = mixColor(c0, c1, 0.35);
        }
        break;
    }
    case SceneBlink:
    {
        // Musical two-beat on / two-beat off pulse instead of a hard
        // high-frequency flicker.
        const double cycle = frac(beatPos / 4.0);
        const bool on = cycle < 0.5;
        const double edge = qMin(frac(beatPos / 4.0) / 0.08,
                                 qMax(0.0, 1.0 - cycle) / 0.08);
        const double blend = qMin(1.0, edge);
        look.level = (on ? 0.16 + 0.78 * blend : 0.14) * energyScale;
        look.color = (info.bar % 2 == 0) ? c0 : c1;
        break;
    }
    case SceneChecker:
    {
        // Musical checkerboard: every two beats swaps which cells are bright
        // while the other half stays on a visible complementary wash. The
        // per-beat pulse (below) supplies the beat, so this never becomes a
        // high-frequency strobe.
        const int columns = (headCount > 8) ? 6 : 4;
        const int rows = (v > 0.01 && v < 0.99) ? 3 : 1;
        const int cx = qBound(0, int(std::floor(u * columns)), columns - 1);
        const int cy = qBound(0, int(std::floor(v * rows)), rows - 1);
        const int step = int(std::floor(qMax(0.0, beatPos) / 2.0));
        const bool on = ((cx + cy + step) % 2) == 0;
        look.level = clamp01((on ? 0.84 : 0.24) * energyScale * sectionScale);
        look.color = on ? c0 : mixColor(c0, c1, 0.60);
        break;
    }
    case SceneVULevels:
    {
        // Level-meter columns rise with the bass/beat but every fixture
        // keeps a base glow so the front row never drops out completely.
        const double height = clamp01((0.36 + (0.28 + 0.35 * info.low))
                                      * (0.85 + 0.15 * energyScale)
                                      + 0.10 * pulse());
        const double inBar = smoothStep((height * 1.15 - v) * 6.0 + 0.5);
        look.level = clamp01((0.16 + 0.72 * inBar)
                             * energyScale * sectionScale);
        look.color = mixColor(c0, c1, clamp01(0.20 + 0.55 * inBar
                                              + 0.15 * v));
        break;
    }
    case SceneFireflies:
    {
        const int step = quantisedStep(0.5);
        const quint32 r = hashMix(seed, quint32(step + 53)) % 100u;
        const bool accent = int(r) < (12 + int(info.energy * 10.0));
        const double glow = 0.5 + 0.5 * std::sin(beatPos * M_PI
                                                 + (seed % 7));
        look.level = clamp01((accent ? 0.34 + 0.24 * glow : 0.13)
                             * energyScale * sectionScale);
        look.color = mixColor(c0, c1, 0.42);
        break;
    }
    case SceneAmbientGlow:
    {
        const double w = wave(beatPos * motionScale / 16.0 + v * 0.12);
        const double spatial = 0.82 + 0.18 * std::sin((u + v) * M_PI * 1.2
                                                      + beatPos * motionScale / 12.0);
        look.level = clamp01((0.42 + 0.22 * w + 0.10 * pulse())
                             * spatial * energyScale * sectionScale);
        look.color = mixColor(c0, c1, clamp01(w * 0.45 + u * 0.25));
        break;
    }
    case SceneColorFade:
    {
        const double w = 0.5 - 0.5 * std::cos(beatPos * motionScale / 24.0 * 2.0 * M_PI);
        const double spatial = 0.88 + 0.12 * std::sin((u - v) * M_PI * 1.4
                                                      + beatPos * motionScale / 18.0);
        look.level = clamp01((0.42 + 0.28 * w) * spatial * energyScale * sectionScale);
        look.color = mixColor(c0, c1, clamp01(w * 0.85 + 0.15 * u));
        break;
    }
    case SceneSoftChase:
    {
        const double pass = frac(beatPos * motionScale / 16.0);
        const double d = frac(u - pass + 1.0);
        const bool active = d < 0.50;
        const double chase = active
                ? std::pow(1.0 - d / 0.50, 1.25) * 0.78 : 0.0;
        look.level = (0.14 + chase) * energyScale * sectionScale;
        look.color = (int(std::floor(beatPos * motionScale / 16.0)) % 2 == 0) ? c0 : c1;
        break;
    }
    case SceneMoonlight:
    {
        const double w = wave(beatPos / 20.0);
        const quint32 r = hashMix(seed, quint32(std::floor(beatPos / 4.0)));
        const double shimmer = (int(r % 100u) < 22) ? 0.12 : 0.0;
        look.level = clamp01((0.30 + 0.18 * w + shimmer + 0.06 * pulse())
                             * energyScale * sectionScale);
        look.color = mixColor(c0, c1, clamp01(0.25 + 0.25 * w + u * 0.15));
        break;
    }
    case SceneSunrise:
    {
        const double w = 0.5 - 0.5 * std::cos(beatPos * motionScale / 32.0 * 2.0 * M_PI);
        const double radial = clamp01(1.0 - centreDist * 0.7);
        look.level = clamp01((0.26 + 0.40 * w) * (0.58 + 0.42 * radial)
                             * energyScale * sectionScale);
        look.color = mixColor(c1, c0, clamp01(w * 1.1 + u * 0.2));
        break;
    }
    case SceneDrift:
    {
        const double w = wave(u * 0.7 * motionScale + v * 0.5
                              - beatPos * motionScale / 28.0);
        look.level = clamp01((0.18 + 0.52 * smoothStep(w)) * energyScale * sectionScale);
        look.color = mixColor(c0, c1, w);
        break;
    }
    case SceneRoomWash:
    {
        const double w = wave(beatPos * motionScale / 16.0);
        look.level = clamp01((0.40 + 0.22 * w + 0.08 * pulse())
                             * energyScale * sectionScale);
        look.color = mixColor(c0, c1, clamp01(u * 0.35 + 0.15 * w));
        break;
    }
    default:
    {
        const double p = pulse();
        look.level = clamp01((0.12 + 0.76 * p) * energyScale * sectionScale);
        look.color = c0;
        break;
    }
    }

    // Whole-stage coverage floor for sparse or traveling effects. Individual
    // fixtures may still dip for a beat during an alternating chase, but no
    // side or front position sits completely dark for an extended period.
    if (sceneIsStrobeLike(scene) == false && scene != SceneBuild
            && scene != SceneLeftRightBeats)
    {
        double floorLevel = 0.10;
        switch (scene)
        {
        case SceneColorChase:
        case SceneRainbowSweep:
        case SceneFanWave:
        case SceneMarquee:
        case SceneColorWave:
        case SceneRipple:
        case SceneSparkle:
        case SceneTwinkle:
        case SceneComet:
        case SceneScannerSweep:
        case ScenePinwheel:
        case SceneSplitChase:
        case SceneChecker:
        case SceneVULevels:
        case SceneFireflies:
            floorLevel = 0.14;
            break;
        default:
            break;
        }
        floorLevel *= 0.72 + 0.28 * energyScale;
        if (look.level < floorLevel)
        {
            const QColor fill = mixColor(c0, c1, 0.38);
            const double blend = clamp01(1.0 - look.level
                                         / qMax(0.001, floorLevel));
            look.color = mixColor(look.color, fill, blend);
            look.level = floorLevel;
        }
    }

    // Keep every look visibly locked to the beat: a short attack on each
    // detected beat, stronger in rhythmic sections and in the build-up,
    // subtle but still readable in calm passages.
    if (sceneIsStrobeLike(scene) == false)
    {
        if (info.hasBeatAnalysis && info.hasConstantBeat == false)
        {
            // No steady pulse: don't fake a rigid beat. React softly to the
            // actual isolated hits detected by SongRequest instead.
            const double accent = beatEventAccentAt(info.position);
            if (accent > 0.005)
            {
                look.level = clamp01(look.level * (1.0 + 0.28 * accent));
                look.color = mixColor(look.color, c1, 0.32 * accent);
            }
        }
        else
        {
            const bool rhythmicSection = info.section == SectionVerse
                    || info.section == SectionChorus || info.section == SectionDrop;
            double pulseDepth = rhythmicSection ? 0.34 : 0.24;
            if (info.section == SectionBuild)
                pulseDepth = 0.50;
            if (info.tempoStable == false)
                pulseDepth *= 0.65;
            if (sceneIsCalmScene(scene))
                pulseDepth *= 0.70;
            if (info.section == SectionIntro || info.section == SectionOutro
                    || info.section == SectionBreakdown)
                pulseDepth *= 0.85;

            // In calm songs/parts let slow fades and waves dominate instead of
            // pulsing visibly with every beat.
            const double calmBlend = clamp01((calmness - 0.52) / 0.26);
            if (calmBlend > 0.0)
                pulseDepth *= lerp(1.0,
                                   sceneIsCalmScene(scene) ? 0.20 : 0.50,
                                   calmBlend);
            pulseDepth = clamp01(pulseDepth);
            const double beatPulse = pulse();
            const double factor = (1.0 - 0.50 * pulseDepth)
                    + 1.05 * pulseDepth * beatPulse;
            look.level = clamp01(look.level * factor);
            if (info.hasBeatAnalysis)
            {
                const double isolated = beatEventAccentAt(info.position);
                if (isolated > 0.02)
                    look.level = clamp01(look.level * (1.0 + 0.10 * isolated));
            }
        }
    }

    // A drop hits across the whole stage, even if the current scene is not
    // a dedicated strobe scene.
    if (info.drop > 0.01)
        look.level = clamp01(look.level * (1.0 + info.drop * 0.15));

    if (look.level <= 0.005)
    {
        look.level = 0.0;
    }
    else
    {
        // Never let a computed effect colour drift to white/grey, even when
        // custom palettes or very bright accents are mixed together.
        look.color = saturatedEffectColor(look.color,
                                          int(hashString(m_song.id) % 360u)
                                          + info.scene * 37 + ordinal * 17);
    }
    return look;
}

/*****************************************************************************
 * Tempo segments, safety limits and song-aware gating
 *****************************************************************************/

int LiveMusicEngine::capabilityValueFor(const QLCChannel *channel,
                                        QLCCapability::Preset preset,
                                        int fallback) const
{
    if (channel == NULL)
        return fallback;
    foreach (QLCCapability *cap, channel->capabilities())
    {
        if (cap->preset() == preset)
            return cap->middle();
    }
    return fallback;
}

bool LiveMusicEngine::segmentReliable(const BpmSegment &segment, double fallback,
                                      double globalConfidence) const
{
    if (segment.bpm <= 20.0 || fallback <= 20.0)
        return false;
    const double confidence = clamp01(segment.confidence);
    const double required = qMax(0.18, clamp01(globalConfidence) * 0.30);
    const double ratio = std::fabs(segment.bpm - fallback) / fallback;
    if (confidence < required)
        return false;
    const double duration = segment.end - segment.start;
    if (ratio <= 0.20 && duration >= 3.0)
        return true;
    // A confident, sustained segment may follow a real tempo change (or a
    // slow/fast section), while low-confidence estimates still fall back.
    return confidence >= 0.50 && ratio <= 0.45 && duration >= 2.0;
}

double LiveMusicEngine::effectiveSegmentBpm(const BpmSegment &segment,
                                            double fallback,
                                            double globalConfidence) const
{
    if (segmentReliable(segment, fallback, globalConfidence) == false)
        return fallback;
    const double confidence = clamp01(segment.confidence);
    const double weight = clamp01((confidence - 0.12) / 0.25);
    return lerp(fallback, segment.bpm, weight);
}

double LiveMusicEngine::bpmAt(const Song &song, double position) const
{
    const double fallback = song.bpm > 20.0 ? song.bpm : 120.0;
    if (song.bpmSegments.isEmpty())
        return fallback;
    const double globalConfidence = song.bpmConfidence > 0.0
            ? song.bpmConfidence : (song.lowConfidence ? 0.1 : 0.6);

    // Find the segment covering the position. Low-confidence or wildly
    // different estimates fall back to the global tempo so noisy analysis
    // windows never make the beat/effect speed jump around.
    for (int i = 0; i < song.bpmSegments.size(); i++)
    {
        const BpmSegment &segment = song.bpmSegments.at(i);
        if (position >= segment.start - 0.05
                && position <= segment.end + 0.05)
            return effectiveSegmentBpm(segment, fallback, globalConfidence);
    }
    return fallback;
}

bool LiveMusicEngine::tempoStableAt(const Song &song, double position) const
{
    if (song.bpm < 20.0 || song.lowConfidence)
        return false;
    const double fallback = song.bpm;
    const double globalConfidence = song.bpmConfidence > 0.0
            ? song.bpmConfidence : 0.6;
    if (song.bpmSegments.isEmpty())
        return globalConfidence >= 0.20;
    for (int i = 0; i < song.bpmSegments.size(); i++)
    {
        const BpmSegment &segment = song.bpmSegments.at(i);
        if (position >= segment.start - 0.05
                && position <= segment.end + 0.05)
            return segmentReliable(segment, fallback, globalConfidence);
    }
    return true;
}

double LiveMusicEngine::beatPositionAt(const Song &song, double position,
                                       double bpm, double *localBpm) const
{
    const double fallback = song.bpm > 20.0 ? song.bpm : 120.0;
    double local = bpmAt(song, position);
    if (local < 20.0)
        local = fallback;
    if (localBpm != NULL)
        *localBpm = local;

    if (song.bpmSegments.isEmpty() == true)
    {
        const double usedBpm = bpm > 20.0 ? bpm : fallback;
        return (position - song.beatOffset) / (60.0 / usedBpm);
    }

    const double globalConfidence = song.bpmConfidence > 0.0
            ? song.bpmConfidence : (song.lowConfidence ? 0.1 : 0.6);

    auto beatsUntil = [&](double time) -> double
    {
        if (time <= 0.0)
            return 0.0;
        double beats = 0.0;
        double cursor = 0.0;
        for (int i = 0; i < song.bpmSegments.size(); i++)
        {
            const BpmSegment &segment = song.bpmSegments.at(i);
            const double segStart = qMax(0.0, segment.start);
            const double segEnd = segment.end;
            if (segEnd <= cursor)
                continue;
            if (segStart >= time)
                break;
            const double start = qMax(cursor, segStart);
            if (start > cursor)
            {
                const double gapEnd = qMin(start, time);
                beats += (gapEnd - cursor) * (fallback / 60.0);
                cursor = gapEnd;
                if (cursor >= time)
                    break;
            }
            const double end = qMin(time, segEnd);
            if (end > cursor)
            {
                const double segBpm = effectiveSegmentBpm(segment, fallback,
                                                          globalConfidence);
                beats += (end - cursor) * (segBpm / 60.0);
                cursor = end;
            }
            if (cursor >= time)
                break;
        }
        if (cursor < time)
            beats += (time - cursor) * (fallback / 60.0);
        return beats;
    };

    return beatsUntil(position) - beatsUntil(qMax(0.0, song.beatOffset));
}

double LiveMusicEngine::timeAtBeat(const Song &song, double targetBeat,
                                   double lo, double hi, double bpm) const
{
    if (hi <= lo)
        return lo;
    auto beatAt = [&](double time) -> double
    {
        return beatPositionAt(song, time, bpm, NULL);
    };
    if (beatAt(lo) >= targetBeat)
        return lo;
    if (beatAt(hi) <= targetBeat)
        return hi;
    double a = lo;
    double b = hi;
    for (int i = 0; i < 28; i++)
    {
        const double mid = (a + b) * 0.5;
        if (beatAt(mid) < targetBeat)
            a = mid;
        else
            b = mid;
    }
    return b;
}

void LiveMusicEngine::rebuildFogSchedule()
{
    m_fogIntervals.clear();
    m_fogDirty = false;

    const double budget = qBound(0.0, m_settings.maxFogSeconds, 60.0);
    if (budget <= 0.001 || m_settings.allowSmoke == false)
        return;

    struct FogCue
    {
        double start;
        double duration;
        double priority;
    };
    QList<FogCue> cues;

    foreach (const Drop &drop, m_song.drops)
    {
        if (drop.confidence <= 0.12)
            continue;
        FogCue cue;
        cue.start = qMax(0.0, drop.time);
        cue.duration = 0.45 + 0.55 * clamp01(drop.confidence);
        cue.priority = 10.0 + drop.confidence;
        cues.append(cue);
    }

    foreach (const Part &part, m_song.parts)
    {
        const int section = sectionFromName(part.type + " " + part.label);
        FogCue cue;
        cue.start = qMax(0.0, part.start + (section == SectionChorus ? 0.10 : 0.0));
        if (section == SectionChorus)
        {
            cue.duration = 0.45;
            cue.priority = 4.0;
        }
        else if (section == SectionDrop)
        {
            cue.duration = 0.70;
            cue.priority = 6.0;
        }
        else if (section == SectionBuild)
        {
            cue.duration = 0.35;
            cue.priority = 3.0;
        }
        else
        {
            continue;
        }
        cues.append(cue);
    }

    std::sort(cues.begin(), cues.end(), [](const FogCue &a, const FogCue &b)
    {
        if (a.priority != b.priority)
            return a.priority > b.priority;
        return a.start < b.start;
    });

    double remaining = budget;
    foreach (const FogCue &cue, cues)
    {
        if (remaining <= 0.01)
            break;
        double start = qMax(0.0, cue.start);
        double duration = qMin(cue.duration, remaining);
        if (m_song.duration > 0.0)
        {
            if (start >= m_song.duration)
                continue;
            duration = qMin(duration, m_song.duration - start);
        }
        if (duration <= 0.05)
            continue;

        // Keep fog cues separate enough to read as distinct bursts.
        bool overlaps = false;
        for (int i = 0; i < m_fogIntervals.size(); i++)
        {
            const QPair<double, double> &interval = m_fogIntervals.at(i);
            if (start < interval.second + 0.05
                    && start + duration > interval.first - 0.05)
            {
                overlaps = true;
                break;
            }
        }
        if (overlaps == true)
            continue;

        m_fogIntervals.append(qMakePair(start, start + duration));
        remaining -= duration;
    }

    std::sort(m_fogIntervals.begin(), m_fogIntervals.end(),
              [](const QPair<double, double> &a, const QPair<double, double> &b)
    {
        return a.first < b.first;
    });
}

double LiveMusicEngine::fogLevelAt(double position) const
{
    if (m_settings.allowSmoke == false || m_settings.maxFogSeconds <= 0.001)
        return 0.0;
    for (int i = 0; i < m_fogIntervals.size(); i++)
    {
        const QPair<double, double> &interval = m_fogIntervals.at(i);
        if (position < interval.first || position >= interval.second)
            continue;
        const double length = interval.second - interval.first;
        const double ramp = qMin(0.12, length * 0.25);
        double level = 1.0;
        if (ramp > 0.001)
        {
            level = qMin(clamp01((position - interval.first) / ramp),
                         clamp01((interval.second - position) / ramp));
        }
        return clamp01(level);
    }
    return 0.0;
}

bool LiveMusicEngine::strobeAllowedAt(const FrameInfo &info, double position,
                                      double &windowStart) const
{
    windowStart = info.sceneStart;
    const double limit = qBound(0.0, m_settings.maxStrobeSeconds, 60.0);
    if (m_settings.allowStrobe == false || limit <= 0.001)
        return false;

    // A strobe accent starts at the scene rendition start, or at the first
    // drop inside this rendition. No strobe may be emitted outside that hard
    // window, and the window itself is never longer than the configured limit.
    double trigger = info.sceneStart;
    bool hasTrigger = false;
    foreach (const Drop &drop, m_song.drops)
    {
        if (drop.confidence <= 0.05)
            continue;
        if (drop.time < info.sceneStart - 0.25 || drop.time >= info.sceneEnd)
            continue;
        const double t = qMax(info.sceneStart, drop.time);
        if (hasTrigger == false || t < trigger)
        {
            trigger = t;
            hasTrigger = true;
        }
    }
    if (hasTrigger == true)
        windowStart = trigger;
    if (windowStart < info.sceneStart)
        windowStart = info.sceneStart;

    return position >= windowStart - 0.005 && position < windowStart + limit;
}

bool LiveMusicEngine::whiteBarStrobeAllowedAt(const FrameInfo &info,
                                              double position,
                                              double &windowStart) const
{
    windowStart = info.sceneStart;
    if (m_settings.allowStrobe == false || m_settings.maxStrobeSeconds <= 0.001
            || info.tempoStable == false
            || styleAvoidsStrobe(info.style)
            || songCalmness(info) > 0.68)
        return false;

    const double limit = qBound(0.0, m_settings.maxStrobeSeconds, 60.0);

    // Risers and build-ups put their white bar strobe at the climax: the
    // last maxStrobeSeconds before the drop/end. Keeping the window tied to
    // the structural event guarantees the complete riser never exceeds the
    // configured budget even when internal scene slots change.
    double riserEnd = -1.0;
    const Riser *riser = activeRiser(m_song, position, &riserEnd);
    if (riser != NULL && riserEnd > riser->start + 0.01)
    {
        windowStart = qMax(riser->start, riserEnd - limit);
        return position >= windowStart - 0.005 && position < riserEnd;
    }

    double buildEnd = -1.0;
    const Drop *buildDrop = activeBuildDrop(m_song, position, &buildEnd);
    if (buildDrop != NULL && buildEnd > buildDrop->time + 0.01)
    {
        windowStart = qMax(buildDrop->time, buildEnd - limit);
        return position >= windowStart - 0.005 && position < buildEnd;
    }

    const bool buildLike = info.section == SectionBuild
            || info.scene == SceneBuild
            || buildStrength(m_song, position) > 0.20;
    if (buildLike)
    {
        const double nextDrop = nextRealDropAfter(m_song, position, 8.0);
        if (nextDrop > position + 0.05)
        {
            windowStart = qMax(0.0, nextDrop - limit);
            return position >= windowStart - 0.005 && position < nextDrop;
        }
        foreach (const Part &part, m_song.parts)
        {
            if (position >= part.start && position < part.end
                    && sectionFromName(part.type + " " + part.label)
                       == SectionBuild)
            {
                windowStart = qMax(part.start, part.end - limit);
                return position >= windowStart - 0.005 && position < part.end;
            }
        }
        windowStart = info.sceneStart;
        return position >= windowStart - 0.005
                && position < windowStart + limit;
    }

    // A real drop impact starts its strobe window at the drop itself.
    double dropEnd = -1.0;
    const Drop *realDrop = activeRealDrop(m_song, position,
                                          qMax(20.0, info.bpm), &dropEnd);
    if (realDrop != NULL)
    {
        windowStart = realDrop->time;
        return position >= windowStart - 0.005
                && position < windowStart + limit
                && position < dropEnd;
    }

    // Normal strobe scenes / drop song parts keep the regular per-rendition
    // safety window.
    return strobeAllowedAt(info, position, windowStart);
}

LiveMusicEngine::WhiteBarLook LiveMusicEngine::whiteBarLook(
        const FrameInfo &info, double position, const Profile &profile,
        double fixtureScale) const
{
    WhiteBarLook look;
    if (profile.hasWhiteBar == false || m_settings.allowColor == false)
        return look;

    const double calmness = songCalmness(info);
    const Part *part = partAt(position);
    const bool detailedPart = m_song.hasBeatAnalysis && part != NULL;
    if (calmness > 0.68)
    {
        // Calm songs can use the white bar sparingly as a very slow, dim
        // fade accent (and as a soft pulse on isolated beats), never as a
        // blinding strobe or constant lamp.
        const quint32 calmSeed = hashString(m_song.id + m_song.title + m_song.artist);
        const bool isolatedPart = detailedPart
                && (part->hasConstantBeat == false || part->isolatedBeats > 0);
        const int period = (isolatedPart || calmness > 0.84) ? 4 : 5;
        const int phaseOffset = int(calmSeed % quint32(period));
        const int ordinal = info.sceneSlot + info.sectionOccurrence * 3
                + info.section * 2;
        if (((ordinal + phaseOffset) % period) != 0)
            return look;

        const double fadePeriod = lerp(14.0, 24.0,
                clamp01((calmness - 0.68) / 0.20));
        const double fadePhase = 2.0 * M_PI
                * (position / fadePeriod + double(profile.index) * 0.13);
        const double fade = 0.5 - 0.5 * std::cos(fadePhase);
        const double accent = beatEventAccentAt(position);
        const double energyScale = clamp01(0.40 + info.energy * 0.60);
        const double scale = clamp01(fixtureScale)
                * qBound(0.50, energyScale, 1.0);
        look.level = clamp01((0.10 + 0.34 * fade + 0.24 * accent)
                             * scale);
        look.strobe = false;
        return look;
    }

    const double build = buildStrength(m_song, position);
    const bool buildLike = info.section == SectionBuild
            || info.scene == SceneBuild || build > 0.20;
    const bool dropLike = info.section == SectionDrop
            || info.drop > 0.15 || sceneIsStrobeLike(info.scene);

    // Keep quiet intros/outros/breakdowns of calm songs free of white bar
    // accents instead of turning every white bar into an always-on blinder.
    if (buildLike == false && dropLike == false
            && (info.section == SectionIntro || info.section == SectionOutro
                || info.section == SectionBreakdown)
            && calmness > 0.45)
        return look;

    const quint32 songSeed = hashString(m_song.id + m_song.title + m_song.artist);
    double keyTime = info.sceneStart;
    quint32 identity = quint32(info.sceneSlot + 1) * 149u
            + quint32(info.sectionOccurrence + 1) * 17u;
    int dropOrdinal = -1;
    int buildVariant = int(info.riserVariant);

    if (buildLike)
    {
        buildVariant = (info.section == SectionBuild)
                ? int(info.riserVariant)
                : riserVariantAt(position, SectionBuild);
        double endTime = -1.0;
        const Riser *riser = activeRiser(m_song, position, &endTime);
        double buildEnd = -1.0;
        const Drop *buildDrop = activeBuildDrop(m_song, position, &buildEnd);
        if (riser != NULL)
        {
            keyTime = riser->start;
        }
        else if (buildDrop != NULL)
        {
            keyTime = buildDrop->time;
        }
        else
        {
            const double nextDrop = nextRealDropAfter(m_song, position, 8.0);
            if (nextDrop > position + 0.05)
                keyTime = nextDrop;
            else
            {
                foreach (const Part &part, m_song.parts)
                {
                    if (position >= part.start && position < part.end)
                    {
                        keyTime = part.start;
                        break;
                    }
                }
            }
        }
        identity = quint32(buildVariant + 1) * 131u;
    }
    else if (dropLike)
    {
        double dropEnd = -1.0;
        const Drop *realDrop = activeRealDrop(m_song, position,
                qMax(20.0, info.bpm), &dropEnd);
        if (realDrop != NULL)
        {
            keyTime = realDrop->time;
            int ord = 0;
            foreach (const Drop &drop, m_song.drops)
            {
                if (dropIsRealDrop(drop) == false || drop.confidence < 0.2)
                    continue;
                if (qAbs(drop.time - realDrop->time) < 1e-4)
                {
                    dropOrdinal = ord;
                    break;
                }
                ord++;
            }
            identity = quint32(dropOrdinal >= 0 ? dropOrdinal + 1 : 1) * 137u;
        }
    }

    const bool canStrobe = m_settings.allowStrobe && info.tempoStable
            && styleAvoidsStrobe(info.style) == false && calmness < 0.62;
    int mode = WhiteBarOff;

    // Six variations rotate across risers and drops: consecutive accents
    // get different white bar behaviour, while one accent keeps the same
    // variation for its whole duration. One of the six is off, so the white
    // bar is not used all the time.
    static const int strongModes[6] = {
        WhiteBarPulse, WhiteBarStrobe, WhiteBarOff,
        WhiteBarDoublePulse, WhiteBarStrobeBursts, WhiteBarAlternate
    };

    if (buildLike || dropLike)
    {
        if (calmness <= 0.68)
        {
            int modeIndex = 0;
            if (buildLike)
                modeIndex = int((songSeed + quint32(buildVariant)) % 6u);
            else if (dropOrdinal >= 0)
                modeIndex = int((songSeed + quint32(dropOrdinal)) % 6u);
            else
                modeIndex = int((songSeed + quint32(info.sceneSlot + 1)
                                 + quint32(info.sectionOccurrence * 2)) % 6u);
            mode = strongModes[qBound(0, modeIndex, 5)];
        }
    }
    else
    {
        quint32 key = songSeed;
        key = hashMix(key, quint32(qRound(keyTime * 100.0)) + 0x9E37u);
        key = hashMix(key, identity);
        key = hashMix(key, quint32((info.section + 1) * 43u
                                   + (info.scene + 1) * 7u));
        int chance = 16;
        switch (info.section)
        {
        case SectionChorus:
        case SectionDrop: chance = 32; break;
        case SectionVerse: chance = 20; break;
        case SectionIntro:
        case SectionOutro:
        case SectionBreakdown: chance = 7; break;
        default: break;
        }
        if (calmness > 0.55) chance /= 3;
        if (calmness > 0.70) chance = 0;
        if (m_settings.energy < 30) chance /= 2;
        if (info.tempoStable == false) chance /= 2;
        if (sceneIsCalmScene(info.scene))
            chance = qMin(chance, 6);
        const int roll = int(hashMix(key, 0x51u) % 100u);
        if (roll < chance)
        {
            const int pick = int(hashMix(key, 0x77u) % 100u);
            if (pick < 44)
                mode = WhiteBarPulse;
            else if (pick < 70)
                mode = WhiteBarAlternate;
            else if (pick < 88)
                mode = WhiteBarDoublePulse;
            else if (canStrobe)
                mode = WhiteBarStrobeBursts;
            else
                mode = WhiteBarPulse;
        }
    }

    if (mode == WhiteBarOff)
        return look;

    if ((mode == WhiteBarStrobe || mode == WhiteBarStrobeBursts)
            && canStrobe == false)
    {
        mode = (mode == WhiteBarStrobe) ? WhiteBarPulse
                                        : WhiteBarDoublePulse;
    }

    const double beatPhase = clamp01(info.beatPhase);
    const double pulse = std::pow(1.0 - beatPhase, 2.2);
    const double energyScale = clamp01(0.40 + info.energy * 0.60);
    const double scale = clamp01(fixtureScale) * qBound(0.50, energyScale, 1.0);

    double base = 0.45 + 0.35 * clamp01(info.energy);
    if (buildLike)
        base = 0.18 + 0.78 * clamp01(build);
    else if (dropLike)
        base = 0.60 + 0.38 * clamp01(info.drop);

    switch (mode)
    {
    case WhiteBarPulse:
        look.level = base * (0.38 + 0.62 * pulse) * scale;
        break;
    case WhiteBarDoublePulse:
    {
        double hit = 0.0;
        const int beatParity = ((info.beat % 2) + 2) % 2;
        if (beatParity == 0)
        {
            if (beatPhase < 0.30)
                hit = std::pow(1.0 - beatPhase / 0.30, 2.0);
            else if (beatPhase >= 0.36 && beatPhase < 0.62)
                hit = 0.78 * std::pow(1.0 - (beatPhase - 0.36) / 0.26, 2.0);
        }
        look.level = base * hit * scale;
        break;
    }
    case WhiteBarAlternate:
    {
        const int cycle = ((info.beat % 4) + 4) % 4;
        if (cycle < 2)
        {
            const double pattern = (cycle == 0)
                    ? (0.45 + 0.55 * pulse)
                    : (0.28 + 0.24 * pulse);
            look.level = base * pattern * scale;
        }
        break;
    }
    case WhiteBarStrobe:
    case WhiteBarStrobeBursts:
    {
        double windowStart = 0.0;
        if (whiteBarStrobeAllowedAt(info, position, windowStart) == false)
            break;

        double freq = qBound(3.5, info.bpm / 60.0 * 4.0, 12.0);
        if (buildLike)
        {
            const double rising = clamp01(build);
            freq = qBound(3.5, info.bpm / 60.0 * (2.5 + 3.5 * rising), 12.0);
        }

        if (mode == WhiteBarStrobeBursts)
        {
            const double burstLength = dropLike
                    ? 0.34 : 0.24 + 0.16 * clamp01(build);
            if (beatPhase >= burstLength)
                break;
            base = qMax(base, 0.72);
        }
        else
        {
            base = qMax(base, 0.80);
        }
        look.level = base * scale;
        look.strobe = true;
        look.strobeHz = freq;
        break;
    }
    default:
        break;
    }

    look.level = clamp01(look.level);
    if (look.level <= 0.005)
    {
        look.level = 0.0;
        look.strobe = false;
    }
    return look;
}

bool LiveMusicEngine::movementFitsSong(const FrameInfo &info, double calmness) const
{
    if (m_settings.allowMovement == false)
        return false;
    if (m_settings.movementStyle == MoveStatic)
        return false;
    switch (info.section)
    {
    case SectionIntro:
    case SectionOutro:
    case SectionBreakdown:
        return calmness < 0.64;
    case SectionVerse:
        return calmness < 0.84;
    default:
        return true;
    }
}

bool LiveMusicEngine::movementActiveFor(const Profile &profile,
                                        const FrameInfo &info,
                                        double calmness) const
{
    if (profile.fixture == NULL)
        return false;
    if (profile.pan.isEmpty() && profile.tilt.isEmpty())
        return false;
    if (movementFitsSong(info, calmness) == false)
        return false;
    return true;
}

bool LiveMusicEngine::fixtureFitsSong(const Profile &profile,
                                      const FrameInfo &info,
                                      double calmness) const
{
    if (profile.fixture == NULL)
        return true;
    if (profile.isSmoke || profile.isHazer)
        return true;

    const bool isMoving = profile.pan.isEmpty() == false
            || profile.tilt.isEmpty() == false;
    const bool hasStageEffects = profile.gobo.isEmpty() == false
            || profile.goboRotation.isEmpty() == false
            || profile.prism.isEmpty() == false
            || profile.beamZoom.isEmpty() == false
            || profile.beamFocus.isEmpty() == false
            || profile.isEffectFixture;
    if (isMoving == false && hasStageEffects == false)
        return true;

    // Effect fixtures (derby, scanner, laser, ...) are accents and should
    // only appear when the section and the song actually call for them.
    if (profile.isEffectFixture)
    {
        if (calmness > 0.62 || m_settings.energy < 25 || info.tempoStable == false)
            return false;
        if (info.section == SectionChorus || info.section == SectionDrop)
        {
            const bool highlightScene = sceneIsStrobeLike(info.scene)
                    || info.scene == SceneBallyhoo
                    || info.scene == SceneSparkle
                    || info.scene == ScenePrismRush
                    || info.scene == ScenePinwheel;
            return info.stableEnergy > 0.50
                    && (highlightScene || (info.sceneSlot % 2 == 1));
        }
        if (info.section == SectionBuild)
            return info.stableEnergy > 0.55 && info.sceneSlot % 2 == 1;
        if (info.section == SectionVerse)
            return calmness < 0.42 && info.stableEnergy > 0.62
                    && info.sceneSlot % 4 == 3
                    && sceneIsCalmScene(info.scene) == false;
        return false;
    }

    // Moving heads stay available for beams and wash-like effects. Only in
    // very calm intros/breakdowns/outros of a calm song do we park them dark.
    if (isMoving)
    {
        if (calmness > 0.78
                && (info.section == SectionIntro
                    || info.section == SectionBreakdown
                    || info.section == SectionOutro))
            return false;
        return true;
    }

    // Non-moving fixtures with gobo/prism/beam channels: usable in normal
    // sections, kept out of the quietest sections unless explicitly needed.
    if (info.section == SectionIntro || info.section == SectionBreakdown
            || info.section == SectionOutro)
        return calmness < 0.55 && info.scene == SceneGoboSpin;
    return calmness < 0.75 || info.section == SectionChorus
            || info.section == SectionDrop;
}

/*****************************************************************************
 * Frame info & render
 *****************************************************************************/

FrameInfo LiveMusicEngine::frameInfo(double position) const
{
    FrameInfo info;
    info.position = position;
    info.playing = m_playback.playing;

    double localBpm = m_song.bpm > 20.0 ? m_song.bpm : 120.0;
    const double baseBpm = localBpm;
    double beatPos = beatPositionAt(m_song, position, baseBpm, &localBpm);
    if (localBpm < 20.0)
        localBpm = 120.0;
    info.bpm = localBpm;
    info.tempoStable = tempoStableAt(m_song, position);
    if (beatPos < 0.0)
        beatPos = 0.0;

    info.beat = int(std::floor(beatPos));
    info.bar = info.beat / 4;
    info.phrase = info.beat / 16;
    info.beatPhase = frac(beatPos);
    info.barPhase = frac(beatPos / 4.0);
    info.section = sectionAt(m_song, position);
    info.style = (m_settings.style == StyleAuto) ? detectStyle(m_song) : m_settings.style;
    info.drop = dropStrength(m_song, position);

    double measured = timelineEnergy(m_song, position);
    if (measured < 0.0)
        measured = sectionBaseEnergy(info.section) / 100.0;
    double energy = qMax(measured, sectionBaseEnergy(info.section) / 100.0 * 0.75);
    energy = clamp01(energy * (0.55 + m_settings.energy / 100.0 * 0.65));
    if (info.drop > 0.0)
        energy = clamp01(energy + info.drop * 0.25);
    info.energy = energy;

    timelineBands(m_song, position, info.low, info.mid, info.high);
    if (info.low <= 0.0 && info.mid <= 0.0 && info.high <= 0.0)
        info.low = info.mid = info.high = info.energy;

    // Scene rendition context. Scenes change at bar boundaries local to the
    // current song part, using the same integrated beat clock as the beat
    // phase so tempo changes never make the scene slot jump.
    int changeBars = qBound(1, m_settings.changeBars, 16);
    if (info.tempoStable == false
            || info.section == SectionIntro
            || info.section == SectionBreakdown
            || info.section == SectionOutro)
        changeBars = qMin(32, changeBars * 2);
    const double beatDuration = 60.0 / qMax(20.0, info.bpm);
    const double slotBeats = qMax(4.0, changeBars * 4.0);

    int partIndex = -1;
    double partStart = qMax(0.0, m_song.beatOffset);
    double partEnd = -1.0;
    for (int i = 0; i < m_song.parts.size(); i++)
    {
        const Part &part = m_song.parts.at(i);
        if (position >= part.start && position < part.end)
        {
            partIndex = i;
            partStart = part.start;
            partEnd = part.end;
            break;
        }
    }

    int occurrence = 0;
    if (partIndex >= 0)
    {
        int normalised = sectionFromName(m_song.parts.at(partIndex).type + " "
                                         + m_song.parts.at(partIndex).label);
        if (normalised == SectionUnknown)
            normalised = info.section;
        for (int i = 0; i < partIndex; i++)
        {
            const Part &part = m_song.parts.at(i);
            if (sectionFromName(part.type + " " + part.label) == normalised)
                occurrence++;
        }
    }

    double timelineNoteRate = 0.0, timelineFastNoteRate = 0.0;
    double timelineBeatStrength = 0.0;
    timelineRhythmAt(m_song, position, timelineNoteRate,
                     timelineFastNoteRate, timelineBeatStrength);
    const bool hasRhythmData = m_song.hasBeatAnalysis
            || m_song.beats.isEmpty() == false
            || timelineNoteRate > 0.001 || timelineFastNoteRate > 0.001
            || timelineBeatStrength > 0.001;
    info.noteRate = timelineNoteRate;
    info.fastNoteRate = timelineFastNoteRate;
    info.beatStrength = timelineBeatStrength;
    info.speed = 0.0;
    info.beatRegularity = 0.0;
    info.hasBeatAnalysis = hasRhythmData;
    info.hasConstantBeat = hasRhythmData ? info.tempoStable : true;
    if (m_song.hasBeatAnalysis)
    {
        const Part *part = partAt(position);
        if (part != NULL)
        {
            info.noteRate = part->noteRate;
            info.fastNoteRate = part->fastNoteRate;
            info.speed = part->speed;
            info.beatStrength = part->beatStrength;
            info.beatRegularity = part->beatRegularity;
            info.hasConstantBeat = part->hasConstantBeat;
        }
        else
        {
            info.noteRate = m_song.noteRate;
            info.fastNoteRate = m_song.fastNoteRate;
            info.speed = m_song.speed;
            info.beatStrength = m_song.beatStrength;
            info.beatRegularity = m_song.beatRegularity;
            info.hasConstantBeat = m_song.hasConstantBeat;
        }
    }

    // Structural intervals owned by special effects: risers, build-up
    // markers, pre-drop builds and drop impacts. Normal scene renditions
    // stop at their boundaries and may not start a look that would be cut
    // short by them.
    struct SpecialInterval
    {
        SpecialInterval(double s = 0.0, double e = 0.0) : start(s), end(e) { }
        double start;
        double end;
    };
    QList<SpecialInterval> specials;
    const double preBuildLead = 8.0 * 0.5333829368376322;
    foreach (const Riser &riser, m_song.risers)
    {
        if (riser.confidence < 0.20 || riser.end <= riser.start + 0.05)
            continue;
        specials.append(SpecialInterval(qMax(0.0, riser.start - 0.25),
                                        riser.end));
    }
    foreach (const Drop &drop, m_song.drops)
    {
        if (dropIsBuildLike(drop))
        {
            double end = nextRealDropAfter(m_song, drop.time, 24.0);
            if (end < 0.0)
                end = drop.time + 6.0;
            specials.append(SpecialInterval(qMax(0.0, drop.time - 0.25),
                                            end));
        }
        else if (drop.confidence >= 0.2)
        {
            const double dropBpm = qMax(20.0, bpmAt(m_song, drop.time));
            const double impact = dropImpactSeconds(dropBpm, drop.confidence);
            specials.append(SpecialInterval(qMax(0.0, drop.time - preBuildLead),
                                            drop.time + impact));
        }
    }
    std::sort(specials.begin(), specials.end(),
              [](const SpecialInterval &a, const SpecialInterval &b)
    {
        return a.start < b.start;
    });
    QList<SpecialInterval> mergedSpecials;
    foreach (const SpecialInterval &interval, specials)
    {
        if (interval.end <= interval.start + 0.01)
            continue;
        if (mergedSpecials.isEmpty() == false
                && interval.start <= mergedSpecials.last().end + 0.05)
        {
            if (interval.end > mergedSpecials.last().end)
                mergedSpecials.last().end = interval.end;
        }
        else
        {
            mergedSpecials.append(interval);
        }
    }

    auto averagedFeatures = [&](double from, double to,
                                double &low, double &mid, double &high,
                                double &novelty) -> double
    {
        low = mid = high = novelty = 0.0;
        if (m_song.timeline.isEmpty() || to <= from + 0.001)
            return -1.0;
        double sumE = 0.0;
        double sumL = 0.0;
        double sumM = 0.0;
        double sumH = 0.0;
        double sumN = 0.0;
        int count = 0;
        const int samples = 7;
        for (int i = 0; i < samples; i++)
        {
            const double t = from + (to - from)
                    * (double(i) + 0.5) / double(samples);
            const double e = timelineEnergy(m_song, t);
            if (e >= 0.0)
            {
                double l = 0.0, m = 0.0, h = 0.0;
                timelineBands(m_song, t, l, m, h);
                sumE += e;
                sumL += l;
                sumM += m;
                sumH += h;
                sumN += timelineNoveltyAt(m_song, t);
                count++;
            }
        }
        if (count <= 0)
            return -1.0;
        low = clamp01(sumL / double(count));
        mid = clamp01(sumM / double(count));
        high = clamp01(sumH / double(count));
        novelty = clamp01(sumN / double(count));
        return clamp01(sumE / double(count));
    };

    bool inSpecial = false;
    foreach (const SpecialInterval &interval, mergedSpecials)
    {
        if (position >= interval.start && position < interval.end)
        {
            inSpecial = true;
            break;
        }
    }

    if (inSpecial)
    {
        // Special structural renditions (riser / build / drop impact) keep
        // their dedicated boundaries and looks.
        const double anchorPart = (partIndex >= 0) ? partStart
                                                   : qMax(0.0, m_song.beatOffset);
        const double anchorBeat = beatPositionAt(m_song, anchorPart, baseBpm, NULL);
        const int localBar = qMax(0, int(std::floor(
                    (beatPos - anchorBeat + 1e-6) / 4.0)));
        const int sceneSlot = localBar / changeBars;
        const double startBeat = anchorBeat + sceneSlot * changeBars * 4.0;
        double sceneStart = anchorPart;
        if (sceneSlot > 0)
            sceneStart = timeAtBeat(m_song, startBeat, anchorPart,
                                    qMax(anchorPart, position), baseBpm);
        if (sceneStart > position)
            sceneStart = position;

        const double endBeat = anchorBeat + (sceneSlot + 1) * changeBars * 4.0;
        double sceneEnd = position + changeBars * 4.0 * beatDuration;
        if (partEnd > position)
        {
            const double partEndBeat = beatPositionAt(m_song, partEnd,
                                                      baseBpm, NULL);
            if (endBeat >= partEndBeat)
                sceneEnd = partEnd;
            else
                sceneEnd = timeAtBeat(m_song, endBeat, position, partEnd,
                                      baseBpm);
        }
        else if (m_song.duration > position)
        {
            const double durationBeat = beatPositionAt(m_song, m_song.duration,
                                                       baseBpm, NULL);
            if (endBeat >= durationBeat)
                sceneEnd = m_song.duration;
            else
                sceneEnd = timeAtBeat(m_song, endBeat, position, m_song.duration,
                                      baseBpm);
        }
        if (sceneEnd <= position)
            sceneEnd = position + changeBars * 4.0 * beatDuration;

        double buildEnd = -1.0;
        const Drop *buildDrop = activeBuildDrop(m_song, position, &buildEnd);
        double dropEnd = -1.0;
        const Drop *realDrop = activeRealDrop(m_song, position, info.bpm,
                                              &dropEnd);
        double riserEnd = -1.0;
        const Riser *riser = activeRiser(m_song, position, &riserEnd);
        if (realDrop != NULL)
        {
            sceneStart = qMin(position, qMax(0.0, realDrop->time));
            sceneEnd = dropEnd;
            if (partEnd > position)
                sceneEnd = qMin(sceneEnd, partEnd);
        }
        else if (riser != NULL)
        {
            if (position >= riser->start)
                sceneStart = qMax(sceneStart, riser->start);
            sceneEnd = qMin(sceneEnd, riserEnd);
        }
        else if (buildDrop != NULL)
        {
            const double buildStart = qMax(0.0, buildDrop->time);
            if (position >= buildStart)
                sceneStart = qMax(sceneStart, buildStart);
            sceneEnd = qMin(sceneEnd, buildEnd);
        }
        else if (info.section == SectionBuild)
        {
            const double nextDrop = nextRealDropAfter(m_song, position, 8.0);
            if (nextDrop > position + 0.05)
            {
                double lo = qMax(sceneStart, nextDrop - 8.0);
                double hi = position;
                if (lo < hi
                        && buildStrength(m_song, lo) <= 0.45
                        && buildStrength(m_song, hi) > 0.45)
                {
                    for (int i = 0; i < 20; i++)
                    {
                        const double mid = (lo + hi) * 0.5;
                        if (buildStrength(m_song, mid) < 0.45)
                            lo = mid;
                        else
                            hi = mid;
                    }
                    sceneStart = qMax(sceneStart, hi);
                }
                sceneEnd = qMin(sceneEnd, nextDrop);
            }
        }
        else
        {
            double lastDropEnd = -1.0;
            foreach (const Drop &drop, m_song.drops)
            {
                if (dropIsRealDrop(drop) == false || drop.confidence < 0.2)
                    continue;
                const double duration = dropImpactSeconds(info.bpm,
                                                          drop.confidence);
                const double end = drop.time + duration;
                if (end <= position && end > lastDropEnd)
                    lastDropEnd = end;
            }
            if (lastDropEnd > sceneStart && lastDropEnd <= position)
                sceneStart = lastDropEnd;
        }
        if (sceneStart > position)
            sceneStart = position;
        if (sceneEnd <= position)
            sceneEnd = position + changeBars * 4.0 * beatDuration;

        info.sceneSlot = sceneSlot;
        info.sceneStart = sceneStart;
        info.sceneEnd = sceneEnd;
        info.sectionOccurrence = occurrence;
        info.renditionIndex = sceneSlot;

        double stableLow = 0.0, stableMid = 0.0, stableHigh = 0.0;
        double stableNovelty = 0.0;
        double selectionEnergy = averagedFeatures(sceneStart, sceneEnd,
                                                  stableLow, stableMid,
                                                  stableHigh, stableNovelty);
        if (selectionEnergy < 0.0)
            selectionEnergy = sectionBaseEnergy(info.section) / 100.0;
        info.stableEnergy = clamp01(selectionEnergy);
        info.stableLow = stableLow;
        info.stableMid = stableMid;
        info.stableHigh = stableHigh;
        info.stableNovelty = stableNovelty;
        info.scene = sceneAt(info);
        info.sceneName = sceneName(info.scene);
        info.riserVariant = riserVariantAt(position, info.section);
        info.activeFixtures = m_fixtures.size();
        return info;
    }

    // Normal section: plan renditions from the start of the song part to
    // the current position. Every effect gets at least one full slot unless
    // its own cycle is longer, in which case the rendition is extended
    // until the cycle completes. Effects that cannot complete before the
    // next structural event are excluded by sceneAt().
    const double planStart = (partIndex >= 0) ? partStart
                                              : qMax(0.0, m_song.beatOffset);
    double planEnd = (partIndex >= 0) ? partEnd
                                      : ((m_song.duration > planStart)
                                         ? m_song.duration
                                         : position + slotBeats * beatDuration);
    if (planEnd <= planStart + 0.001)
        planEnd = position + slotBeats * beatDuration;

    const double anchorBeat = beatPositionAt(m_song, planStart, baseBpm, NULL);

    auto sceneForRendition = [&](double start, int slot,
                                 double nominalEnd) -> int
    {
        FrameInfo selection;
        selection.position = start;
        selection.bpm = qMax(20.0, bpmAt(m_song, start));
        selection.tempoStable = tempoStableAt(m_song, start);
        selection.section = sectionAt(m_song, start);
        selection.style = info.style;
        selection.sceneSlot = slot;
        selection.sectionOccurrence = occurrence;
        selection.sceneStart = start;
        selection.sceneEnd = nominalEnd;
        selection.drop = dropStrength(m_song, start);
        double stableLow = 0.0, stableMid = 0.0, stableHigh = 0.0;
        double stableNovelty = 0.0;
        double stable = averagedFeatures(start, nominalEnd, stableLow,
                                         stableMid, stableHigh,
                                         stableNovelty);
        if (stable < 0.0)
            stable = sectionBaseEnergy(selection.section) / 100.0;
        selection.stableEnergy = clamp01(stable);
        selection.stableLow = stableLow;
        selection.stableMid = stableMid;
        selection.stableHigh = stableHigh;
        selection.stableNovelty = stableNovelty;
        return sceneAt(selection);
    };

    struct Rendition
    {
        Rendition() : start(0), end(0), slot(0), scene(ScenePulse), rendition(0) { }
        double start;
        double end;
        int slot;
        int scene;
        int rendition;
    };

    Rendition activeRendition;
    bool haveRendition = false;
    double cursor = planStart;
    int lastSlot = -1;
    int renditionOrdinal = 0;

    for (int guard = 0; guard < 400; guard++)
    {
        bool skipped = false;
        foreach (const SpecialInterval &interval, mergedSpecials)
        {
            if (cursor >= interval.start - 1e-6 && cursor < interval.end - 1e-6)
            {
                cursor = qMin(planEnd, interval.end);
                skipped = true;
                break;
            }
        }
        if (skipped)
        {
            if (cursor >= planEnd - 1e-6)
                break;
            continue;
        }

        double stop = planEnd;
        foreach (const SpecialInterval &interval, mergedSpecials)
        {
            if (interval.start > cursor + 0.001)
                stop = qMin(stop, interval.start);
        }
        if (stop <= cursor + 1e-6)
        {
            stop = planEnd;
            if (stop <= cursor + 1e-6)
                break;
        }

        const double startBeat = beatPositionAt(m_song, cursor, baseBpm, NULL);
        int rawSlot = qMax(0, int(std::floor(
                    (startBeat - anchorBeat + 1e-6) / slotBeats)));
        if (rawSlot <= lastSlot)
            rawSlot = lastSlot + 1;

        const double stopBeat = beatPositionAt(m_song, stop, baseBpm, NULL);
        double nominalEnd = stop;
        const double nominalTarget = startBeat + slotBeats;
        if (stopBeat >= nominalTarget)
            nominalEnd = timeAtBeat(m_song, nominalTarget, cursor, stop, baseBpm);

        const int scene = sceneForRendition(cursor, rawSlot, nominalEnd);
        const double cycleBeats = sceneCycleBeats(scene);
        const double requiredBeats = qMax(slotBeats, cycleBeats);
        const double targetBeat = startBeat + requiredBeats;
        double endTime = stop;
        if (stopBeat >= targetBeat - 1e-6)
            endTime = timeAtBeat(m_song, targetBeat, cursor, stop, baseBpm);
        if (endTime <= cursor + 0.001)
            endTime = qMin(stop, cursor + 0.05);

        activeRendition.start = cursor;
        activeRendition.end = endTime;
        activeRendition.slot = rawSlot;
        activeRendition.scene = scene;
        activeRendition.rendition = renditionOrdinal;
        haveRendition = true;
        lastSlot = rawSlot;

        if (position < endTime - 1e-6)
            break;
        cursor = endTime;
        if (cursor >= planEnd - 1e-6)
            break;
        renditionOrdinal++;
    }

    if (haveRendition == false)
    {
        activeRendition.start = qMax(planStart, position);
        activeRendition.end = activeRendition.start + slotBeats * beatDuration;
        activeRendition.slot = 0;
        activeRendition.scene = sceneAt(info);
        activeRendition.rendition = 0;
    }

    if (activeRendition.start > position)
        activeRendition.start = position;
    if (activeRendition.end <= position)
        activeRendition.end = position + slotBeats * beatDuration;

    info.sceneSlot = activeRendition.slot;
    info.sceneStart = activeRendition.start;
    info.sceneEnd = activeRendition.end;
    info.sectionOccurrence = occurrence;
    info.renditionIndex = activeRendition.rendition;

    double stableLow = 0.0, stableMid = 0.0, stableHigh = 0.0;
    double stableNovelty = 0.0;
    double selectionEnergy = averagedFeatures(info.sceneStart, info.sceneEnd,
                                              stableLow, stableMid,
                                              stableHigh, stableNovelty);
    if (selectionEnergy < 0.0)
        selectionEnergy = sectionBaseEnergy(info.section) / 100.0;
    info.stableEnergy = clamp01(selectionEnergy);
    info.stableLow = stableLow;
    info.stableMid = stableMid;
    info.stableHigh = stableHigh;
    info.stableNovelty = stableNovelty;
    info.scene = activeRendition.scene;
    info.sceneName = sceneName(info.scene);
    info.riserVariant = riserVariantAt(position, info.section);
    info.activeFixtures = m_fixtures.size();

    return info;
}

QMap<QPair<quint32, quint32>, uchar> LiveMusicEngine::render(double position,
                                                              FrameInfo *infoPtr)
{
    FrameInfo info = frameInfo(position);
    if (infoPtr != NULL)
        *infoPtr = info;

    QMap<QPair<quint32, quint32>, uchar> frame;
    if (m_playback.playing == false || m_doc == NULL || m_fixtures.isEmpty())
        return frame;

    if (m_dirty)
        rebuildProfiles();
    if (m_profiles.isEmpty())
        return frame;
    if (m_fogDirty)
        rebuildFogSchedule();

    const double calmness = songCalmness(info);
    double strobeWindowStart = 0.0;
    const bool strobeScene = sceneIsStrobeLike(info.scene);
    const bool strobeActive = strobeScene && m_settings.allowStrobe
            && info.tempoStable
            && styleAvoidsStrobe(info.style) == false
            && strobeAllowedAt(info, position, strobeWindowStart);
    const double strobeSubdivision = (info.scene == SceneWhiteOut) ? 2.0 : 4.0;
    const double strobeHz = qBound(3.5, info.bpm / 60.0 * strobeSubdivision, 12.0);
    const int movement = movementForScene(info.scene, info.style, info.section);

    int movementPattern = movement;
    if (movementPattern == MoveAuto)
        movementPattern = MoveSweep;

    // Continuous movement clock in beats. Keeping the phase tied to the
    // integrated beat position avoids jumps at section / tempo boundaries,
    // while the section amplitude shapes how lively the movement feels.
    const double movementCycleBeats = 14.0;
    const double beatPosNow = qMax(0.0, double(info.beat) + info.beatPhase);
    const double phase = 2.0 * M_PI * beatPosNow / movementCycleBeats;
    double sectionMovement = movementAmplitudeForSection(
                info.section, calmness, m_settings.energy);
    if (info.tempoStable == false)
        sectionMovement *= 0.55;

    FrameInfo previousInfo;
    int previousMovementPattern = movementPattern;
    double previousSectionMovement = sectionMovement;
    double previousCalmness = calmness;
    bool hasPreviousRendition = info.sceneStart > 0.01;
    if (hasPreviousRendition)
    {
        previousInfo = frameInfo(info.sceneStart - 0.001);
        previousCalmness = songCalmness(previousInfo);
        previousMovementPattern = movementForScene(
                    previousInfo.scene, previousInfo.style, previousInfo.section);
        if (previousMovementPattern == MoveAuto)
            previousMovementPattern = MoveSweep;
        previousSectionMovement = movementAmplitudeForSection(
                    previousInfo.section, calmness, m_settings.energy);
        if (previousInfo.tempoStable == false)
            previousSectionMovement *= 0.55;
    }
    const int calibratedRoute = calibratedRouteFor(info, movementPattern, calmness);
    int previousCalibratedRoute = calibratedRoute;
    if (hasPreviousRendition)
        previousCalibratedRoute = calibratedRouteFor(previousInfo,
                                                     previousMovementPattern,
                                                     previousCalmness);

    // Order the calibrated moving heads once so a path can assign each one an
    // equal 1/n slot around the stage/room perimeter.
    QMap<quint32, int> calibratedOrdinal;
    if (m_calibration.isValid())
    {
        int moverIndex = 0;
        foreach (const Profile &profile, m_profiles)
        {
            if (profile.fixture == NULL)
                continue;
            if (profile.pan.isEmpty() && profile.tilt.isEmpty())
                continue;
            if (m_calibration.head(profile.fixture->id()) == NULL)
                continue;
            calibratedOrdinal.insert(profile.fixture->id(), moverIndex++);
        }
    }
    const int calibratedCount = calibratedOrdinal.size();
    const double fogLevel = fogLevelAt(position);

    const QList<QColor> palette = scenePalette(info);

    int totalHeads = 0;
    foreach (const Profile &profile, m_profiles)
        totalHeads += qMax(1, profile.heads.size());
    totalHeads = qMax(1, totalHeads);

    int headOrdinal = 0;

    foreach (const Profile &profile, m_profiles)
    {
        if (profile.fixture == NULL)
            continue;

        const int fi = profile.index;
        const int fc = qMax(1, profile.count);
        const double fixturePhase = (double(fi) / qMax(1, fc)) * 2.0 * M_PI;

        double fixtureScale = profile.config.intensityLimit / 100.0;
        fixtureScale *= m_settings.intensityLimit / 100.0;
        // Calm songs keep a softer overall level, energetic songs run at
        // full strength. The shape of the show still comes from the scene
        // energy matching above.
        fixtureScale *= qBound(0.75, 1.05 - calmness * 0.32, 1.05);

        bool headHasDimmer = false;
        bool headHasColor = false;
        foreach (const ProfileHead &head, profile.heads)
        {
            if (head.hasDimmer)
                headHasDimmer = true;
            if (head.red.isEmpty() == false || head.green.isEmpty() == false
                    || head.blue.isEmpty() == false || head.cyan.isEmpty() == false
                    || head.magenta.isEmpty() == false || head.yellow.isEmpty() == false
                    || head.white.isEmpty() == false || head.amber.isEmpty() == false)
                headHasColor = true;
        }

        const bool fixtureActive = fixtureFitsSong(profile, info, calmness);
        const bool movementAnimate = fixtureActive
                && movementActiveFor(profile, info, calmness);

        double calmDimmerBlend = 0.0;
        if (profile.isIncandescentDimmer)
        {
            calmDimmerBlend = clamp01((calmness - 0.42) / 0.18);
            if (info.section == SectionBuild || info.section == SectionDrop)
                calmDimmerBlend *= 0.35;
        }

        // Evaluate every head/segment at its 2D stage position.
        QVector<HeadLook> looks;
        looks.resize(profile.heads.size());
        double maxLevel = 0.0;
        QColor fixtureColor = palette.isEmpty() ? QColor("#FF2020") : palette.first();
        for (int h = 0; h < profile.heads.size(); h++)
        {
            const ProfileHead &head = profile.heads[h];
            const quint32 seed = hashMix(hashString(m_song.id + m_song.title + m_song.artist),
                                         quint32(profile.fixture->id() * 131u + quint32(h) * 17u + 5u));
            HeadLook look = sampleEffect(info, position, info.scene,
                                         head.x, head.y, headOrdinal, totalHeads,
                                         palette, seed, strobeActive, calmness);
            look.level = clamp01(look.level * fixtureScale);
            if (calmDimmerBlend > 0.01 && fixtureActive)
            {
                // Conventional dimmer channels fade like incandescent lamps:
                // a slow, continuous breathing curve independent of the beat,
                // with a gentle bump on isolated detected hits.
                const double period = lerp(11.0, 19.0, calmDimmerBlend);
                const double spatial = (head.x - 0.5) * 0.30
                        + (head.y - 0.5) * 0.12;
                const double phase = 2.0 * M_PI
                        * (position / period + spatial
                           + double(profile.index) * 0.05);
                const double fade = 0.5 - 0.5 * std::cos(phase);
                const double energyFactor = clamp01(0.42 + info.energy * 0.58);
                const double slowLevel = (0.14 + 0.55 * fade) * energyFactor
                        + beatEventAccentAt(position) * 0.06;
                const double targetLevel = clamp01(slowLevel * fixtureScale);
                look.level = clamp01(lerp(look.level, targetLevel,
                                         calmDimmerBlend));
            }
            if (look.level <= 0.002)
                look.level = 0.0;
            if (look.level > maxLevel)
            {
                maxLevel = look.level;
                fixtureColor = look.color;
            }
            looks[h] = look;
            headOrdinal++;
        }

        if (fixtureActive == false)
        {
            for (int h = 0; h < looks.size(); h++)
                looks[h].level = 0.0;
            maxLevel = 0.0;
        }

        // Effect fixtures without a normal dimmer use their colour macro /
        // motor as on/off state; keep them dark when their look is off.
        const bool stageActive = fixtureActive
                && (profile.isEffectFixture == false || maxLevel > 0.01);

        // Global / master dimmers.
        if (profile.dimmer.isEmpty() == false || profile.dimmerFine.isEmpty() == false)
        {
            double masterLevel = 1.0;
            if (headHasColor == false && headHasDimmer == false)
                masterLevel = maxLevel;
            else if (headHasDimmer == true)
                masterLevel = 1.0; // segment dimmers carry the level
            else if (headHasColor == true)
                masterLevel = 1.0; // per-head colour scaling carries the level

            foreach (quint32 channel, profile.dimmer)
            {
                const QLCChannel *ch = profile.fixture->channel(channel);
                put(frame, profile, channel, dimmerValue(ch, masterLevel));
            }
            if (profile.dimmer.isEmpty() == false)
                putList(frame, profile, profile.dimmerFine, 0);
            else
            {
                foreach (quint32 channel, profile.dimmerFine)
                {
                    const QLCChannel *ch = profile.fixture->channel(channel);
                    put(frame, profile, channel, dimmerValue(ch, masterLevel));
                }
            }
        }
        addLampState(frame, profile, profile.lamp, maxLevel > 0.01);

        // Per-head / per-segment output.
        for (int h = 0; h < profile.heads.size(); h++)
        {
            const ProfileHead &head = profile.heads[h];
            const HeadLook &look = looks[h];
            const double level = look.level;
            const bool on = level > 0.01;

            addLampState(frame, profile, head.lamp, on);

            if (head.dimmer.isEmpty() == false)
            {
                foreach (quint32 channel, head.dimmer)
                {
                    const QLCChannel *ch = profile.fixture->channel(channel);
                    put(frame, profile, channel, dimmerValue(ch, level));
                }
                putList(frame, profile, head.dimmerFine, 0);
            }
            else if (head.dimmerFine.isEmpty() == false)
            {
                foreach (quint32 channel, head.dimmerFine)
                {
                    const QLCChannel *ch = profile.fixture->channel(channel);
                    put(frame, profile, channel, dimmerValue(ch, level));
                }
            }

            // If a head has its own dimmer, the colour channels stay open and
            // the dimmer does the intensity work. Otherwise colour channels
            // are scaled directly by the head level.
            const double colorScale = head.hasDimmer ? 1.0 : level;

            double r = 0.0, g = 0.0, b = 0.0;
            if (m_settings.allowColor && on)
            {
                r = look.color.redF();
                g = look.color.greenF();
                b = look.color.blueF();
            }
            r *= colorScale;
            g *= colorScale;
            b *= colorScale;

            // RGBW fixtures: extract a real white component so saturated
            // colours never add an unintended white wash.
            const bool hasMixer = head.red.isEmpty() == false
                    || head.green.isEmpty() == false
                    || head.blue.isEmpty() == false
                    || head.cyan.isEmpty() == false
                    || head.magenta.isEmpty() == false
                    || head.yellow.isEmpty() == false;
            double wr = r, wg = g, wb = b, white = 0.0;
            if (head.white.isEmpty() == false)
            {
                if (hasMixer == false)
                {
                    // A plain white-only fixture follows the look intensity.
                    white = on && m_settings.allowColor
                            ? (head.hasDimmer ? 1.0 : level) : 0.0;
                    wr = wg = wb = 0.0;
                }
                else
                {
                    // Only use the white LED for genuinely neutral colours.
                    // Saturated effect colours stay in RGB so the show is
                    // vivid and less blinding instead of washing out white.
                    const double maxc = qMax(r, qMax(g, b));
                    const double minc = qMin(r, qMin(g, b));
                    const double saturation = maxc > 0.001
                            ? (maxc - minc) / maxc : 0.0;
                    if (saturation < 0.28)
                    {
                        white = minc;
                        wr -= white;
                        wg -= white;
                        wb -= white;
                    }
                }
            }

            // Amber extraction for RGBAW fixtures.
            double amber = 0.0;
            if (head.amber.isEmpty() == false && head.white.isEmpty())
            {
                const double maxc = qMax(wr, qMax(wg, wb));
                const double minc = qMin(wr, qMin(wg, wb));
                if (maxc > minc && wr > wb && wg > wb && wg > 0.25)
                {
                    amber = qMin(wr, wg) * 0.35;
                    wr = qMax(0.0, wr - amber);
                    wg = qMax(0.0, wg - amber);
                }
            }

            const double cyan = 1.0 - r;
            const double magenta = 1.0 - g;
            const double yellow = 1.0 - b;

            putList(frame, profile, head.red, int(clamp01(wr) * 255.0));
            putList(frame, profile, head.green, int(clamp01(wg) * 255.0));
            putList(frame, profile, head.blue, int(clamp01(wb) * 255.0));
            putList(frame, profile, head.white, int(clamp01(white) * 255.0));
            putList(frame, profile, head.amber, int(clamp01(amber) * 255.0));
            putList(frame, profile, head.uv, 0);
            putList(frame, profile, head.cyan, int(clamp01(cyan) * 255.0));
            putList(frame, profile, head.magenta, int(clamp01(magenta) * 255.0));
            putList(frame, profile, head.yellow, int(clamp01(yellow) * 255.0));
        }

        // Colour wheels / colour macros. Fixtures with real RGB segments
        // must keep their macro wheel in the "off/no function" slot or it
        // would override the individual segment colours.
        foreach (quint32 channel, profile.colorWheel)
        {
            const QLCChannel *ch = profile.fixture->channel(channel);
            if (ch == NULL)
                continue;

            if (stageActive == false || headHasColor == true
                    || m_settings.allowColor == false)
            {
                put(frame, profile, channel,
                    colorWheelOffValue(ch, headHasColor == false
                                          && m_settings.allowColor == false));
                continue;
            }

            int bestValue = -1;
            int bestDistance = INT_MAX;
            int staticMin = -1;
            int staticMax = -1;
            QList<QLCCapability *> caps = ch->capabilities();
            foreach (QLCCapability *cap, caps)
            {
                const QColor capColor = colorFromCapability(ch, cap);
                if (capColor.isValid())
                {
                    const int dr = capColor.red() - fixtureColor.red();
                    const int dg = capColor.green() - fixtureColor.green();
                    const int db = capColor.blue() - fixtureColor.blue();
                    const int distance = dr * dr + dg * dg + db * db;
                    if (distance < bestDistance)
                    {
                        bestDistance = distance;
                        bestValue = cap->middle();
                    }
                }
                if (staticMin < 0 && cap->max() > cap->min()
                        && cap->preset() != QLCCapability::ColorMacro
                        && cap->preset() != QLCCapability::ColorWheelIndex)
                {
                    staticMin = cap->min();
                    staticMax = cap->max();
                }
            }

            if (bestValue < 0)
            {
                if (staticMin >= 0 && staticMax >= staticMin)
                {
                    int hue = fixtureColor.hue();
                    if (hue < 0)
                        hue = (info.bar * 37 + fi * 53) % 360;
                    bestValue = staticMin
                            + (hue * (staticMax - staticMin + 1)) / 360;
                }
                else
                {
                    bestValue = int(hashMix(hashString(m_song.id), quint32(info.sceneSlot + fi))
                                    % 96u);
                }
            }
            put(frame, profile, channel, bestValue);
        }

        // Effect / motor channels (e.g. derby motor). Keep automatic fixture
        // programs off and run only a slow motor rotation while the fixture
        // actually fits the current song section.
        foreach (quint32 channel, profile.motor)
        {
            const QLCChannel *ch = profile.fixture->channel(channel);
            if (ch == NULL)
                continue;
            put(frame, profile, channel,
                stageActive && maxLevel > 0.01
                    ? slowRotationValue(ch, maxLevel * (1.0 - calmness * 0.4))
                    : 0);
        }
        foreach (quint32 channel, profile.effectMode)
        {
            const QLCChannel *ch = profile.fixture->channel(channel);
            if (ch == NULL)
                continue;
            put(frame, profile, channel, 0);
        }

        // Coordinated stage movement. Fixtures move continuously through a
        // section; crossing a scene boundary blends briefly to the next
        // pattern instead of parking the heads. Calibrated moving heads aim
        // at real stage/room points; uncalibrated fixtures keep the original
        // raw pan/tilt percentages.
        if (m_settings.allowMovement)
        {
            const double configRange = (profile.config.movementRange / 100.0)
                    * (m_settings.movementRange / 100.0);
            const CalibratedMovingHead *calibrated = NULL;
            if (m_calibration.isValid()
                    && profile.pan.isEmpty() == false
                    && profile.tilt.isEmpty() == false)
            {
                calibrated = m_calibration.head(profile.fixture->id());
            }

            if (calibrated != NULL)
            {
                const int ord = calibratedOrdinal.value(profile.fixture->id(), 0);
                const int cnt = qMax(1, calibratedCount);
                StagePoint target;
                if (movementAnimate)
                {
                    target = calibratedTargetFor(info, beatPosNow,
                                                 movementPattern, calibratedRoute,
                                                 calmness, *calibrated,
                                                 ord, cnt, configRange);
                    if (hasPreviousRendition && position - info.sceneStart < 1.2)
                    {
                        const StagePoint previousTarget = calibratedTargetFor(
                                    previousInfo, beatPosNow,
                                    previousMovementPattern,
                                    previousCalibratedRoute, previousCalmness,
                                    *calibrated, ord, cnt, configRange);
                        const double blend = smoothStep(clamp01(
                                    (position - info.sceneStart) / 1.2));
                        target.x = lerp(previousTarget.x, target.x, blend);
                        target.y = lerp(previousTarget.y, target.y, blend);
                        target.z = lerp(previousTarget.z, target.z, blend);
                    }
                }
                else
                {
                    // Park on the stage centre instead of sending raw 50%
                    // pan/tilt, which is arbitrary on a calibrated fixture.
                    target = StagePoint(
                                m_calibration.stageWidth
                                    * (0.5 + 0.02 * ((ord % 3) - 1)),
                                m_calibration.stageDepth * 0.52, 0.0);
                }

                const QPair<double, double> previous =
                        m_lastStageAim.value(profile.fixture->id(),
                                             QPair<double, double>(-1.0, -1.0));
                double panValue = -1.0, tiltValue = -1.0;
                if (aimCalibratedHead(*calibrated, target,
                                      previous.first, previous.second,
                                      panValue, tiltValue))
                {
                    m_lastStageAim.insert(profile.fixture->id(),
                                          qMakePair(panValue, tiltValue));
                    const int panRaw = qBound(0, int(qRound(panValue * 256.0)), 65535);
                    const int tiltRaw = qBound(0, int(qRound(tiltValue * 256.0)), 65535);
                    if (profile.panFine.isEmpty() == false)
                    {
                        foreach (quint32 channel, profile.pan)
                            put(frame, profile, channel, panRaw >> 8);
                        foreach (quint32 channel, profile.panFine)
                            put(frame, profile, channel, panRaw & 0xFF);
                    }
                    else
                    {
                        const int pan8 = qBound(0, int(qRound(panValue)), 255);
                        foreach (quint32 channel, profile.pan)
                            put(frame, profile, channel, pan8);
                    }
                    if (profile.tiltFine.isEmpty() == false)
                    {
                        foreach (quint32 channel, profile.tilt)
                            put(frame, profile, channel, tiltRaw >> 8);
                        foreach (quint32 channel, profile.tiltFine)
                            put(frame, profile, channel, tiltRaw & 0xFF);
                    }
                    else
                    {
                        const int tilt8 = qBound(0, int(qRound(tiltValue)), 255);
                        foreach (quint32 channel, profile.tilt)
                            put(frame, profile, channel, tilt8);
                    }
                }
            }
            else
            {
                const double p = phase + fixturePhase;
                const double parkPan = 0.5 + 0.01 * ((fi % 3) - 1);
                const double parkTilt = 0.52;
                double pan = parkPan;
                double tilt = parkTilt;

                auto targetForPattern = [&](int pattern, double &tp, double &tt)
                {
                    switch (pattern)
                    {
                    case MoveCircle:
                        tp = 0.5 + 0.38 * std::cos(p + fi * 0.35);
                        tt = 0.5 + 0.30 * std::sin(p + fi * 0.35);
                        break;
                    case MoveFan:
                        tp = 0.5 + (fi - (fc - 1) / 2.0) * (0.58 / qMax(1, fc - 1))
                                + 0.10 * std::sin(p);
                        tt = 0.48 + 0.24 * std::sin(p * 0.9);
                        break;
                    case MoveFigure8:
                        tp = 0.5 + 0.38 * std::sin(p + fi * 0.22);
                        tt = 0.5 + 0.30 * std::sin(2.0 * p + fi * 0.32);
                        break;
                    case MoveBallyhoo:
                        tp = 0.5 + 0.38 * std::sin(p + (fi % 2) * M_PI);
                        tt = 0.5 + 0.30 * std::cos(p + (fi % 2) * M_PI);
                        break;
                    case MoveStatic:
                        tp = 0.5 + 0.06 * std::sin(p * 0.35);
                        tt = 0.54 + 0.04 * std::cos(p * 0.30);
                        break;
                    case MoveSweep:
                    default:
                        tp = 0.5 + 0.38 * std::sin(p + fi * 0.28);
                        tt = 0.52 + 0.16 * std::sin(p * 0.50 + fi * 0.20);
                        break;
                    }
                };

                if (movementAnimate)
                {
                    double targetPan = 0.5;
                    double targetTilt = 0.5;
                    targetForPattern(movementPattern, targetPan, targetTilt);
                    pan = 0.5 + (targetPan - 0.5) * configRange * sectionMovement;
                    tilt = 0.5 + (targetTilt - 0.5) * configRange * sectionMovement;

                    if (hasPreviousRendition && position - info.sceneStart < 1.2)
                    {
                        double previousPan = 0.5;
                        double previousTilt = 0.5;
                        targetForPattern(previousMovementPattern,
                                         previousPan, previousTilt);
                        previousPan = 0.5 + (previousPan - 0.5)
                                * configRange * previousSectionMovement;
                        previousTilt = 0.5 + (previousTilt - 0.5)
                                * configRange * previousSectionMovement;
                        const double blend = smoothStep(clamp01(
                                    (position - info.sceneStart) / 1.2));
                        pan = lerp(previousPan, pan, blend);
                        tilt = lerp(previousTilt, tilt, blend);
                    }
                }
                if (profile.config.invertPan)
                    pan = 1.0 - pan;
                if (profile.config.invertTilt)
                    tilt = 1.0 - tilt;

                const int pan16 = int(clamp01(pan) * 65535.0);
                const int tilt16 = int(clamp01(tilt) * 65535.0);
                foreach (quint32 channel, profile.pan)
                    put(frame, profile, channel, pan16 >> 8);
                foreach (quint32 channel, profile.panFine)
                    put(frame, profile, channel, pan16 & 0xFF);
                foreach (quint32 channel, profile.tilt)
                    put(frame, profile, channel, tilt16 >> 8);
                foreach (quint32 channel, profile.tiltFine)
                    put(frame, profile, channel, tilt16 & 0xFF);
            }
        }

        // Shutter / strobe. Combined shutter/strobe channels must be set
        // to their explicit "open" value when not strobing (e.g. Hero Spot
        // uses 251..255 for open, not 0, which is closed). Hardware strobe is
        // only used by the dedicated strobe scenes and only inside the hard
        // per-rendition strobe window.
        foreach (quint32 channel, profile.shutter)
        {
            const QLCChannel *ch = profile.fixture->channel(channel);
            if (ch == NULL)
                continue;
            put(frame, profile, channel, stageActive ? shutterOpenValue(ch)
                                                     : shutterCloseValue(ch));
        }

        const bool fixtureStrobe = strobeActive && stageActive
                && maxLevel > 0.01 && profile.strobe.isEmpty() == false;
        foreach (quint32 channel, profile.strobe)
        {
            const QLCChannel *ch = profile.fixture->channel(channel);
            if (ch == NULL)
                continue;
            if (fixtureStrobe)
                put(frame, profile, channel, strobeValueForHz(ch, strobeHz));
            else if (stageActive)
                put(frame, profile, channel, shutterOpenValue(ch));
            else
                put(frame, profile, channel, shutterCloseValue(ch));
        }

        // Dedicated white bar accents (e.g. Varytec Colors NerveStrobe HP):
        // switch the bar off, pulse it on the beat, or use its real hardware
        // strobe in drops/build-ups with variation and safety limits.
        if (profile.hasWhiteBar)
        {
            const WhiteBarLook wb = whiteBarLook(info, position, profile,
                                                 fixtureScale);
            if (wb.level <= 0.005)
            {
                putList(frame, profile, profile.whiteBarDimmer, 0);
                foreach (quint32 channel, profile.whiteBarStrobe)
                {
                    const QLCChannel *ch = profile.fixture->channel(channel);
                    if (ch != NULL)
                        put(frame, profile, channel, shutterCloseValue(ch));
                }
                putList(frame, profile, profile.whiteBarPulse, 0);
            }
            else
            {
                foreach (quint32 channel, profile.whiteBarDimmer)
                {
                    const QLCChannel *ch = profile.fixture->channel(channel);
                    if (ch != NULL)
                        put(frame, profile, channel,
                            dimmerValue(ch, wb.level));
                }
                foreach (quint32 channel, profile.whiteBarStrobe)
                {
                    const QLCChannel *ch = profile.fixture->channel(channel);
                    if (ch == NULL)
                        continue;
                    if (wb.strobe)
                        put(frame, profile, channel,
                            strobeValueForHz(ch, wb.strobeHz));
                    else
                        put(frame, profile, channel, shutterOpenValue(ch));
                }
                putList(frame, profile, profile.whiteBarPulse, 0);
            }
        }

        // Gobos: a dedicated scene feature (Gobo Spin) instead of an
        // always-on overlay. Only the first gobo wheel is used so two wheels
        // never overlap accidentally; rotation only runs in Gobo Spin.
        const bool wantGobo = stageActive && m_settings.allowGobo
                && (styleLikesGobo(info.style) || info.scene == SceneGoboSpin)
                && info.scene == SceneGoboSpin;
        int goboWheelIndex = 0;
        foreach (quint32 channel, profile.gobo)
        {
            const QLCChannel *ch = profile.fixture->channel(channel);
            if (ch == NULL)
                continue;
            const bool primaryWheel = (goboWheelIndex++ == 0);
            if (wantGobo == false || primaryWheel == false)
            {
                put(frame, profile, channel,
                    capabilityMatchingName(ch, QStringList() << "no gobo"
                                                             << "open"
                                                             << "no function", 0));
                continue;
            }

            const int goboSlot = info.sceneSlot / 2 + fi;
            QList<int> staticValues;
            foreach (QLCCapability *cap, ch->capabilities())
            {
                const QString capName = cap->name().toLower();
                if (capName.contains("open") || capName.contains("no gobo")
                        || capName.contains("rotation") || capName.contains("shake")
                        || capName.contains("jitter") || capName.contains("macro"))
                    continue;
                if (cap->preset() == QLCCapability::GoboShakeMacro)
                    continue;
                staticValues << cap->middle();
            }
            if (staticValues.isEmpty() == false)
            {
                int value = staticValues.at(int(quint32(goboSlot) % quint32(staticValues.size())));
                put(frame, profile, channel, value);
            }
            else
            {
                put(frame, profile, channel, int(hashMix(hashString(m_song.id),
                                                          quint32(goboSlot + fi)) % 64u));
            }
        }
        foreach (quint32 channel, profile.goboRotation)
        {
            const QLCChannel *ch = profile.fixture->channel(channel);
            if (ch == NULL)
                continue;
            put(frame, profile, channel, goboRotationValue(ch, wantGobo));
        }

        // Prism: its own scene feature (Prism Rush), not a permanent
        // overlay on top of other scenes.
        const bool wantPrism = stageActive && m_settings.allowPrism
                && (styleLikesPrism(info.style) || info.scene == ScenePrismRush)
                && info.scene == ScenePrismRush;
        foreach (quint32 channel, profile.prism)
        {
            const QLCChannel *ch = profile.fixture->channel(channel);
            if (ch == NULL)
                continue;
            int value = 0;
            if (wantPrism)
            {
                value = capabilityValueFor(ch, QLCCapability::PrismEffectOn, 200);
            }
            else
            {
                value = capabilityValueFor(ch, QLCCapability::PrismEffectOff, 0);
            }
            put(frame, profile, channel, value);
        }
        foreach (quint32 channel, profile.prismRotation)
        {
            const int speed = wantPrism
                    ? int(clamp01(0.16 + (1.0 - calmness) * 0.16
                                  + info.drop * 0.10) * 255.0)
                    : 0;
            put(frame, profile, channel, speed);
        }

        // Beam / zoom accents. Slow changes only; parked/dark fixtures keep
        // their beam controls neutral.
        if (m_settings.allowBeam)
        {
            const double zoomTarget = info.section == SectionBuild
                    ? 0.15 + 0.35 * (1.0 - buildStrength(m_song, position))
                    : info.section == SectionDrop ? 0.72
                    : info.section == SectionIntro || info.section == SectionOutro ? 0.32
                    : 0.52 + 0.08 * std::sin(position * 0.12 + fi);
            foreach (quint32 channel, profile.beamZoom)
            {
                const QLCChannel *ch = profile.fixture->channel(channel);
                if (ch == NULL)
                    continue;
                if (stageActive == false)
                {
                    put(frame, profile, channel, 0);
                    continue;
                }
                int value = int(clamp01(zoomTarget) * 255.0);
                foreach (QLCCapability *cap, ch->capabilities())
                {
                    if (cap->preset() == QLCCapability::BigToSmall)
                    {
                        value = int(lerp(cap->max(), cap->min(), zoomTarget));
                        break;
                    }
                    if (cap->preset() == QLCCapability::SmallToBig)
                    {
                        value = int(lerp(cap->min(), cap->max(), zoomTarget));
                        break;
                    }
                }
                put(frame, profile, channel, value);
            }
            foreach (quint32 channel, profile.beamFocus)
            {
                const QLCChannel *ch = profile.fixture->channel(channel);
                if (ch == NULL)
                    continue;
                if (stageActive == false)
                {
                    put(frame, profile, channel, 0);
                    continue;
                }
                int value = int(clamp01(0.5 + 0.10 * std::sin(position * 0.10 + fi)) * 255.0);
                foreach (QLCCapability *cap, ch->capabilities())
                {
                    if (cap->preset() == QLCCapability::NearToFar
                            || cap->preset() == QLCCapability::SmallToBig)
                    {
                        value = int(lerp(cap->min(), cap->max(), 0.5));
                        break;
                    }
                }
                put(frame, profile, channel, value);
            }
        }

        // Smoke / haze. All fog and haze fixtures share one hard per-song
        // budget whose cues are built from drops and section starts.
        if (profile.isSmoke || profile.isHazer)
        {
            const int smokeValue = int(clamp01(fogLevel) * 230.0);
            foreach (quint32 channel, profile.smoke)
            {
                const QLCChannel *ch = profile.fixture->channel(channel);
                if (ch == NULL)
                    continue;
                int value = smokeValue;
                // Fan channels should run whenever fog is actually emitted.
                if (ch->name().toLower().contains("fan"))
                    value = fogLevel > 0.02 ? qMax(120, smokeValue) : 0;
                put(frame, profile, channel, value);
            }
        }
    }

    info.outputChannels = frame.size();
    if (infoPtr != NULL)
        *infoPtr = info;

    return frame;
}

QList<ChannelInfo> LiveMusicEngine::channelInfos(quint32 fixtureId) const
{
    QList<ChannelInfo> infos;
    if (m_doc == NULL)
        return infos;
    Fixture *fixture = m_doc->fixture(fixtureId);
    if (fixture == NULL)
        return infos;

    for (quint32 i = 0; i < fixture->channels(); i++)
    {
        const QLCChannel *channel = fixture->channel(i);
        if (channel == NULL)
            continue;
        ChannelInfo info;
        info.index = i;
        info.group = channel->group();
        info.preset = channel->preset();
        info.colour = channel->colour();
        info.controlByte = channel->controlByte();
        info.name = channel->name();
        infos.append(info);
    }
    return infos;
}

QMap<QString, QList<quint32> > LiveMusicEngine::defaultRoles(quint32 fixtureId) const
{
    QMap<QString, QList<quint32> > roles;
    if (m_doc == NULL)
        return roles;
    Fixture *fixture = m_doc->fixture(fixtureId);
    if (fixture == NULL)
        return roles;

    Profile profile;
    profile.fixture = fixture;
    profile.isSmoke = fixture->type() == QLCFixtureDef::Smoke;
    profile.isHazer = fixture->type() == QLCFixtureDef::Hazer;

    int headCount = fixture->heads();
    if (headCount <= 0)
        headCount = 1;
    for (int h = 0; h < headCount; h++)
    {
        ProfileHead head;
        head.index = h;
        profile.heads.append(head);
    }

    QLCFixtureMode *mode = fixture->fixtureMode();
    for (quint32 i = 0; i < fixture->channels(); i++)
    {
        int headIndex = mode != NULL ? mode->headForChannel(i) : -1;
        classifyChannel(profile, headIndex, i);
    }

    QList<quint32> intensity = profile.dimmer + profile.dimmerFine + profile.lamp
            + profile.whiteBarDimmer;
    QList<quint32> color = profile.colorWheel;
    QList<quint32> lamp;
    foreach (const ProfileHead &head, profile.heads)
    {
        intensity += head.dimmer + head.dimmerFine;
        lamp += head.lamp;
        color += head.red + head.green + head.blue
               + head.cyan + head.magenta + head.yellow
               + head.white + head.amber + head.uv;
    }
    roles.insert("intensity", intensity + lamp);
    roles.insert("color", color);
    roles.insert("movement", profile.pan + profile.panFine + profile.tilt + profile.tiltFine);
    roles.insert("gobo", profile.gobo + profile.goboRotation);
    roles.insert("prism", profile.prism + profile.prismRotation);
    roles.insert("shutter", profile.shutter + profile.strobe
                 + profile.whiteBarStrobe + profile.whiteBarPulse);
    roles.insert("beam", profile.beamZoom + profile.beamFocus);
    roles.insert("effect", profile.motor + profile.effectMode);
    roles.insert("smoke", profile.smoke);
    return roles;
}

QColor LiveMusicEngine::colorFromCapability(const QLCChannel *channel,
                                            const QLCCapability *capability)
{
    if (capability == NULL)
        return QColor();

    const QVariantList resources = capability->resources();
    if (resources.isEmpty() == false)
    {
        const QString str = resources.first().toString().trimmed();
        QColor color(str);
        if (color.isValid())
            return color;
        if (str.startsWith("#") == false)
        {
            color = QColor("#" + str);
            if (color.isValid())
                return color;
        }
    }

    if (channel != NULL && channel->colour() != QLCChannel::NoColour)
    {
        switch (channel->colour())
        {
        case QLCChannel::Red: return QColor(Qt::red);
        case QLCChannel::Green: return QColor(Qt::green);
        case QLCChannel::Blue: return QColor(Qt::blue);
        case QLCChannel::Cyan: return QColor(Qt::cyan);
        case QLCChannel::Magenta: return QColor(Qt::magenta);
        case QLCChannel::Yellow: return QColor(Qt::yellow);
        case QLCChannel::White: return QColor(Qt::white);
        case QLCChannel::Amber: return QColor(255, 160, 0);
        case QLCChannel::UV: return QColor(120, 0, 255);
        default: break;
        }
    }

    const QString name = capability->name().toLower();

    // Combined colours such as "Red + Green" or "Blue/White": average the
    // named components instead of only matching the first keyword.
    if (name.contains("+") || name.contains("/") || name.contains("&")
            || name.contains(" and "))
    {
        struct NamedColor { const char *needle; QColor color; };
        const NamedColor colors[] = {
            { "white", QColor(Qt::white) }, { "warm white", QColor(255, 220, 180) },
            { "red", QColor(Qt::red) }, { "green", QColor(Qt::green) },
            { "blue", QColor(Qt::blue) }, { "cyan", QColor(Qt::cyan) },
            { "magenta", QColor(Qt::magenta) }, { "yellow", QColor(Qt::yellow) },
            { "orange", QColor(255, 140, 0) }, { "pink", QColor(255, 105, 180) },
            { "purple", QColor(150, 0, 255) }, { "violet", QColor(150, 0, 255) },
            { "amber", QColor(255, 160, 0) }
        };
        int r = 0, g = 0, b = 0, count = 0;
        for (size_t i = 0; i < sizeof(colors) / sizeof(colors[0]); i++)
        {
            if (name.contains(colors[i].needle))
            {
                r += colors[i].color.red();
                g += colors[i].color.green();
                b += colors[i].color.blue();
                count++;
            }
        }
        if (count > 0)
            return QColor(r / count, g / count, b / count);
    }

    if (name.contains("white") || name.contains("open")) return QColor(Qt::white);
    if (name.contains("red")) return QColor(Qt::red);
    if (name.contains("green")) return QColor(Qt::green);
    if (name.contains("blue")) return QColor(Qt::blue);
    if (name.contains("cyan")) return QColor(Qt::cyan);
    if (name.contains("magenta")) return QColor(Qt::magenta);
    if (name.contains("yellow")) return QColor(Qt::yellow);
    if (name.contains("orange")) return QColor(255, 140, 0);
    if (name.contains("pink")) return QColor(255, 105, 180);
    if (name.contains("purple") || name.contains("violet")) return QColor(150, 0, 255);
    if (name.contains("amber")) return QColor(255, 160, 0);

    return QColor();
}

} // namespace LiveMusic
