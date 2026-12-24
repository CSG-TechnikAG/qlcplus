/*
  Q Light Controller Plus
  mmrender.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmrender.h"

#include <algorithm>
#include <cmath>

#include "fixture.h"
#include "qlccapability.h"
#include "qlcchannel.h"

namespace MusicMode
{

/*****************************************************************************
 * DMX helpers (shared semantics with the Classic engine)
 *****************************************************************************/

namespace
{

QList<double> angleToDmxValues(double angle, double k, double t)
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
        bool dup = false;
        for (double v : out)
            if (qAbs(v - value) < 1e-4)
                dup = true;
        if (dup == false)
            out.append(value);
    }
    std::sort(out.begin(), out.end());
    return out;
}

/** Calibrated aiming (Stage Geometry pan/tilt models), world metres. */
bool aimCalibrated(double hx, double hy, double hz, double panK, double panT, double tiltK, double tiltT,
                   double tx, double ty, double tz, double prevPan, double prevTilt,
                   double &panValue, double &tiltValue)
{
    if (qAbs(panK) < 1e-12 || qAbs(tiltK) < 1e-12)
        return false;
    const double r = std::sqrt((tx - hx) * (tx - hx) + (ty - hy) * (ty - hy));
    const double pan = std::atan2(ty - hy, tx - hx);
    const double tilt = std::atan2(r, hz - tz);
    const QPair<double, double> branches[2] = {
        QPair<double, double>(pan, tilt), QPair<double, double>(pan + M_PI, -tilt) };
    double bestCost = 1e30;
    for (int b = 0; b < 2; b++)
    {
        const QList<double> pans = angleToDmxValues(branches[b].first, panK, panT);
        const QList<double> tilts = angleToDmxValues(branches[b].second, tiltK, tiltT);
        for (double pv : pans)
        {
            for (double tv : tilts)
            {
                // the way the head has to turn, in degrees; both axes turn at the same time
                const bool known = prevPan >= 0.0 && prevTilt >= 0.0;
                const double dp = qAbs(pv - (known ? prevPan : 127.5)) * qAbs(panK);
                const double dt = qAbs(tv - (known ? prevTilt : 127.5)) * qAbs(tiltK);
                const double cost = qMax(dp, dt) + 0.2 * (dp + dt);
                if (cost < bestCost)
                {
                    bestCost = cost;
                    panValue = pv;
                    tiltValue = tv;
                }
            }
        }
    }
    return bestCost < 1e29;
}

int shutterOpenValue(const QLCChannel *ch)
{
    if (ch == NULL)
        return 0;
    for (QLCCapability *cap : ch->capabilities())
        if (cap->preset() == QLCCapability::ShutterOpen)
            return cap->min();
    const QStringList needles = QStringList() << "open" << "no function" << "no strobe"
                                              << "off" << "on" << "no";
    for (const QString &needle : needles)
    {
        for (QLCCapability *cap : ch->capabilities())
        {
            const QString n = cap->name().trimmed().toLower();
            if (n == needle || n.startsWith(needle + " ") || n.contains(needle))
            {
                if (needle == "off" && n.contains("blackout"))
                    continue;
                return cap->min();
            }
        }
    }
    return 0;
}

int dimmerValue(const QLCChannel *ch, double level)
{
    level = clamp01(level);
    if (ch == NULL)
        return int(std::lround(level * 255.0));
    for (QLCCapability *cap : ch->capabilities())
    {
        const QString n = cap->name().toLower();
        if (n.contains("dimmer") || n.contains("intensity") || n.contains("brightness")
                || cap->preset() == QLCCapability::LampOn)
            return int(std::lround(lerp(cap->min(), cap->max(), level)));
    }
    const QList<QLCCapability *> caps = ch->capabilities();
    if (caps.isEmpty() == false && caps.first()->max() - caps.first()->min() >= 100)
        return int(std::lround(lerp(caps.first()->min(), caps.first()->max(), level)));
    return int(std::lround(level * 255.0));
}

int lampOnValue(const QLCChannel *ch)
{
    if (ch == NULL)
        return 255;
    for (QLCCapability *cap : ch->capabilities())
        if (cap->preset() == QLCCapability::LampOn)
            return cap->middle();
    return 255;
}

/** \a speed 0 = stop .. 1 = as fast as it gets; negative: the other way round. */
int goboRotationValue(const QLCChannel *ch, double speed)
{
    if (ch == NULL)
        return 0;
    if (qAbs(speed) > 0.001)
    {
        const double v = clamp01(qAbs(speed));
        for (QLCCapability *cap : ch->capabilities())
        {
            if (speed > 0.0)
                break;
            const QString n = cap->name().toLower();
            const bool counter = n.contains("counter");
            if (cap->preset() == QLCCapability::RotationCounterClockwiseSlowToFast || (counter && n.contains("slow to fast")))
                return int(lerp(cap->min(), cap->max(), v));
            if (cap->preset() == QLCCapability::RotationCounterClockwiseFastToSlow || (counter && n.contains("fast to slow")))
                return int(lerp(cap->max(), cap->min(), v));
        }
        for (QLCCapability *cap : ch->capabilities())
        {
            const QString n = cap->name().toLower();
            if (cap->preset() == QLCCapability::RotationClockwiseSlowToFast
                    || (n.contains("clockwise") && n.contains("counter") == false && n.contains("slow to fast")))
                return int(lerp(cap->min(), cap->max(), v));
            if (cap->preset() == QLCCapability::RotationClockwiseFastToSlow
                    || (n.contains("clockwise") && n.contains("counter") == false && n.contains("fast to slow")))
                return int(lerp(cap->max(), cap->min(), v));
            if ((n.contains("rotat") || n.contains("spin")) && n.contains("stop") == false
                    && cap->preset() != QLCCapability::RotationStop)
                return int(lerp(cap->min(), cap->max(), v));
        }
    }
    for (QLCCapability *cap : ch->capabilities())
    {
        const QString n = cap->name().toLower();
        if (cap->preset() == QLCCapability::RotationStop || n.contains("stop") || n.contains("no rotation"))
            return cap->middle();
    }
    return 0;
}

int presetZoomValue(const QLCChannel *ch, double zoom)
{
    if (ch == NULL)
        return int(zoom * 255.0);
    if (ch->preset() == QLCChannel::BeamZoomBigSmall)
        return int(std::lround((1.0 - zoom) * 255.0));
    return int(std::lround(zoom * 255.0));
}

void put(DmxFrame &frame, const RigFixture &rf, quint32 ch, int value)
{
    if (rf.mayUse(ch) == false)
        return;
    frame[qMakePair(rf.id, ch)] = uchar(qBound(0, value, 255));
}

void put16(DmxFrame &frame, const RigFixture &rf, const QList<quint32> &coarse,
           const QList<quint32> &fine, double value)
{
    value = qBound(0.0, value, 255.0);
    const int c = int(std::floor(value));
    const int f = int(std::lround((value - c) * 255.0));
    for (quint32 ch : coarse)
        put(frame, rf, ch, c);
    for (quint32 ch : fine)
        put(frame, rf, ch, f);
}

struct ChannelMix
{
    ChannelMix() : r(0), g(0), b(0), w(0), a(0), uv(0) { }
    double r, g, b, w, a, uv;
};

/** Palette colour -> emitter channels (RGB / W / A / UV), 0..1. */
ChannelMix mixColor(const LightColor &c, const RigHead &h, bool fixtureHasWhite, bool fixtureHasAmber,
                    bool fixtureHasUv)
{
    ChannelMix m;
    if (c.uv)
    {
        if (fixtureHasUv)
        {
            m.uv = 1.0;
            m.b = 0.25;
            m.r = 0.08;
        }
        else
        {
            m.r = 0.35; // UV slot rendered as deep violet (24.3)
            m.b = 1.0;
        }
        return m;
    }
    const QColor q = c.toRgb();
    m.r = q.redF();
    m.g = q.greenF();
    m.b = q.blueF();
    const bool hasW = fixtureHasWhite && h.white.isEmpty() == false;
    const bool hasA = fixtureHasAmber && h.amber.isEmpty() == false;
    if (c.isWhite())
    {
        if (hasW)
        {
            m.w = 1.0;
            const double warmth = clamp01((5000.0 - c.cct) / 2500.0);
            const double cool = clamp01((c.cct - 5600.0) / 3000.0);
            m.r = hasA ? 0.0 : 0.35 * warmth;
            m.g = hasA ? 0.0 : 0.12 * warmth;
            m.b = 0.35 * cool;
            m.a = hasA ? 0.8 * warmth : 0.0;
        }
        else if (hasA)
        {
            const double warmth = clamp01((5000.0 - c.cct) / 2500.0);
            m.a = 0.7 * warmth;
        }
        return m;
    }
    if (hasW)
    {
        const double w = qMin(m.r, qMin(m.g, m.b));
        m.w = w;
        m.r -= w;
        m.g -= w;
        m.b -= w;
    }
    if (hasA)
    {
        const double hue = c.hue;
        if (hue >= 15.0 && hue <= 55.0)
        {
            const double a = qMin(m.r, m.g) * 0.8;
            m.a = a;
            m.g = qMax(0.0, m.g - a * 0.5);
        }
    }
    return m;
}

} // namespace

/** How closely a head follows its target (1/s). */
static const double kFollowGain = 8.0;

/*****************************************************************************
 * Renderer
 *****************************************************************************/

Renderer::Renderer()
{
    reset();
}

void Renderer::reset()
{
    m_from = ShowPlan();
    m_last = ShowPlan();
    m_hasLast = false;
    m_blendStartMs = 0;
    m_blendSec = 0;
    m_fromFrozen = false;
    m_lastHeads.clear();
    m_fromHeads.clear();
    m_fromTargets.clear();
    m_accents.clear();
    m_kicks.clear();
    m_snares.clear();
    m_hats.clear();
    m_stutterAnchor = 0;
    m_stutterOn = false;
    m_darkSinceMs = -1;
    m_lastMs = 0;
    m_lastCycleRate = 0;
    m_travel.clear();
    m_testSinceMs = -1;
    m_hop = HopNone;
    m_hopLight = 1.0;
    m_hopDirect = false;
    m_moveKey.clear();
    m_otherLight = 0.0;
    m_globalFlashes.clear();
    m_suppressed = 0;
    m_state.clear();
    m_outputs.clear();
}

int Renderer::flashesLastSecond(qint64 nowMs) const
{
    int n = 0;
    for (qint64 t : m_globalFlashes)
        if (nowMs - t <= 1000)
            n++;
    return n;
}

/** Looks without music: the picture stands still and nothing follows a beat. */
static bool halted(int look)
{
    return look == LookStopped || look == LookPaused;
}

double Renderer::beatsSince(double startBeat, qint64 startMs, const MusicalState &s) const
{
    if (s.hasClock)
        return s.beat - startBeat;
    return (s.nowMs - startMs) / 1000.0 / qMax(0.05, s.beatSec);
}

double Renderer::emitterU(const Emitter &e, const Rig &rig, bool reverse) const
{
    const double u = rig.layoutLevel() == LayoutL0 ? e.order : 0.5 + 0.5 * e.xn;
    return reverse ? 1.0 - u : u;
}

bool Renderer::alternationMatch(int alt, int index, const Emitter &e, int head, const Rig &rig) const
{
    switch (alt)
    {
    case AltLeftRight:
    {
        int side = e.side;
        if (rig.layoutLevel() == LayoutL0)
            side = e.order < 0.45 ? -1 : (e.order > 0.55 ? 1 : 0);
        if (side == 0)
            return true;
        return (index % 2 == 0) == (side < 0);
    }
    case AltOddEven:
    {
        const int parity = rig.layoutLevel() == LayoutL0 ? (int(std::lround(e.order * 16)) + head) & 1
                                                       : e.rank & 1;
        return (index & 1) == parity;
    }
    case AltSequential:
    case AltRandomNr:
    {
        const int groups = qBound(2, e.count, 4);
        int g = qBound(0, int(std::floor(e.u * groups)), groups - 1);
        int sel = index % groups;
        if (alt == AltRandomNr)
            sel = int(hashMix(quint32(index / groups), 77) % groups + index) % groups;
        return g == sel;
    }
    default:
        return true;
    }
}

double Renderer::pulseEnvelope(const ShowPlan &p, const RoleCard &c, const Emitter &e, int head,
                               const MusicalState &s, const Rig &rig) const
{
    double delay = 0.0;
    if (c.alternation == AltCenterOut)
        delay = qAbs(e.xn) * 0.5;
    const double glow = p.afterglowMul;
    if (c.pulseOn == EvBeat)
    {
        const double div = qMax(0.25, c.pulseDiv);
        for (int k = 0; k < 8; k++)
        {
            const double idx = std::floor(s.beat / div) - k;
            if (alternationMatch(c.alternation, int(idx), e, head, rig) == false)
                continue;
            const double since = s.beat - idx * div - delay;
            if (since < 0)
                continue;
            return envelopeValue(c.pulseEnv, since / glow, s.beatSec);
        }
        return 0.0;
    }
    const QList<double> *list = &m_kicks;
    if (c.pulseOn == EvSnare)
    {
        list = &m_snares;
        if (m_snares.isEmpty() || s.beat - m_snares.last() > 4.0)
        {
            // no snare in the analysis: answer on beats 2 and 4
            const int since = s.beatInBar % 2 == 0 ? 0 : 1;
            return envelopeValue(c.pulseEnv, (since + s.beatPhase) / glow, s.beatSec);
        }
    }
    else if (c.pulseOn == EvHat) list = &m_hats;
    for (int i = list->size() - 1; i >= 0 && i >= list->size() - 8; i--)
    {
        const double t = list->at(i);
        const int idx = int(std::floor(t + 0.5));
        if (alternationMatch(c.alternation, idx, e, head, rig) == false)
            continue;
        const double since = s.beat - t - delay;
        if (since < 0)
            continue;
        if (since > 8.0)
            break;
        return envelopeValue(c.pulseEnv, since / glow, s.beatSec);
    }
    return 0.0;
}

double Renderer::pixelValue(const ShowPlan &p, const RoleCard &c, double u, int count, int head, quint32 key,
                            const MusicalState &s) const
{
    double t = s.beat;
    if (p.stutter && m_stutterOn)
        t = m_stutterAnchor + std::fmod(qMax(0.0, t - m_stutterAnchor), qMax(0.125, p.stutterBeats));
    // one step per emitter: never a step that hits no light
    const int n = qBound(2, count, 8);
    const double base = 0.25;   // the rest of the row stays visible
    switch (c.pixel)
    {
    case PixBreath:
        return 0.6 + 0.4 * std::sin(2.0 * M_PI * t / qMax(1.0, c.pixelBeats));
    case PixChase:
    case PixComet:
    case PixBounce:
    {
        const double step = qMax(0.0625, c.pixelBeats);
        double pos = 0;
        if (c.pulseOn >= 0 && c.pulseDepth > 0.9)
            pos = frac((std::floor(m_kicks.isEmpty() ? t : m_kicks.last()) + 0.5) / n); // step on kicks (tunnel)
        else if (c.pixel == PixBounce)
        {
            const double ph = frac(t / (step * n * 2.0)) * 2.0;
            pos = ph <= 1.0 ? ph : 2.0 - ph;
        }
        else
            pos = frac((std::floor(t / step) + 0.5) / n);
        double d = frac(u - pos + 1.0);
        if (c.pixel == PixComet)
        {
            d = frac(pos - u + 1.0);
            return qMax(base, d < 0.6 ? std::exp(-d * n * 0.6) : 0.0);
        }
        d = qMin(d, 1.0 - d);
        return qMax(base, 1.0 - d * n);
    }
    case PixWave:
        return 0.6 + 0.4 * std::sin(2.0 * M_PI * (u - t / qMax(0.25, c.pixelBeats)));
    case PixCenterOut:
    case PixOutCenter:
    {
        const double r = qAbs(u - 0.5) * 2.0;
        double ph = frac(t / qMax(0.25, c.pixelBeats));
        if (c.pixel == PixOutCenter)
            ph = 1.0 - ph;
        return qMax(base, 1.0 - qAbs(r - ph) * 3.0);
    }
    case PixSparkle:
    {
        const quint32 h = hashMix(hashMix(key, quint32(head)), quint32(std::floor(t * 4.0)));
        return hashUnit(h) < qMax(0.05, c.pixelParam) ? 1.0 : 0.15;
    }
    case PixVuMeter:
        return u <= s.energyFast ? 1.0 : 0.05;
    case PixFillProgress:
        return u <= c.pixelParam + 1e-3 ? 1.0 : base;
    case PixAlternate:
        return ((head + int(std::floor(t))) % 2 == 0) ? 1.0 : 0.1;
    default:
        return 1.0;
    }
}

double Renderer::fieldValue(const ShowPlan &p, const RoleCard &c, const Emitter &e, const MusicalState &s,
                            const Rig &rig) const
{
    const double t = s.beat;
    const double beats = qMax(0.25, c.fieldBeats);
    double ph = frac(t / beats);
    if (p.reverse)
        ph = 1.0 - ph;
    switch (c.field)
    {
    case FieldPlaneWave:
    {
        const double x = emitterU(e, rig, false);
        double d = frac(x - ph + 1.0);
        d = qMin(d, 1.0 - d);
        return qMax(0.0, 1.0 - d / 0.3);
    }
    case FieldRadialWaveOut:
    case FieldRadialWaveIn:
    {
        const double r = clamp01(e.radiusDj / qMax(0.5, rig.extent()));
        const double target = c.field == FieldRadialWaveOut ? ph : 1.0 - ph;
        return qMax(0.0, 1.0 - qAbs(r - target) / 0.25);
    }
    case FieldRotarySweep:
    {
        const double a = frac(e.azimuth / (2.0 * M_PI) + 0.5);
        double d = frac(a - ph + 1.0);
        d = qMin(d, 1.0 - d);
        return qMax(0.0, 1.0 - d / 0.15);
    }
    case FieldHeightRise:
    {
        const double level = p.heightRise >= 0 ? p.heightRise : 0.5 + 0.5 * std::sin(2.0 * M_PI * ph);
        return e.zn <= level + 0.1 ? 1.0 : 0.15;
    }
    case FieldNoise:
    {
        const double w = 2.0 * M_PI * t / beats;
        return clamp01(0.5 + 0.5 * std::sin(e.pos.x * 1.3 + w) * std::cos(e.pos.y * 0.9 + 0.7 * w));
    }
    case FieldZoneHighlight:
    {
        const double d = (e.pos - rig.djPoint()).planar();
        return clamp01(1.0 - d / 3.0);
    }
    default:
        return 1.0;
    }
}

LightColor Renderer::slotColor(const ShowPlan &p, const RoleCard &c, const Emitter &e, double u, int head,
                               const MusicalState &s) const
{
    LightColor col;
    if (c.fixedColor)
        col = c.color;
    else if (c.white)
        col = LightColor::white(c.cct);
    else
    {
        const LightColor a = p.palette.slot(c.slot, p.rainbowStep);
        const LightColor b = c.slot2 >= 0 ? p.palette.slot(c.slot2, p.rainbowStep) : a;
        col = a;
        if (c.slot2 >= 0)
        {
            switch (c.split)
            {
            case SplitSide:
                col = e.side < 0 ? a : (e.side > 0 ? b : LightColor::mix(a, b, 0.5));
                break;
            case SplitAlternate:
                col = ((e.checker + head) & 1) ? b : a;
                break;
            case SplitFrontBack:
                col = LightColor::mix(a, b, e.yn);
                break;
            default:
                break;
            }
            if (c.pixel == PixGradientRoll)
                col = LightColor::mix(a, b, 0.5 + 0.5 * std::sin(2.0 * M_PI * (u - s.beat / qMax(1.0, c.pixelBeats))));
            else if (c.pixel == PixSplitColor)
                col = ((u < 0.5) != ((s.phraseIndex & 1) == 1)) ? a : b;
            else if (c.field == FieldGradient)
                col = LightColor::mix(a, b, u);
        }
        col.sat = clamp01(col.sat * c.satMul);
    }
    if (p.underwater > 0.05 && col.isWhite() == false)
        col.sat = clamp01(col.sat * (1.0 - 0.5 * p.underwater));
    return col;
}

double Renderer::spatialMask(const ShowPlan &p, int role, const Emitter &e, const Rig &rig) const
{
    if (rig.layoutLevel() == LayoutL0 || role == RoleAmbient || role == RoleAtmos)
        return 1.0;
    // the space shapes the picture, but it never switches fixtures off
    const double floor = role == RoleStrobe ? 0.0 : 0.5;
    double m = 1.0;
    if (p.extentMeters > 0)
        m *= 1.0 - smooth01((e.radiusDj - p.extentMeters) / 1.0);
    if (p.radialIn >= 0 && role != RoleStrobe)
    {
        const double r01 = clamp01(e.radiusDj / qMax(0.5, rig.extent()));
        const double threshold = 1.0 - 0.85 * p.radialIn;
        m *= 1.0 - smooth01((r01 - threshold) / 0.15);
    }
    if (p.heightRise >= 0 && (role == RolePixel || role == RoleBack || role == RoleWash))
        m *= e.zn <= p.heightRise + 0.15 ? 1.0 : 0.6;
    return floor + (1.0 - floor) * m;
}

void Renderer::applyPixelShow(const ShowPlan &p, const RoleCard &c, const Emitter &e, EmitterOut &out) const
{
    PixelPlace place(e.fx, e.cells);
    place.y = e.fy;
    place.line = e.line;
    place.lines = e.lines;
    auto picture = [&](const PixelCard &card)
    {
        const PixelLight light = pixelShow(card, place, m_music);
        EmitterOut o;
        o.intensity = lerp(1.0, light.level, card.depth);
        o.color = out.color;
        if (c.white || c.fixedColor)
            return o;
        const LightColor a = p.palette.slot(card.slotA, p.rainbowStep);
        LightColor b = p.palette.slot(card.slotB, p.rainbowStep);
        // palettes with a single colour play with white instead
        if (a.isWhite() == b.isWhite() && qAbs(hueDelta(a.hue, b.hue)) < 12.0)
            b = p.palette.slot(card.slotC == SlotP3 ? int(SlotAcc) : card.slotC, p.rainbowStep);
        if (light.hue >= 0.0)
            o.color = LightColor(light.hue, 1.0);
        else if (light.colour <= 1.0)
            o.color = LightColor::mix(a, b, light.colour);
        else
            o.color = LightColor::mix(b, p.palette.slot(card.slotC, p.rainbowStep), light.colour - 1.0);
        o.color.sat = clamp01(o.color.sat * c.satMul * (1.0 - 0.5 * p.underwater));
        if (light.white * p.pixelWhite > 0.01)
            o.color = LightColor::mix(o.color, LightColor::white(6500), light.white * p.pixelWhite);
        return o;
    };
    const bool panel = e.panel && p.panelShow.type != ShowNone;
    const PixelCard &from = panel ? p.panelFrom : p.pixelFrom;
    const double blend = panel ? p.panelBlend : p.pixelBlend;
    EmitterOut now = picture(panel ? p.panelShow : p.pixelShow);
    if (blend < 0.999 && from.type != ShowNone)
    {
        const EmitterOut before = picture(from);
        now.intensity = lerp(before.intensity, now.intensity, blend);
        now.color = LightColor::mix(before.color, now.color, blend);
    }
    out.picture = now.intensity;
    out.color = now.color;
}

double Renderer::hookLevel(const ShowPlan &p, const MusicalState &s, int lamp, int count) const
{
    if (s.hookSince > 8.0 || count < 1)
        return 0.0;
    // many lamps: a pair on both sides plays every note, few lamps: one of them
    const bool pairs = count >= 6;
    const int places = pairs ? (count + 1) / 2 : count;
    const int own = pairs ? qMin(lamp, count - 1 - lamp) : lamp;
    const int hit = qBound(0, int(s.hookPlace * places), places - 1);
    if (own != hit)
        return 0.0;
    const double ring = p.hook.vocals ? qMax(0.9, 1.3 * s.hookLength) : qMax(0.45, 1.1 * s.hookLength);
    return (0.6 + 0.4 * s.hookStrength) * std::exp(-s.hookSince / ring);
}

/** Which picture, how fast it turns, and the focus that belongs to the way the
 *  beam has to go right now. */
void Renderer::renderGobos(const ShowPlan &plan, const MusicalState &s, const RigFixture &rf, const Rig &rig, double light,
                           double dt, FixtureState &st, DmxFrame &frame)
{
    Fixture *fx = rf.fixture;
    const bool test = plan.focusTest.on && plan.focusTest.fixture == rf.id;
    const MoveCard &mv = plan.move;
    const bool open = plan.houseLights || (test == false && (mv.gobo == GoboOpen || plan.focusTest.on));
    const bool rotating = open == false && (test ? plan.focusTest.wheel == 2 : mv.gobo == GoboRotating || mv.goboRotate);
    int wheel = 1;
    if (rf.gobo1.isEmpty() == false || rf.gobo2.isEmpty() == false)
    {
        int g1 = rf.gobo1Open, g2 = rf.gobo2Open;
        if (open == false)
        {
            const bool second = rotating && rf.gobo2Slots.isEmpty() == false;
            const QList<GoboSlot> &pool = second ? rf.gobo2Slots : rf.gobo1Slots;
            // pictures that suit the place and the song, then the place, then any
            QList<int> matches;
            for (int pass = 0; pass < 3 && matches.isEmpty(); pass++)
            {
                for (const GoboSlot &gs : pool)
                {
                    const bool place = test || mv.goboUse == GoboNoUse
                            ? (test || gs.category == mv.gobo || mv.gobo == GoboRotating) : (gs.use & mv.goboUse) != 0;
                    const bool mood = mv.goboMood == 0 || ((gs.use & mv.goboMood) != 0
                            && ((gs.use & GoboFlames) == 0 || (mv.goboMood & GoboFlames) != 0));
                    if (pass == 2 || (place && (pass == 1 || mood)))
                        matches << gs.value;
                }
            }
            if (matches.isEmpty() == false)
            {
                quint32 pick = mv.goboUse == GoboNoUse ? hashMix(rf.id, quint32(qMax(0, s.phraseIndex) / 2)) : mv.goboPick;
                if (mv.goboUse != GoboNoUse && mv.goboPairs)
                    pick += quint32(qMin(rf.moverIndex, rig.moverCount() - 1 - rf.moverIndex) & 1);
                const int value = matches.at(test ? 0 : int(pick % quint32(matches.size())));
                if (second)
                    g2 = value;
                else
                    g1 = value;
                wheel = second ? 2 : 1;
            }
        }
        // the wheel only turns on a downbeat, and nobody sees the pictures in between
        const bool now = light < 0.05 || s.isDownbeat || test;
        const bool turns = (st.gobo1 >= 0 && g1 != st.gobo1) || (st.gobo2 >= 0 && g2 != st.gobo2);
        if (st.gobo1 < 0 || st.gobo2 < 0 || (turns && now))
        {
            if (turns && light >= 0.05 && test == false)
                st.dipUntilMs = s.nowMs + 120;
            st.gobo1 = g1;
            st.gobo2 = g2;
        }
        if (rf.gobo2.isEmpty() == false && st.gobo2 != rf.gobo2Open)
            wheel = 2;
        for (quint32 ch : rf.gobo1)
            put(frame, rf, ch, st.gobo1);
        for (quint32 ch : rf.gobo2)
            put(frame, rf, ch, st.gobo2);
    }
    // both sides turn towards each other
    double speed = 0.0;
    if (rotating && test == false)
        speed = (mv.goboUse == GoboNoUse ? 0.15 : qMax(0.03, mv.goboSpeed)) * (rf.emitter.side > 0 ? -1.0 : 1.0);
    for (quint32 ch : rf.goboRotation)
        put(frame, rf, ch, goboRotationValue(fx->channel(ch), speed));
    const bool prism = mv.prism && plan.houseLights == false && plan.focusTest.on == false && rf.prismOn >= 0;
    for (quint32 ch : rf.prism)
        put(frame, rf, ch, prism ? rf.prismOn : rf.prismOff);
    for (quint32 ch : rf.prismRotation)
        put(frame, rf, ch, goboRotationValue(fx->channel(ch), 0.0));

    if (rf.focus.isEmpty())
        return;
    double want = 127.0;
    if (test)
        want = plan.focusTest.value;
    else if (rf.focusCurve.isEmpty() == false && st.pan >= 0.0)
    {
        const Vec3 dir = beamDirection(rf, st.pan, st.tilt, rig);
        double distance = rig.throwDistance(rf.emitter.pos, dir);
        // in the haze the picture has to be sharp above the crowd, not on the wall behind it
        const double crowd = rig.danceFloorCenter().y - rf.emitter.pos.y;
        if (mv.goboUse == GoboAir && dir.y > 0.05 && crowd > 0.5)
            distance = qMin(distance, crowd / dir.y);
        want = focusValue(rf.focusCurve, wheel, distance);
    }
    // the lens is a motor too: it glides along with the head, and jumps in the dark
    if (st.focus < 0.0 || light < 0.02 || test)
        st.focus = want;
    else
        st.focus += (want - st.focus) * (1.0 - std::exp(-dt / 0.12));
    for (quint32 ch : rf.focus)
    {
        const QLCChannel *channel = fx->channel(ch);
        const bool iris = channel != NULL && channel->name().contains(QLatin1String("iris"), Qt::CaseInsensitive);
        const bool fine = channel != NULL && channel->controlByte() == QLCChannel::LSB;
        put(frame, rf, ch, iris ? 127 : (fine ? 0 : int(std::lround(st.focus))));
    }
}

/** Real bulbs glow and breathe. Their level never jumps: a filament is slow, and
 *  switching it all the time looks bad and wears it out. */
void Renderer::renderBulbs(const ShowPlan &p, const MusicalState &s, const RigFixture &rf, const Rig &rig, double dt, DmxFrame &frame)
{
    FixtureState &st = m_state[rf.id];
    const int own = int(rf.heads.size()), count = qMax(1, rig.bulbCount());
    if (st.bulbs.size() != own)
        st.bulbs.fill(0.0, own);
    const double bars = (s.hasClock ? s.beat : s.nowMs / 500.0) / qMax(1, s.beatsPerBar);
    const double turn = 2.0 * M_PI;
    const bool off = p.blackout || p.look == LookStopped || p.look == LookCutBlack;
    const double master = p.grandMaster * p.maxIntensity * (rf.config.intensityLimit / 100.0);
    double most = 0.0;
    for (int h = 0; h < own; h++)
    {
        const int i = rf.bulbIndex + h;
        const double along = double(i) / count;
        double v = 0.0;
        if (off == false && p.bulbs > 0.0)
        {
            switch (p.look == LookHouseLights ? -1 : p.bulbPattern)
            {
            case -1: v = 1.0; break;
            case BulbWander:
            {
                // one of them stands out and hands over to a neighbour every two bars
                const double at = 0.5 * bars;
                const double away = qAbs(std::remainder(at - i, double(count)));
                v = 0.30 + 0.70 * smooth01(1.2 - away);
                break;
            }
            case BulbTurns: v = 0.62 + 0.38 * std::sin(turn * bars / 4.0 + (i % 2 ? M_PI : 0.0)); break;
            case BulbMelody: v = 0.45 + 0.55 * clamp01(s.melody >= 0.0 ? s.melody : 0.5) * (0.75 + 0.25 * std::sin(turn * (bars / 4.0 + along))); break;
            case BulbRise: v = 0.20 + 0.80 * smooth01(count * 1.15 * qMax(0.0, s.sectionProgress) - i); break;
            default: v = 0.80 + 0.20 * std::sin(turn * (bars / 4.0 - 0.5 * along)); break;
            }
            v *= p.bulbs * master;
        }
        double &level = st.bulbs[h];
        // at most so much per second, whatever happens to the target
        const double wanted = (v - level) * (1.0 - std::exp(-dt / (v > level ? 0.7 : (off ? 0.5 : 1.4))));
        level = clamp01(level + qBound(-(off ? 1.6 : 0.6) * dt, wanted, 0.6 * dt));
        if (v <= 0.0 && level < 0.004)
            level = 0.0;
        most = qMax(most, level);
        for (quint32 ch : rf.heads.at(h).dimmer)
            put(frame, rf, ch, dimmerValue(rf.fixture->channel(ch), level));
    }
    FixtureOutput fo;
    fo.fixtureId = rf.id;
    fo.intensity = most;
    fo.color = LightColor::white(2700).toRgb();
    m_outputs << fo;
}

Renderer::EmitterOut Renderer::baseEmitter(const ShowPlan &p, const RoleCard &c, const RigFixture &rf,
                                           const Emitter &e, int head, int heads, const MusicalState &s,
                                           const Rig &rig) const
{
    if (e.panel && (c.alternation != AltUnison || c.field != FieldNone))
    {
        // both strobes follow the beat together, the picture is mirrored already
        RoleCard same = c;
        same.alternation = AltUnison;
        same.field = FieldNone;
        return baseEmitter(p, same, rf, e, head, heads, s, rig);
    }
    EmitterOut out;
    const double u = effectU(e, p.reverse);
    out.color = slotColor(p, c, e, u, head, s);
    double I = c.intensity;
    if (I <= 0.0 && c.sparkle <= 0.0)
        return out;
    // LED rows show a picture of their own, the pulse only underlines it
    const bool row = e.field >= 0 && p.pixelShow.type != ShowNone && halted(p.look) == false;

    if (c.breathBars > 0)
    {
        const double period = c.breathBars * qMax(1, s.beatsPerBar);
        I *= 1.0 - c.breathDepth * (0.5 + 0.5 * std::cos(2.0 * M_PI * s.beat / period));
    }
    if (c.pulseDepth > 0 && c.pulseOn >= 0 && p.beatCoupled)
    {
        // a deep pulse needs some body, or the lamps are dark most of the time
        const double env = std::pow(pulseEnvelope(p, c, e, head, s, rig), lerp(1.0, 0.55, c.pulseDepth));
        I *= 1.0 - (row ? p.rowPulse : 1.0) * c.pulseDepth * (1.0 - env);
    }
    if (c.snareBoost > 0 && p.beatCoupled && m_snares.isEmpty() == false)
    {
        const double t = m_snares.last();
        const int idx = m_snares.size();
        const bool match = c.alternation == AltLeftRight
                ? alternationMatch(AltLeftRight, idx, e, head, rig) : true;
        if (match)
            I += c.snareBoost * envelopeValue(EnvPunch, s.beat - t, s.beatSec);
    }
    if (c.bassFollow > 0)
        I *= lerp(1.0, 0.25 + 0.75 * s.bassEnvelope, c.bassFollow);
    if (c.melodyFollow > 0 && s.melody >= 0.0)
        I *= lerp(1.0, 0.50 + 0.75 * s.melody, c.melodyFollow);
    if (c.pixel != PixStatic && row == false)
        I *= lerp(1.0, pixelValue(p, c, u, e.count, head, rf.id, s), c.pixelMix);
    if (row)
        applyPixelShow(p, c, e, out);
    if (c.sparkle > 0 && m_hats.isEmpty() == false && row == false)
    {
        const double since = s.beat - m_hats.last();
        const quint32 h = hashMix(hashMix(rf.id, quint32(head)), quint32(m_hats.size()));
        if (since >= 0 && since < 0.25 && hashUnit(h) < c.sparkle * (0.5 + s.energy))
            I = qMax(I, envelopeValue(EnvSnap, since, s.beatSec) * qMax(0.6, c.intensity));
    }
    // animations through the rig: lamps, moving heads and segments
    const int lamp = rf.isMover ? rf.moverIndex : rf.lampIndex;
    const AnimCard &anim = rf.isMover ? p.headAnim : p.lampAnim;
    if (anim.type != AnimNone && lamp >= 0 && p.beatCoupled && halted(p.look) == false)
    {
        const double v = animLevel(anim, lamp, rf.isMover ? rig.moverCount() : rig.lampCount(),
                                   s.beat / qMax(0.0625, anim.stepBeats), p.reverse);
        if (anim.duotone)
        {
            I *= 1.0 - anim.cut * anim.depth * (1.0 - v);
            if (c.white == false && c.fixedColor == false)
            {
                out.color = p.palette.slot(v > 0.4 ? anim.slotOn : anim.slotOff, p.rainbowStep);
                out.color.sat = clamp01(out.color.sat * c.satMul * (1.0 - 0.5 * p.underwater));
            }
        }
        else
            I *= lerp(1.0, v, anim.depth);
    }
    // the repeating melody plays on the lamps
    if (p.hook.depth > 0.0 && row == false && lamp >= 0 && p.beatCoupled && halted(p.look) == false)
    {
        if (rf.isMover == false)
        {
            const double v = hookLevel(p, s, lamp, rig.lampCount());
            I = I * (1.0 - 0.62 * p.hook.depth * (1.0 - v));
            I = qMax(I, v * p.hook.depth * clamp01(0.35 + 0.95 * c.intensity));
            if (c.white == false && c.fixedColor == false && v > 0.05)
            {
                LightColor note = p.palette.slot(p.hook.slot, p.rainbowStep);
                if (note.isWhite() == false)
                    note.sat = clamp01(note.sat * c.satMul);
                out.color = LightColor::mix(out.color, note, smooth01(1.6 * v));
            }
        }
        else if (p.hook.vocals)
            I *= lerp(1.0, 0.55 + 0.6 * std::exp(-s.hookSince / qMax(0.8, s.hookLength)), p.hook.depth);
    }
    if (p.pixelAnim.type != AnimNone && row == false && heads > 1 && rf.isMover == false && p.beatCoupled)
    {
        // bars and panels: a second picture runs through their own segments
        const double v = animLevel(p.pixelAnim, head, heads, s.beat / qMax(0.0625, p.pixelAnim.stepBeats), p.reverse);
        I *= lerp(1.0, v, p.pixelAnim.duotone ? 0.6 * p.pixelAnim.depth : p.pixelAnim.depth);
        if (p.pixelAnim.duotone && c.white == false && c.fixedColor == false && v > 0.4)
        {
            out.color = p.palette.slot(p.pixelAnim.slotOn, p.rainbowStep);
            out.color.sat = clamp01(out.color.sat * c.satMul * (1.0 - 0.5 * p.underwater));
        }
    }
    // heads that travel to their next picture are dark
    if (rf.isMover && p.move.path == PathJump && p.move.freeze == false && rig.stageWidth() > 0.0)
        I *= pathPoint(p.move.path, s.beat / qMax(0.25, p.move.stepBeats), rf.moverIndex, rig.moverCount()).gate;
    if (c.field != FieldNone && c.fieldDepth > 0)
        I *= lerp(1.0, fieldValue(p, c, e, s, rig), c.fieldDepth);
    if (c.strobeHz > 0)
    {
        const double phase = frac((s.nowMs / 1000.0) * c.strobeHz);
        I *= phase < 0.35 ? 1.0 : 0.0;
    }
    out.intensity = clamp01(I);
    return out;
}

double Renderer::accentValue(const Accent &a, double since, const ShowPlan &p, const MusicalState &s) const
{
    if (since < 0)
        return 0.0;
    switch (a.kind)
    {
    case AccDim:
        return since < a.durationBeats ? a.strength : 0.0;
    case AccStrobe:
        if (a.strobeHz > 0)
        {
            if (since > a.durationBeats)
                return 0.0;
            const double sec = since * s.beatSec;
            return frac(sec * a.strobeHz) < 0.35 ? a.strength : 0.0;
        }
        return since < qMax(0.125, a.durationBeats) ? a.strength : 0.0;
    default:
        break;
    }
    if (a.envelope == EnvSnap)
        return since < qMax(0.125, a.durationBeats) ? a.strength : 0.0;
    const double glow = a.envelope == EnvAfterglow ? p.afterglowMul : 1.0;
    return a.strength * envelopeValue(a.envelope, since / glow, s.beatSec);
}

void Renderer::applyAccents(const ShowPlan &p, int role, const RigFixture &rf, const Emitter &e, double u,
                            const MusicalState &s, const Rig &rig, EmitterOut &out) const
{
    Q_UNUSED(rf)
    for (const Accent &a : m_accents)
    {
        if ((a.roles & roleBit(role)) == 0)
            continue;
        if (a.side != 0 && e.side != 0 && a.side != e.side)
            continue;
        double delay = 0.0;
        if (a.delayByDistance)
            delay = clamp01(e.radiusDj / qMax(0.5, rig.extent())) * a.traverseBeats;
        const double since = beatsSince(a.startBeat, a.startMs, s) - delay;
        if (a.kind == AccDim)
        {
            out.intensity *= 1.0 - accentValue(a, since, p, s);
            continue;
        }
        double v = 0.0;
        if (a.kind == AccChase)
        {
            if (since < 0 || since > a.durationBeats)
                continue;
            // accelerating sequential chase towards the downbeat
            const double prog = clamp01(since / qMax(0.5, a.durationBeats));
            const double pos = frac(prog * prog * 4.0);
            v = a.strength * qMax(0.0, 1.0 - qAbs(u - pos) * 6.0);
        }
        else
            v = accentValue(a, since, p, s);
        if (v <= 0.0)
            continue;
        if (v > out.intensity)
        {
            if (a.useColor)
                out.color = a.color;
            out.intensity = v;
        }
        else if (a.useColor && v > 0.3)
            out.color = LightColor::mix(out.color, a.color, v / (v + out.intensity));
    }
}

/*****************************************************************************
 * Movement (9.4, 9.10.3)
 *****************************************************************************/

Vec3 Renderer::presetPoint(int preset, const RigFixture &rf, const Rig &rig, int formation) const
{
    const Vec3 P = rf.emitter.pos;
    const double halfW = qMax(1.5, (rig.roomMax().x - rig.roomMin().x) / 2.0);
    const double floorY = rig.danceFloorCenter().y;
    const double eye = rig.eyeHigh();
    const double ceil = qMax(rig.roomMax().z, 2.8);
    const double xn = formation == FormConverge || formation == FormSharedShape ? 0.0 : rf.emitter.xn;
    const double px = formation == FormConverge || formation == FormSharedShape ? 0.0 : P.x;
    int side = rf.emitter.side;
    if (side == 0)
        side = rf.emitter.order < 0.5 ? -1 : 1;
    switch (preset)
    {
    case PosSky: return Vec3(px * 1.3, P.y + 4.0, ceil + 4.0);
    case PosCrowdCenter: return Vec3(0.0 + xn * 0.6, floorY, eye + (formation == FormConverge ? 1.5 : 0.5));
    case PosCrowdLeft: return Vec3(-halfW * 0.6, floorY, eye + 0.5);
    case PosCrowdRight: return Vec3(halfW * 0.6, floorY, eye + 0.5);
    case PosFanOut: return Vec3(xn * halfW * 1.4, floorY + 1.0, ceil + 0.5);
    case PosFanIn: return Vec3(-xn * halfW * 0.8, floorY, eye + 1.0);
    case PosDj: return rig.djPoint();
    case PosFloor: return Vec3(px * 0.6, qMax(1.0, floorY * 0.8), 0.0);
    case PosWalls: return Vec3(side * (halfW + 0.5), P.y + 1.0, 2.0);
    case PosAudienceSweep: return Vec3(px * 0.5, floorY + 1.0, eye + 0.4);
    case PosCeiling: return Vec3(px, P.y + 1.5, ceil);
    case PosHome:
    default:
        return Vec3(P.x, P.y + 2.0, 0.0);
    }
}

double Renderer::moveCycles(const MoveCard &m, const MusicalState &s, double beat)
{
    const double feel = s.bpm > 1 ? s.feelBpm / s.bpm : 1.0;
    return beat * feel / qMax(0.5, m.cycleBeats);
}

Vec3 Renderer::moveTarget(const ShowPlan &p, const MoveCard &m, const RigFixture &rf, const MusicalState &s,
                          const Rig &rig, bool focus) const
{
    if (focus)
    {
        if (p.focusTarget == PosFloor)
            return Vec3(0.0, rig.danceFloorCenter().y * 0.7, 0.0);
        // next to the performer: he stands in the light, but nothing shines into his eyes
        const Vec3 dj = rig.djPoint();
        return Vec3(dj.x + (rf.emitter.pos.x < dj.x ? -0.75 : 0.75), dj.y + 0.1, rig.boothPoint().z);
    }
    // the head answers late: ask for the position it has to reach (8.5)
    const double beat = s.beat + (rf.latencyMs / 1000.0 + 1.0 / kFollowGain) / qMax(0.05, s.beatSec);
    // one step ahead in the dark is part of the path, the light has to be on the beat
    const double steps = (m.path == PathJump ? s.beat : beat) / qMax(0.25, m.stepBeats);
    return shapeTarget(p, m, rf, rig, moveCycles(m, s, beat) + m.phaseShift, steps);
}

Vec3 Renderer::shapeTarget(const ShowPlan &p, const MoveCard &m, const RigFixture &rf, const Rig &rig,
                           double cycles, double steps) const
{
    const Vec3 P = rf.emitter.pos;
    if (m.path != PathNone && rf.moverIndex >= 0 && rig.stageWidth() > 0.0)
    {
        if (m.reverse && isStepPath(m.path) == false)
            cycles = -cycles;
        const PathPoint pt = pathPoint(m.path, isStepPath(m.path) ? steps : cycles, rf.moverIndex, rig.moverCount());
        if (m.zone == ZoneDj || m.zone == ZoneCrown)
        {
            const Vec3 dj = rig.djPoint();
            const double floor = rig.boothPoint().z;
            if (m.zone == ZoneCrown)    // the beams meet above him and go on to the ceiling
                return Vec3(dj.x - 1.3 * pt.a, dj.y, dj.z + 1.1 + 0.25 * pt.b);
            // every head has its own part of the ring, so no beam has to cross the DJ
            const double angle = 2.1 * pt.a, radius = lerp(0.95, 2.6, clamp01(m.size)) * (1.0 + 0.12 * pt.b);
            const double front = qMax(0.25, rig.boothPoint().y + 0.25);
            return Vec3(dj.x + radius * std::sin(angle), qMin(front, dj.y + radius * std::cos(angle)), floor);
        }
        const double a = pt.a * m.size, b = pt.b * m.size;
        Vec3 t;
        const double halfW = qMax(1.5, (rig.roomMax().x - rig.roomMin().x) / 2.0);
        const double far = qMax(4.0, rig.roomMax().y), ceiling = qMax(rig.eyeHigh() + 1.0, rig.roomMax().z);
        const int zone = m.zone == ZoneSplit ? (rf.moverIndex % 2 ? int(ZoneAudience) : int(ZoneStage)) : m.zone;
        const double up = 0.5 + 0.5 * b;
        if (zone == ZoneSky)
            t = Vec3(a * halfW * 1.1, P.y + 1.0 + 4.0 * up, ceiling + 2.5);
        else if (zone == ZoneRoom)
            t = Vec3(a * halfW * 1.2, lerp(2.0, far, up), qMax(rig.eyeHigh() + 1.0, ceiling - 0.2));
        else if (zone == ZoneSides)
        {
            const double side = P.x > 0.05 || (P.x > -0.05 && rf.moverIndex % 2) ? -1.0 : 1.0;
            t = Vec3(side * (halfW + 0.3), lerp(1.5, 0.85 * far, 0.5 + 0.5 * a), lerp(rig.eyeHigh() + 0.8, ceiling + 0.5, up));
        }
        else if (zone == ZoneCrowd)
            t = Vec3(a * halfW * 0.9, lerp(1.8, qMax(4.0, 0.75 * far), up), rig.eyeHigh() - 0.5);
        else if (zone == ZoneAudience)
        {
            // beams over the heads of the audience, never into their eyes
            t = Vec3(a * halfW, far + 3.0, 0.0);
            t.z = rig.eyeHigh() + 0.8 + 0.45 * qMax(3.0, t.y - P.y) * (0.5 + 0.5 * b);
        }
        else
        {
            const double depth = qMax(1.0, rig.stageDepth());
            t = Vec3(a * rig.stageWidth() / 2.0, lerp(-0.80 * depth, -0.04 * depth, 0.5 + 0.5 * b), 0.0);
        }
        if (p.brake > 0)
            t = t + (presetPoint(PosFloor, rf, rig, FormNone) - t) * p.brake;
        return t;
    }

    int preset = m.preset;
    if (m.shape == ShapeStep && m.steps.isEmpty() == false)
    {
        const int idx = int(std::floor(steps));
        preset = m.steps.at(((idx % m.steps.size()) + m.steps.size()) % m.steps.size());
    }
    int formation = m.formation;
    Vec3 base = presetPoint(preset, rf, rig, formation);
    const int side = rf.emitter.side != 0 ? rf.emitter.side : (rf.emitter.order < 0.5 ? -1 : 1);
    const double halfW = qMax(1.5, (rig.roomMax().x - rig.roomMin().x) / 2.0);
    switch (formation)
    {
    case FormCrossfire:
        base.x = -side * halfW * 0.7;
        break;
    case FormFan:
        base.x = rf.emitter.xn * halfW * 1.2;
        break;
    case FormZoneSweep:
        base.x = rf.emitter.xn * halfW * 0.8;
        break;
    case FormParallel:
    {
        RigFixture centre = rf;
        centre.emitter.pos.x = 0;
        centre.emitter.xn = 0;
        const Vec3 c = presetPoint(preset, centre, rig, FormNone);
        Vec3 dir = c - Vec3(0, P.y, P.z);
        const double len = qMax(0.1, dir.length());
        base = P + dir * (6.0 / len);
        break;
    }
    default:
        break;
    }

    // shape offset around the base point
    double phase = cycles;
    if (formation == FormSharedShape)
        phase += rf.emitter.azimuth / (2.0 * M_PI);
    else
        phase += m.spread * rf.emitter.order;
    if (m.reverse)
        phase = -phase;
    const double phi = 2.0 * M_PI * phase;
    const double dist = qMax(1.0, (base - P).length());
    const double A = m.size * dist * 0.45 * (rf.config.movementRange / 100.0);
    double dx = 0, dv = 0;
    switch (m.shape)
    {
    case ShapePanSweep: dx = A * std::sin(phi); break;
    case ShapeTiltSweep: dv = A * std::sin(phi); break;
    case ShapeCircle: dx = A * std::sin(phi); dv = A * std::cos(phi); break;
    case ShapeFigure8: dx = A * std::sin(phi); dv = 0.5 * A * std::sin(2.0 * phi); break;
    case ShapeBallyhoo:
        dx = A * (0.7 * std::sin(phi) + 0.3 * std::sin(2.7 * phi));
        dv = A * 0.6 * std::cos(1.3 * phi);
        break;
    case ShapeLissajous: dx = A * std::sin(3.0 * phi); dv = A * std::sin(2.0 * phi); break;
    case ShapeFanBreath: base.x *= 0.35 + 0.65 * (0.5 + 0.5 * std::cos(phi)); break;
    default: break;
    }
    if (m.mirror && side > 0)
        dx = -dx;
    Vec3 t = base;
    t.x += dx;
    const bool flat = base.z <= 0.3 || base.z >= rig.roomMax().z - 0.1;
    if (flat)
        t.y += dv;
    else
        t.z += dv;
    if (m.tiltBias != 0.0)
    {
        if (t.z <= 0.3)
            t.y += m.tiltBias * 2.0;
        else
            t.z += m.tiltBias * 2.0;
    }
    if (p.brake > 0)
    {
        const Vec3 fl = presetPoint(PosFloor, rf, rig, FormNone);
        t = t + (fl - t) * p.brake;
    }
    return t;
}

Vec3 Renderer::clearOfCrowd(const RigFixture &rf, const Vec3 &target, const Rig &rig) const
{
    const Vec3 P = rf.emitter.pos;
    const double ahead = target.y - P.y;
    if (target.y > 0.3 || ahead < 0.05 || target.z <= 0.0)
        return target;
    // the height of the beam from the first row to a few metres behind it
    bool eyes = false;
    for (double y : { 0.8, 2.0, 4.0 })
    {
        const double z = P.z + (target.z - P.z) * (y - P.y) / ahead;
        eyes = eyes || (z > rig.eyeLow() - 0.3 && z < rig.eyeHigh() + 0.2);
    }
    return eyes ? Vec3(target.x, target.y, 0.0) : target;
}

Vec3 Renderer::beamDirection(const RigFixture &rf, double pan, double tilt, const Rig &rig)
{
    if (rf.calibrated)
    {
        const double p = rf.panK * pan + rf.panT, t = rf.tiltK * tilt + rf.tiltT;
        const Vec3 world(std::sin(t) * std::cos(p), std::sin(t) * std::sin(p), -std::cos(t));
        return rig.toConcept(world) - rig.toConcept(Vec3());
    }
    // the way back from solve()
    const double range = qMax(0.01, rf.config.movementRange / 100.0);
    double pn = pan / 255.0 - 0.5, tn = tilt / 255.0 - 0.5;
    if (rf.config.invertPan) pn = -pn;
    if (rf.config.invertTilt) tn = -tn;
    const double p = qDegreesToRadians(pn / range * qMax(90, rf.panMax) + rf.yaw);
    const double t = qDegreesToRadians(tn / range * qMax(90, rf.tiltMax));
    const double z = std::cos(t);
    return Vec3(std::sin(t) * std::sin(p), std::sin(t) * std::cos(p), rf.mounting == MountHanging ? -z : z);
}

double Renderer::clearOfFace(const RigFixture &rf, const Vec3 &direction, const Rig &rig)
{
    const Vec3 way = rig.djPoint() - rf.emitter.pos;
    const double along = way.x * direction.x + way.y * direction.y + way.z * direction.z;
    if (along <= 0.0)
        return 1.0;
    const double miss = (way - direction * along).length();
    const double beam = along * std::tan(qDegreesToRadians(0.5 * qBound(2.0, rf.beamDeg, 40.0)));
    return smooth01((miss - beam - 0.12) / 0.15);
}

Vec3 Renderer::beamSafety(const ShowPlan &p, const RigFixture &rf, const Vec3 &target, const Rig &rig,
                          double &intensityScale) const
{
    // 19.3: narrow beams never enter the eye-level band above the audience
    Vec3 t = clearOfCrowd(rf, target, rig);
    intensityScale = 1.0;
    const bool narrow = rf.fixtureClass == ClassMoverBeam || rf.beamDeg <= 10.0;
    const bool audience = t.y > 0.3;
    const double eyeTop = rig.eyeHigh();
    const Vec3 P = rf.emitter.pos;
    if (narrow && audience)
    {
        if (t.z < eyeTop + 0.3)
            t.z = eyeTop + 0.3;
        if (P.z < eyeTop)
        {
            // mounted below the band: at least 10 degrees upward
            const double planar = (t - P).planar();
            const double minZ = P.z + planar * std::tan(qDegreesToRadians(10.0));
            if (t.z < minZ)
                t.z = minZ;
        }
        if (p.audienceNarrowAllowed == false && t.z < eyeTop + 1.0)
            intensityScale = 0.0;
    }
    else if (audience && t.z < eyeTop && rf.fixtureClass != ClassMoverWash)
        intensityScale = p.audienceSweepMax;
    return t;
}

void Renderer::solve(const RigFixture &rf, const Vec3 &target, const Rig &rig, double prevPan, double prevTilt,
                     double &pan, double &tilt) const
{
    pan = tilt = -1.0;
    if (rf.calibrated)
    {
        const Vec3 w = rig.toWorld(target);
        auto reach = [&](double z)
        {
            return aimCalibrated(rf.worldPos.x, rf.worldPos.y, rf.worldPos.z, rf.panK, rf.panT, rf.tiltK, rf.tiltT,
                                 w.x, w.y, z, prevPan, prevTilt, pan, tilt);
        };
        if (reach(w.z))
            return;
        // higher than the head can tilt: as high as it goes, without a jump
        double low = qMin(w.z, rf.worldPos.z - 0.5), high = w.z;
        if (reach(low))
        {
            for (int i = 0; i < 12; i++)
            {
                const double mid = 0.5 * (low + high);
                if (reach(mid))
                    low = mid;
                else
                    high = mid;
            }
            if (reach(low))
                return;
        }
        pan = tilt = -1.0;
    }
    const Vec3 v = target - rf.emitter.pos;
    const bool hanging = rf.mounting == MountHanging;
    const double theta = qRadiansToDegrees(std::atan2(v.planar(), hanging ? -v.z : v.z));
    double panDeg = qRadiansToDegrees(std::atan2(v.x, v.y)) - rf.yaw;
    const double panMax = qMax(90, rf.panMax);
    const double tiltMax = qMax(90, rf.tiltMax);
    double tiltDeg = theta;
    if (tiltDeg > tiltMax / 2.0)
    {
        // beyond the tilt range: flip pan by 180 deg and tilt the other way
        panDeg += 180.0;
        tiltDeg = -tiltDeg;
    }
    while (panDeg > panMax / 2.0) panDeg -= 360.0;
    while (panDeg < -panMax / 2.0) panDeg += 360.0;
    // choose the pan alias closest to the previous value
    if (prevPan >= 0)
    {
        const double prevDeg = (prevPan / 255.0 - 0.5) * panMax;
        for (double alt : { panDeg - 360.0, panDeg + 360.0 })
            if (qAbs(alt) <= panMax / 2.0 && qAbs(alt - prevDeg) < qAbs(panDeg - prevDeg))
                panDeg = alt;
    }
    const double range = rf.config.movementRange / 100.0;
    double pn = qBound(-0.5, panDeg / panMax * range, 0.5);
    double tn = qBound(-0.5, tiltDeg / tiltMax * range, 0.5);
    if (rf.config.invertPan) pn = -pn;
    if (rf.config.invertTilt) tn = -tn;
    pan = (0.5 + pn) * 255.0;
    tilt = (0.5 + tn) * 255.0;
}

void Renderer::follow(const RigFixture &rf, double pan, double tilt, double speed, double dt, FixtureState &st)
{
    if (st.pan < 0.0 || st.tilt < 0.0)
    {
        st.pan = pan;
        st.tilt = tilt;
        st.panVel = st.tiltVel = 0.0;
        return;
    }
    const double perPan = rf.panDegrees(), perTilt = rf.tiltDegrees();
    auto axis = [](double error, double limit, double step, double &velocity)
    {
        const double acceleration = 4.0 * limit;
        const double brake = std::sqrt(2.0 * acceleration * qAbs(error));
        const double wanted = qBound(-qMin(limit, brake), error * kFollowGain, qMin(limit, brake));
        velocity += qBound(-acceleration * step, wanted - velocity, acceleration * step);
        velocity = qBound(-limit, velocity, limit);
        return velocity * step;
    };
    double left = qBound(0.0, dt, 0.5);
    while (left > 1e-6)
    {
        const double step = qMin(left, 0.02);
        left -= step;
        const double ep = (pan - st.pan) * perPan, et = (tilt - st.tilt) * perTilt;
        if (qAbs(ep) < 0.03 && qAbs(et) < 0.03 && qAbs(st.panVel) < 1.0 && qAbs(st.tiltVel) < 1.0)
        {
            st.pan = pan;
            st.tilt = tilt;
            st.panVel = st.tiltVel = 0.0;
            return;
        }
        // on long ways both axes arrive together, so the beam travels in a straight line
        const double way = qMax(qAbs(ep), qAbs(et));
        const double lp = way > 15.0 ? speed * qMax(0.25, qAbs(ep) / way) : speed;
        const double lt = way > 15.0 ? speed * qMax(0.25, qAbs(et) / way) : speed;
        st.pan = qBound(0.0, st.pan + axis(ep, lp, step, st.panVel) / perPan, 255.0);
        st.tilt = qBound(0.0, st.tilt + axis(et, lt, step, st.tiltVel) / perTilt, 255.0);
    }
}

void Renderer::aim(const RigFixture &rf, const Vec3 &target, const Rig &rig, double speed, double dt, FixtureState &st) const
{
    // a moving target keeps its way of turning; a new one takes the shortest way
    const bool moving = st.aimPan >= 0.0 && (target - st.aimed).length() < 0.6;
    const double pan = st.aimPan, tilt = st.aimTilt;
    solve(rf, target, rig, moving ? st.aimPan : st.pan, moving ? st.aimTilt : st.tilt, st.aimPan, st.aimTilt);
    st.aimed = target;
    st.aimSpeed = moving && dt > 0.001 ? std::hypot((st.aimPan - pan) * rf.panDegrees(), (st.aimTilt - tilt) * rf.tiltDegrees()) / dt : 0.0;
    follow(rf, st.aimPan, st.aimTilt, speed, dt, st);
}

void Renderer::fitMovement(ShowPlan &plan, const MusicalState &s, const Rig &rig)
{
    MoveCard &m = plan.move;
    const bool onStage = m.path != PathNone && rig.stageWidth() > 0.0;
    const bool steps = onStage ? isStepPath(m.path) : m.shape == ShapeStep && m.steps.isEmpty() == false;
    if (rig.moverCount() == 0 || (onStage == false && m.shape == ShapeStatic))
        return;

    QByteArray key;
    for (double v : { double(m.path), double(m.zone), double(m.shape), double(m.preset), double(m.formation),
                      std::floor(m.size * 25.0 + 0.5), m.spread, double(m.mirror), std::floor(m.tiltBias * 10.0 + 0.5),
                      double(steps) })
        key += QByteArray::number(v, 'g', 5) + ',';
    for (int step : m.steps)
        key += QByteArray::number(step) + ',';
    double speed = 1e9;
    for (const RigFixture &rf : rig.fixtures())
        if (rf.isMover)
            speed = qMin(speed, qMin(rf.moveSpeedDegPerSec, plan.headSpeed));
    speed = qMax(5.0, speed);

    if (m_travel.contains(key) == false)
    {
        // walk through one cycle and measure how far the heads have to turn
        double need = 0.0;
        const int samples = steps ? (onStage ? 12 : m.steps.size()) : 32;
        for (const RigFixture &rf : rig.fixtures())
        {
            if (rf.isMover == false || rf.steered() == false)
                continue;
            QList<double> way;
            double pan = -1, tilt = -1;
            for (int i = 0; i <= samples + samples / 2; i++)
            {
                double np, nt;
                const double at = steps ? i + 0.5 : double(i) / samples;
                solve(rf, shapeTarget(plan, m, rf, rig, at, at), rig, pan, tilt, np, nt);
                if (i > samples / 2)
                    way << qMax(qAbs(np - pan) * rf.panDegrees(), qAbs(nt - tilt) * rf.tiltDegrees());
                pan = np;
                tilt = nt;
            }
            std::sort(way.begin(), way.end());
            if (way.isEmpty())
                continue;
            // a short peak (right below the head) may lag a little
            need = qMax(need, steps ? way.last() : way.at(int((way.size() - 1) * 0.85)) * samples);
        }
        if (m_travel.size() > 400)
            m_travel.clear();
        m_travel.insert(key, need);
    }
    const double way = m_travel.value(key);
    const double beatSec = qMax(0.05, s.beatSec);
    if (steps)
    {
        // travel plus the time to get going and to stop
        const double need = way / (0.9 * speed) + 0.3;
        // the dark half has the whole step, visible heads should stand still for a while
        const double wanted = m.path == PathJump ? need : 1.5 * need;
        m.stepBeats = qMax(0.5, m.stepBeats);
        while (m.stepBeats * beatSec < wanted && m.stepBeats < 128.0)
            m.stepBeats *= 2.0;
        return;
    }
    const double feel = s.bpm > 1 ? s.feelBpm / s.bpm : 1.0;
    // motors smooth out a cycle shorter than this
    const double needBeats = qMax(1.6, way / (0.8 * speed)) / beatSec * feel;
    if (m.ramp)
        m.cycleBeats = qMax(m.cycleBeats, needBeats);
    else
    {
        m.cycleBeats = qMax(0.5, m.cycleBeats);
        while (m.cycleBeats < needBeats && m.cycleBeats < 512.0)
            m.cycleBeats *= 2.0;
    }
}

/** Speed test: every head swings by 90 degrees at exactly the chosen speed. It
 *  waits at both ends, and the light blinks when the head should be there. */
void Renderer::testHeads(const ShowPlan &plan, const MusicalState &s, const RigFixture &rf, const Rig &rig,
                         double dt, FixtureState &st, double &light)
{
    const double speed = qMin(rf.moveSpeedDegPerSec, plan.headSpeed);
    const double swing = 90.0;
    const double travel = swing / speed + 0.25, hold = 1.2;
    const double t = (s.nowMs - m_testSinceMs) / 1000.0;
    const double in = std::fmod(t, travel + hold);
    const bool there = int(std::floor(t / (travel + hold))) % 2 == 0;
    const Vec3 centre = rig.stageDepth() > 0.0 ? Vec3(0.0, -0.5 * rig.stageDepth(), 0.0)
                                               : Vec3(0.0, rig.danceFloorCenter().y, 0.0);
    double pan, tilt;
    solve(rf, centre, rig, 127.5, 127.5, pan, tilt);
    const double half = 0.5 * swing / rf.panDegrees();
    pan = qBound(half, pan, 255.0 - half) + (there ? half : -half);
    follow(rf, pan, tilt, speed, dt, st);
    st.aimPan = -1.0;
    const double after = in - travel;
    light = after >= 0.0 && after < 0.45 && std::fmod(after, 0.3) < 0.15 ? 0.0 : 1.0;
}

double Renderer::aimError(const RigFixture &rf, const FixtureState &st)
{
    if (st.pan < 0.0 || st.aimPan < 0.0)
        return 0.0;
    return qMax(qAbs(st.aimPan - st.pan) * rf.panDegrees(), qAbs(st.aimTilt - st.tilt) * rf.tiltDegrees());
}

void Renderer::updateHop(const ShowPlan &plan, const MusicalState &s, const Rig &rig, double dt)
{
    const MoveCard &m = plan.move;
    if (plan.houseLights || plan.headTest || plan.focusTest.on || halted(plan.look) || m.freeze)
    {
        m_hop = HopNone;
        m_hopLight = 1.0;
        return;
    }
    QByteArray key;
    for (int v : { m.path, m.zone, m.shape, m.preset, m.formation, int(m.mirror), int(m.reverse) })
        key += QByteArray::number(v) + ',';
    for (int step : m.steps)
        key += QByteArray::number(step) + ',';

    const bool quick = plan.energyBand >= 4 || isPeakSection(s.section);
    if (key != m_moveKey || plan.lookChanged)
    {
        const bool first = m_moveKey.isEmpty();
        m_moveKey = key;
        // how far away is the new picture?
        double far = 0.0;
        for (const RigFixture &rf : rig.fixtures())
        {
            const FixtureState st = m_state.value(rf.id);
            if (rf.isMover == false || rf.steered() == false || st.pan < 0.0 || st.focusOn)
                continue;
            double pan, tilt;
            solve(rf, moveTarget(plan, m, rf, s, rig, false), rig, st.pan, st.tilt, pan, tilt);
            far = qMax(far, qMax(qAbs(pan - st.pan) * rf.panDegrees(), qAbs(tilt - st.tilt) * rf.tiltDegrees()));
        }
        // the beams that burst out on the first beat of a drop are meant to be seen
        const bool burst = isPeakSection(s.section) && s.beat - s.sectionStartBeat < 1.0;
        // heads that are the only light have to stay on
        if (first == false && burst == false && far > 25.0 && m_otherLight > 0.12)
        {
            if (m_hop == HopNone || m_hop == HopIn)
                m_hopStartMs = s.nowMs;
            m_hop = m_hop == HopNone || m_hop == HopIn ? HopFade : (m_hop == HopWait ? HopTravel : m_hop);
            m_hopMs = s.nowMs;
            m_hopDirect = true;
        }
    }

    // nobody else gives light any more: come back at once
    if (m_hop != HopNone && m_otherLight < 0.12)
        m_hop = HopIn;

    switch (m_hop)
    {
    case HopFade:
        m_hopLight = qMax(0.0, m_hopLight - dt / (quick ? 0.12 : 0.35));
        if (m_hopLight <= 0.0)
        {
            m_hop = HopTravel;
            m_hopMs = s.nowMs;
        }
        break;
    case HopTravel:
    {
        double error = 0.0;
        for (const RigFixture &rf : rig.fixtures())
        {
            if (rf.isMover == false || rf.steered() == false || m_state.contains(rf.id) == false)
                continue;
            // the dark half of a jump does not count
            if (m.path == PathJump && pathPoint(m.path, s.beat / qMax(0.25, m.stepBeats), rf.moverIndex, rig.moverCount()).gate < 0.5)
                continue;
            // a head that follows a moving picture is always a little behind it
            const FixtureState &st = m_state[rf.id];
            error = qMax(error, aimError(rf, st) - qMin(st.aimSpeed, plan.headSpeed) / kFollowGain);
        }
        const qint64 since = s.nowMs - m_hopMs;
        if ((since < 100 || error > 4.0) && s.nowMs - m_hopStartMs < 2000)
            break;
        // back on the beat, if the next one is near
        m_hopBeat = plan.beatCoupled && s.hasClock ? std::ceil(s.beat - 0.1) : s.beat;
        if ((m_hopBeat - s.beat) * s.beatSec > 0.65)
            m_hopBeat = s.beat;
        m_hop = HopWait;
        m_hopMs = s.nowMs;
        break;
    }
    case HopWait:
        if (s.beat >= m_hopBeat - 0.016 / qMax(0.1, s.beatSec) || s.nowMs - m_hopMs > 700)
            m_hop = HopIn;
        break;
    default:
        break;
    }
    if (m_hop == HopIn || m_hop == HopNone)
    {
        m_hopLight = qMin(1.0, m_hopLight + dt / (quick ? 0.08 : 0.5));
        if (m_hopLight >= 1.0)
            m_hop = HopNone;
    }
}

/*****************************************************************************
 * Frame
 *****************************************************************************/

DmxFrame Renderer::render(const ShowPlan &directed, const MusicalState &s, const Rig &rig)
{
    DmxFrame frame;
    ShowPlan plan = directed;
    if (halted(plan.look) == false && plan.move.freeze == false)
        fitMovement(plan, s, rig);
    if (plan.headTest == false)
        m_testSinceMs = -1;
    else if (m_testSinceMs < 0)
        m_testSinceMs = s.nowMs;
    // builds speed the heads up while they move: go on from where they are
    if (m_hasLast && plan.lookChanged == false && plan.look == m_last.look)
        plan.move.phaseShift = m_last.move.phaseShift + m_lastCycleRate * s.beat
                - moveCycles(plan.move, s, s.beat);
    m_lastCycleRate = moveCycles(plan.move, s, 1.0);
    m_outputs.clear();
    m_focusTestDistance = -1.0;
    const double dt = m_lastMs > 0 ? qBound(0.0, (s.nowMs - m_lastMs) / 1000.0, 0.5) : 0.033;
    m_lastMs = s.nowMs;

    // event history (beat positions)
    for (const StateEvent &e : s.events)
    {
        const double b = s.beat - e.lateBeats;
        if (e.type == EvKick) m_kicks << b;
        else if (e.type == EvSnare) m_snares << b;
        else if (e.type == EvHat) m_hats << b;
    }
    while (m_kicks.size() > 32) m_kicks.removeFirst();
    while (m_snares.size() > 32) m_snares.removeFirst();
    while (m_hats.size() > 32) m_hats.removeFirst();
    if (plan.stutter && m_stutterOn == false)
        m_stutterAnchor = s.beat;
    m_stutterOn = plan.stutter;

    // what the LED rows hear
    m_music = PixelMusic();
    m_music.beat = s.hasClock ? s.beat : s.nowMs / 500.0;
    m_music.beatSec = qMax(0.1, s.beatSec);
    m_music.energy = clamp01(s.energy);
    m_music.level = clamp01(s.energyFast);
    m_music.bass = clamp01(s.bassEnvelope);
    m_music.melody = s.melody >= 0.0 ? clamp01(s.melody) : 0.5 * m_music.level;
    if (plan.beatCoupled)
    {
        // drum rolls do not become a flicker
        const double rest = 0.3 / m_music.beatSec;
        auto recent = [&](const QList<double> &hits)
        {
            QVector<double> out;
            double before = -1e9;
            for (double b : hits)
            {
                if (b > s.beat || b - before < rest)
                    continue;
                before = b;
                if (s.beat - b < 8.0)
                    out.prepend(b);
            }
            return out;
        };
        m_music.kicks = recent(m_kicks);
        m_music.snares = recent(m_snares);
        // no kicks in the analysis: the beat of the song takes over
        if (m_music.kicks.isEmpty() && s.energy > 0.4)
            for (int k = 0; k < 4; k++)
                m_music.kicks << std::floor(s.beat) - k;
        if (m_music.kicks.isEmpty() == false)
            m_music.kick = s.beat - m_music.kicks.first();
        if (m_music.snares.isEmpty() == false)
            m_music.snare = s.beat - m_music.snares.first();
        if (m_hats.isEmpty() == false && m_hats.last() <= s.beat)
            m_music.hat = s.beat - m_hats.last();
    }
    if (plan.hook.depth > 0.0 && s.hook >= 0 && s.hook < s.song.hooks.size())
    {
        const QVector<HookSpan::Note> &notes = s.song.hooks.at(s.hook).notes;
        for (int i = int(notes.size()) - 1; i >= 0 && m_music.notes.size() < 6; i--)
        {
            const double since = s.beat - notes.at(i).beat;
            if (since > 6.0)
                break;
            if (since >= 0.0)
                m_music.notes << PixelMusic::Note{ since, notes.at(i).place, notes.at(i).strength, notes.at(i).length };
        }
    }

    // base look crossfade
    if (m_hasLast == false)
    {
        m_from = plan;
        m_blendSec = 0;
    }
    else if (plan.lookChanged || plan.paletteChanged)
    {
        const bool hold = halted(plan.look);
        const bool resume = halted(m_last.look);
        m_from = m_last;
        m_fromFrozen = hold || resume;
        m_fromHeads = m_lastHeads;
        m_fromTargets.clear();
        for (auto it = m_state.constBegin(); it != m_state.constEnd(); ++it)
        {
            if (it.value().hasTarget)
                m_fromTargets.insert(it.key(), it.value().target);
        }
        m_blendStartMs = s.nowMs;
        m_hopDirect = false;
        // real time: the fade has to go on when the beat stops
        m_blendSec = qMax(plan.blendBeats, plan.paletteChanged && m_fromFrozen == false ? 8.0 : 0.0) * s.beatSec;
        if (hold)
            m_accents.clear();
    }
    double blend = 1.0;
    if (m_blendSec > 0.0)
        blend = smooth01((s.nowMs - m_blendStartMs) / 1000.0 / m_blendSec);
    const bool blending = blend < 0.999;
    updateHop(plan, s, rig, dt);

    // accents
    for (const Accent &a : plan.accents)
        m_accents << a;
    for (int i = m_accents.size() - 1; i >= 0; i--)
    {
        const Accent &a = m_accents.at(i);
        const double maxLen = qMax(a.durationBeats, a.envelope == EnvAfterglow ? 5.0 * plan.afterglowMul : 1.5)
                + a.traverseBeats + 0.5;
        if (beatsSince(a.startBeat, a.startMs, s) > maxLen)
            m_accents.removeAt(i);
    }

    // per fixture
    struct Pending
    {
        int index;
        double level;
        double weight;
        bool largeAlone;
        bool red;
    };
    QList<Pending> pend;
    QHash<quint32, QVector<EmitterOut> > headOut;
    QHash<quint32, double> whiteBarLevel;
    QHash<quint32, LightColor> fixtureColor;
    QHash<quint32, double> focusUse;
    double totalWeight = 0;

    const QList<RigFixture> &fixtures = rig.fixtures();
    for (int fi = 0; fi < fixtures.size(); fi++)
    {
        const RigFixture &rf = fixtures.at(fi);
        if (rf.role == RoleAtmos)
            continue;
        if (rf.bulbs)
        {
            renderBulbs(plan, s, rf, rig, dt, frame);
            continue;
        }
        FixtureState &st = m_state[rf.id];

        const int role = rf.role;
        // one or two heads leave the show for the performer and come back,
        // both without a jump (8.6, 13)
        const double lead = plan.roles[RoleFocus].intensity
                - (role == RoleFocus ? 0.0 : plan.roles[role].intensity);
        if (halted(plan.look) == false)
        {
            st.focusOn = rf.focusPick && plan.focusTarget >= 0 && plan.roles[RoleFocus].intensity > 0.0
                    && lead > (st.focusOn ? -0.1 : 0.0);
            const double step = dt / qBound(0.5, 2.0 * s.beatSec, 1.5);
            st.focusMix = st.focusOn ? qMin(1.0, st.focusMix + step) : qMax(0.0, st.focusMix - step);
        }
        // without music the head keeps its position, but has no performer to light
        const double focus = halted(plan.look) ? 0.0 : smooth01(st.focusMix);
        // strobe hybrids: segments render the PIXEL role, the white bar is the strobe
        int headRole = role;
        if (rf.role == RoleStrobe && rf.hasRole(RolePixel) && rf.heads.size() > 1)
            headRole = RolePixel;
        focusUse[rf.id] = smooth01(st.focusMix);

        const int hc = qMax(1, rf.heads.size());
        QVector<EmitterOut> outs(hc);
        const bool ledRow = rf.heads.isEmpty() == false && rf.heads.first().emitter.field >= 0;
        const int group = rf.isMover ? GroupHeads : (ledRow ? GroupRows : GroupLamps);
        if (ledRow && st.row.size() != hc)
            st.row.resize(hc);
        double fixtureMax = 0, fixtureSum = 0;
        LightColor fixtureCol;
        for (int h = 0; h < hc; h++)
        {
            const Emitter &e = rf.heads.isEmpty() ? rf.emitter : rf.heads.at(h).emitter;
            EmitterOut o = baseEmitter(plan, plan.roles[headRole], rf, e, h, hc, s, rig);
            o.intensity *= spatialMask(plan, headRole, e, rig) * plan.groupLevel[group];
            if (focus > 0.0 && role != RoleFocus)
            {
                const EmitterOut f = baseEmitter(plan, plan.roles[RoleFocus], rf, e, h, hc, s, rig);
                o.intensity = lerp(o.intensity, f.intensity, focus);
                o.color = LightColor::mix(o.color, f.color, focus);
            }
            if (blending)
            {
                const QVector<EmitterOut> &held = m_fromHeads[rf.id];
                const EmitterOut f = m_fromFrozen
                        ? (h < held.size() ? held.at(h) : EmitterOut())
                        : baseEmitter(m_from, m_from.roles[headRole], rf, e, h, hc, s, rig);
                const double mask = m_fromFrozen ? 1.0 : spatialMask(m_from, headRole, e, rig) * m_from.groupLevel[group];
                o.picture = lerp(f.picture, o.picture, blend);
                o.intensity = lerp(f.intensity * mask, o.intensity, blend);
                o.color = LightColor::mix(f.color, o.color, blend);
            }
            if (ledRow)
            {
                // the LEDs follow their picture softly: movement instead of flicker
                EmitterOut &led = st.row[h];
                const double tau = o.picture > led.picture ? plan.pixelAttack : plan.pixelDecay;
                const double follow = halted(plan.look) || tau < 0.001 ? 1.0 : 1.0 - std::exp(-dt / tau);
                led.color = led.picture < 0.05 ? o.color : LightColor::mix(led.color, o.color, qMax(follow, 0.25));
                led.picture = lerp(led.picture, o.picture, follow);
                o.intensity *= led.picture;
                o.color = led.color;
                o.picture = 1.0;
            }
            const double u = effectU(e, plan.reverse);
            applyAccents(plan, headRole, rf, e, u, s, rig, o);
            if (headRole != role)
                applyAccents(plan, role, rf, e, u, s, rig, o);
            // secondary roles take part in accents (e.g. Typhoon as BLINDER)
            if (rf.hasRole(RoleBlinder) && headRole != RoleBlinder && rf.whiteBarDimmer.isEmpty())
            {
                EmitterOut b;
                applyAccents(plan, RoleBlinder, rf, e, u, s, rig, b);
                const double bl = qMax(b.intensity, plan.roles[RoleBlinder].intensity);
                if (bl > o.intensity)
                {
                    o.intensity = bl;
                    o.color = LightColor::white(3000);
                }
            }
            // dim-to-warm tungsten emulation (24.4)
            if (plan.roles[headRole].dimToWarm && o.color.isWhite())
                o.color = LightColor::white(int(lerp(2000.0, 3200.0, o.intensity)));
            if (plan.brake > 0)
                o.intensity *= 1.0 - 0.8 * plan.brake;
            if (plan.underwater > 0.05)
                o.intensity *= 1.0 - 0.3 * plan.underwater;
            if (o.intensity > fixtureMax)
            {
                fixtureMax = o.intensity;
                fixtureCol = o.color;
            }
            fixtureSum += o.intensity;
            outs[h] = o;
        }
        if (fixtureMax <= 0.0 && outs.isEmpty() == false)
            fixtureCol = outs.first().color;

        // white bar / dedicated strobe emitter
        if (rf.whiteBarDimmer.isEmpty() == false)
        {
            EmitterOut w;
            const RoleCard &sc = plan.roles[RoleStrobe];
            if (rf.role == RoleStrobe && sc.intensity > 0)
            {
                w.intensity = sc.intensity;
                if (sc.strobeHz > 0)
                    w.intensity *= frac(s.nowMs / 1000.0 * sc.strobeHz) < 0.35 ? 1.0 : 0.0;
            }
            if (rf.hasRole(RoleBlinder))
            {
                w.intensity = qMax(w.intensity, plan.roles[RoleBlinder].intensity);
                applyAccents(plan, RoleBlinder, rf, rf.emitter, 0.5, s, rig, w);
            }
            EmitterOut sAcc;
            applyAccents(plan, RoleStrobe, rf, rf.emitter, 0.5, s, rig, sAcc);
            w.intensity = qMax(w.intensity, sAcc.intensity);
            // the bar flashes over bright segments, where the limiter below
            // sees no change of the fixture level: count its flashes here
            while (st.whiteFlashes.isEmpty() == false && s.nowMs - st.whiteFlashes.first() > 1000)
                st.whiteFlashes.removeFirst();
            if (w.intensity < 0.2)
                st.whiteOn = st.whiteHeld = false;
            else if (w.intensity >= 0.5 && st.whiteOn == false && st.whiteHeld == false)
            {
                if (st.whiteFlashes.size() < int(std::floor(qMin(plan.flashCapHz, 10.0) + 1e-6)))
                {
                    st.whiteOn = true;
                    st.whiteFlashes << s.nowMs;
                }
                else
                {
                    st.whiteHeld = true;
                    m_suppressed++;
                }
            }
            if (st.whiteHeld)
                w.intensity = 0.0;
            whiteBarLevel[rf.id] = clamp01(w.intensity);
        }

        // tungsten-like smoothing for WARM role LEDs
        if (rf.role == RoleWarm || rf.isTungsten)
        {
            const double target = fixtureMax;
            const double tau = target > st.warm ? 0.12 : 0.35 * plan.afterglowMul;
            st.warm += (target - st.warm) * (1.0 - std::exp(-dt / tau));
            const double ratio = fixtureMax > 1e-4 ? st.warm / fixtureMax : 0.0;
            for (int h = 0; h < hc; h++)
                outs[h].intensity = fixtureMax > 1e-4 ? outs[h].intensity * ratio : st.warm;
            if (plan.look == LookStopped && target <= 0.0 && st.warm < 0.01)
                st.warm = 0.0;
            fixtureMax = st.warm;
        }

        m_lastHeads.insert(rf.id, outs);
        headOut.insert(rf.id, outs);
        fixtureColor.insert(rf.id, fixtureCol);
        const double weight = qMax(0.05, rf.visualWeight);
        totalWeight += weight;
        const bool large = rf.fixtureClass == ClassStrobe || rf.fixtureClass == ClassBlinder
                || rf.role == RoleStrobe || rf.role == RoleBlinder;
        const bool red = fixtureCol.isWhite() == false && fixtureCol.sat > 0.7
                && (fixtureCol.hue <= 20.0 || fixtureCol.hue >= 340.0);
        Pending pd;
        pd.index = fi;
        // an LED that lights up is no flash: what counts is the area
        const bool pixels = hc >= 8 && rf.heads.first().emitter.field >= 0;
        pd.level = qMax(pixels ? qMin(fixtureMax, 2.0 * fixtureSum / hc) : fixtureMax, whiteBarLevel.value(rf.id, 0.0));
        pd.weight = weight;
        pd.largeAlone = large;
        pd.red = red;
        pend << pd;
    }

    // --- safety limiter: flash caps (19.1) ---
    const double cap = qMin(plan.flashCapHz, 10.0);
    while (m_globalFlashes.isEmpty() == false && s.nowMs - m_globalFlashes.first() > 1000)
        m_globalFlashes.removeFirst();
    double risingWeight = 0;
    QList<int> rising;
    for (int i = 0; i < pend.size(); i++)
    {
        const RigFixture &rf = fixtures.at(pend[i].index);
        FixtureState &st = m_state[rf.id];
        st.trough = qMin(st.trough, st.out);
        if (st.armed && pend[i].level >= st.trough + 0.5)
        {
            rising << i;
            risingWeight += pend[i].weight;
        }
    }
    const bool groupFlash = totalWeight > 0 && risingWeight / totalWeight >= 0.25;
    bool groupRed = false;
    for (int i : rising)
        groupRed = groupRed || pend[i].red;
    const double groupCap = groupRed ? qMin(cap, 3.0) : cap;
    const bool groupAllowed = groupFlash == false || flashesLastSecond(s.nowMs) < int(std::floor(groupCap + 1e-6));
    if (groupFlash && groupAllowed)
        m_globalFlashes << s.nowMs;

    for (int i = 0; i < pend.size(); i++)
    {
        const RigFixture &rf = fixtures.at(pend[i].index);
        FixtureState &st = m_state[rf.id];
        double level = pend[i].level;
        bool isRising = rising.contains(i);
        bool allowed = true;
        if (isRising)
        {
            if (pend[i].largeAlone)
            {
                while (st.flashes.isEmpty() == false && s.nowMs - st.flashes.first() > 1000)
                    st.flashes.removeFirst();
                const double fcap = pend[i].red ? qMin(cap, 3.0) : cap;
                allowed = st.flashes.size() < int(std::floor(fcap + 1e-6));
            }
            if (groupFlash && groupAllowed == false)
                allowed = false;
            if (allowed)
            {
                if (pend[i].largeAlone)
                    st.flashes << s.nowMs;
                st.armed = false;
                st.peak = level;
            }
            else
            {
                const double limited = st.trough + (cap < 1.0 ? 0.30 : 0.45);
                const double scale = level > 1e-4 ? qMin(1.0, limited / level) : 1.0;
                QVector<EmitterOut> &outs = headOut[rf.id];
                for (int h = 0; h < outs.size(); h++)
                    outs[h].intensity *= scale;
                if (whiteBarLevel.contains(rf.id))
                    whiteBarLevel[rf.id] *= scale;
                level = limited;
                m_suppressed++;
            }
        }
        else if (st.armed == false)
        {
            st.peak = qMax(st.peak, level);
            if (level <= st.peak - 0.5)
            {
                st.armed = true;
                st.trough = level;
            }
        }
        if (st.armed)
            st.trough = qMin(st.trough, level);
        st.out = level;
    }

    // --- max blackout and ambient floor (9.9, 19.4) ---
    double totalOut = 0;
    for (const Pending &pd : pend)
        totalOut += m_state[fixtures.at(pd.index).id].out * pd.weight;
    const bool operatorDark = plan.blackout;
    if (totalWeight > 0 && totalOut / totalWeight < 0.02 && operatorDark == false && plan.look != LookIdle
            && plan.look != LookStopped)
    {
        if (m_darkSinceMs < 0)
            m_darkSinceMs = s.nowMs;
    }
    else
        m_darkSinceMs = -1;
    const bool allDark = totalWeight > 0 && totalOut / totalWeight < 0.02;
    const bool forceFloor = m_darkSinceMs >= 0 && s.nowMs - m_darkSinceMs > qint64(plan.maxBlackoutSec * 1000.0);

    bool hasAmbient = rig.hasRole(RoleAmbient);
    for (const Pending &pd : pend)
    {
        const RigFixture &rf = fixtures.at(pd.index);
        FixtureState &st = m_state[rf.id];
        QVector<EmitterOut> &outs = headOut[rf.id];
        double master = plan.grandMaster * plan.maxIntensity * (rf.config.intensityLimit / 100.0);
        const bool floorRole = rf.role == RoleAmbient || (hasAmbient == false && rf.role == RoleWash);
        double floor = 0.0;
        if (floorRole && (plan.blackout == false || plan.fullBlackout == false)
                && plan.look != LookStopped)
            floor = plan.blackout || allDark ? plan.ambientFloor : plan.restFloor;
        if (forceFloor && floorRole)
            floor = qMax(floor, 0.08);
        if (plan.blackout)
        {
            for (int h = 0; h < outs.size(); h++)
                outs[h].intensity = 0.0;
            whiteBarLevel[rf.id] = 0.0;
        }

        if (plan.focusTest.on && rf.isMover == false)
        {
            // only the head somebody looks at gives light
            floor = 0.0;
            for (int h = 0; h < outs.size(); h++)
                outs[h].intensity = 0.0;
            whiteBarLevel[rf.id] = 0.0;
        }

        // movement
        double beamScale = 1.0;
        if (rf.isMover && rf.steered())
        {
            Vec3 target;
            const double focus = focusUse.value(rf.id, 0.0);
            if (plan.houseLights)
                target = presetPoint(PosHome, rf, rig, FormNone);
            else if ((plan.move.freeze || m_hop == HopFade) && st.hasTarget)
                target = st.target;     // first dark, then away
            else
                target = moveTarget(plan, plan.move, rf, s, rig, false);
            const bool held = m_from.move.freeze || m_fromFrozen;
            if (blending && m_hopDirect == false && plan.houseLights == false
                    && plan.move.freeze == false && (held == false || m_fromTargets.contains(rf.id)))
            {
                const Vec3 from = held ? m_fromTargets.value(rf.id)
                                       : moveTarget(m_from, m_from.move, rf, s, rig, false);
                target = from + (target - from) * blend;
            }
            if (focus < 1.0)
                target = beamSafety(plan, rf, target, rig, beamScale);
            st.target = target;
            st.hasTarget = true;
            if (focus > 0.0 && plan.houseLights == false)
            {
                const Vec3 performer = clearOfCrowd(rf, moveTarget(plan, plan.move, rf, s, rig, true), rig);
                if (focus > 0.02 && focus < 0.98 && m_otherLight > 0.12)
                {
                    const Vec3 one = performer - rf.emitter.pos, other = target - rf.emitter.pos;
                    const double cosine = (one.x * other.x + one.y * other.y + one.z * other.z)
                            / qMax(0.01, one.length() * other.length());
                    st.away = st.away || cosine < 0.966;    // 15 degrees
                }
                target = target + (performer - target) * focus;
                beamScale = focus < 1.0 ? lerp(beamScale, 1.0, focus) : 1.0;
            }
            const double speed = qMin(rf.moveSpeedDegPerSec, plan.headSpeed);
            if (plan.focusTest.on)
            {
                const bool own = plan.focusTest.fixture == rf.id;
                const QVector<Vec3> spots = own ? rig.focusSpots(rf) : QVector<Vec3>();
                if (spots.isEmpty() == false)
                {
                    aim(rf, spots.at(qMin(plan.focusTest.spot, int(spots.size()) - 1)), rig, speed, dt, st);
                    // on its way the head points anywhere: that distance would spoil the curve
                    if (qAbs(st.aimPan - st.pan) * rf.panDegrees() + qAbs(st.aimTilt - st.tilt) * rf.tiltDegrees() < 1.0)
                        m_focusTestDistance = rig.throwDistance(rf.emitter.pos, beamDirection(rf, st.pan, st.tilt, rig));
                }
                st.hasTarget = false;
                beamScale = 1.0;
                for (int h = 0; h < outs.size(); h++)
                {
                    outs[h].intensity = own && plan.blackout == false ? 1.0 : 0.0;
                    outs[h].color = LightColor::white(6500);
                }
                fixtureColor[rf.id] = LightColor::white(6500);
            }
            else if (plan.headTest && plan.houseLights == false)
            {
                double light = 1.0;
                testHeads(plan, s, rf, rig, dt, st, light);
                st.hasTarget = false;
                beamScale = 1.0;
                for (int h = 0; h < outs.size(); h++)
                {
                    outs[h].intensity = plan.blackout ? 0.0 : light;
                    outs[h].color = LightColor::white(6500);
                }
                fixtureColor[rf.id] = LightColor::white(6500);
            }
            else
                aim(rf, target, rig, speed, dt, st);
            // through the crowd only while the beam really moves, and not at full power
            const bool crowd = (plan.move.path != PathNone && plan.move.zone == ZoneCrowd)
                    || (blending && m_from.move.path != PathNone && m_from.move.zone == ZoneCrowd);
            if (crowd && st.target.y > 0.3 && st.target.z < rig.eyeHigh() && plan.houseLights == false && plan.headTest == false)
                beamScale *= 0.7 * smooth01((std::hypot(st.panVel, st.tiltVel) - 5.0) / 14.0);
            // the way to the performer and back is dark, too
            if (st.away && (focus <= 0.02 || focus >= 0.98) && aimError(rf, st) < 5.0)
                st.away = false;
            if (plan.houseLights || plan.headTest || plan.focusTest.on || halted(plan.look))
                st.away = false;
            st.awayLight = qBound(0.0, st.awayLight + (st.away ? -dt : dt) / 0.25, 1.0);
            beamScale *= m_hopLight * st.awayLight;
            floor *= m_hopLight * st.awayLight;
            if (plan.houseLights)
                beamScale = 0.0;
            // while the heads are with the DJ (or on their way) none of them blinds him
            if (plan.djMoment != DjNone || focus > 0.0)
                beamScale *= clearOfFace(rf, beamDirection(rf, st.pan, st.tilt, rig), rig);
        }

        // dip for colour wheel changes (24.3)
        if (st.dipUntilMs > s.nowMs)
            beamScale = 0.0;

        FixtureOutput fo;
        fo.fixtureId = rf.id;
        double maxI = 0;
        for (int h = 0; h < outs.size(); h++)
        {
            outs[h].intensity = qMax(floor, outs[h].intensity * beamScale) * master;
            const bool pixel = rf.heads.isEmpty() == false && rf.heads.at(h).emitter.field >= 0;
            if (rf.noDimmerChannel && outs[h].intensity < (pixel ? 0.02 : 0.08))
                outs[h].intensity = 0.0; // 8 % minimum (24.8), tails of LED rows fade out softly
            maxI = qMax(maxI, outs[h].intensity);
        }
        const double white = clamp01(whiteBarLevel.value(rf.id, 0.0) * master);
        fo.intensity = maxI;
        fo.color = fixtureColor.value(rf.id).toRgb();
        fo.whiteBar = white;

        // --- DMX encoding ---
        Fixture *fx = rf.fixture;
        for (const QPair<quint32, int> &fixed : rf.fixed)
            put(frame, rf, fixed.first, fixed.second);
        for (quint32 ch : rf.lamp)
            put(frame, rf, ch, lampOnValue(fx->channel(ch)));
        for (quint32 ch : rf.shutter)
            put(frame, rf, ch, shutterOpenValue(fx->channel(ch)));
        for (quint32 ch : rf.strobe)
            put(frame, rf, ch, shutterOpenValue(fx->channel(ch)));
        for (quint32 ch : rf.whiteBarStrobe)
            put(frame, rf, ch, shutterOpenValue(fx->channel(ch)));
        for (quint32 ch : rf.whiteBarPulse)
            put(frame, rf, ch, shutterOpenValue(fx->channel(ch)));
        for (quint32 ch : rf.whiteBarDimmer)
            put(frame, rf, ch, dimmerValue(fx->channel(ch), white));
        for (quint32 ch : rf.zoom)
            put(frame, rf, ch, presetZoomValue(fx->channel(ch), plan.move.zoom));

        // Typhoon dimmer curve: afterglow for WARM/BLINDER, standard else; change only in the dark
        if (rf.dimmerCurve.isEmpty() == false)
        {
            const int want = (rf.role == RoleWarm || rf.role == RoleBlinder) ? 125 : 25;
            if (st.curve < 0 || (st.curve != want && maxI < 0.02))
                st.curve = want;
            for (quint32 ch : rf.dimmerCurve)
                put(frame, rf, ch, st.curve);
        }

        const bool headDimmers = [&rf]()
        {
            for (const RigHead &h : rf.heads)
                if (h.hasDimmer) return true;
            return false;
        }();
        const double masterDim = headDimmers ? (maxI > 0 ? 1.0 : 0.0) : maxI;
        for (quint32 ch : rf.dimmer)
            put(frame, rf, ch, dimmerValue(fx->channel(ch), masterDim));
        for (quint32 ch : rf.dimmerFine)
            put(frame, rf, ch, int(std::lround(frac(masterDim * 255.0) * 255.0)));

        for (int h = 0; h < rf.heads.size(); h++)
        {
            const RigHead &head = rf.heads.at(h);
            const EmitterOut &o = outs.at(qMin(h, outs.size() - 1));
            const double hi = o.intensity;
            for (quint32 ch : head.dimmer)
                put(frame, rf, ch, dimmerValue(fx->channel(ch), hi));
            for (quint32 ch : head.lamp)
                put(frame, rf, ch, lampOnValue(fx->channel(ch)));
            if (head.hasColor() || head.white.isEmpty() == false || head.amber.isEmpty() == false
                    || head.uv.isEmpty() == false)
            {
                // colour scaling: by the head level when no dimmer handles it
                double scale = 1.0;
                if (head.hasDimmer == false && rf.hasMasterDimmer == false)
                    scale = hi;
                else if (head.hasDimmer == false && rf.hasMasterDimmer && maxI > 1e-4)
                    scale = hi / maxI;
                if (hi <= 0.0)
                    scale = 0.0;
                const ChannelMix m = mixColor(o.color, head, rf.hasWhite, rf.hasAmber, rf.hasUv);
                auto out = [&](const QList<quint32> &chs, double v)
                {
                    for (quint32 ch : chs)
                        put(frame, rf, ch, int(std::lround(clamp01(v * scale) * 255.0)));
                };
                if (head.cyan.isEmpty() == false || head.magenta.isEmpty() == false)
                {
                    out(head.cyan, 1.0 - m.r);
                    out(head.magenta, 1.0 - m.g);
                    out(head.yellow, 1.0 - m.b);
                }
                out(head.red, m.r);
                out(head.green, m.g);
                out(head.blue, m.b);
                out(head.white, m.w);
                out(head.amber, m.a);
                out(head.uv, m.uv);
            }
        }

        // colour wheel / macro (nearest slot, change only dark or on a beat with a dip)
        if (rf.colorWheel.isEmpty() == false && rf.wheelSlots.isEmpty() == false)
        {
            const LightColor want = fixtureColor.value(rf.id);
            int best = rf.wheelOffValue;
            if (want.isWhite())
            {
                for (const WheelSlot &ws : rf.wheelSlots)
                    if (ws.color.isWhite()) { best = ws.value; break; }
            }
            else
            {
                double bestD = 1e9;
                for (const WheelSlot &ws : rf.wheelSlots)
                {
                    if (ws.color.isWhite())
                        continue;
                    double d = qAbs(hueDelta(ws.color.hue, want.hue)) + (1.0 - ws.color.sat) * 30.0;
                    if (want.hue >= 300.0 && want.hue <= 345.0
                            && (ws.name.contains("Violet") || ws.name.contains("Red") || ws.name == "R+B"))
                        d -= 15.0;
                    if (d < bestD)
                    {
                        bestD = d;
                        best = ws.value;
                    }
                }
                if (bestD > 35.0 && rf.model != ModelDerby)
                {
                    for (const WheelSlot &ws : rf.wheelSlots)
                        if (ws.color.isWhite()) { best = ws.value; break; }
                }
            }
            if (rf.model == ModelDerby && maxI < 0.3)
                best = 0; // Derby has no dimmer: off
            // the wheel is mechanical: at full light it changes once per bar at most
            const qint64 rest = qint64(qMax(1500.0, s.beatsPerBar * s.beatSec * 950.0));
            if (st.wheel < 0 || maxI < 0.05)
                st.wheel = best;
            else if (best != st.wheel && s.isBeat && (st.wheelMs < 0 || s.nowMs - st.wheelMs >= rest))
            {
                st.wheel = best;
                st.wheelMs = s.nowMs;
                st.dipUntilMs = s.nowMs + 60;
            }
            for (quint32 ch : rf.colorWheel)
                put(frame, rf, ch, st.wheel);
        }
        else if (rf.colorWheel.isEmpty() == false)
        {
            for (quint32 ch : rf.colorWheel)
                put(frame, rf, ch, rf.wheelOffValue);
        }

        renderGobos(plan, s, rf, rig, maxI, dt, st, frame);
        for (quint32 ch : rf.motor)
        {
            // Derby motor: rotation speed follows energy; fixed index when calm
            const int v = maxI > 0.3 ? int(lerp(140.0, 230.0, clamp01(s.energy))) : 10;
            put(frame, rf, ch, v);
        }

        if (rf.isMover && st.pan >= 0)
        {
            put16(frame, rf, rf.pan, rf.panFine, st.pan);
            put16(frame, rf, rf.tilt, rf.tiltFine, st.tilt);
            fo.pan = st.pan;
            fo.tilt = st.tilt;
        }
        st.lastOutMs = s.nowMs;
        m_outputs << fo;
    }

    // atmosphere fixtures
    for (const RigFixture &rf : fixtures)
    {
        if (rf.role != RoleAtmos)
            continue;
        for (const QPair<quint32, int> &fixed : rf.fixed)
            put(frame, rf, fixed.first, fixed.second);
        const double level = rf.fixtureClass == ClassHazer ? plan.haze : plan.fog;
        for (int i = 0; i < rf.smoke.size(); i++)
        {
            const quint32 ch = rf.smoke.at(i);
            int v = int(std::lround(clamp01(level) * 255.0));
            if (rf.fixtureClass == ClassHazer && i > 0)
                v = level > 0 ? 200 : 0; // fan channel
            put(frame, rf, ch, v);
        }
        for (quint32 ch : rf.dimmer)
            put(frame, rf, ch, int(std::lround(clamp01(level) * 255.0)));
        FixtureOutput fo;
        fo.fixtureId = rf.id;
        fo.intensity = level;
        m_outputs << fo;
    }

    double other = 0.0;
    for (const FixtureOutput &fo : m_outputs)
        if (fo.pan < 0.0)
            other = qMax(other, fo.intensity);
    m_otherLight = qMax(other, m_otherLight * std::exp(-dt / 1.5));

    m_last = plan;
    m_hasLast = true;
    return frame;
}

} // namespace MusicMode
