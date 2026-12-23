/*
  Q Light Controller Plus
  mmcontrols.cpp

  Music Mode: live controls and what they do to the plan of the director:
  energy contrast, pulse depth, resting lights, colour changes and the
  patterns of a song that come back.

  Licensed under the Apache License, Version 2.0
*/

#include "mmcontrols.h"

#include <QJsonValue>
#include <cmath>

#include "mmdirector.h"
#include "mmpaths.h"
#include "mmstyles.h"

namespace MusicMode
{

static const char *kControlNames[CtlCount] = { "pattern_variance", "colour_variance", "energy", "flash_limit",
                                               "pulse", "darkness", "speed", "led_bars" };

QString liveControlName(int control)
{
    return control >= 0 && control < CtlCount ? QString::fromLatin1(kControlNames[control]) : QString();
}

int liveControlFromName(const QString &name)
{
    const QString n = name.trimmed().toLower();
    if (n == "color_variance")
        return CtlColourVariance;
    for (int i = 0; i < CtlCount; i++)
        if (n == QLatin1String(kControlNames[i]))
            return i;
    return -1;
}

double speedStep(double speed)
{
    return speed < 0.34 ? 2.0 : (speed <= 0.67 ? 1.0 : 0.5);
}

/*****************************************************************************
 * Values
 *****************************************************************************/

double ShowDirector::controlMax(int control) const
{
    return control == CtlFlashLimit ? baseFlashCap() : 1.0;
}

bool ShowDirector::controlManual(int control) const
{
    return control >= 0 && control < CtlCount && m_settings.controls[control] >= 0.0;
}

double ShowDirector::controlAuto(int control) const
{
    return control >= 0 && control < CtlCount ? qBound(0.0, m_autoControls[control], controlMax(control)) : 0.0;
}

double ShowDirector::control(int control) const
{
    if (controlManual(control) == false)
        return controlAuto(control);
    return qMin(m_settings.controls[control], controlMax(control));
}

bool ShowDirector::setControl(int control, const QJsonValue &value)
{
    if (control < 0 || control >= CtlCount)
        return false;
    const QString text = value.toString().trimmed();
    bool number = value.isDouble();
    double v = value.toDouble();
    if (value.isString())
        v = text.toDouble(&number);
    if (number && std::isfinite(v) && v >= 0.0)
        m_settings.controls[control] = qMin(v, control == CtlFlashLimit ? 10.0 : 1.0);
    else if (number || value.isNull() || value.isUndefined() || text.toLower() == "auto")
        m_settings.controls[control] = -1.0;
    else
        return false;
    return true;
}

/** What the software chooses for the current part of the song. All but the
 *  energy stay the same for a whole section, so that effects do not jump. */
void ShowDirector::updateControls(const MusicalState &s, int genre, double confidence)
{
    struct Row { double patterns, colours, energy, pulse, darkness, speed, leds; };
    const double build = s.planned && s.buildProgress >= 0 ? s.buildProgress : 0.3;
    Row r = { 0.40, 0.45, 0.50, 0.50, 0.40, 0.50, 0.35 };
    switch (s.section)
    {
    case SecIntro:      r = { 0.30, 0.35, 0.28, 0.40, 0.60, 0.30, 0.20 }; break;
    case SecVerse:      r = { 0.45, 0.45, 0.48, 0.55, 0.48, 0.45, 0.35 }; break;
    case SecPreChorus:  r = { 0.50, 0.50, 0.58, 0.65, 0.45, 0.50, 0.45 }; break;
    case SecBuild:      r = { 0.50, 0.45, lerp(0.50, 0.78, build), 0.70, 0.50, build < 0.6 ? 0.50 : 0.70, build < 0.6 ? 0.45 : 0.60 }; break;
    case SecDrop:       r = { 0.70, 0.65, 1.00, 0.90, 0.48, 0.72, 0.58 }; break;
    case SecChorus:     r = { 0.55, 0.60, 0.92, 0.80, 0.40, 0.58, 0.55 }; break;
    case SecGroove:     r = { 0.50, 0.50, 0.58, 0.82, 0.50, 0.50, 0.50 }; break;
    case SecBreakdown:  r = { 0.30, 0.35, 0.24, 0.30, 0.60, 0.20, 0.18 }; break;
    case SecBridge:     r = { 0.45, 0.55, 0.42, 0.50, 0.55, 0.40, 0.35 }; break;
    case SecSolo:       r = { 0.50, 0.55, 0.66, 0.65, 0.50, 0.50, 0.50 }; break;
    case SecOutro:      r = { 0.25, 0.35, lerp(0.30, 0.12, qMax(0.0, s.sectionProgress)), 0.35, 0.65, 0.25, 0.18 }; break;
    default: break;
    }
    const GenreProfile g = blendedGenreProfile(genre, confidence, s.metal);
    const bool calm = confidence >= 0.4 && (genre == GenreBallad || genre == GenreAmbient || genre == GenreOrchestral);
    const double mood = 0.4 * (m_settings.excitement - 0.5);

    r.patterns += mood + 0.12 * qBound(-1.0, std::log2(1.0 / qMax(0.25, g.cadence)), 1.0);
    r.colours += 0.12 * qBound(-2, g.maxHues - 2, 2);
    r.pulse = r.pulse * g.pulseDepth + mood;
    if (calm)
        r.pulse *= 0.25;
    r.speed += mood + 0.15 * (g.moveSpeed - 1.0) - (s.halfTime ? 0.2 : 0.0)
            + (s.bpm > 155.0 ? -0.12 : (s.bpm < 85.0 ? 0.10 : 0.0));
    // the LED bars get restless long before the lamps do
    r.leds += (mood > 0.0 ? 0.25 : 1.0) * mood + 0.15 * (g.strobe - 0.5) - (calm ? 0.15 : 0.0);

    // the light style of the song
    const StyleTraits &style = styleTraits(styleOf(s));
    r.patterns += style.patterns;
    r.colours += style.colours;
    r.pulse *= style.pulse;
    r.darkness += style.darkness;
    r.speed += style.speed;
    r.leds += style.leds;
    r.leds = qMin(r.leds, 0.70);    // more is the choice of the operator
    // a drop that is not the last one keeps something back
    if (reserved(s))
    {
        r.patterns -= 0.10;
        r.leds *= lerp(0.6, 1.0, s.power);
        r.darkness += 0.02;
    }

    // the part of the song leads, how loud it is fills in the rest
    if (s.strength >= 0.0 && isPeakSection(s.section) == false && s.section != SecBuild)
        r.energy = lerp(r.energy, 0.10 + 0.50 * s.strength, 0.70);
    if (isPeakSection(s.section) && s.planned && s.dropRole == DropFinal && s.song.powers.size() > 1)
        r.energy = 1.08;
    const double part = s.planned ? (s.strength >= 0.0 ? 0.75 : 0.65) : 0.35;
    const double energy = clamp01(part * r.energy + (1.0 - part) * s.energy
                                  + 0.10 * (m_settings.energyBias + s.annotations.energyBias) + 0.5 * mood)
            * (isPeakSection(s.section) ? lerp(1.0, s.power, s.power > 0.7 ? 0.5 : 1.0) : 1.0) * lerp(0.60, 1.0, smooth01((s.fullness - 0.50) / 0.38));
    const double k = 1.0 - std::exp(-qMax(0.0, s.dt) / 0.4);
    m_autoControls[CtlEnergy] = m_controlSection < 0 || s.sectionChanged || s.trackChanged
            ? energy : lerp(m_autoControls[CtlEnergy], energy, k);

    m_controlSection = s.section;
    m_autoControls[CtlPatternVariance] = clamp01(r.patterns);
    // colours that change within a section are the choice of the operator
    m_autoControls[CtlColourVariance] = qBound(0.0, r.colours, 0.60);
    m_autoControls[CtlPulse] = clamp01(r.pulse);
    m_autoControls[CtlDarkness] = clamp01(r.darkness);
    m_autoControls[CtlSpeed] = clamp01(r.speed);
    m_autoControls[CtlLedBars] = clamp01(r.leds);

    // quiet parts get along with fewer flashes, but never fewer than the beat needs
    const double cap = baseFlashCap(), beatHz = 1.0 / qMax(0.2, s.beatSec);
    double flashes = cap;
    if (isPeakSection(s.section) == false && s.section != SecBuild && s.section != SecGroove && m_plan.energyBand < 3)
        flashes = m_plan.energyBand <= 1 ? 1.0 : qBound(1.0, std::ceil(beatHz - 0.05), cap);
    m_autoControls[CtlFlashLimit] = qMin(cap, flashes);
}

/** Energy that counts now. The song keeps moving around the value of the operator. */
double ShowDirector::showEnergy() const
{
    const double automatic = controlAuto(CtlEnergy);
    if (controlManual(CtlEnergy) == false)
        return automatic;
    return clamp01(control(CtlEnergy) + 0.4 * (automatic - 0.6));
}

/** Bars between two changes. */
int ShowDirector::patternBars(int bars) const
{
    const double v = control(CtlPatternVariance);
    return v < 0.15 ? 4 * bars : (v < 0.25 ? 2 * bars : (v <= 0.75 ? bars : qMax(2, bars / 2)));
}

/** How many of the \a size effects of a pool take part. */
int ShowDirector::patternPool(int size) const
{
    const double v = control(CtlPatternVariance);
    return qBound(1, int(std::ceil(size * qMin(1.0, 0.15 + 2.0 * v))), size);
}

/*****************************************************************************
 * Patterns of the song
 *****************************************************************************/

/** The same music gets the same effects. Each kind of light listens to its
 *  own stem (lamps: drums, heads: bass, LED bars: melody); if the whole song
 *  repeats itself, all of them do what they did the first time. */
void ShowDirector::updatePatterns(const MusicalState &s)
{
    const PatternRef &whole = s.patterns[PatOverall];
    const int bpb = qMax(1, s.beatsPerBar);
    const int stems[LightGroupCount] = { PatDrums, PatBass, PatOther };

    const bool changed = whole.index != m_patternIndex || s.trackChanged;
    if (changed)
    {
        m_patternIndex = whole.index;
        if (whole.id.isEmpty() == false)
        {
            // the variation engine goes on from where it was the first time
            const quint32 id = hashString(whole.id);
            m_lastSmallBar = m_lastBigBar = s.barIndex;
            m_patternSteps = 0;
            if (m_patternMemory.contains(id))
            {
                const PatternMemory &memory = m_patternMemory[id];
                m_var = memory.var;
                m_bigCount = memory.bigCount;
            }
            else
            {
                PatternMemory memory;
                memory.var = m_var;
                memory.bigCount = m_bigCount;
                for (int g = 0; g < LightGroupCount; g++)
                {
                    const PatternRef &stem = s.patterns[stems[g]];
                    memory.key[g] = hashMix(id, 1u);
                    memory.offset[g] = 0.0;
                    if (stem.id.isEmpty() == false)
                    {
                        memory.key[g] = hashMix(hashString(stem.id), quint32(16 + stems[g]));
                        memory.offset[g] = qMax(0.0, (whole.startBeat - stem.startBeat) / bpb);
                    }
                }
                m_patternMemory.insert(id, memory);
            }
            m_plan.notes << QStringLiteral("pattern %1").arg(whole.id);
        }
    }
    for (int g = 0; g < LightGroupCount; g++)
    {
        const PatternRef &stem = s.patterns[stems[g]];
        GroupKey &key = m_groupKeys[g];
        if (whole.id.isEmpty() == false)
        {
            const PatternMemory memory = m_patternMemory.value(hashString(whole.id));
            key.key = memory.key[g];
            key.startBeat = whole.startBeat - memory.offset[g] * bpb;
        }
        else if (stem.id.isEmpty() == false)
        {
            key.key = hashMix(hashString(stem.id), quint32(16 + stems[g]));
            key.startBeat = stem.startBeat;
        }
        else
        {
            key.key = quint32(s.section * 16 + s.sectionOccurrence);
            key.startBeat = s.sectionStartBeat;
        }
    }
}

bool ShowDirector::hasPattern(const MusicalState &s) const
{
    return s.patterns[PatOverall].id.isEmpty() == false;
}

/** Bars since the music that a group of lights follows began. */
double ShowDirector::groupBars(const MusicalState &s, int group) const
{
    return qMax(0.0, (s.beat - m_groupKeys[group].startBeat) / qMax(1, s.beatsPerBar));
}

/*****************************************************************************
 * What the controls do to the plan
 *****************************************************************************/

void ShowDirector::applyColourVariance(const MusicalState &s)
{
    ShowPlan &p = m_plan;
    const double v = control(CtlColourVariance);
    Palette &pal = p.palette;
    if (pal.rainbow)
        return;
    if (v < 0.30 && m_trackPalette.isValid())
    {
        // one colour family: the second and third colour move towards the first
        if (v < 0.20 && m_hueShift == 0)
            pal = m_trackPalette;
        const double keep = 0.15 + 0.85 * v / 0.30;
        if (pal.p1.isWhite() == false)
        {
            for (LightColor *c : { &pal.p2, &pal.p3 })
                if (c->isWhite() == false)
                    c->hue = wrapHue(pal.p1.hue + keep * hueDelta(pal.p1.hue, c->hue));
        }
        return;
    }
    // the music comes back in other colours: that is what tells the repetitions apart
    int turn = s.patterns[PatOverall].variant;
    if (v > 0.62)
    {
        const int bars = v > 0.9 ? 4 : (v > 0.75 ? 8 : 16);
        const int step = int(qMax(0.0, (s.beat - s.sectionStartBeat) / qMax(1, s.beatsPerBar)) / bars + 1e-6);
        turn += step;
        const bool locked = m_settings.paletteLock.isEmpty() == false || s.annotations.palette.isEmpty() == false || m_colorLock;
        if (step > 0 && v > 0.75 && locked == false)
        {
            // slowly around the colour circle
            const double shift = (step % 6) * (v > 0.9 ? 60.0 : 30.0);
            for (LightColor *c : { &pal.p1, &pal.p2, &pal.p3 })
                if (c->isWhite() == false)
                    c->hue = wrapHue(c->hue + shift);
        }
    }
    if (turn % 3 == 1)
        qSwap(pal.p1, pal.p2);
    else if (turn % 3 == 2)
        qSwap(pal.p2, pal.p3);
}

/** Loud parts get the full power, calm ones much less of it. */
void ShowDirector::applyContrast(const MusicalState &s)
{
    ShowPlan &p = m_plan;
    const double e = showEnergy();
    double gain = qMin(1.0, lerp(0.27, 1.06, std::pow(e, 1.05)));
    // soft styles have no strobes and no darkness to set the final chorus apart
    if (isPeakSection(s.section) && s.planned)
        gain *= 1.0 - (0.12 + 0.88 * styleTraits(styleOf(s)).softness) * (1.0 - s.power);
    for (int r = 0; r < RoleCount; r++)
    {
        if (r != RoleStrobe && r != RoleBlinder && r != RoleAtmos)
            p.roles[r].intensity = clamp01(p.roles[r].intensity * gain);
    }
}

void ShowDirector::applyPulse()
{
    const double v = control(CtlPulse);
    // half time is the choice of the operator: every second beat is enough
    const bool half = speedStep(control(CtlSpeed)) > speedStep(controlAuto(CtlSpeed)) && control(CtlSpeed) < 0.34;
    for (int r = 0; r < RoleCount; r++)
    {
        RoleCard &c = m_plan.roles[r];
        if (half && (c.pulseOn == EvKick || c.pulseOn == EvBeat))
        {
            c.pulseDiv = c.pulseOn == EvBeat ? 2.0 * c.pulseDiv : 2.0;
            c.pulseOn = EvBeat;
        }
        // the lights that answer the snare rest for a whole beat: they keep a glow
        const double most = c.pulseOn == EvSnare ? 0.70 : 0.90;
        c.pulseDepth = qMin(lerp(most, 1.0, smooth01((v - 0.92) / 0.08)), c.pulseDepth * 2.3 * v);
        c.snareBoost *= 0.6 + 0.6 * v;
    }
    m_plan.rowPulse = lerp(0.10, 0.60, v);
}

/** Sends whole groups of lights to rest, so that the others stand out and
 *  the next big part has somewhere to go. One group always plays. */
void ShowDirector::applyRests(const MusicalState &s, const Rig &rig)
{
    ShowPlan &p = m_plan;
    const double dark = control(CtlDarkness);
    bool rests[LightGroupCount] = { false, false, false };
    QList<int> there;
    if (rig.lampCount() > 0) there << GroupLamps;
    if (rig.moverCount() > 0) there << GroupHeads;
    if (rig.pixelFields().isEmpty() == false) there << GroupRows;

    double share = 0.0, fadeBeats = s.beatsPerBar;
    int bars = 8;
    const double prog = qMax(0.0, s.sectionProgress);
    switch (p.look)
    {
    case LookIntro: share = lerp(0.9, 0.2, prog); break;
    case LookBreakdown: share = 0.95; break;
    case LookVocalFocus: share = 1.0; break;
    case LookVerse: share = 0.75; fadeBeats = 2.0; break;
    case LookBridge: share = 0.9; fadeBeats = 2.0; break;
    case LookOutro: share = lerp(0.6, 1.3, prog); break;
    case LookPreChorus: share = 0.5 * (1.0 - prog); fadeBeats = 1.0; bars = 4; break;
    case LookBuild: share = finale(s) >= 0.0 ? 0.0 : 0.7 * (1.0 - clamp01(1.3 * prog)); fadeBeats = 1.0; bars = 4; break;
    case LookSolo: share = 0.6; fadeBeats = 1.0; break;
    case LookGroove: case LookRetroDisco: share = 0.32; fadeBeats = 0.5; break;
    case LookChorus: share = reserved(s) ? 0.30 : (s.dropRole == DropFinal && s.planned ? 0.05 : 0.25); fadeBeats = 0.25; break;
    case LookDrop: share = reserved(s) ? (s.dropRole == DropFake ? 0.40 : 0.20) : (s.dropRole == DropFinal && s.planned ? 0.05 : 0.18); fadeBeats = 0.25; bars = 4; break;
    default: break;
    }
    // the biggest verse of a song is no time to rest, the smallest one is
    if (s.strength >= 0.0 && isPeakSection(s.section) == false && p.look != LookOutro && p.look != LookIntro)
        share *= lerp(1.15, 0.35, smooth01((s.strength - 0.35) / 0.60));
    fadeBeats *= 1.0 + 3.0 * styleTraits(styleOf(s)).softness;
    const double barsIn = groupBars(s, GroupLamps);
    bars = patternBars(bars);
    const int slot = int(barsIn / bars + 1e-6) + m_pickBump;
    const bool peak = isPeakSection(s.section);
    const quint32 h = hashMix(hashMix(m_seed, 0x5253u), m_groupKeys[GroupLamps].key);
    if (there.size() >= 2 && share > 0.0 && dark > 0.05 && p.houseLights == false)
    {
        int count = int(std::floor(share * dark * there.size() + 0.95 * hashUnit(hashMix(h, quint32(slot)))));
        // a peak begins with everything there is
        if (peak && (s.beat - s.sectionStartBeat) < bars * s.beatsPerBar)
            count = 0;
        // now and then the last bar of a phrase belongs to one group alone
        if ((p.look == LookGroove || p.look == LookDrop) && dark > 0.4 && s.phraseLen >= 8 && s.barInPhrase == s.phraseLen
                && hashUnit(hashMix(h, quint32(s.phraseIndex + 77))) < 0.7 * dark)
            count = there.size() - 1;
        count = qMin(count, int(there.size()) - 1);
        // beams that sweep through the crowd get dark whenever they stand: they never play alone
        if (p.move.zone == ZoneCrowd && p.move.path != PathNone)
            count = 0;
        const int first = int((h >> 5) % quint32(there.size()));
        for (int i = 0; i < count; i++)
            rests[there.at((first + slot + i) % there.size())] = true;
        // the lamps play the melody: something else rests
        if (rests[GroupLamps] && p.hook.depth > 0.0)
        {
            rests[GroupLamps] = false;
            for (int g : there)
            {
                if (g != GroupLamps && rests[g] == false && count < int(there.size()) - 1)
                {
                    rests[g] = true;
                    break;
                }
            }
        }
    }
    const double step = fadeBeats <= 0.0 ? 1.0 : s.dt / qMax(0.02, fadeBeats * s.beatSec);
    for (int g = 0; g < LightGroupCount; g++)
    {
        const double target = rests[g] ? 0.0 : 1.0;
        double &level = m_groupLevel[g];
        if (p.look == LookDrop && s.sectionChanged)
            level = 1.0;
        level = target > level ? qMin(target, level + step) : qMax(target, level - step);
        p.groupLevel[g] = smooth01(level);
    }
    // a glow that never ends is no darkness
    p.restFloor = p.ambientFloor * (1.0 - smooth01(2.0 * dark));
}

} // namespace MusicMode
