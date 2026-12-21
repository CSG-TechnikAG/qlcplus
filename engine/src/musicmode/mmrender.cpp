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
    const double fallbackZ[] = { tz, qMin(tz, hz), hz - 1.0, 0.0 };
    for (int attempt = 0; attempt < 4; attempt++)
    {
        const double pz = fallbackZ[attempt];
        const double r = std::sqrt((tx - hx) * (tx - hx) + (ty - hy) * (ty - hy));
        const double pan = std::atan2(ty - hy, tx - hx);
        const double tilt = std::atan2(r, hz - pz);
        const QPair<double, double> branches[2] = {
            QPair<double, double>(pan, tilt), QPair<double, double>(pan + M_PI, -tilt) };
        QList<QPair<double, double> > pairs;
        for (int b = 0; b < 2; b++)
        {
            const QList<double> pans = angleToDmxValues(branches[b].first, panK, panT);
            const QList<double> tilts = angleToDmxValues(branches[b].second, tiltK, tiltT);
            for (double pv : pans)
                for (double tv : tilts)
                    pairs.append(qMakePair(pv, tv));
        }
        if (pairs.isEmpty())
            continue;
        QPair<double, double> best = pairs.first();
        double bestCost = 1e30;
        for (const QPair<double, double> &pr : pairs)
        {
            const double cost = (prevPan >= 0.0 && prevTilt >= 0.0)
                    ? qAbs(pr.first - prevPan) + qAbs(pr.second - prevTilt)
                    : qAbs(pr.first - 127.5) + qAbs(pr.second - 127.5);
            if (cost < bestCost)
            {
                bestCost = cost;
                best = pr;
            }
        }
        panValue = best.first;
        tiltValue = best.second;
        return true;
    }
    return false;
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

int goboRotationValue(const QLCChannel *ch, bool rotating)
{
    if (ch == NULL)
        return 0;
    if (rotating)
    {
        for (QLCCapability *cap : ch->capabilities())
        {
            const QString n = cap->name().toLower();
            if (cap->preset() == QLCCapability::RotationClockwiseSlowToFast
                    || (n.contains("clockwise") && n.contains("counter") == false && n.contains("slow to fast")))
                return int(lerp(cap->min(), cap->max(), 0.15));
            if (cap->preset() == QLCCapability::RotationClockwiseFastToSlow
                    || (n.contains("clockwise") && n.contains("counter") == false && n.contains("fast to slow")))
                return int(lerp(cap->min(), cap->max(), 0.85));
            if ((n.contains("rotat") || n.contains("spin")) && n.contains("stop") == false
                    && cap->preset() != QLCCapability::RotationStop)
                return int(lerp(cap->min(), cap->max(), 0.15));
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
    if (rf.config.allChannels == false && rf.config.allowedChannels.contains(ch) == false)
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
    m_blendStartBeat = 0;
    m_blendStartMs = 0;
    m_blendBeats = 0;
    m_accents.clear();
    m_kicks.clear();
    m_snares.clear();
    m_hats.clear();
    m_stutterAnchor = 0;
    m_stutterOn = false;
    m_darkSinceMs = -1;
    m_lastMs = 0;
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
                                                       : (e.checker + head) & 1;
        return (index & 1) == parity;
    }
    case AltSequential:
    case AltRandomNr:
    {
        const int groups = 4;
        int g = qBound(0, int(std::floor(emitterU(e, rig, false) * groups)), groups - 1);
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
    if (c.pulseOn == EvSnare) list = &m_snares;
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

double Renderer::pixelValue(const ShowPlan &p, const RoleCard &c, double u, int head, quint32 key,
                            const MusicalState &s) const
{
    double t = s.beat;
    if (p.stutter && m_stutterOn)
        t = m_stutterAnchor + std::fmod(qMax(0.0, t - m_stutterAnchor), qMax(0.125, p.stutterBeats));
    const int n = 8;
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
            pos = frac(double(m_kicks.size()) / n); // step on kicks (tunnel)
        else if (c.pixel == PixBounce)
        {
            const double ph = frac(t / (step * n * 2.0)) * 2.0;
            pos = ph <= 1.0 ? ph : 2.0 - ph;
        }
        else
            pos = frac(std::floor(t / step) / n);
        double d = frac(u - pos + 1.0);
        if (c.pixel == PixComet)
        {
            d = frac(pos - u + 1.0);
            return d < 0.6 ? std::exp(-d * n * 0.6) : 0.06;
        }
        d = qMin(d, 1.0 - d);
        return qMax(0.1, 1.0 - d * n);
    }
    case PixWave:
        return 0.5 + 0.5 * std::sin(2.0 * M_PI * (u - t / qMax(0.25, c.pixelBeats)));
    case PixCenterOut:
    case PixOutCenter:
    {
        const double r = qAbs(u - 0.5) * 2.0;
        double ph = frac(t / qMax(0.25, c.pixelBeats));
        if (c.pixel == PixOutCenter)
            ph = 1.0 - ph;
        return qMax(0.1, 1.0 - qAbs(r - ph) * 4.0);
    }
    case PixSparkle:
    {
        const quint32 h = hashMix(hashMix(key, quint32(head)), quint32(std::floor(t * 4.0)));
        return hashUnit(h) < qMax(0.05, c.pixelParam) ? 1.0 : 0.15;
    }
    case PixVuMeter:
        return u <= s.energyFast ? 1.0 : 0.05;
    case PixFillProgress:
        return u <= c.pixelParam + 1e-3 ? 1.0 : 0.05;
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
        m *= e.zn <= p.heightRise + 0.15 ? 1.0 : 0.35;
    return m;
}

Renderer::EmitterOut Renderer::baseEmitter(const ShowPlan &p, const RoleCard &c, const RigFixture &rf,
                                           const Emitter &e, int head, int heads, const MusicalState &s,
                                           const Rig &rig) const
{
    Q_UNUSED(heads)
    EmitterOut out;
    const double u = emitterU(e, rig, p.reverse);
    out.color = slotColor(p, c, e, u, head, s);
    double I = c.intensity;
    if (I <= 0.0 && c.sparkle <= 0.0)
        return out;

    if (c.breathBars > 0)
    {
        const double period = c.breathBars * qMax(1, s.beatsPerBar);
        I *= 1.0 - c.breathDepth * (0.5 + 0.5 * std::cos(2.0 * M_PI * s.beat / period));
    }
    if (c.pulseDepth > 0 && c.pulseOn >= 0 && p.beatCoupled)
    {
        const double env = pulseEnvelope(p, c, e, head, s, rig);
        I *= 1.0 - c.pulseDepth + c.pulseDepth * env;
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
    I *= pixelValue(p, c, u, head, rf.id, s);
    if (c.sparkle > 0 && m_hats.isEmpty() == false)
    {
        const double since = s.beat - m_hats.last();
        const quint32 h = hashMix(hashMix(rf.id, quint32(head)), quint32(m_hats.size()));
        if (since >= 0 && since < 0.25 && hashUnit(h) < c.sparkle * (0.5 + s.energy))
            I = qMax(I, envelopeValue(EnvSnap, since, s.beatSec) * qMax(0.6, c.intensity));
    }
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

Vec3 Renderer::moveTarget(const ShowPlan &p, const MoveCard &m, const RigFixture &rf, const MusicalState &s,
                          const Rig &rig, bool focus) const
{
    const Vec3 P = rf.emitter.pos;
    if (focus)
    {
        if (p.focusTarget == PosFloor)
            return Vec3(0.0, rig.danceFloorCenter().y * 0.7, 0.0);
        return rig.djPoint();
    }
    int preset = m.preset;
    if (m.shape == ShapeStep && m.steps.isEmpty() == false)
    {
        const int idx = int(std::floor(s.beat / qMax(0.5, m.stepBeats)));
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
    const double feel = s.bpm > 1 ? s.feelBpm / s.bpm : 1.0;
    double phase = (s.beat * feel) / qMax(0.5, m.cycleBeats);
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

Vec3 Renderer::beamSafety(const ShowPlan &p, const RigFixture &rf, const Vec3 &target, const Rig &rig,
                          double &intensityScale) const
{
    // 19.3: narrow beams never enter the eye-level band above the audience
    Vec3 t = target;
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

void Renderer::aim(const RigFixture &rf, const Vec3 &target, const Rig &rig, FixtureState &st) const
{
    double panV = -1, tiltV = -1;
    if (rf.calibrated)
    {
        const Vec3 w = rig.toWorld(target);
        if (aimCalibrated(rf.worldPos.x, rf.worldPos.y, rf.worldPos.z, rf.panK, rf.panT, rf.tiltK, rf.tiltT,
                          w.x, w.y, w.z, st.pan, st.tilt, panV, tiltV) == false)
            panV = -1;
    }
    if (panV < 0)
    {
        const Vec3 v = target - rf.emitter.pos;
        const bool hanging = rf.mounting == MountHanging;
        const double planar = v.planar();
        const double theta = qRadiansToDegrees(std::atan2(planar, hanging ? -v.z : v.z));
        double pan = qRadiansToDegrees(std::atan2(v.x, v.y)) - rf.yaw;
        const double panMax = qMax(90, rf.panMax);
        const double tiltMax = qMax(90, rf.tiltMax);
        double tilt = theta;
        if (tilt > tiltMax / 2.0)
        {
            // beyond the tilt range: flip pan by 180 deg and tilt the other way
            pan += 180.0;
            tilt = -tilt;
        }
        while (pan > panMax / 2.0) pan -= 360.0;
        while (pan < -panMax / 2.0) pan += 360.0;
        // choose the pan alias closest to the previous value
        if (st.pan >= 0)
        {
            const double prevDeg = (st.pan / 255.0 - 0.5) * panMax;
            for (double alt : { pan - 360.0, pan + 360.0 })
                if (qAbs(alt) <= panMax / 2.0 && qAbs(alt - prevDeg) < qAbs(pan - prevDeg))
                    pan = alt;
        }
        const double range = rf.config.movementRange / 100.0;
        double pn = qBound(-0.5, pan / panMax * range, 0.5);
        double tn = qBound(-0.5, tilt / tiltMax * range, 0.5);
        if (rf.config.invertPan) pn = -pn;
        if (rf.config.invertTilt) tn = -tn;
        panV = (0.5 + pn) * 255.0;
        tiltV = (0.5 + tn) * 255.0;
    }
    st.pan = panV;
    st.tilt = tiltV;
}

/*****************************************************************************
 * Frame
 *****************************************************************************/

DmxFrame Renderer::render(const ShowPlan &plan, const MusicalState &s, const Rig &rig)
{
    DmxFrame frame;
    m_outputs.clear();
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

    // base look crossfade
    if (m_hasLast == false)
    {
        m_from = plan;
        m_blendBeats = 0;
    }
    else if (plan.lookChanged || plan.paletteChanged)
    {
        m_from = m_last;
        m_blendStartBeat = s.beat;
        m_blendStartMs = s.nowMs;
        m_blendBeats = qMax(plan.blendBeats, plan.paletteChanged ? 8.0 : 0.0);
    }
    double blend = 1.0;
    if (m_blendBeats > 0.0)
        blend = smooth01(beatsSince(m_blendStartBeat, m_blendStartMs, s) / m_blendBeats);
    const bool blending = blend < 0.999;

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
    QHash<quint32, bool> focusUse;
    double totalWeight = 0;

    const QList<RigFixture> &fixtures = rig.fixtures();
    for (int fi = 0; fi < fixtures.size(); fi++)
    {
        const RigFixture &rf = fixtures.at(fi);
        if (rf.role == RoleAtmos)
            continue;
        FixtureState &st = m_state[rf.id];

        int role = rf.role;
        bool focus = false;
        if (plan.focusTarget >= 0 && rf.hasRole(RoleFocus)
                && plan.roles[RoleFocus].intensity > plan.roles[role].intensity)
        {
            role = RoleFocus;
            focus = true;
        }
        // strobe hybrids: segments render the PIXEL role, the white bar is the strobe
        int headRole = role;
        if (rf.role == RoleStrobe && rf.hasRole(RolePixel) && rf.heads.size() > 1)
            headRole = RolePixel;
        focusUse[rf.id] = focus;

        const int hc = qMax(1, rf.heads.size());
        QVector<EmitterOut> outs(hc);
        double fixtureMax = 0;
        LightColor fixtureCol;
        for (int h = 0; h < hc; h++)
        {
            const Emitter &e = rf.heads.isEmpty() ? rf.emitter : rf.heads.at(h).emitter;
            EmitterOut o = baseEmitter(plan, plan.roles[headRole], rf, e, h, hc, s, rig);
            if (blending)
            {
                const EmitterOut f = baseEmitter(m_from, m_from.roles[headRole], rf, e, h, hc, s, rig);
                o.intensity = lerp(f.intensity, o.intensity, blend);
                o.color = LightColor::mix(f.color, o.color, blend);
            }
            o.intensity *= spatialMask(plan, headRole, e, rig);
            const double u = emitterU(e, rig, plan.reverse);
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
            fixtureMax = st.warm;
        }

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
        pd.level = qMax(fixtureMax, whiteBarLevel.value(rf.id, 0.0));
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
                const double limited = st.trough + 0.45;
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
    if (totalWeight > 0 && totalOut / totalWeight < 0.02 && operatorDark == false && plan.look != LookIdle)
    {
        if (m_darkSinceMs < 0)
            m_darkSinceMs = s.nowMs;
    }
    else
        m_darkSinceMs = -1;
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
        if (floorRole && (plan.blackout == false || plan.fullBlackout == false))
            floor = plan.ambientFloor;
        if (forceFloor && floorRole)
            floor = qMax(floor, 0.08);
        if (plan.blackout)
        {
            for (int h = 0; h < outs.size(); h++)
                outs[h].intensity = 0.0;
            whiteBarLevel[rf.id] = 0.0;
        }

        // movement
        double beamScale = 1.0;
        if (rf.isMover && rf.pan.isEmpty() == false)
        {
            Vec3 target;
            const bool focus = focusUse.value(rf.id, false);
            if (plan.houseLights)
                target = presetPoint(PosHome, rf, rig, FormNone);
            else if (plan.move.freeze && st.hasTarget && focus == false)
                target = st.target;
            else
                target = moveTarget(plan, plan.move, rf, s, rig, focus);
            if (blending && focus == false && plan.houseLights == false && m_from.move.freeze == false)
            {
                const Vec3 from = moveTarget(m_from, m_from.move, rf, s, rig, false);
                target = from + (target - from) * blend;
            }
            if (focus == false)
                target = beamSafety(plan, rf, target, rig, beamScale);
            st.target = target;
            st.hasTarget = true;
            aim(rf, target, rig, st);
            if (plan.houseLights)
                beamScale = 0.0;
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
            if (rf.noDimmerChannel && outs[h].intensity < 0.08)
                outs[h].intensity = 0.0; // 8 % minimum (24.8)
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
        for (quint32 ch : rf.focus)
            put(frame, rf, ch, 127);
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
            if (st.wheel < 0 || maxI < 0.05)
                st.wheel = best;
            else if (best != st.wheel && s.isBeat)
            {
                st.wheel = best;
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

        // gobos, prism
        if (rf.gobo1.isEmpty() == false || rf.gobo2.isEmpty() == false)
        {
            int g1 = rf.gobo1Open, g2 = rf.gobo2Open;
            const int cat = plan.houseLights ? int(GoboOpen) : plan.move.gobo;
            const bool rotating = cat == GoboRotating || plan.move.goboRotate;
            if (cat != GoboOpen)
            {
                const QList<GoboSlot> &pool = (rotating && rf.gobo2Slots.isEmpty() == false) ? rf.gobo2Slots : rf.gobo1Slots;
                QList<int> matches;
                for (const GoboSlot &gs : pool)
                    if (gs.category == cat || cat == GoboRotating)
                        matches << gs.value;
                if (matches.isEmpty())
                    for (const GoboSlot &gs : pool)
                        matches << gs.value;
                if (matches.isEmpty() == false)
                {
                    const int pick = matches.at(int(hashMix(rf.id, quint32(qMax(0, s.phraseIndex) / 2)) % quint32(matches.size())));
                    if (&pool == &rf.gobo2Slots) g2 = pick;
                    else g1 = pick;
                }
            }
            if (st.gobo1 < 0 || maxI < 0.05 || s.isDownbeat) st.gobo1 = g1;
            if (st.gobo2 < 0 || maxI < 0.05 || s.isDownbeat) st.gobo2 = g2;
            for (quint32 ch : rf.gobo1)
                put(frame, rf, ch, st.gobo1);
            for (quint32 ch : rf.gobo2)
                put(frame, rf, ch, st.gobo2);
            for (quint32 ch : rf.goboRotation)
                put(frame, rf, ch, goboRotationValue(fx->channel(ch), rotating && cat != GoboOpen));
        }
        for (quint32 ch : rf.prism)
            put(frame, rf, ch, plan.move.prism && plan.houseLights == false && rf.prismOn >= 0 ? rf.prismOn : rf.prismOff);
        for (quint32 ch : rf.prismRotation)
            put(frame, rf, ch, goboRotationValue(fx->channel(ch), false));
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

    m_last = plan;
    m_hasLast = true;
    return frame;
}

} // namespace MusicMode
