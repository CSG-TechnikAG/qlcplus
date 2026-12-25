/*
  Q Light Controller Plus
  visualstage.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "visualstage.h"

#include <cmath>

using namespace MusicMode;

/** How long after its moment a granted flash may still get brighter. */
static const double kFlashMs = 100.0;
static const int kSlots[5] = { SlotP1, SlotP2, SlotP3, SlotAcc, SlotFloor };

static const VisualSettings &comfort()
{
    static const VisualSettings settings;
    return settings;
}

VisualStage::VisualStage()
    : m_hasPlan(false), m_target(OutBlack), m_from{ 1, 0, 0, 0 }, m_now{ 1, 0, 0, 0 }, m_fadeStart(0), m_fadeMs(0)
    , m_openUntil(-1), m_transition(TransitionCut), m_changeMs(0), m_changeLength(0), m_fromBlack(true), m_colourMs(0)
    , m_colourLength(0), m_ms(-1), m_sceneSec(0), m_timeScale(1), m_mainMix(0), m_level{ }, m_vocal(0), m_energy(0), m_fx{ }
    , m_loopBeat(-1), m_loopSec(0), m_historyMs(0), m_history(128 * 4, 0.0f)
{
}

static double toLinear(double v)
{
    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}

QVector3D VisualStage::linear(const LightColor &colour)
{
    // no lamp for ultraviolet here: a deep violet stands for it (4)
    const QColor c = colour.uv ? QColor::fromHsvF(0.75f, 1.0f, 0.55f) : colour.toRgb();
    return QVector3D(float(toLinear(c.redF())), float(toLinear(c.greenF())), float(toLinear(c.blueF())));
}

static bool sameColour(const LightColor &a, const LightColor &b)
{
    return qAbs(hueDelta(a.hue, b.hue)) < 0.5 && qAbs(a.sat - b.sat) < 0.01 && a.uv == b.uv && a.cct == b.cct;
}

/** The next world. The old one goes on behind it until it is gone. */
void VisualStage::show(const SceneCard &card, int transition, double beats, double ms, bool cut)
{
    const bool dark = m_now[OutShow] < 0.02;
    const bool same = m_player.valid && card.family == m_player.card.family;
    m_before = m_player;
    m_player.card = card;
    m_player.startMs = ms;
    m_player.startBeat = m_clock.beatAt(ms);
    m_player.valid = true;
    m_player.density = card.density;
    if (same == false || cut)
    {
        m_player.camera.reset();
        m_player.zoom = 1.0;
        m_player.panX = m_player.panY = m_player.pitch = m_player.height = 0.0;
    }
    m_transition = cut || m_before.valid == false ? int(TransitionCut) : transition;
    m_changeMs = ms;
    m_changeLength = m_transition == TransitionCut ? 0.0 : beats * 60000.0 / qMax(40.0, m_plan.bpm);
    m_fromBlack = dark;
}

void VisualStage::take(const VisualPlan &plan)
{
    const bool first = m_hasPlan == false;
    m_plan = plan;
    m_hasPlan = true;
    m_clock.sync(plan.beat, plan.bpm, plan.running, plan.jumped, plan.nowMs);
    m_accents << plan.accents;

    // colours change on the grid, but never as a jump
    bool other = first;
    for (int i = 0; i < 5; i++)
    {
        const LightColor to = plan.palette.isValid() ? plan.palette.slot(kSlots[i], plan.rainbowStep) : LightColor(230, 0.6);
        other = other || sameColour(to, m_colourTo[i]) == false;
        m_colourTo[i] = to;
    }
    if (other)
    {
        for (int i = 0; i < 5; i++)
        {
            m_colourFrom[i] = first ? m_colourTo[i] : m_colours[i];
            m_colours[i] = m_colourFrom[i];
        }
        m_colourMs = double(plan.nowMs);
        m_colourLength = plan.sceneChanged && plan.transition == TransitionCut ? 1.0 : 60000.0 / qMax(40.0, plan.bpm);
    }

    // a hit may have opened this world already
    if (m_player.valid == false || (plan.scene.sameWorld(m_player.card) == false && (m_openUntil < 0.0 || plan.output == OutShow)))
        show(plan.scene, plan.transition, plan.transitionBeats, double(plan.nowMs), plan.jumped || first);
    else if (plan.scene.sameWorld(m_player.card))
        m_player.card = plan.scene;

    if (plan.output == OutShow)
        m_openUntil = -1.0;
    if (plan.output != m_target && m_openUntil < 0.0)
    {
        m_target = plan.output;
        m_fadeStart = double(plan.nowMs);
        m_fadeMs = 1000.0 * plan.fadeSec;
        for (int i = 0; i < 4; i++)
            m_from[i] = m_now[i];
    }
}

/** Camera grammar (7.3, catalog 6). Turning and flying keep the comfort limits. */
void VisualStage::move(Player &p, double ms, double dt, double beat, double beatSec)
{
    const SceneCard &c = p.card;
    const double since = qMax(0.0, beat - p.startBeat), bpb = qMax(1, m_plan.beatsPerBar);
    const double secs = (ms - p.startMs) / 1000.0, segment = 1.0 / (qMax(0.25, c.cameraBeats) * beatSec);
    const double phrase = 8.0 * bpb;
    CameraWish wish;
    wish.speed = 0.25 * segment;                    // nothing ever stands still in the depth
    double zoom = 1.0, panX = 0.0, panY = 0.0, pitch = 0.0, height = 0.0;
    double ease = 1.2;                              // seconds to a new place
    switch (c.camera)
    {
    case CamStatic: wish.speed = 0.1 * segment; break;
    case CamDrift:
        wish.speed = 0.12;
        panX = 0.03 * std::sin(0.11 * secs);
        panY = 0.02 * std::sin(0.083 * secs + 1.0);
        break;
    case CamDolly: wish.speed = segment; break;
    case CamFlyThrough:
        wish.speed = 1.3 * segment;
        panX = 0.10 * std::sin(2.0 * M_PI * since / (2.0 * phrase));
        panY = 0.05 * std::sin(2.0 * M_PI * since / (1.5 * phrase));
        wish.roll = 4.0 * std::sin(2.0 * M_PI * since / (2.0 * phrase));
        break;
    case CamOrbit: wish.yawRate = 360.0 / (qMax(4.0, 4.0 * c.cameraBeats) * beatSec); break;
    case CamArc:
    {
        // a part of a circle at the start of a phrase, then hold
        const double at = std::fmod(since, phrase) / phrase;
        wish.yawRate = at < 0.5 ? 70.0 / (0.5 * phrase * beatSec) * (int(since / phrase) % 2 ? -1.0 : 1.0) : 0.0;
        break;
    }
    case CamCrane: height = 0.45 * std::sin(0.5 * M_PI * qMin(1.0, since / (2.0 * phrase))) * (c.flow >= 0 ? 1.0 : -1.0); pitch = -0.12 * height; break;
    case CamTilt: pitch = 0.16 * std::sin(0.5 * M_PI * qMin(1.0, since / (2.0 * phrase))) * (c.flow >= 0 ? 1.0 : -1.0); break;
    case CamPushIn: zoom = 1.0 + 0.55 * (m_plan.buildProgress >= 0.0 ? smooth01(m_plan.buildProgress) : qMin(1.0, since / (2.0 * phrase))); break;
    case CamPullBack: zoom = 1.45 - 0.55 * smooth01(qMin(1.0, since / (2.0 * phrase))); break;
    case CamTrack: panX = 0.16 * std::sin(2.0 * M_PI * since / (2.0 * phrase)) * c.flow; break;
    case CamZoom2D: zoom = 1.0 + 0.35 * (0.5 - 0.5 * std::cos(M_PI * qMin(2.0, since / phrase))); break;
    case CamBreathe: zoom = 1.0 + 0.08 * std::sin(2.0 * M_PI * since / phrase); break;
    case CamBeatStep:
    {
        // one step per beat, and still in between
        const int step = int(std::floor(since / qMax(1.0, 0.5 * c.cameraBeats)));
        wish.speed = 0.0;
        zoom = 1.0 + 0.10 * ((step % 4) / 3.0);
        panX = 0.05 * ((step / 2) % 3 - 1) * c.flow;
        ease = 0.06;
        break;
    }
    case CamHandheld:
        panX = 0.012 * (std::sin(1.3 * secs) + 0.6 * std::sin(2.17 * secs + 2.0));
        panY = 0.010 * (std::sin(1.1 * secs + 1.0) + 0.6 * std::sin(1.93 * secs));
        break;
    case CamFollow: panY = 0.22 * (m_plan.mods.hookPlace - 0.5); panX = 0.08 * std::sin(2.0 * M_PI * since / phrase); ease = 0.5; break;
    case CamRevealRise: height = -0.6 * (1.0 - smooth01(since / phrase)); pitch = 0.25 * (1.0 - smooth01(since / phrase)); break;
    case CamDollyZoom: wish.speed = 1.5 * segment; zoom = 1.0 - 0.35 * smooth01(qMax(0.0, m_plan.buildProgress)); break;
    case CamTopDown: pitch = -0.9; height = 0.4; wish.yawRate = 3.0; break;
    case CamSpiralIn: zoom = 1.0 + 0.5 * smooth01(qMax(0.0, m_plan.buildProgress)); wish.roll = 12.0 * smooth01(qMax(0.0, m_plan.buildProgress)); wish.speed = segment; break;
    case CamRoll: wish.roll = 10.0 * std::sin(2.0 * M_PI * since / (2.0 * phrase)); wish.speed = segment; break;
    default: break;
    }
    // what rises in the music lifts the camera, what falls lets it dive (6, CANYON)
    const double lift = m_plan.mods.riser - m_plan.mods.downlifter;
    if (c.family == SceneCanyon || c.family == SceneCityFly)
    {
        height += (c.family == SceneCanyon ? 0.55 : 0.30) * lift;
        pitch -= 0.10 * lift;
    }
    else if (c.camera == CamCrane || c.camera == CamTilt || c.camera == CamRevealRise)
    {
        height += 0.25 * lift;
    }
    // every cut shows the same world from somewhere else (SNAP)
    if (c.angle > 0)
    {
        const quint32 h = hashMix(c.seed, quint32(c.angle));
        zoom *= 0.85 + 0.5 * hashUnit(h);
        panX += 0.14 * (hashUnit(h ^ 1u) - 0.5);
        height += 0.3 * (hashUnit(h ^ 2u) - 0.3);
        ease = 0.03;
    }
    const double slow = clamp01(m_timeScale);
    wish.speed *= c.speed * slow * (c.flow >= 0 ? 1.0 : 1.0);
    wish.yawRate *= c.speed * slow * c.flow;
    p.camera.step(dt, wish, beat, beatSec, int(bpb), m_plan.strictComfort, comfort());
    const double k = dt <= 0.0 ? 0.0 : 1.0 - std::exp(-dt / ease);
    p.zoom += (zoom - p.zoom) * k;
    p.panX += (panX - p.panX) * k;
    p.panY += (panY - p.panY) * k;
    p.pitch += (pitch - p.pitch) * k;
    p.height += (height - p.height) * k;
    p.density += (c.density - p.density) * clamp01(dt / 0.5);
}

/** The slots of the palette after the colour treatment (catalog 10). The hues stay those of the show. */
void VisualStage::colours(const SceneCard &card, SceneFrame &f) const
{
    LightColor c[5];
    for (int i = 0; i < 5; i++)
        c[i] = m_colours[i];
    double light[5] = { 1, 1, 1, 1, 1 };
    auto warmth = [](const LightColor &x) { return x.isWhite() ? 0.3 : std::cos((x.hue - 40.0) * M_PI / 180.0); };
    auto sort = [&](bool warm)
    {
        for (int i = 0; i < 2; i++)
            for (int k = 0; k < 2 - i; k++)
                if ((warmth(c[k]) < warmth(c[k + 1])) == warm)
                    qSwap(c[k], c[k + 1]);
        c[4] = c[0];
        c[4].sat *= 0.7;
        light[2] = 0.6;
    };
    if (card.swap)
        qSwap(c[0], c[1]);
    switch (card.treatment)
    {
    case TreatMono:
        c[1] = c[2] = c[3] = c[4] = c[0];
        c[1].sat = c[0].sat * 0.85;
        c[3].sat = c[0].sat * 0.35;
        light[2] = 0.35;
        light[0] = 0.7;
        break;
    case TreatDuo: c[1] = c[3]; c[2] = c[0]; light[2] = 0.5; break;
    case TreatAccentOnBlack: light[0] = 0.10; light[1] = 0.22; light[2] = 0.08; light[4] = 0.0; break;
    case TreatWarm: sort(true); break;
    case TreatCold: sort(false); break;
    case TreatLightMatch:
    {
        // the colour that most of the lamps have now
        double r = 0, g = 0, b = 0;
        for (const LightRay &ray : m_plan.mods.rays)
        {
            r += ray.r * ray.level;
            g += ray.g * ray.level;
            b += ray.b * ray.level;
        }
        const double top = qMax(r, qMax(g, b));
        if (top > 0.05)
        {
            const QColor q = QColor::fromRgbF(float(r / top), float(g / top), float(b / top));
            c[0] = LightColor(qMax(0.0, double(q.hueF())) * 360.0, q.saturationF());
        }
        break;
    }
    case TreatBlackWhite:
        c[0] = LightColor::white(5600);
        c[1] = LightColor::white(6500);
        c[2] = LightColor::white(4500);
        c[4] = LightColor::white(6500);
        light[2] = 0.4;
        light[0] = 0.7;
        break;
    case TreatArtwork:
        // the cover only colours what lies behind everything else
        f.back = linear(LightColor(m_plan.mods.coverHue, qMin(0.55, 0.6 * m_plan.mods.coverSat)));
        break;
    case TreatPastel:
        for (LightColor &x : c)
            x.sat *= 0.45;
        break;
    default: break;
    }
    // pure blue and violet are nearly black on a projector: a little white makes them carry
    auto seen = [](const LightColor &x)
    {
        const QVector3D v = linear(x);
        const float luma = 0.2126f * v.x() + 0.7152f * v.y() + 0.0722f * v.z(), lack = qMax(0.0f, 1.0f - luma / 0.18f);
        return v + (QVector3D(1, 1, 1) - v) * 0.16f * lack;
    };
    f.p1 = seen(c[0]) * float(light[0]);
    f.p2 = seen(c[1]) * float(light[1]);
    f.p3 = seen(c[2]) * float(light[2]);
    f.acc = linear(c[3]) * float(light[3]);
    f.floor = linear(c[4]) * float(light[4]);
    f.main = seen(LightColor::mix(c[0], c[1], m_mainMix)) * float(lerp(light[0], light[1], m_mainMix));
}

SceneFrame VisualStage::picture(const Player &p, double beat, double beatSec) const
{
    SceneFrame f;
    const SceneCard &c = p.card;
    f.family = c.family;
    f.variant = c.variant;
    f.seed = hashUnit(c.seed);
    f.density = p.density;
    f.complexity = c.complexity;
    f.glow = c.glow;
    const double angle = c.angle > 0 ? 50.0 * (hashUnit(hashMix(c.seed, quint32(c.angle)) ^ 3u) - 0.5) : 0.0;
    f.yaw = (p.camera.yaw() + angle) * M_PI / 180.0;
    f.roll = p.camera.roll() * M_PI / 180.0;
    f.pitch = p.pitch;
    f.height = p.height;
    f.travel = p.camera.travel();
    f.zoom = p.zoom;
    f.panX = p.panX;
    f.panY = p.panY;
    // sharp in front while somebody sings, behind it in between (RACK_FOCUS)
    f.focus = c.camera == CamRackFocus ? 0.75 * (1.0 - smooth01(2.2 * m_vocal)) : 0.0;
    f.flow = c.flow;
    f.composition = c.composition;
    f.beats = qMax(0.0, beat - p.startBeat);
    Q_UNUSED(beatSec)
    colours(c, f);
    return f;
}

/** A hit of the drums some time ago. */
static double struck(double ms, const VisualPulse &pulse, double decayMs)
{
    const double since = ms - pulse.ms;
    return since < 0.0 || since > 8.0 * decayMs ? 0.0 : pulse.strength * std::exp(-since / decayMs);
}

StageFrame VisualStage::frame(double ms)
{
    StageFrame f;
    if (m_hasPlan == false)
        return f;
    const double dt = m_ms < 0.0 ? 0.0 : qBound(0.0, (ms - m_ms) / 1000.0, 0.25);
    m_ms = qMax(m_ms, ms);
    const double beatMs = 60000.0 / qMax(40.0, m_plan.bpm), beatSec = beatMs / 1000.0;
    const VisualMods &mods = m_plan.mods;

    f.beat = m_clock.beatAt(ms);
    f.beatsPerBar = qMax(1, m_plan.beatsPerBar);
    f.beatPulse = m_plan.running ? envelopeValue(EnvPulse, frac(f.beat), beatSec) * m_plan.scene.beatDepth : 0.0;

    // accents: from their own time on, not from the arrival of the plan
    double effects[VisualEffectCount] = { }, freeze = 0.0;
    for (int i = m_accents.size() - 1; i >= 0; i--)
    {
        const VisualAccent a = m_accents.at(i);
        const double since = ms - double(a.ms), beats = since / beatMs;
        if (since < 0.0)
            continue;
        const double length = qMax(a.beats, envelopeLengthBeats(a.envelope, beatSec));
        if (beats > qMax(1.0, length))
        {
            m_accents.removeAt(i);
            continue;
        }
        if (a.opens && since < 500.0 && m_plan.hasNext && m_plan.nowMs < a.ms + 100 && m_plan.next.sameWorld(m_player.card) == false)
            show(m_plan.next, m_plan.nextTransition, m_plan.nextTransitionBeats, double(a.ms), false);
        if (a.opens && since < 500.0 && m_target != OutShow && m_openUntil < 0.0 && m_plan.output == OutBlack)
        {
            m_target = OutShow;
            m_fadeStart = double(a.ms);
            m_fadeMs = a.flash ? 0.0 : beatMs;
            m_openUntil = double(a.ms) + 500.0;
            for (int w = 0; w < 4; w++)
                m_from[w] = m_now[w];
        }
        const double value = a.strength * envelopeValue(a.envelope, beats, beatSec);
        if (a.hook >= 0 && a.hook < AccentHookCount)
            f.hooks[a.hook] = qMax(f.hooks[a.hook], a.hook == HookGap || a.hook == HookFreeze ? (beats < a.beats ? a.strength : 0.0) : value);
        if (a.hook == HookFreeze && beats < a.beats)
            freeze = 1.0;
        const bool big = a.hook == HookHit || a.flash;
        f.hit = qMax(f.hit, value * (big ? 1.0 : (a.hook == HookPulse ? 0.35 : 0.15)));
        if ((a.hook == HookHit || a.hook == HookShockwave) && beats < 0.75)
            f.shock = qMax(f.shock, beats / 0.75);
        if (a.effect >= 0 && a.effect < VisualEffectCount)
            effects[a.effect] = qMax(effects[a.effect], value);
        // a short shake with the biggest hits (20.4)
        if (a.hook == HookHit && a.opens && m_plan.energyBand >= 5 && beats < 0.5)
            f.shake = (m_plan.strictComfort ? 0.01 : 0.02) * a.strength * (1.0 - beats / 0.5);
        if (a.flash)
        {
            f.flashAllowed = f.flashAllowed || since <= kFlashMs;
            f.peak = f.peak || beats <= 1.0;
        }
    }
    // the plan behind the hit never came: dark again
    if (m_openUntil >= 0.0 && ms > m_openUntil)
    {
        m_openUntil = -1.0;
        m_target = m_plan.output;
        m_fadeStart = ms;
        m_fadeMs = 200.0;
        for (int w = 0; w < 4; w++)
            m_from[w] = m_now[w];
    }

    const double t = m_fadeMs <= 0.0 ? 1.0 : clamp01((ms - m_fadeStart) / m_fadeMs);
    for (int w = 0; w < 4; w++)
        f.weights[w] = m_now[w] = lerp(m_from[w], w == m_target ? 1.0 : 0.0, t);

    // time of the picture
    const double wanted = m_plan.timeScale * (1.0 - freeze);
    m_timeScale = freeze > 0.0 ? 0.0 : m_timeScale + (wanted - m_timeScale) * clamp01(dt / 0.4);
    m_mainMix += (m_plan.mainMix - m_mainMix) * clamp01(dt / 0.25);
    m_sceneSec += dt * m_timeScale * m_plan.scene.speed;
    f.sceneSec = m_sceneSec;
    f.wallSec = ms / 1000.0;
    // a roll of the DJ repeats a piece of the picture as well (STUTTER)
    const double loop = m_plan.effects.value(FxStutter) > 0.5 ? (m_plan.stutterBeats > 0.0 ? m_plan.stutterBeats : 0.5) : 0.0;
    if (loop >= 0.25)
    {
        if (m_loopBeat < 0.0)
        {
            m_loopBeat = std::floor(f.beat / loop) * loop;
            m_loopSec = m_sceneSec;
        }
        const double at = std::fmod(qMax(0.0, f.beat - m_loopBeat), loop);
        f.beat = m_loopBeat + at;
        f.sceneSec = m_loopSec + at * beatSec;
    }
    else
    {
        m_loopBeat = -1.0;
    }
    f.bar = frac(f.beat / f.beatsPerBar);
    f.phrase = frac(f.beat / (8.0 * f.beatsPerBar));

    // two worlds while one turns into the other
    move(m_player, ms, dt, f.beat, beatSec);
    f.now = picture(m_player, f.beat, beatSec);
    f.transition = m_transition;
    f.mix = m_plan.transitionDrive >= 0.0 ? m_plan.transitionDrive : (m_changeLength <= 0.0 ? 1.0 : clamp01((ms - m_changeMs) / m_changeLength));
    if (m_plan.transitionDrive >= 0.0)
        f.transition = m_plan.transition;
    f.fromBlack = m_fromBlack;
    if (f.mix < 1.0 && m_before.valid)
    {
        move(m_before, ms, dt, f.beat, beatSec);
        f.before = picture(m_before, f.beat, beatSec);
    }
    else
    {
        f.mix = 1.0;
        f.before = f.now;
    }

    // --- the music ---
    if (mods.drums)
    {
        f.kick = struck(ms, mods.kick, 110.0);
        f.snare = struck(ms, mods.snare, 90.0);
        f.hat = struck(ms, mods.hat, 45.0);
        f.perc = struck(ms, mods.perc, 80.0);
    }
    else if (m_plan.running)
    {
        // nobody hears the drums: the clock stands in for them (5.4.7)
        const double in = frac(f.beat) * beatMs, half = frac(f.beat + 0.5) * beatMs;
        const int beatInBar = int(std::floor(f.beat)) % f.beatsPerBar;
        f.kick = 0.7 * std::exp(-in / 110.0);
        f.snare = beatInBar % 2 == 1 ? 0.5 * std::exp(-in / 90.0) : 0.0;
        f.hat = 0.35 * std::exp(-half / 45.0);
    }
    const double levels[9] = { mods.sub, mods.low, mods.mid, mods.high, mods.loud, mods.stems[0], mods.stems[1], mods.stems[2], mods.stems[3] };
    for (int i = 0; i < 9; i++)
        m_level[i] += (levels[i] - m_level[i]) * (dt <= 0.0 ? 0.0 : 1.0 - std::exp(-dt / (levels[i] > m_level[i] ? 0.04 : 0.18)));
    f.sub = m_level[0];
    f.low = m_level[1];
    f.mid = m_level[2];
    f.high = m_level[3];
    f.loud = m_level[4];
    for (int i = 0; i < 4; i++)
        f.stems[i] = m_level[5 + i];
    m_vocal += (mods.vocal - m_vocal) * clamp01(dt / 0.4);
    m_energy += (mods.energy - m_energy) * clamp01(dt / 0.5);
    f.vocal = m_vocal;
    f.energy = m_energy;
    f.build = qMax(0.0, m_plan.buildProgress);
    f.arousal = mods.arousal;
    f.valence = mods.valence;
    f.aggressive = mods.aggressive;
    f.major = mods.major;
    f.hookPlace = mods.hookPlace;
    f.hookLight = mods.hookStrength * std::exp(-qMax(0.0, mods.hookSince) / 0.7);

    // --- what moves with it ---
    const quint32 bound = m_plan.scene.bindings;
    auto on = [bound](int b, double otherwise) { return bound & (1u << b) ? 1.0 : otherwise; };
    const double depth = qBound(0.0, 2.0 * m_plan.pulse, 1.6) * (m_plan.running ? 1.0 : 0.0);
    static const double bandDepth[6] = { 0.0, 0.1, 0.2, 0.3, 0.5, 0.6 };        // 11.2
    const double limit = bandDepth[qBound(0, m_plan.energyBand, 5)];
    f.pump = qMin(1.0, depth * on(BindKickPump, 0.35) * f.kick) * limit / 0.6;
    f.snap = depth * on(BindSnareSnap, 0.0) * f.snare * limit / 0.6;
    f.shimmer = on(BindHatShimmer, 0.4) * qMax(f.hat, 0.5 * f.high);
    f.bounce = depth * on(BindOffbeatBounce, 0.0) * envelopeValue(EnvPulse, frac(f.beat + 0.5), beatSec) * mods.dance * limit / 0.6;
    f.bounce = qMax(f.bounce, f.hooks[HookBounce] * limit);
    const double bass = mods.stemsKnown ? f.stems[1] : f.low;
    f.swell = on(BindBassSwell, 0.35) * bass;
    f.rumble = on(BindSubRumble, 0.0) * (mods.stemsKnown ? f.stems[1] : f.sub) * std::sin(2.0 * M_PI * f.beat * 2.0);
    f.vocalGlow = on(BindVocalGlow, 0.25) * f.vocal;
    f.sway = m_plan.running ? on(BindGrooveSway, 0.0) * std::sin(2.0 * M_PI * f.beat / (2.0 * f.beatsPerBar)) : 0.0;
    f.evolve = on(BindPhraseEvolve, 0.3) * f.phrase;
    f.melody = on(BindMelodyTrace, 0.0) * f.hookLight;
    f.scatter = on(BindPercScatter, 0.0) * f.perc;
    f.scale = 1.0 + 0.10 * on(BindLoudnessScale, 0.0) * (f.loud - 0.5);
    if (bound & (1u << BindArousalBreath))
        f.scale *= 1.0 + 0.06 * (mods.arousal - 0.5) * std::sin(2.0 * M_PI * f.phrase);

    // effects come and go within a beat, moments at once
    for (int e = 0; e < VisualEffectCount; e++)
    {
        const double to = m_plan.effects.value(e, 0.0);
        m_fx[e] += (to - m_fx[e]) * clamp01(dt / (0.6 * beatSec));
        f.effects[e] = m_fx[e];
    }
    double moment = 0.0;
    for (int e = 0; e < VisualEffectCount; e++)
        moment = qMax(moment, effects[e]);
    for (int e = 1; e < VisualEffectCount; e++)
        f.effects[e] = qMax(f.effects[e] * (moment > 0.05 && e == m_plan.scene.effects[1] ? 1.0 - moment : 1.0), effects[e]);

    // the last seconds of sound, for ridges and scopes
    if (ms - m_historyMs > 40.0)
    {
        m_historyMs = ms - m_historyMs > 400.0 ? ms : m_historyMs + 40.0;
        m_history.remove(m_history.size() - 4, 4);
        m_history.insert(0, 4, 0.0f);
        m_history[0] = float(f.low);
        m_history[1] = float(f.mid);
        m_history[2] = float(f.high);
        m_history[3] = float(qMax(f.loud, 0.6 * f.kick));
    }
    f.history = m_history;
    f.wave = mods.wave;
    f.waveAt = f.beat - mods.waveBeat;
    f.notes = mods.notes;
    f.rays = mods.rays;
    f.djX = mods.djX;
    f.haze = mods.haze ? 1.0 : 0.0;
    f.effects[FxFisheye] *= 0.35 + 0.65 * f.kick;       // the lens breathes with the kick

    const double mix = m_colourLength <= 0.0 ? 1.0 : clamp01((ms - m_colourMs) / m_colourLength);
    for (int i = 0; i < 5; i++)
        m_colours[i] = LightColor::mix(m_colourFrom[i], m_colourTo[i], mix);
    f.p1 = linear(m_colours[0]);
    f.floor = linear(m_colours[4]);

    f.warm = m_plan.warm;
    f.density = m_player.density;
    f.tension = m_plan.tension;
    f.underwater = m_plan.underwater;
    f.level = m_plan.level;
    f.aplCap = m_plan.aplCap;
    f.aplPeak = m_plan.aplPeak;
    f.distribution = m_plan.distribution;
    return f;
}
