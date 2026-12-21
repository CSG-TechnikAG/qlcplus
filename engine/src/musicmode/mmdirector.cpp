/*
  Q Light Controller Plus
  mmdirector.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmdirector.h"

#include <QJsonArray>
#include <cmath>

namespace MusicMode
{

/*****************************************************************************
 * Value types
 *****************************************************************************/

RoleCard::RoleCard()
    : intensity(0), slot(SlotP1), slot2(-1), split(SplitNone), satMul(1.0), white(false), cct(5600)
    , pulseDepth(0), pulseEnv(EnvPulse), pulseOn(EvKick), pulseDiv(1.0), alternation(AltUnison)
    , snareBoost(0), bassFollow(0), pixel(PixStatic), pixelBeats(4), pixelParam(0)
    , field(FieldNone), fieldBeats(8), fieldDepth(0), breathBars(0), breathDepth(0)
    , strobeHz(0), sparkle(0), dimToWarm(false), fixedColor(false)
{
}

MoveCard::MoveCard()
    : preset(PosHome), shape(ShapeStatic), formation(FormNone), cycleBeats(16), size(0.5)
    , spread(0), mirror(true), reverse(false), stepBeats(4), gobo(GoboOpen), goboRotate(false)
    , prism(false), zoom(0.5), tiltBias(0), freeze(false), surface(false)
{
}

Accent::Accent()
    : kind(AccFlash), roles(0), startBeat(0), startMs(0), strength(1), envelope(EnvPulse)
    , useColor(false), durationBeats(1), strobeHz(0), delayByDistance(false), traverseBeats(0.25)
    , side(0)
{
}

DirectorSettings::DirectorSettings()
    : venue(VenueClub), genreOverride(-1), harmonic(false), expertFlash(false), expertFlashHz(3.0)
    , atmosphereAvailable(true), fogEnabled(false), excitement(0.5), energyBias(0)
    , grandMaster(1.0), movementSize(1.0), fogLatencySec(1.0), fogHeatupSec(480)
    , hazeIntervalSec(180), hazeBurstSec(1.5), fullBlackout(false), variety(false)
{
}

ShowPlan::ShowPlan()
    : look(LookIdle), variant(-1), escalation(1), energyBand(0), rainbowStep(0), blendBeats(4)
    , lookChanged(false), paletteChanged(false), reverse(false), focusTarget(-1)
    , grandMaster(1), maxIntensity(1), ambientFloor(0.05), flashCapHz(3), maxBlackoutSec(4)
    , blackout(false), fullBlackout(false), houseLights(false), punt(false), safeMode(false)
    , beatCoupled(false), extentMeters(-1), radialIn(-1), heightRise(-1), stutter(false)
    , stutterBeats(1), tension(0), underwater(0), afterglowMul(1), brake(0), fog(0), haze(0)
    , audienceNarrowAllowed(true), audienceSweepMax(1), moment(MomentNone)
{
}

/*****************************************************************************
 * Helpers
 *****************************************************************************/

static const RoleMask kAllLightRoles = roleBit(RoleAir) | roleBit(RoleWash) | roleBit(RoleBack)
        | roleBit(RolePixel) | roleBit(RoleAmbient) | roleBit(RoleWarm) | roleBit(RoleFocus)
        | roleBit(RoleFx);

/** Largest musical note value whose rate stays below the cap (9.6, 19.1). */
static double noteRateUnderCap(double bpm, double cap, double maxPerBeat)
{
    // no tempo known (silence, operator strobe): assume 120 BPM
    const double beatHz = (bpm > 30.0 ? bpm : 120.0) / 60.0;
    const double divs[] = { 4.0, 2.0, 1.0, 0.5, 0.25 };
    for (double d : divs)
    {
        if (d > maxPerBeat)
            continue;
        if (beatHz * d <= cap + 1e-6)
            return beatHz * d;
    }
    return qMin(cap, beatHz * 0.25);
}

static double barsBetween(const MusicalState &s, double fromBeat)
{
    return (s.beat - fromBeat) / qMax(1, s.beatsPerBar);
}

static bool calmGenre(int g)
{
    return g == GenreBallad || g == GenreAmbient || g == GenreOrchestral;
}

static bool partyGenre(int g)
{
    return g == GenreParty || g == GenrePop || g == GenreLatinAfro;
}

static int effectiveGenre(const DirectorSettings &st, const MusicalState &s, int moment,
                          double *confidence)
{
    if (moment == MomentSlowSong || moment == MomentFirstDance)
    {
        *confidence = 1.0;
        return GenreBallad;
    }
    if (st.genreOverride >= 0)
    {
        *confidence = 1.0;
        return st.genreOverride;
    }
    *confidence = s.genreConfidence;
    return s.genre;
}

/*****************************************************************************
 * ShowDirector
 *****************************************************************************/

ShowDirector::ShowDirector()
{
    reset();
}

void ShowDirector::reset()
{
    m_plan = ShowPlan();
    m_budget = Budget();
    m_trackId.clear();
    m_seed = 0x9e3779b9u;
    m_paletteIndex = -1;
    m_trackPalette = Palette();
    m_recentPalettes.clear();
    m_recentVariants.clear();
    m_trackVariants.clear();
    m_lastLook = -1;
    m_lookSinceMs = 0;
    m_lookSinceBeat = 0;
    m_lastSection = -1;
    m_sectionStartBeat = 0;
    m_tunnelUntilBar = -1;
    m_lastTunnelBar = -100000;
    m_stormUntilBar = -1;
    m_celebrationUntilBar = -1;
    m_deferredDrop = false;
    m_deferredHitType = EvDropHit;
    m_accentBar = -1;
    m_accentCount = 0;
    m_hueShift = 0;
    m_wasTension = false;
    m_wasEqKill = false;
    m_wasLoop = false;
    m_prevBand = 0;
    m_smallCount = 0;
    m_bigCount = 0;
    m_lastSmallBar = -1;
    m_lastBigBar = -1;
    m_forcedSmall = 0;
    m_forcedBig = 0;
    m_var = VarState();
    m_stillUntilBar = -1;
    m_hitMoveUntilBeat = -1e9;
    m_hitMovePreset = PosFanOut;
    m_fogPrefired = false;
    m_inhaleDone = false;
    m_dropCount = 0;
    m_trackTier = T0;
    m_brake = 0;
    m_entrancePending = false;
    m_countdownSec = 10.0;
    m_lastPhraseAccentBar = -1;
    m_lastLightningBeat = -1e9;
    m_strobeAccentUntilMs = -1;
    m_firstDropVariant = -1;
    m_prevSectionForTease = -1;
    m_prevSectionForEsc = -1;

    m_auto = true;
    m_blackout = false;
    m_houseLights = false;
    m_holdLook = false;
    m_freeze = false;
    m_safeMode = false;
    m_colorLock = false;
    m_djSpot = false;
    m_punt = false;
    m_moment = MomentNone;
    m_momentSinceMs = 0;
    m_momentStartBeat = 0;
    m_strobeHeld = false;
    m_strobeHeldSinceMs = 0;
    m_strobeLockUntilMs = -1;
    m_blinderHeld = false;
    m_blinderHeldSinceMs = 0;
    m_blinderReleased = false;
    m_fogHeld = false;
    m_fogHeldSinceMs = 0;
    m_heldLook = -1;
    m_engineStartMs = -1;
    m_lastHazeMs = -1;
    m_hazeUntilMs = -1;
}

void ShowDirector::setSettings(const DirectorSettings &settings)
{
    m_settings = settings;
    m_settings.expertFlashHz = qBound(1.0, m_settings.expertFlashHz, 10.0);
    m_settings.excitement = clamp01(m_settings.excitement);
    m_settings.energyBias = qBound(-2, m_settings.energyBias, 2);
    m_settings.grandMaster = clamp01(m_settings.grandMaster);
    m_settings.movementSize = clamp01(m_settings.movementSize);
}

VenueProfile ShowDirector::venue() const
{
    return venueProfile(m_settings.venue);
}

double ShowDirector::flashCap() const
{
    const VenueProfile v = venue();
    if (m_safeMode || m_settings.expertFlash == false || v.expertAllowed == false)
        return 3.0;
    return qBound(3.0, m_settings.expertFlashHz, 10.0);
}

/*****************************************************************************
 * Operator controls (Section 18.1)
 *****************************************************************************/

static bool jsonBool(const QJsonValue &v)
{
    if (v.isBool())
        return v.toBool();
    if (v.isDouble())
        return v.toDouble() != 0.0;
    if (v.isString())
    {
        const QString s = v.toString().trimmed().toLower();
        return s == "true" || s == "on" || s == "1" || s == "yes";
    }
    return v.isNull() || v.isUndefined(); // bare trigger = true
}

bool ShowDirector::applyControl(const QString &actionIn, const QJsonValue &value, StateBuilder *builder)
{
    const QString action = actionIn.trimmed().toLower();

    if (action == "blackout") { m_blackout = jsonBool(value); return true; }
    if (action == "house_lights") { m_houseLights = jsonBool(value); return true; }
    if (action == "hold_look")
    {
        m_holdLook = jsonBool(value);
        if (m_holdLook)
        {
            m_heldLook = m_plan.look;
            for (int r = 0; r < RoleCount; r++)
                m_heldRoles[r] = m_plan.roles[r];
            m_heldMove = m_plan.move;
        }
        return true;
    }
    if (action == "movement_freeze") { m_freeze = jsonBool(value); return true; }
    if (action == "safe_mode") { m_safeMode = jsonBool(value); return true; }
    if (action == "color_lock") { m_colorLock = jsonBool(value); return true; }
    if (action == "dj_spot") { m_djSpot = jsonBool(value); return true; }
    if (action == "punt") { m_punt = jsonBool(value); return true; }
    if (action == "auto")
    {
        m_auto = jsonBool(value);
        if (m_auto == false)
        {
            m_heldLook = m_plan.look;
            for (int r = 0; r < RoleCount; r++)
                m_heldRoles[r] = m_plan.roles[r];
            m_heldMove = m_plan.move;
        }
        return true;
    }
    if (action == "strobe")
    {
        const bool on = jsonBool(value);
        if (on && m_strobeHeld == false)
            m_strobeHeldSinceMs = -1; // stamped in update()
        m_strobeHeld = on;
        return true;
    }
    if (action == "blinder")
    {
        const bool on = jsonBool(value);
        if (on && m_blinderHeld == false)
            m_blinderHeldSinceMs = -1;
        if (on == false && m_blinderHeld)
            m_blinderReleased = true;
        m_blinderHeld = on;
        return true;
    }
    if (action == "fog")
    {
        const bool on = jsonBool(value);
        if (on && m_fogHeld == false)
            m_fogHeldSinceMs = -1;
        m_fogHeld = on;
        return true;
    }
    if (action == "grand_master") { m_settings.grandMaster = clamp01(value.toDouble(1.0)); return true; }
    if (action == "excitement") { m_settings.excitement = clamp01(value.toDouble(0.5)); return true; }
    if (action == "movement_size") { m_settings.movementSize = clamp01(value.toDouble(1.0)); return true; }
    if (action == "energy_bias")
    {
        m_settings.energyBias = qBound(-2, int(std::lround(value.toDouble(0))), 2);
        return true;
    }
    if (action == "force_build")
    {
        int bars = int(value.toDouble(8));
        if (value.isString())
            bars = value.toString().toInt();
        bars = bars <= 4 ? 4 : (bars <= 8 ? 8 : 16);
        if (builder != NULL)
            builder->forceBuild(bars);
        return true;
    }
    if (action == "arm_drop")
    {
        if (builder != NULL)
        {
            if (jsonBool(value))
                builder->armDrop();
            else
                builder->cancelForced();
        }
        return true;
    }
    if (action == "cancel")
    {
        if (builder != NULL)
            builder->cancelForced();
        return true;
    }
    if (action == "next_variation")
    {
        if (value.isString() && value.toString().toLower() == "big")
            m_forcedBig++;
        else
            m_forcedSmall++;
        return true;
    }
    if (action == "moment")
    {
        const QString name = value.toString();
        int m = momentFromName(name);
        if (m < 0)
            m = MomentNone;
        if (m != m_moment)
        {
            m_moment = m;
            m_momentSinceMs = -1;
            if (m == MomentEntrance && builder != NULL)
            {
                builder->forceBuild(8);
                m_entrancePending = true;
            }
        }
        return true;
    }
    if (action == "countdown_seconds")
    {
        m_countdownSec = qBound(3.0, value.toDouble(10.0), 120.0);
        return true;
    }
    if (action == "genre_override")
    {
        const QString g = value.toString();
        if (g.isEmpty() || g.toUpper() == "AUTO")
            m_settings.genreOverride = -1;
        else
        {
            bool metal = false;
            const int genre = genreFromText(g, &metal);
            m_settings.genreOverride = genre;
        }
        return true;
    }
    if (action == "venue_profile")
    {
        const int v = venueFromName(value.toString());
        if (v >= 0)
            m_settings.venue = v;
        return true;
    }
    if (action == "palette_lock")
    {
        const QString id = value.toString().trimmed();
        if (id.isEmpty() || id.toUpper() == "NONE")
            m_settings.paletteLock.clear();
        else if (paletteIndex(id) >= 0)
            m_settings.paletteLock = id.toUpper();
        m_trackId.clear(); // re-run palette selection
        return true;
    }
    return false;
}

/*****************************************************************************
 * Track change, palette (9.2.3), freshness (14.4)
 *****************************************************************************/

void ShowDirector::onTrackChange(const MusicalState &s)
{
    if (m_trackPalette.isValid() && m_trackId.isEmpty() == false)
    {
        m_recentPalettes.prepend(m_trackPalette.id);
        while (m_recentPalettes.size() > 3)
            m_recentPalettes.removeLast();
        if (m_firstDropVariant >= 0)
        {
            m_recentVariants.prepend(m_firstDropVariant);
            while (m_recentVariants.size() > 3)
                m_recentVariants.removeLast();
        }
    }
    m_trackId = s.trackId;
    m_trackTier = s.tier;
    // deterministic per track at T2+ (unless variety mode), else seeded by time
    m_seed = hashString(s.trackId.isEmpty() ? QStringLiteral("live") : s.trackId);
    if (s.tier < T2 || m_settings.variety)
        m_seed = hashMix(m_seed, quint32(s.nowMs & 0xffffffff));

    const Palette previous = m_trackPalette;
    double conf = 0;
    const int genre = effectiveGenre(m_settings, s, m_moment, &conf);
    const Character &c = s.analysis.character;
    const double valence = c.valence >= 0 ? c.valence : s.valence;
    const double arousal = c.arousal >= 0 ? c.arousal : s.arousal;

    if (m_colorLock && previous.isValid())
        m_trackPalette = previous;
    else if (m_settings.paletteLock.isEmpty() == false && paletteIndex(m_settings.paletteLock) >= 0)
        m_trackPalette = paletteById(m_settings.paletteLock);
    else if (s.annotations.palette.isEmpty() == false && paletteIndex(s.annotations.palette) >= 0)
        m_trackPalette = paletteById(s.annotations.palette);
    else if (m_moment == MomentFirstDance)
        m_trackPalette = paletteById(valence < 0.5 ? "MIDNIGHT_ROSE" : "GOLDEN_HOUR");
    else if (m_settings.harmonic && s.key.isEmpty() == false)
        m_trackPalette = harmonicPalette(s.key, valence, arousal);
    else
    {
        const int idx = choosePalette(valence, arousal, genre, conf, m_recentPalettes, m_seed, s.rbBank);
        m_trackPalette = paletteLibrary().at(idx);
    }
    m_plan.paletteChanged = previous.id != m_trackPalette.id || previous.p1.hue != m_trackPalette.p1.hue;

    m_trackVariants.clear();
    m_firstDropVariant = -1;
    m_budget.stormsThisTrack = 0;
    m_hueShift = 0;
    m_var = VarState();
    m_var.altIdx = int(m_seed % 3);
    m_var.posFamily = int((m_seed >> 3) % 3);
    m_deferredDrop = false;
    m_lastSection = -1;
    m_dropCount = 0;
    m_tunnelUntilBar = -1;
    m_stormUntilBar = -1;
    m_fogPrefired = false;

    // MOMENT:<id> annotation auto-runs a moment at track start (18.4)
    if (s.annotations.moment > 0 && m_moment == MomentNone)
    {
        m_moment = s.annotations.moment;
        m_momentSinceMs = s.nowMs;
        m_momentStartBeat = s.beat;
    }
    else if (m_moment == MomentLastSong || m_moment == MomentSlowSong)
    {
        // these moments last for one track
        if (m_momentSinceMs >= 0 && s.nowMs - m_momentSinceMs > 5000)
            m_moment = MomentNone;
    }
}

/*****************************************************************************
 * Variation engine (13.3, 13.4)
 *****************************************************************************/

void ShowDirector::updateVariationCounters(const MusicalState &s)
{
    if (s.section != m_lastSection)
    {
        m_lastSection = s.section;
        m_sectionStartBeat = s.sectionStartBeat;
        m_lastSmallBar = s.barIndex;
        m_lastBigBar = s.barIndex;
        m_stillUntilBar = -1;
        m_inhaleDone = false;
        m_var.stepFamily = false;
    }
    if (s.isDownbeat == false)
        return;

    double small = 8, big = 16;
    switch (s.section)
    {
    case SecIntro: small = 8; big = 0; break;
    case SecVerse: small = 8; big = 16; break;
    case SecPreChorus: small = 4; big = 0; break;
    case SecBuild: small = 4; big = 0; break;
    case SecDrop: small = 4; big = 8; break;
    case SecChorus: small = 8; big = 16; break;
    case SecGroove: small = 8; big = 16; break;
    case SecBreakdown: small = 8; big = 16; break;
    case SecOutro: small = 8; big = 0; break;
    default: small = 8; big = 16; break;
    }
    double conf = 0;
    const int genre = effectiveGenre(m_settings, s, m_moment, &conf);
    const GenreProfile g = blendedGenreProfile(genre, conf, s.metal);
    double mul = g.cadence * (1.5 - m_settings.excitement);
    if (m_plan.escalation >= 2)
        mul *= 0.5;
    if (s.section == SecGroove && genre == GenreTechno)
        big = 32;
    const int smallBars = qMax(2, int(std::lround(small * qBound(0.5, mul, 2.0))));
    const int bigBars = big > 0 ? qMax(4, int(std::lround(big * qBound(0.5, mul, 2.0)))) : 0;

    const int barsSince = s.barIndex - m_lastBigBar;
    bool bigStep = (bigBars > 0 && barsSince >= bigBars) || m_forcedBig > 0;
    bool smallStep = s.barIndex - m_lastSmallBar >= smallBars || m_forcedSmall > 0;

    if (bigStep)
    {
        m_forcedBig = qMax(0, m_forcedBig - 1);
        m_bigCount++;
        m_lastBigBar = s.barIndex;
        m_lastSmallBar = s.barIndex;
        const quint32 h = hashMix(m_seed, quint32(1000 + m_bigCount));
        switch (h % 5)
        {
        case 0: m_var.stepFamily = !m_var.stepFamily; break;
        case 1: m_var.posFamily = (m_var.posFamily + 1) % 3; break;
        case 2: m_var.splitSwap = !m_var.splitSwap; break;
        case 3: m_var.pixelAlt = (m_var.pixelAlt + 1) % 3; break;
        default:
            if (s.section == SecDrop || s.section == SecGroove)
                m_stillUntilBar = s.barIndex + s.phraseLen; // STILLNESS phrase
            else
                m_var.goboIdx++;
            break;
        }
        m_plan.lookChanged = true;
        m_plan.blendBeats = isPeakSection(s.section) ? 0.25 : double(s.beatsPerBar);
        m_plan.notes << QStringLiteral("big variation %1").arg(m_bigCount);
    }
    else if (smallStep)
    {
        m_forcedSmall = qMax(0, m_forcedSmall - 1);
        m_smallCount++;
        m_lastSmallBar = s.barIndex;
        const quint32 h = hashMix(m_seed, quint32(m_smallCount));
        switch (h % 5)
        {
        case 0: m_var.reverse = !m_var.reverse; break;
        case 1: m_var.mirror = !m_var.mirror; break;
        case 2: m_var.altIdx = (m_var.altIdx + 1) % 3; break;
        case 3: m_var.prism = !m_var.prism; break;
        default: m_var.pixelStepMul = m_var.pixelStepMul > 0.75 ? 0.5 : 1.0; break;
        }
        m_plan.notes << QStringLiteral("small variation %1").arg(m_smallCount);
    }
}

void ShowDirector::applyVariation(const MusicalState &s)
{
    ShowPlan &p = m_plan;
    p.reverse = m_var.reverse;
    p.move.reverse = m_var.reverse;
    p.move.mirror = p.move.mirror != m_var.mirror ? true : p.move.mirror;
    if (m_var.mirror)
        p.move.mirror = !p.move.mirror;

    const int alts[] = { AltLeftRight, AltOddEven, AltSequential };
    const bool peak = p.look == LookDrop || p.look == LookStrobeStorm || p.look == LookTechnoTunnel;
    for (int r = 0; r < RoleCount; r++)
    {
        RoleCard &c = p.roles[r];
        if (c.alternation != AltUnison && peak == false)
            c.alternation = alts[(m_var.altIdx + r) % 3];
        if (m_var.splitSwap && c.slot2 >= 0)
            qSwap(c.slot, c.slot2);
        if (c.pixel == PixChase || c.pixel == PixComet || c.pixel == PixBounce)
            c.pixelBeats *= m_var.pixelStepMul;
        if (m_var.pixelAlt == 1)
        {
            if (c.pixel == PixChase) c.pixel = PixWave;
            else if (c.pixel == PixWave) c.pixel = PixComet;
            else if (c.pixel == PixGradientRoll) c.pixel = PixBreath;
        }
        else if (m_var.pixelAlt == 2)
        {
            if (c.pixel == PixChase) c.pixel = PixComet;
            else if (c.pixel == PixWave) c.pixel = PixSplitColor;
            else if (c.pixel == PixComet) c.pixel = PixBounce;
        }
    }

    // movement family (big): continuous <-> STEP in drops and grooves
    if (m_var.stepFamily && (p.look == LookDrop || p.look == LookGroove))
    {
        if (p.move.shape == ShapeStep)
            p.move.shape = p.look == LookDrop ? ShapeFigure8 : ShapeTiltSweep;
        else
        {
            p.move.shape = ShapeStep;
            p.move.stepBeats = p.look == LookDrop ? 2.0 * s.beatsPerBar / 2.0 : 2.0 * s.beatsPerBar;
        }
    }
    // position family (big)
    if (p.look == LookVerse || p.look == LookGroove || p.look == LookChorus || p.look == LookBridge)
    {
        const int fam[] = { PosCrowdCenter, PosSky, PosWalls };
        const int famSurface[] = { PosFloor, PosWalls, PosCeiling };
        const int idx = (m_var.posFamily + (p.look == LookBridge ? 1 : 0)) % 3;
        if (p.move.shape != ShapeStep)
            p.move.preset = p.move.surface ? famSurface[idx] : fam[idx];
    }
    if (p.look == LookDrop)
        p.move.prism = m_var.prism != (p.escalation >= 2);
    if (m_var.goboIdx > 0 && p.move.gobo != GoboOpen)
    {
        const int g[] = { GoboGeometric, GoboRotating, GoboBreakup };
        p.move.gobo = g[(m_var.goboIdx + p.move.gobo) % 3];
    }
    if (m_stillUntilBar > s.barIndex)
        p.move.freeze = true;
}

/*****************************************************************************
 * Look selection
 *****************************************************************************/

int ShowDirector::chooseLook(const MusicalState &s, const Rig &rig)
{
    if (m_punt)
        return LookPunt;
    if (s.sourcesLost || (s.silence && m_moment == MomentNone))
        return LookIdle;

    switch (m_moment)
    {
    case MomentSpeech: return LookSpeech;
    case MomentFirstDance: return LookFirstDance;
    case MomentCake: return LookCake;
    case MomentCountdown: return LookCountdown;
    default: break;
    }
    if (s.silence)
        return LookIdle;
    if (s.barIndex < m_celebrationUntilBar)
        return LookCelebration;
    if (s.inCut)
        return LookCutBlack;
    if (s.buildPhase == 3 && s.planned)
        return LookPredropSuck;
    if (s.barIndex < m_stormUntilBar)
        return LookStrobeStorm;
    if (s.barIndex < m_tunnelUntilBar)
        return LookTechnoTunnel;

    double conf = 0;
    const int genre = effectiveGenre(m_settings, s, m_moment, &conf);
    const VenueProfile v = venue();
    const int band = m_plan.energyBand;
    int look = lookForSection(s.section);
    const bool atmos = m_settings.atmosphereAvailable && (rig.hasRole(RoleAtmos) || rig.count() == 0);

    // signature / event looks (Section 21)
    if (s.isPhraseStart && band >= 4)
    {
        const bool technoish = (genre == GenreTechno || genre == GenreHard) && conf >= 0.4;
        if (technoish && atmos && (s.section == SecGroove || s.section == SecDrop)
                && s.barIndex - m_lastTunnelBar >= 32)
        {
            m_lastTunnelBar = s.barIndex;
            m_tunnelUntilBar = s.barIndex + (genre == GenreTechno ? 16 : 8);
            m_plan.notes << QStringLiteral("TECHNO_TUNNEL");
            return LookTechnoTunnel;
        }
        const GenreProfile g = blendedGenreProfile(genre, conf, s.metal);
        const bool stormOk = band >= 5 && (s.section == SecDrop || s.section == SecGroove)
                && m_budget.stormsThisTrack < 1
                && barsBetween(s, m_budget.lastStormBeat) >= 32
                && m_plan.escalation >= 2 && g.strobe >= 0.6 && m_safeMode == false
                && s.annotations.noStrobe == false && rig.hasRole(RoleStrobe)
                && strobeSecondsLastMinute(s.nowMs) + v.maxContinuousStrobe <= v.strobePerMinute * v.budgetFactor;
        if (stormOk)
        {
            const double barSec = s.beatSec * s.beatsPerBar;
            const int bars = qBound(1, int(std::floor(v.maxContinuousStrobe / qMax(0.2, barSec))), 2);
            m_stormUntilBar = s.barIndex + bars;
            m_budget.stormsThisTrack++;
            m_budget.lastStormBeat = s.beat;
            m_plan.notes << QStringLiteral("STROBE_STORM %1 bar(s)").arg(bars);
            return LookStrobeStorm;
        }
    }

    if (s.section == SecChorus && s.vocalPresence > 0.6 && s.lowPresence < 0.2 && s.tier >= T2)
        return LookSingalong;
    if ((s.section == SecVerse || s.section == SecIntro || s.section == SecBreakdown
         || s.section == SecBridge) && s.vocalPresence > 0.65 && s.lowPresence < 0.12
            && s.density < 0.25 && band <= 2)
        return LookVocalFocus;
    if (s.section == SecGroove && (genre == GenreParty || (genre == GenreHouse && m_trackPalette.rainbow)))
        return LookRetroDisco;
    if ((s.section == SecBreakdown && (genre == GenreRock || genre == GenreHard || s.metal) && band <= 1)
            || (s.section == SecIntro && s.metal && band <= 1))
        return LookLightning;
    if (m_moment == MomentLastSong && s.section == SecChorus && partyGenre(genre))
        return LookCelebration;
    return look;
}

/*****************************************************************************
 * Look cards (Section 11, 21, 18.3)
 *****************************************************************************/

void ShowDirector::buildCard(int look, const MusicalState &s, const Rig &rig)
{
    ShowPlan &p = m_plan;
    for (int r = 0; r < RoleCount; r++)
        p.roles[r] = RoleCard();
    p.move = MoveCard();
    p.focusTarget = -1;
    p.extentMeters = -1;
    p.radialIn = -1;
    p.heightRise = -1;

    RoleCard &air = p.roles[RoleAir];
    RoleCard &wash = p.roles[RoleWash];
    RoleCard &back = p.roles[RoleBack];
    RoleCard &pix = p.roles[RolePixel];
    RoleCard &amb = p.roles[RoleAmbient];
    RoleCard &warm = p.roles[RoleWarm];
    RoleCard &blind = p.roles[RoleBlinder];
    RoleCard &strobe = p.roles[RoleStrobe];
    RoleCard &focus = p.roles[RoleFocus];
    RoleCard &fx = p.roles[RoleFx];
    MoveCard &mv = p.move;

    warm.dimToWarm = true;
    warm.white = true;
    warm.cct = 3000;
    focus.white = true;
    focus.cct = 3200;
    amb.slot2 = -1;

    const int bpb = qMax(1, s.beatsPerBar);
    const double prog = s.sectionProgress >= 0 ? s.sectionProgress : 0.5;
    const double barsIn = qMax(0.0, (s.beat - s.sectionStartBeat) / bpb);
    const int phraseIn = int(barsIn / qMax(1, s.phraseLen));
    const double vocal = s.vocalPresence;
    double conf = 0;
    const int genre = effectiveGenre(m_settings, s, m_moment, &conf);
    const int esc = p.escalation;
    const double escMul = esc >= 2 ? 1.1 : 1.0;
    const bool beatIntro = s.lowPresence > 0.3 && p.beatCoupled;

    switch (look)
    {
    case LookIdle:
        air.intensity = 0.10; air.slot = SlotP1;
        wash.intensity = 0.20; wash.satMul = 0.6;
        back.intensity = 0.20;
        pix.intensity = 0.25; pix.slot2 = SlotP3; pix.pixel = PixGradientRoll;
        pix.pixelBeats = 30.0 / qMax(0.2, s.beatSec);
        amb.intensity = 0.40; amb.slot2 = SlotP3; amb.split = SplitFrontBack;
        amb.field = FieldNoise; amb.fieldBeats = 64; amb.fieldDepth = 0.3;
        warm.intensity = 0.28;
        mv.preset = PosWalls; mv.shape = ShapeStatic; mv.gobo = GoboBreakup; mv.goboRotate = true;
        mv.zoom = 0.8;
        p.blendBeats = bpb;
        break;

    case LookIntro:
    {
        // progressive reveal (11.2), one layer per phrase
        amb.intensity = 0.30; amb.slot = SlotFloor;
        back.intensity = 0.50;
        warm.intensity = beatIntro ? 0.30 : 0.45;
        if (beatIntro == false)
        {
            warm.breathBars = 2;
            warm.breathDepth = 0.3;
        }
        if (phraseIn >= 1 || beatIntro == false)
        {
            pix.intensity = 0.35;
            pix.pixel = beatIntro ? PixChase : PixBreath;
            pix.pixelBeats = 1.0;
            pix.pulseOn = beatIntro ? EvKick : -1;
        }
        if (phraseIn >= 2)
        {
            air.intensity = 0.35;
            mv.shape = ShapeTiltSweep;
            mv.cycleBeats = 24;
            mv.size = 0.4;
            mv.mirror = true;
            mv.gobo = GoboGeometric;
            mv.preset = PosCeiling;
            mv.formation = rig.layoutLevel() >= LayoutL2 ? FormSharedShape : FormNone;
        }
        if (phraseIn >= 3)
        {
            wash.intensity = 0.30;
            wash.pulseDepth = 0.2;
            back.pulseDepth = 0.25;
            back.pulseOn = EvKick;
        }
        if (vocal > 0.5 && beatIntro == false)
            focus.intensity = 0.4;
        p.extentMeters = 1.5 + 1.2 * phraseIn;
        amb.field = FieldGradient;
        p.blendBeats = bpb;
        break;
    }

    case LookVerse:
        air.intensity = 0.50 * escMul;
        mv.shape = ShapeFigure8; mv.cycleBeats = 12; mv.size = esc >= 2 ? 0.6 : 0.4;
        mv.spread = 0.25; mv.preset = PosFloor; mv.gobo = GoboGeometric; mv.formation = FormZoneSweep;
        wash.intensity = 0.50 * escMul; wash.satMul = 0.85; wash.pulseDepth = 0.15;
        back.intensity = 0.50 * escMul; back.pulseDepth = 0.30; back.pulseOn = EvKick;
        back.snareBoost = 0.15; back.alternation = AltLeftRight;
        pix.intensity = 0.40 * escMul; pix.pixel = PixChase; pix.pixelBeats = esc >= 2 ? 0.5 : 1.0;
        pix.sparkle = p.energyBand >= 3 ? 0.15 : 0.0;
        amb.intensity = 0.40;
        warm.intensity = 0.40;
        if (genre == GenreRock)
        {
            warm.pulseOn = EvBeat; warm.pulseDiv = bpb; warm.pulseDepth = 0.4; warm.pulseEnv = EnvPunch;
        }
        else
        {
            warm.breathBars = 2; warm.breathDepth = 0.25;
        }
        focus.intensity = vocal > 0.4 ? 0.5 : 0.0;
        wash.field = FieldPlaneWave; wash.fieldBeats = 2.0 * bpb; wash.fieldDepth = 0.3;
        p.extentMeters = 3.0;
        p.blendBeats = bpb;
        break;

    case LookPreChorus:
        air.intensity = lerp(0.5, 0.7, prog); air.slot2 = SlotP2;
        air.split = prog >= 0.5 ? SplitAlternate : SplitNone;
        mv.shape = ShapeFanBreath; mv.formation = FormFan; mv.preset = PosCrowdCenter;
        mv.cycleBeats = lerp(8, 4, prog); mv.size = 0.5; mv.zoom = lerp(0.5, 0.2, prog);
        wash.intensity = lerp(0.5, 0.7, prog); wash.slot = prog > 0.66 ? SlotP2 : SlotP1;
        wash.pulseDepth = 0.35; wash.pulseOn = EvKick;
        back.intensity = 0.6; back.pulseDepth = 0.3; back.snareBoost = 0.2;
        pix.intensity = 0.5; pix.pixel = PixFillProgress; pix.pixelParam = 0.7 * prog;
        pix.slot = prog > 0.5 ? SlotP2 : SlotP1; pix.pulseOn = EvSnare; pix.pulseDepth = 0.3;
        amb.intensity = 0.4;
        warm.intensity = lerp(0.4, 0.6, prog);
        p.heightRise = 0.6 * prog;
        p.extentMeters = 3.0 + 3.0 * prog;
        p.blendBeats = 0.5 * bpb;
        break;

    case LookBuild:
    {
        double bp = s.buildProgress >= 0 ? s.buildProgress : prog;
        if (s.planned == false)
            bp = qMin(0.45, barsIn / 16.0); // T0/T1: phase A only (R1)
        const bool phaseB = bp >= 0.5;
        if (phaseB == false)
        {
            const double a = bp / 0.5;
            air.intensity = lerp(0.5, 0.7, a);
            mv.formation = FormConverge; mv.preset = PosCrowdCenter;
            mv.cycleBeats = lerp(8, 4, a); mv.shape = ShapeCircle; mv.size = lerp(0.5, 0.25, a);
            mv.zoom = lerp(0.5, 0.15, a);
            wash.intensity = 0.4; wash.slot = bp > 0.3 ? SlotP2 : SlotP1; wash.satMul = lerp(0.8, 1.0, a);
            back.intensity = 0.5; back.pulseDepth = s.lowPresence > 0.3 ? 0.3 : 0.0; back.pulseOn = EvKick;
            pix.intensity = 0.6; pix.pixel = PixFillProgress; pix.pixelParam = bp;
            amb.intensity = 0.4; amb.slot = bp > 0.3 ? SlotP2 : SlotP1;
            warm.intensity = lerp(0.2, 0.4, a);
        }
        else
        {
            const double b = clamp01((bp - 0.5) / 0.45);
            const double beatHz = s.bpm / 60.0;
            air.intensity = lerp(0.7, 1.0, b); air.slot = SlotP2;
            mv.formation = FormFollowTarget; mv.preset = PosSky; mv.shape = ShapeCircle;
            mv.cycleBeats = lerp(4, 2, b); mv.size = 0.2; mv.zoom = 0.1; mv.tiltBias = b;
            wash.intensity = lerp(0.4, 0.7, b); wash.slot = SlotP2; wash.split = SplitNone;
            back.intensity = 0.55; back.slot = SlotP2;
            pix.intensity = 0.9; pix.pixel = PixFillProgress; pix.pixelParam = lerp(0.5, 1.0, b);
            pix.strobeHz = beatHz * (b < 0.4 ? 1.0 : (b < 0.75 ? 2.0 : 4.0)); // small-area segment strobe
            amb.intensity = 0.4; amb.slot = SlotP2;
            warm.intensity = lerp(0.4, 0.8, b);
            const double barsLeft = s.barsToBoundary >= 0 ? s.barsToBoundary : 8.0;
            const double rampBars = esc >= 2 ? 8.0 : 4.0;
            if (barsLeft <= rampBars && s.planned)
            {
                strobe.intensity = 0.8;
                strobe.white = true;
                strobe.cct = 6500;
                strobe.strobeHz = beatHz * (barsLeft > rampBars * 0.5 ? 1.0 : (barsLeft > 1.0 ? 2.0 : 4.0));
            }
            if (barsLeft <= 2.0 && esc >= 2 && s.buildEndsInDrop == 1)
            {
                blind.intensity = 0.3 * (1.0 - barsLeft / 2.0); // BLINDER_SWELL
                blind.white = true;
                blind.cct = 3200;
            }
        }
        p.radialIn = s.planned ? bp : -1.0;
        p.heightRise = bp;
        p.extentMeters = -1;
        p.blendBeats = 0.25 * bpb;
        break;
    }

    case LookPredropSuck:
    case LookCutBlack:
        mv.preset = PosFanOut; mv.formation = FormFan; mv.shape = ShapeStatic; mv.prism = true;
        mv.zoom = 0.1;
        p.blendBeats = 1.0 / 16.0;
        break;

    case LookDrop:
    {
        const bool halfTime = s.halfTime || genre == GenreBass;
        air.intensity = 0.9 * escMul; air.slot = SlotP2;
        mv.shape = ShapeBallyhoo; mv.cycleBeats = halfTime ? 6 : 3; mv.size = 0.8; mv.spread = 0.25;
        mv.zoom = 0.1; mv.gobo = GoboOpen; mv.preset = PosCrowdCenter; mv.formation = FormCrossfire;
        mv.steps << PosFanOut << PosCrowdLeft << PosSky << PosCrowdRight;
        mv.stepBeats = halfTime ? bpb : 0.5 * bpb;
        if (esc >= 2)
            mv.steps.prepend(PosFanIn);
        wash.intensity = 0.85 * escMul; wash.slot = SlotP2; wash.slot2 = SlotP1;
        wash.split = (s.phraseIndex % 2) ? SplitSide : SplitNone;
        wash.pulseDepth = 0.7; wash.pulseOn = EvKick; wash.pulseEnv = EnvPulse;
        wash.snareBoost = 0.2; wash.alternation = AltUnison;
        wash.bassFollow = halfTime ? 0.7 : 0.0;
        back.intensity = 0.8; back.slot = SlotP2; back.pulseDepth = 0.5; back.pulseOn = EvKick;
        back.alternation = AltLeftRight;
        pix.intensity = 0.9; pix.slot = SlotP2; pix.slot2 = SlotAcc;
        pix.pixel = PixChase; pix.pixelBeats = 0.25; pix.pulseOn = EvKick; pix.pulseDepth = 0.4;
        pix.sparkle = 0.3;
        amb.intensity = 0.65; amb.slot = (m_bigCount % 2) ? SlotP3 : SlotP2;
        warm.intensity = 0.5; warm.pulseDepth = 0.5; warm.pulseEnv = EnvPunch;
        if (s.bpm <= 110.0) warm.pulseOn = EvKick;
        else { warm.pulseOn = EvBeat; warm.pulseDiv = 2; }
        fx.intensity = (genre == GenreEdm || partyGenre(genre) || genre == GenreHouse) ? 0.9 : 0.0;
        wash.field = FieldPlaneWave; wash.fieldBeats = bpb; wash.fieldDepth = 0.25;
        if (s.reducedDrive)
        {
            for (int r = 0; r < RoleCount; r++)
                p.roles[r].pulseDepth *= 0.8;
        }
        p.blendBeats = 0.0;
        break;
    }

    case LookChorus:
        air.intensity = 0.8 * escMul; air.slot = SlotP2; air.slot2 = SlotP1; air.split = SplitAlternate;
        mv.shape = (m_bigCount % 2) ? ShapeCircle : ShapeFigure8; mv.cycleBeats = 6; mv.size = 0.8;
        mv.mirror = true; mv.zoom = 0.6; mv.preset = PosAudienceSweep; mv.formation = FormZoneSweep;
        wash.intensity = 0.8 * escMul; wash.slot = SlotP2; wash.pulseDepth = 0.5; wash.pulseOn = EvKick;
        wash.snareBoost = 0.2; wash.alternation = AltLeftRight;
        back.intensity = 0.8; back.slot = SlotP2; back.slot2 = SlotP1;
        back.split = (s.phraseIndex % 2) ? SplitSide : SplitNone; back.pulseDepth = 0.4;
        pix.intensity = 0.7; pix.slot = SlotP2; pix.slot2 = SlotP1; pix.pixel = PixWave;
        pix.pixelBeats = 2.0 * bpb; pix.sparkle = 0.3;
        amb.intensity = 0.6; amb.slot = SlotP2;
        warm.intensity = 0.7; warm.pulseOn = EvBeat; warm.pulseDiv = bpb; warm.pulseDepth = 0.4;
        focus.intensity = vocal > 0.45 ? 0.6 : 0.0;
        fx.intensity = partyGenre(genre) ? 0.7 : 0.0;
        if (esc >= 3)
        {
            wash.slot2 = SlotAcc; // audience light on the final chorus
            wash.intensity = qMin(1.0, wash.intensity + 0.1);
        }
        p.blendBeats = 0.25;
        break;

    case LookGroove:
        air.intensity = 0.7; air.slot = SlotP1;
        mv.shape = (m_bigCount % 2) ? ShapePanSweep : ShapeTiltSweep; mv.cycleBeats = 12; mv.size = 0.5;
        mv.spread = 0.12; mv.formation = (m_bigCount % 2) ? FormSharedShape : FormParallel;
        mv.preset = PosSky; mv.gobo = GoboRotating;
        mv.steps << PosSky << PosCrowdCenter << PosFanOut;
        mv.stepBeats = 3.0 * bpb;
        wash.intensity = 0.6; wash.pulseDepth = 0.5; wash.pulseOn = EvKick;
        back.intensity = 0.6; back.pulseDepth = 0.3; back.alternation = AltSequential;
        pix.intensity = 0.6; pix.pixel = (m_bigCount % 2) ? PixComet : PixChase; pix.pixelBeats = 0.5;
        pix.sparkle = 0.35; pix.slot2 = SlotAcc;
        amb.intensity = 0.45;
        amb.bassFollow = 0.3;
        warm.intensity = 0.35; warm.pulseOn = EvBeat; warm.pulseDiv = 1; warm.pulseDepth = 0.3;
        warm.alternation = AltSequential;
        fx.intensity = (genre == GenreHouse || partyGenre(genre)) ? 0.6 : 0.0;
        // evolution: every 16 bars add or remove one layer
        if ((m_bigCount % 3) == 1) pix.sparkle = 0.0;
        if ((m_bigCount % 3) == 2) air.intensity = 0.55;
        p.extentMeters = 6.0;
        p.blendBeats = bpb;
        break;

    case LookBreakdown:
    {
        const bool sad = s.valence < 0.45;
        air.intensity = 0.4; air.slot = sad ? SlotP1 : SlotP3; air.satMul = sad ? 0.7 : 1.0;
        mv.shape = ShapeCircle; mv.cycleBeats = 24; mv.size = 0.8; mv.zoom = 0.8;
        mv.gobo = GoboBreakup; mv.goboRotate = true; mv.preset = PosCeiling;
        mv.formation = rig.layoutLevel() >= LayoutL2 ? FormSharedShape : FormNone;
        wash.intensity = 0.3; wash.slot = SlotP1; wash.slot2 = SlotP3; wash.split = SplitSide;
        wash.breathBars = 2; wash.breathDepth = 0.3; wash.pulseOn = -1;
        back.intensity = 0.5; back.slot = SlotP3; back.pulseOn = -1;
        pix.intensity = 0.3; pix.slot2 = SlotP3; pix.pixel = PixGradientRoll; pix.pixelBeats = 8.0 * bpb;
        pix.sparkle = 0.1; pix.pulseOn = -1;
        amb.intensity = 0.3; amb.slot = SlotP3;
        warm.intensity = 0.4; warm.breathBars = 4; warm.breathDepth = 0.4;
        focus.intensity = vocal > 0.45 ? 0.6 : 0.0;
        if (m_settings.venue == VenueStage)
        {
            blind.intensity = 0.15; blind.white = true; blind.cct = 2800; // BLINDER_GLOW
        }
        amb.field = FieldRotarySweep; amb.fieldBeats = 6.0 * bpb; amb.fieldDepth = 0.4;
        wash.field = FieldRotarySweep; wash.fieldBeats = 6.0 * bpb; wash.fieldDepth = 0.3;
        p.blendBeats = 3.0 * bpb;
        break;
    }

    case LookBridge:
        air.intensity = 0.5; air.slot = SlotP3;
        mv.shape = ShapeLissajous; mv.cycleBeats = 12; mv.size = 0.6; mv.preset = PosWalls;
        mv.gobo = GoboGeometric;
        wash.intensity = 0.5; wash.slot = SlotP3; wash.pulseDepth = 0.25;
        back.intensity = 0.5; back.slot = SlotP3; back.pulseDepth = 0.2;
        pix.intensity = 0.45; pix.slot = SlotP3; pix.pixel = PixBounce; pix.pixelBeats = 0.5;
        amb.intensity = 0.4; amb.slot = SlotP3;
        warm.intensity = 0.4;
        wash.field = FieldHeightRise; // new direction family: vertical
        p.blendBeats = bpb;
        break;

    case LookSolo:
        focus.intensity = 0.8; p.focusTarget = PosDj;
        air.intensity = 0.3; air.slot = SlotP2;
        mv.shape = ShapePanSweep; mv.cycleBeats = 16; mv.size = 0.3; mv.preset = PosSky;
        wash.intensity = 0.5; wash.slot = SlotP2; wash.pulseDepth = 0.3;
        back.intensity = 0.5; back.slot = SlotP2; back.pulseDepth = 0.3;
        pix.intensity = 0.5; pix.slot = SlotP2; pix.pixel = PixWave; pix.pixelBeats = bpb;
        warm.intensity = 0.4;
        if (genre == GenreRock) { warm.pulseOn = EvKick; warm.pulseDepth = 0.5; warm.pulseEnv = EnvPunch; }
        amb.intensity = 0.35; amb.slot = SlotP2;
        p.blendBeats = bpb;
        break;

    case LookOutro:
    {
        // reverse reveal: rhythm first, then AIR, then PIXEL
        const double f = qMax(0.4, 1.0 - 0.15 * phraseIn);
        air.intensity = phraseIn >= 2 ? 0.0 : 0.5 * f;
        mv.shape = ShapeTiltSweep; mv.cycleBeats = qMin(32.0, 12.0 * std::pow(2.0, phraseIn));
        mv.size = 0.4; mv.preset = PosCeiling;
        wash.intensity = 0.45 * f; wash.pulseDepth = phraseIn >= 1 ? 0.0 : 0.3;
        back.intensity = 0.45 * f; back.pulseDepth = phraseIn >= 1 ? 0.0 : 0.25;
        pix.intensity = phraseIn >= 3 ? 0.0 : 0.4 * f; pix.pixel = PixWave; pix.pixelBeats = 2.0 * bpb;
        amb.intensity = 0.4;
        warm.intensity = 0.35;
        p.extentMeters = qMax(1.5, 6.0 - 1.5 * phraseIn);
        p.blendBeats = bpb;
        break;
    }

    case LookTechnoTunnel:
        air.intensity = 0.9; air.slot = SlotP1; air.white = (m_bigCount % 2) == 1;
        mv.formation = FormConverge; mv.preset = PosFanIn; mv.shape = ShapeTiltSweep; mv.cycleBeats = 16;
        mv.size = 0.25; mv.spread = 0.0; mv.zoom = 0.05;
        wash.intensity = 0.3; wash.pulseDepth = 0.8; wash.pulseOn = EvKick; wash.alternation = AltUnison;
        back.intensity = 0.15;
        pix.intensity = 0.8; pix.pixel = PixChase; pix.pulseOn = EvKick; pix.pulseDepth = 1.0;
        pix.alternation = AltSequential; pix.pixelBeats = 1.0;
        amb.intensity = 0.08;
        p.blendBeats = 0.25;
        break;

    case LookStrobeStorm:
    {
        const double rate = noteRateUnderCap(s.bpm, flashCap(), 4.0);
        strobe.intensity = 1.0; strobe.white = true; strobe.cct = 6500; strobe.strobeHz = rate;
        air.intensity = 1.0; air.white = true; air.cct = 6500;
        mv.shape = ShapeStep; mv.steps << PosSky << PosFanIn << PosSky << PosFanOut; mv.stepBeats = 1;
        pix.intensity = 1.0; pix.white = true; pix.pixel = PixSegmentStrobe; pix.strobeHz = rate;
        p.blendBeats = 0.0;
        break;
    }

    case LookLightning:
    {
        const LightColor deep(250.0, 1.0);
        for (int r : { int(RoleAir), int(RoleWash), int(RoleBack), int(RolePixel), int(RoleAmbient) })
        {
            p.roles[r].intensity = 0.15;
            p.roles[r].fixedColor = true;
            p.roles[r].color = deep;
            p.roles[r].pulseOn = -1;
        }
        mv.shape = ShapeStatic; mv.preset = PosSky;
        p.blendBeats = bpb;
        break;
    }

    case LookSingalong:
        wash.intensity = 0.45; wash.white = true; wash.cct = 3200; wash.pulseOn = -1;
        blind.intensity = 0.4; blind.white = true; blind.cct = 3000;
        air.intensity = 0.5; air.slot = SlotP2; mv.preset = PosSky; mv.shape = ShapeStatic;
        pix.intensity = 0.4; pix.slot = SlotP2; pix.pixel = PixWave; pix.pixelBeats = 4.0 * bpb;
        pix.pulseOn = -1;
        focus.intensity = 0.6;
        amb.intensity = 0.4; amb.slot = SlotP2;
        p.blendBeats = bpb;
        break;

    case LookVocalFocus:
        focus.intensity = 0.7; p.focusTarget = PosDj;
        for (int r : { int(RoleAir), int(RoleWash), int(RoleBack), int(RolePixel), int(RoleAmbient), int(RoleWarm) })
        {
            p.roles[r].intensity = 0.15;
            p.roles[r].pulseOn = -1;
        }
        mv.freeze = true;
        p.blendBeats = bpb;
        break;

    case LookRetroDisco:
        air.intensity = 0.6; mv.shape = ShapeCircle; mv.cycleBeats = 16; mv.size = 0.6;
        mv.formation = FormSharedShape; mv.preset = PosCeiling; mv.gobo = GoboRotating; mv.goboRotate = true;
        pix.intensity = 0.6; pix.pixel = PixSparkle; pix.pixelParam = 0.3; pix.sparkle = 0.5;
        wash.intensity = 0.6; wash.fixedColor = true;
        wash.color = LightColor(double((s.phraseIndex < 0 ? 0 : s.phraseIndex) % 6) * 60.0, 1.0);
        wash.pulseDepth = 0.4; wash.pulseOn = EvKick;
        warm.intensity = 0.5; warm.pulseOn = EvBeat; warm.pulseDiv = 1; warm.pulseDepth = 0.5;
        warm.alternation = AltSequential;
        back.intensity = 0.5; back.pulseDepth = 0.3;
        amb.intensity = 0.5;
        fx.intensity = 0.8;
        p.blendBeats = bpb;
        break;

    case LookCelebration:
        air.intensity = 0.9; air.slot = SlotP2; mv.shape = ShapeBallyhoo; mv.cycleBeats = 4; mv.size = 0.9;
        mv.preset = PosAudienceSweep;
        pix.intensity = 0.9; pix.slot = SlotP2; pix.pixel = PixCenterOut; pix.pixelBeats = bpb;
        warm.intensity = 0.8; warm.pulseOn = EvBeat; warm.pulseDiv = 1; warm.pulseDepth = 0.4;
        wash.intensity = 0.9; wash.slot = SlotP2; wash.pulseDepth = 0.5; wash.pulseOn = EvKick;
        back.intensity = 0.8; back.slot = SlotP2; back.pulseDepth = 0.4;
        amb.intensity = 0.7; amb.slot = SlotP2;
        fx.intensity = 0.9;
        p.blendBeats = 0.25;
        break;

    case LookPunt:
        wash.intensity = 0.5; wash.white = true; wash.cct = 3200; wash.pulseOn = -1;
        amb.intensity = 0.4; amb.pulseOn = -1;
        air.intensity = 0.3; air.pulseOn = -1; mv.preset = PosHome; mv.shape = ShapeStatic; mv.zoom = 1.0;
        mv.freeze = false;
        p.blendBeats = bpb;
        break;

    case LookSpeech:
        focus.intensity = 0.7; p.focusTarget = PosDj;
        wash.intensity = 0.3; wash.pulseOn = -1;
        amb.intensity = 0.3; amb.pulseOn = -1;
        pix.intensity = 0.2; pix.pulseOn = -1;
        warm.intensity = 0.3;
        mv.freeze = true; mv.preset = PosHome;
        p.blendBeats = bpb;
        break;

    case LookFirstDance:
        focus.intensity = 0.45; focus.white = false; focus.slot = SlotP1; p.focusTarget = PosFloor;
        wash.intensity = 0.2; wash.slot = SlotP1; wash.pulseOn = -1;
        warm.intensity = 0.4; warm.breathBars = 4; warm.breathDepth = 0.35;
        pix.intensity = 0.2; pix.pixel = PixGradientRoll; pix.pixelBeats = 8.0 * bpb; pix.pulseOn = -1;
        amb.intensity = 0.3; amb.pulseOn = -1;
        mv.gobo = GoboBreakup; mv.goboRotate = true; mv.shape = ShapeStatic; mv.preset = PosFloor;
        p.blendBeats = 2.0 * bpb;
        break;

    case LookCake:
        wash.intensity = 0.2; wash.white = true; wash.cct = 2700; wash.pulseOn = -1;
        amb.intensity = 0.2; amb.white = true; amb.cct = 2700;
        focus.intensity = 0.7; p.focusTarget = PosFloor;
        pix.intensity = 0.3; pix.pixel = PixSparkle; pix.pixelParam = 0.25; pix.white = true; pix.cct = 3200;
        warm.intensity = 0.3;
        mv.freeze = true;
        p.blendBeats = bpb;
        break;

    case LookCountdown:
    {
        const double cp = m_momentSinceMs >= 0 ? clamp01((s.nowMs - m_momentSinceMs) / (m_countdownSec * 1000.0)) : 0.0;
        pix.intensity = 0.8; pix.pixel = PixFillProgress; pix.pixelParam = cp; pix.slot = SlotP2;
        air.intensity = lerp(0.4, 0.9, cp); mv.formation = FormConverge; mv.preset = PosSky;
        mv.tiltBias = cp; mv.shape = ShapeCircle; mv.size = lerp(0.4, 0.1, cp); mv.cycleBeats = 4;
        warm.intensity = lerp(0.2, 0.8, cp);
        wash.intensity = lerp(0.3, 0.6, cp); wash.slot = SlotP2;
        amb.intensity = 0.4;
        p.heightRise = cp;
        p.blendBeats = bpb;
        break;
    }

    case LookHouseLights:
    default:
        wash.intensity = 1.0; wash.white = true; wash.cct = 4000;
        amb.intensity = 1.0; amb.white = true; amb.cct = 4000;
        p.blendBeats = 0;
        break;
    }

    // vocal focus light follows vocal phrases (SWELL on VOCAL_IN, fade on VOCAL_OUT)
    if (focus.intensity > 0.0 && (look == LookVerse || look == LookChorus || look == LookBreakdown
                                  || look == LookIntro))
        focus.intensity *= smooth01((vocal - 0.3) / 0.3);
    if (focus.intensity > 0.0 && p.focusTarget < 0)
        p.focusTarget = PosDj;

    // AIR tilt height follows brightness (9.3)
    if (look == LookVerse || look == LookGroove || look == LookChorus || look == LookDrop)
        mv.tiltBias += (s.brightness - 0.5) * 0.4;
}

/*****************************************************************************
 * Genre / venue / band / spatial / DJ FX modifiers
 *****************************************************************************/

void ShowDirector::applyGenreVenue(const MusicalState &s)
{
    ShowPlan &p = m_plan;
    double conf = 0;
    const int genre = effectiveGenre(m_settings, s, m_moment, &conf);
    const GenreProfile g = blendedGenreProfile(genre, conf, s.metal);
    const VenueProfile v = venue();
    const bool calm = calmGenre(genre) && conf >= 0.4;

    for (int r = 0; r < RoleCount; r++)
    {
        RoleCard &c = p.roles[r];
        c.pulseDepth = clamp01(c.pulseDepth * g.pulseDepth);
        c.snareBoost *= g.accentDensity;
        if (g.strobe < 0.15 || calm)
            c.strobeHz = (r == RolePixel && c.strobeHz > 0) ? 0.0 : (r == RoleStrobe ? 0.0 : c.strobeHz);
        if (calm)
        {
            c.pulseDepth *= 0.2;
            c.sparkle *= 0.3;
        }
        if (g.maxHues <= 1)
        {
            if (c.slot == SlotP3) c.slot = SlotP1;
            if (c.slot2 == SlotP3 || c.slot2 == SlotP2) c.slot2 = -1;
        }
        // low valence: more saturated/darker, high valence: lighter (9.3)
        c.satMul *= s.valence < 0.35 ? 1.0 : 1.0;
    }
    p.roles[RoleWarm].intensity = clamp01(p.roles[RoleWarm].intensity * (0.6 + 0.8 * g.warm));
    if (calm)
    {
        p.roles[RoleStrobe].intensity = 0;
        p.roles[RoleBlinder].intensity = 0;
        p.roles[RoleFx].intensity = 0;
    }

    MoveCard &mv = p.move;
    const double speed = g.moveSpeed * (0.75 + 0.5 * m_settings.excitement);
    mv.cycleBeats = mv.cycleBeats / qMax(0.2, speed);
    if (calm)
        mv.cycleBeats = qMax(16.0, mv.cycleBeats);
    mv.size = clamp01(mv.size * g.moveSize * v.moveSizeLimit * m_settings.movementSize);
    if (s.halfTime && mv.shape != ShapeStep)
        mv.cycleBeats *= 2.0;

    p.maxIntensity = v.maxIntensity;
    p.ambientFloor = v.ambientFloor;
    p.maxBlackoutSec = v.maxBlackout;
    p.audienceSweepMax = m_safeMode ? 0.0 : v.audienceSweepMax;
    p.audienceNarrowAllowed = v.audienceSweepNarrow && m_safeMode == false;
}

void ShowDirector::applyBandLimits(const MusicalState &s)
{
    ShowPlan &p = m_plan;
    const int band = p.energyBand;
    const double depthCap[] = { 0.0, 0.15, 0.30, 0.50, 1.0, 1.0 };

    auto unlocked = [band](int role) -> bool
    {
        switch (role)
        {
        case RoleAmbient: case RoleWarm: case RoleBack: case RoleAtmos: return true;
        case RoleAir: case RoleFocus: return band >= 1;
        case RoleWash: case RolePixel: case RoleFx: return band >= 2;
        case RoleBlinder: case RoleStrobe: return band >= 4;
        default: return true;
        }
    };

    // within the band: base intensities 80..120 % (10)
    const double lo[] = { 0.0, 0.10, 0.30, 0.50, 0.70, 0.85 };
    const double hi[] = { 0.10, 0.30, 0.50, 0.70, 0.85, 1.00 };
    const double inBand = clamp01((s.energy - lo[band]) / qMax(0.01, hi[band] - lo[band]));
    const double scale = 0.8 + 0.4 * inBand;

    int leadGroups = 0;
    QList<QPair<double, int> > pulses;
    for (int r = 0; r < RoleCount; r++)
    {
        RoleCard &c = p.roles[r];
        if (unlocked(r) == false)
        {
            if (r == RoleStrobe || r == RoleBlinder)
            {
                c.intensity = 0;
                c.strobeHz = 0;
            }
            else
                c.intensity *= 0.35;
        }
        c.intensity = clamp01(c.intensity * scale);
        c.pulseDepth = qMin(c.pulseDepth, depthCap[band]);
        if (band < 4 && r == RolePixel && c.strobeHz > 0 && p.look != LookBuild)
            c.strobeHz = 0;
        if (c.pulseDepth > 0 && c.pulseOn >= 0)
            pulses << qMakePair(c.pulseDepth, r);
    }
    // lead groups: E2 one, E3 two, else no limit (12.1, 10)
    std::sort(pulses.begin(), pulses.end(), [](const QPair<double, int> &a, const QPair<double, int> &b)
    {
        return a.first > b.first;
    });
    const int maxGroups = band <= 2 ? 1 : (band == 3 ? 2 : RoleCount);
    for (const QPair<double, int> &pr : pulses)
    {
        leadGroups++;
        if (leadGroups > maxGroups)
            p.roles[pr.second].pulseDepth *= 0.5 * (leadGroups == maxGroups + 1 ? 1.0 : 0.0);
    }

    // beatless passage: no beat coupling (11.13)
    if (p.beatCoupled == false)
    {
        for (int r = 0; r < RoleCount; r++)
        {
            RoleCard &c = p.roles[r];
            c.pulseDepth = 0;
            c.snareBoost = 0;
            c.strobeHz = 0;
            if (c.pixel == PixChase || c.pixel == PixComet || c.pixel == PixSegmentStrobe
                    || c.pixel == PixAlternate)
                c.pixel = PixBreath;
        }
    }
}

void ShowDirector::applySpatial(const MusicalState &s, const Rig &rig)
{
    ShowPlan &p = m_plan;
    if (rig.layoutLevel() == LayoutL0)
    {
        p.extentMeters = -1;
        return;
    }
    if (p.extentMeters < 0 && (p.look == LookVerse || p.look == LookGroove || p.look == LookDrop
                               || p.look == LookChorus || p.look == LookPreChorus))
    {
        const double ext[] = { 2.0, 2.0, 3.0, 4.5, 7.0, -1.0 };
        p.extentMeters = ext[p.energyBand];
    }
    else if (p.extentMeters > 0 && p.energyBand >= 5)
        p.extentMeters = -1;
    Q_UNUSED(s)
}

void ShowDirector::applyDjFx(const MusicalState &s)
{
    ShowPlan &p = m_plan;
    p.tension = clamp01(s.hpf);
    p.underwater = clamp01(s.lpf);
    p.afterglowMul = s.echo ? 2.5 : (s.reverb ? 1.5 : 1.0);
    p.stutter = s.loopRoll || (s.loopActive && s.loopBeats > 0 && s.loopBeats <= 1.0);
    p.stutterBeats = s.loopBeats > 0 ? s.loopBeats : 0.5;

    if (p.tension > 0.05)
    {
        p.roles[RoleWash].intensity *= 1.0 - 0.3 * p.tension;
        p.move.tiltBias += 0.5 * p.tension;
        if (p.tension > 0.3)
        {
            p.roles[RolePixel].pixel = PixFillProgress;
            p.roles[RolePixel].pixelParam = p.tension;
        }
    }
    if (p.underwater > 0.05)
        p.move.cycleBeats *= 1.0 + p.underwater;
    if (s.eqLowKill)
    {
        for (int r = 0; r < RoleCount; r++)
            p.roles[r].pulseDepth = 0;
        p.roles[RoleWash].intensity *= 0.7;
    }
    if (s.reverb)
        p.move.zoom = qMin(1.0, p.move.zoom + 0.3);
    if (s.brake)
        m_brake = qMin(1.0, m_brake + s.dt / qMax(0.2, 2.0 * s.beatSec));
    else
        m_brake = qMax(0.0, m_brake - s.dt);
    p.brake = m_brake;
}

/*****************************************************************************
 * Budgets (14.3) and accents
 *****************************************************************************/

double ShowDirector::strobeSecondsLastMinute(qint64 nowMs) const
{
    double sum = 0;
    for (const QPair<qint64, qint64> &sp : m_budget.strobeSpans)
    {
        const qint64 a = qMax(sp.first, nowMs - 60000);
        if (sp.second > a)
            sum += (sp.second - a) / 1000.0;
    }
    return sum;
}

bool ShowDirector::whiteAllowed(const MusicalState &s) const
{
    double sum = 0;
    for (const QPair<qint64, double> &w : m_budget.whiteSamples)
    {
        if (s.nowMs - w.first <= 600000)
            sum += w.second;
    }
    const double budget = 60.0 * (m_plan.escalation >= 3 ? 1.1 : 1.0); // 10 % of 10 min
    return sum < budget;
}

void ShowDirector::noteWhite(const MusicalState &s, double seconds)
{
    m_budget.whiteSamples << qMakePair(s.nowMs, seconds);
    while (m_budget.whiteSamples.isEmpty() == false && s.nowMs - m_budget.whiteSamples.first().first > 600000)
        m_budget.whiteSamples.removeFirst();
}

bool ShowDirector::accentSlot(const MusicalState &s, int priority)
{
    // 12.2: max accents per bar per band; priority 0 = IMPACT / hits (always)
    if (s.barIndex != m_accentBar)
    {
        m_accentBar = s.barIndex;
        m_accentCount = 0;
    }
    const int caps[] = { 0, 0, 1, 2, 4, 8 };
    const int cap = int(std::lround(caps[m_plan.energyBand] * (0.5 + m_settings.excitement)));
    if (priority == 0 || m_accentCount < cap)
    {
        m_accentCount++;
        return true;
    }
    return false;
}

Accent ShowDirector::makeAccent(int kind, RoleMask roles, const MusicalState &s, double strength,
                                int env, double beats) const
{
    Accent a;
    a.kind = kind;
    a.roles = roles;
    a.startBeat = s.beat;
    a.startMs = s.nowMs;
    a.strength = strength;
    a.envelope = env;
    a.durationBeats = beats;
    return a;
}

bool ShowDirector::fireBlinder(const MusicalState &s, double strength, bool impactPair)
{
    const VenueProfile v = venue();
    if (v.blinders == false || m_safeMode || s.annotations.noBlinder)
        return false;
    if (m_plan.energyBand < 4 || (s.reducedDrive && impactPair == false))
        return false;
    double conf = 0;
    const int genre = effectiveGenre(m_settings, s, m_moment, &conf);
    if (calmGenre(genre) && conf >= 0.4)
        return false;
    const double cooldownBars = 8.0 / qMax(0.3, v.budgetFactor);
    const bool pairOk = impactPair && barsBetween(s, m_budget.lastBlinderBeat) < s.phraseLen;
    if (barsBetween(s, m_budget.lastBlinderBeat) < cooldownBars && pairOk == false)
        return false;
    QList<qint64> &times = m_budget.blinderTimes;
    while (times.isEmpty() == false && s.nowMs - times.first() > 60000)
        times.removeFirst();
    double perMinute = v.blinderHitsPerMinute * v.budgetFactor;
    if (s.tier <= T1 && m_plan.energyBand < 5)
        perMinute *= 0.7; // running budget with 30 % reserve
    if (times.size() >= int(std::floor(perMinute + 0.5)))
        return false;
    times << s.nowMs;
    m_budget.lastBlinderBeat = s.beat;
    m_budget.lastBlinderMs = s.nowMs;
    Accent a = makeAccent(AccBlinder, roleBit(RoleBlinder), s, strength * v.blinderMax,
                          EnvAfterglow, 1.5);
    a.useColor = true;
    a.color = LightColor::white(3200);
    a.name = QStringLiteral("BLINDER_HIT");
    m_plan.accents << a;
    return true;
}

bool ShowDirector::fireStrobe(const MusicalState &s, double strength, double beats, double hz, RoleMask roles)
{
    const VenueProfile v = venue();
    double conf = 0;
    const int genre = effectiveGenre(m_settings, s, m_moment, &conf);
    const GenreProfile g = blendedGenreProfile(genre, conf, s.metal);
    if (s.annotations.noStrobe || g.strobe < 0.15 || m_plan.energyBand < 4)
        return false;
    if (s.nowMs < m_budget.strobePauseUntilMs)
        return false;
    const double seconds = beats * s.beatSec;
    if (beats > 0.5 && strobeSecondsLastMinute(s.nowMs) + seconds > v.strobePerMinute * v.budgetFactor)
        return false;
    const double cap = flashCap();
    Accent a = makeAccent(AccStrobe, roles, s, strength, EnvSnap, qMin(beats, v.maxContinuousStrobe / s.beatSec));
    a.strobeHz = hz > 0 ? qMin(hz, cap) : 0.0;
    a.useColor = true;
    a.color = LightColor::white(6500);
    a.name = beats > 0.5 ? QStringLiteral("STROBE_BURST") : QStringLiteral("STROBE_HIT");
    m_plan.accents << a;
    if (beats > 0.5)
        m_strobeAccentUntilMs = qMax(m_strobeAccentUntilMs, s.nowMs + qint64(a.durationBeats * s.beatSec * 1000.0));
    return true;
}

bool ShowDirector::canFog(const MusicalState &s) const
{
    const VenueProfile v = venue();
    if (m_settings.atmosphereAvailable == false || m_safeMode || s.annotations.noFog)
        return false;
    if (v.fogBursts == false && m_settings.fogEnabled == false)
        return false;
    if (m_moment == MomentSpeech || m_moment == MomentFirstDance)
        return false;
    if (m_engineStartMs >= 0 && s.nowMs - m_engineStartMs < qint64(m_settings.fogHeatupSec * 1000.0))
        return false;
    if (m_budget.lastFogMs >= 0 && s.nowMs - m_budget.lastFogMs < 60000)
        return false;
    return true;
}

void ShowDirector::startFog(const MusicalState &s, double seconds)
{
    m_budget.lastFogMs = s.nowMs;
    m_budget.fogUntilMs = s.nowMs + qint64(qMin(3.0, seconds) * 1000.0);
    m_plan.notes << QStringLiteral("fog burst %1 s").arg(qMin(3.0, seconds), 0, 'f', 1);
}

void ShowDirector::fireDropHit(const MusicalState &s, const Rig &rig, double strength)
{
    ShowPlan &p = m_plan;
    const VenueProfile v = venue();
    const RoleMask all = kAllLightRoles;

    // variant (11.6): rotate A..D for freshness
    QList<int> cand;
    cand << 0 << 1 << 2;
    const bool dOk = p.energyBand >= 5 && m_budget.dropsSinceD >= 2 && m_safeMode == false
            && s.annotations.noStrobe == false && v.blinders && rig.hasRole(RoleStrobe);
    if (dOk)
        cand << 3;
    if (m_trackVariants.isEmpty() == false && cand.size() > 1)
        cand.removeAll(m_trackVariants.last());
    if (m_trackVariants.isEmpty() && m_recentVariants.isEmpty() == false && cand.size() > 1)
        cand.removeAll(m_recentVariants.first());
    int variant = cand.at(int(hashMix(m_seed, quint32(7 + m_dropCount)) % quint32(cand.size())));
    if (p.escalation >= 3)
        variant = dOk ? 3 : (cand.contains(0) ? 0 : variant);
    m_dropCount++;
    m_trackVariants << variant;
    if (m_firstDropVariant < 0)
        m_firstDropVariant = variant;
    m_budget.dropsSinceD = variant == 3 ? 0 : m_budget.dropsSinceD + 1;
    p.variant = variant;

    const bool white = whiteAllowed(s);
    Accent hit = makeAccent(AccFlash, all, s, strength, EnvSnap, 0.5);
    hit.delayByDistance = rig.layoutLevel() >= LayoutL1;
    hit.traverseBeats = 0.25;
    hit.useColor = true;
    switch (variant)
    {
    case 0: // A: white flash + fan out
        hit.color = white ? p.palette.acc : p.palette.p2;
        hit.durationBeats = 0.25;
        hit.name = QStringLiteral("DROP_HIT_A");
        p.accents << hit;
        if (white) noteWhite(s, 0.25 * s.beatSec);
        fireBlinder(s, 1.0, false);
        fireStrobe(s, 1.0, 0.25, 0, roleBit(RoleStrobe));
        m_hitMovePreset = PosFanOut;
        break;
    case 1: // B: blackout-to-colour snap, no white
        hit.color = p.palette.p2;
        hit.durationBeats = 1.0;
        hit.envelope = EnvPunch;
        hit.name = QStringLiteral("DROP_HIT_B");
        p.accents << hit;
        m_hitMovePreset = PosCrowdCenter;
        break;
    case 2: // C: centre-out pixel burst + beams up
    {
        hit.color = p.palette.p2;
        hit.roles = roleBit(RolePixel) | roleBit(RoleWash) | roleBit(RoleBack) | roleBit(RoleAmbient);
        hit.envelope = EnvPunch;
        hit.durationBeats = 1.0;
        hit.name = QStringLiteral("DROP_HIT_C");
        p.accents << hit;
        Accent air = makeAccent(AccFlash, roleBit(RoleAir), s, strength, EnvPunch, 2.0);
        air.useColor = true;
        air.color = p.palette.p2;
        p.accents << air;
        fireStrobe(s, 1.0, 0.25, 0, roleBit(RoleStrobe));
        m_hitMovePreset = PosSky;
        break;
    }
    default: // D: strobe burst + blinders
    {
        hit.color = p.palette.p2;
        hit.name = QStringLiteral("DROP_HIT_D");
        p.accents << hit;
        const double rate = noteRateUnderCap(s.bpm, flashCap(), 4.0);
        fireStrobe(s, 1.0, 1.0, rate, roleBit(RoleStrobe) | roleBit(RolePixel));
        fireBlinder(s, 1.0, false);
        m_hitMovePreset = PosFanOut;
        break;
    }
    }
    m_hitMoveUntilBeat = s.beat + 2.0;
    p.lookChanged = true;
    p.blendBeats = 0.0;

    // reactive fog (T0/T1: CLUB/STAGE only, first downbeat after a confirmed drop)
    if (m_fogPrefired == false && canFog(s) && (s.tier >= T2 || v.fogBursts))
        startFog(s, 2.0);
    m_fogPrefired = false;
    p.notes << QStringLiteral("DROP_HIT variant %1").arg(QChar('A' + variant));
}

void ShowDirector::fireChorusHit(const MusicalState &s, const Rig &rig)
{
    ShowPlan &p = m_plan;
    Accent hit = makeAccent(AccFlash, roleBit(RoleWash) | roleBit(RoleBack), s, 0.7, EnvAfterglow, 2.0);
    hit.useColor = true;
    hit.color = whiteAllowed(s) ? p.palette.acc : p.palette.p2;
    hit.delayByDistance = rig.layoutLevel() >= LayoutL1;
    hit.name = QStringLiteral("CHORUS_HIT");
    p.accents << hit;
    m_hitMovePreset = PosFanOut;
    m_hitMoveUntilBeat = s.beat + 2.0;
    double conf = 0;
    const int genre = effectiveGenre(m_settings, s, m_moment, &conf);
    if (p.escalation >= 2 || genre == GenreRock || s.metal)
        fireBlinder(s, 0.8, false);
    p.lookChanged = true;
    p.blendBeats = 0.0;
}

void ShowDirector::fireImpact(const MusicalState &s, const Rig &rig, double strength)
{
    ShowPlan &p = m_plan;
    Accent a = makeAccent(AccFlash, roleBit(RoleAir) | roleBit(RoleWash), s, strength, EnvPunch, 1.0);
    a.useColor = true;
    a.color = whiteAllowed(s) ? p.palette.acc : p.palette.p2;
    a.delayByDistance = rig.layoutLevel() >= LayoutL1;
    a.name = QStringLiteral("IMPACT");
    p.accents << a;
    if (p.energyBand >= 4)
    {
        fireBlinder(s, 0.9, true);
        fireStrobe(s, 1.0, 0.25, 0, roleBit(RoleStrobe));
    }
}

void ShowDirector::handleEvents(const MusicalState &s, const Rig &rig)
{
    ShowPlan &p = m_plan;
    const int band = p.energyBand;
    bool hitFired = false;

    // never fire a late hit: deferred drops land on the next downbeat
    if (m_deferredDrop && s.isDownbeat)
    {
        m_deferredDrop = false;
        if (m_deferredHitType == EvChorusHit) fireChorusHit(s, rig);
        else fireDropHit(s, rig, 1.0);
        hitFired = true;
    }

    for (const StateEvent &e : s.events)
    {
        switch (e.type)
        {
        case EvDropHit:
        case EvChorusHit:
            if (e.confidence < 0.85 || hitFired)
                break;
            if (e.lateBeats > 0.25)
            {
                m_deferredDrop = true;
                m_deferredHitType = e.type;
                break;
            }
            if (m_entrancePending)
            {
                m_entrancePending = false;
                fireChorusHit(s, rig);
                if (m_moment == MomentEntrance)
                    m_moment = MomentNone;
            }
            else if (e.type == EvDropHit)
                fireDropHit(s, rig, qMax(0.8, e.strength));
            else
                fireChorusHit(s, rig);
            accentSlot(s, 0);
            hitFired = true;
            break;
        case EvImpact:
            if (e.confidence >= 0.6 && hitFired == false && accentSlot(s, 0))
                fireImpact(s, rig, qMax(0.7, e.strength));
            break;
        case EvCutEnd:
            if (hitFired == false && s.hasEvent(EvImpact) == false && accentSlot(s, 0))
                fireImpact(s, rig, 0.9);
            break;
        case EvKeyChange:
            m_hueShift = wrapHue(m_hueShift + 30.0);
            if (accentSlot(s, 0))
                fireImpact(s, rig, 0.8);
            break;
        case EvSnare:
            if (p.look == LookDrop && band >= 5 && accentSlot(s, 2))
            {
                Accent a = makeAccent(AccFlash, roleBit(RoleAir), s, 1.0, EnvSnap, 0.125);
                a.useColor = true;
                a.color = p.palette.acc;
                a.name = QStringLiteral("SNARE_ACC");
                p.accents << a;
                if (p.escalation >= 2 && (s.beatInBar == 2 || s.beatInBar == 4))
                    fireStrobe(s, 1.0, 0.125, 0, roleBit(RoleStrobe));
            }
            else if (p.look == LookChorus && p.escalation >= 2 && accentSlot(s, 2))
            {
                Accent a = makeAccent(AccFlash, roleBit(RoleAir), s, 0.5, EnvPunch, 0.5);
                a.name = QStringLiteral("SNARE_AIR");
                p.accents << a;
            }
            else if (p.look == LookGroove && band >= 4 && (s.barIndex % 2) == 0 && accentSlot(s, 2))
            {
                Accent a = makeAccent(AccFlash, roleBit(RoleAir), s, 0.4, EnvPunch, 0.5);
                a.useColor = true;
                a.color = p.palette.acc;
                p.accents << a;
            }
            break;
        case EvFill:
            if (accentSlot(s, 3))
            {
                Accent a = makeAccent(AccChase, roleBit(RoleBack) | roleBit(RolePixel), s, 0.8, EnvSnap,
                                      qMax(1.0, double(s.beatsPerBar - s.beatInBar + 1)));
                a.name = QStringLiteral("FILL");
                p.accents << a;
            }
            break;
        default:
            break;
        }
    }

    // fill start from the analysis timeline (T2)
    if (s.fillStartBeat > 0 && s.isBeat && std::floor(s.beat) == std::floor(s.fillStartBeat)
            && accentSlot(s, 3))
    {
        Accent a = makeAccent(AccChase, roleBit(RoleBack) | roleBit(RolePixel), s, 0.8, EnvSnap,
                              qMax(1.0, s.barsToBoundary * s.beatsPerBar));
        a.name = QStringLiteral("FILL");
        p.accents << a;
    }

    // phrase start accent at E3+ (13.2)
    if (s.isPhraseStart && band >= 3 && hitFired == false && m_lastPhraseAccentBar != s.barIndex
            && p.look != LookPredropSuck && p.look != LookCutBlack && accentSlot(s, 4))
    {
        m_lastPhraseAccentBar = s.barIndex;
        Accent a = makeAccent(AccFlash, roleBit((s.phraseIndex % 2) ? RolePixel : RoleAir), s, 0.3,
                              EnvPunch, 1.0);
        a.name = QStringLiteral("PHRASE");
        p.accents << a;
        // blinder hits on drop drive phrase starts / groove 32-bar starts
        if (p.look == LookDrop)
            fireBlinder(s, 0.9, false);
        else if (p.look == LookGroove && band >= 4 && (s.phraseIndex % 4) == 0)
            fireBlinder(s, 0.8, false);
        if (p.look == LookTechnoTunnel || (p.look == LookGroove && band >= 4))
            fireStrobe(s, 1.0, s.beatsPerBar, noteRateUnderCap(s.bpm, flashCap(), 4.0), roleBit(RoleStrobe));
    }
    // final chorus: blinders every 4 bars
    if (p.look == LookChorus && p.escalation >= 3 && s.isDownbeat && (s.barInPhrase == 5)
            && hitFired == false)
        fireBlinder(s, 0.7, false);
    // drop drive: capped RATE in the last bar of a phrase at E5 L2+
    if (p.look == LookDrop && band >= 5 && p.escalation >= 2 && s.isDownbeat
            && s.barInPhrase == s.phraseLen)
        fireStrobe(s, 1.0, s.beatsPerBar, noteRateUnderCap(s.bpm, flashCap(), 4.0),
                   roleBit(RoleStrobe));

    // build end without drop: TEASE (11.5)
    if (s.sectionChanged && m_prevSectionForTease == SecBuild && isPeakSection(s.section) == false
            && s.section != SecBuild)
    {
        Accent a = makeAccent(AccFlash, kAllLightRoles, s, 0.5, EnvPunch, 1.0);
        a.useColor = true;
        a.color = p.palette.acc;
        a.name = QStringLiteral("TEASE");
        p.accents << a;
    }
    m_prevSectionForTease = s.section;

    // pre-chorus "inhale" before a big jump (11.4)
    if ((p.look == LookPreChorus || (p.look == LookBuild && s.planned == false)) && m_inhaleDone == false
            && s.beatsToNextHit > 0 && s.beatsToNextHit <= 0.5)
    {
        m_inhaleDone = true;
        Accent a = makeAccent(AccDim, kAllLightRoles, s, 0.3, EnvSnap, s.beatsToNextHit);
        a.name = QStringLiteral("INHALE");
        p.accents << a;
    }

    // DJ FX releases
    if (m_wasTension && s.hpf < 0.1 && s.energyTrend > 0.15 && accentSlot(s, 0))
        fireImpact(s, rig, 0.9);
    m_wasTension = s.hpf > 0.4;
    if (m_wasEqKill && s.eqLowKill == false && accentSlot(s, 1))
    {
        Accent a = makeAccent(AccFlash, roleBit(RoleWash) | roleBit(RoleBack), s, 0.7, EnvPunch, 1.0);
        a.name = QStringLiteral("EQ_LOW_BACK");
        p.accents << a;
    }
    m_wasEqKill = s.eqLowKill;
    if (m_wasLoop && p.stutter == false && accentSlot(s, 1))
    {
        Accent a = makeAccent(AccFlash, roleBit(RolePixel) | roleBit(RoleWash), s, 0.7, EnvPunch, 1.0);
        a.name = QStringLiteral("LOOP_EXIT");
        p.accents << a;
    }
    m_wasLoop = p.stutter;

    // DJ cut mix: IMPACT only if the incoming energy is higher (17.2)
    if (s.masterSwitched && s.energyTrend > 0.1 && hitFired == false && accentSlot(s, 0))
        fireImpact(s, rig, 0.7);

    // LIGHTNING look: irregular single flashes, min interval 1 / cap
    if (p.look == LookLightning && s.isOffbeat == false)
    {
        const double minBeats = (1.0 / flashCap()) / s.beatSec;
        const quint32 h = hashMix(m_seed, quint32(std::floor(s.beat * 4.0)));
        if (s.beat - m_lastLightningBeat >= qMax(minBeats, 1.0) && hashUnit(h) < 0.08)
        {
            m_lastLightningBeat = s.beat;
            Accent a = makeAccent(AccFlash, roleBit(RoleStrobe) | roleBit(RoleAir) | roleBit(RolePixel),
                                  s, 1.0, EnvSnap, 0.125);
            a.useColor = true;
            a.color = LightColor::white(6500);
            a.name = QStringLiteral("LIGHTNING");
            p.accents << a;
        }
    }

    // celebration start
    if (p.look == LookCelebration && p.lookChanged)
    {
        fireBlinder(s, 1.0, false);
        if (canFog(s))
            startFog(s, 2.0);
    }
    m_prevBand = band;
}

/*****************************************************************************
 * Overrides (18.1, 18.2) and atmosphere (9.8)
 *****************************************************************************/

void ShowDirector::handleOverrides(const MusicalState &s, const Rig &rig)
{
    ShowPlan &p = m_plan;
    const VenueProfile v = venue();
    p.houseLights = m_houseLights;
    p.blackout = m_blackout;
    p.fullBlackout = m_settings.fullBlackout;
    p.safeMode = m_safeMode;
    p.punt = m_punt;
    p.moment = m_moment;
    p.grandMaster = m_settings.grandMaster;
    p.flashCapHz = flashCap();

    if (m_houseLights)
    {
        for (int r = 0; r < RoleCount; r++)
            p.roles[r] = RoleCard();
        p.roles[RoleWash].intensity = 1.0; p.roles[RoleWash].white = true; p.roles[RoleWash].cct = 4000;
        p.roles[RoleAmbient].intensity = 1.0; p.roles[RoleAmbient].white = true; p.roles[RoleAmbient].cct = 4000;
        p.roles[RoleWarm].intensity = 1.0; p.roles[RoleWarm].white = true; p.roles[RoleWarm].cct = 4000;
        p.move = MoveCard();
        p.move.preset = PosHome;
        p.accents.clear();
        p.look = LookHouseLights;
        p.fog = 0;
        return;
    }

    // momentary strobe: max 4 s, then a forced pause of the same length
    if (m_strobeHeld)
    {
        if (m_strobeHeldSinceMs < 0)
            m_strobeHeldSinceMs = s.nowMs;
        if (s.nowMs - m_strobeHeldSinceMs >= 4000)
        {
            m_strobeHeld = false;
            m_strobeLockUntilMs = s.nowMs + 4000;
        }
        else if (s.nowMs >= m_strobeLockUntilMs)
        {
            const double rate = noteRateUnderCap(s.bpm, p.flashCapHz, 2.0); // default 1/8, capped
            RoleCard &st = p.roles[rig.hasRole(RoleStrobe) ? RoleStrobe : RolePixel];
            st.intensity = 1.0;
            st.white = true;
            st.cct = 6500;
            st.strobeHz = rate;
            m_strobeAccentUntilMs = qMax(m_strobeAccentUntilMs, s.nowMs + 100);
        }
    }
    // momentary blinder: max 2 s, AFTERGLOW on release
    if (m_blinderHeld)
    {
        if (m_blinderHeldSinceMs < 0)
            m_blinderHeldSinceMs = s.nowMs;
        if (s.nowMs - m_blinderHeldSinceMs >= 2000)
        {
            m_blinderHeld = false;
            m_blinderReleased = true;
        }
        else
        {
            RoleCard &b = p.roles[RoleBlinder];
            b.intensity = m_safeMode ? 0.0 : v.blinderMax;
            b.white = true;
            b.cct = 3200;
            b.pulseDepth = 0;
        }
    }
    if (m_blinderReleased)
    {
        m_blinderReleased = false;
        if (m_safeMode == false)
        {
            Accent a = makeAccent(AccBlinder, roleBit(RoleBlinder), s, v.blinderMax, EnvAfterglow, 1.5);
            a.useColor = true;
            a.color = LightColor::white(3200);
            p.accents << a;
            m_budget.lastBlinderBeat = s.beat;
            m_budget.blinderTimes << s.nowMs;
        }
    }
    if (m_fogHeld)
    {
        if (m_fogHeldSinceMs < 0)
            m_fogHeldSinceMs = s.nowMs;
        if (s.nowMs - m_fogHeldSinceMs >= 3000)
            m_fogHeld = false;
    }

    if (m_djSpot)
    {
        RoleCard &f = p.roles[RoleFocus];
        f.intensity = 0.8;
        f.white = true;
        f.cct = 3200;
        p.focusTarget = PosDj;
    }
    if (m_freeze)
        p.move.freeze = true;
    if (m_safeMode)
    {
        p.roles[RoleBlinder].intensity = 0;
        for (int i = p.accents.size() - 1; i >= 0; i--)
        {
            if (p.accents.at(i).kind == AccBlinder)
                p.accents.removeAt(i);
        }
    }

    // continuous strobe budget (19.2): enforce max continuous duration
    bool strobing = s.nowMs < m_strobeAccentUntilMs;
    for (int r = 0; r < RoleCount; r++)
    {
        if (p.roles[r].strobeHz > 0 && p.roles[r].intensity > 0 && (r == RoleStrobe || r == RoleAir))
            strobing = true;
    }
    QList<QPair<qint64, qint64> > &spans = m_budget.strobeSpans;
    if (strobing)
    {
        if (spans.isEmpty() || s.nowMs - spans.last().second > 150)
            spans << qMakePair(s.nowMs, s.nowMs);
        else
            spans.last().second = s.nowMs;
        const qint64 run = spans.last().second - spans.last().first;
        if (run > qint64(v.maxContinuousStrobe * 1000.0))
        {
            m_budget.strobePauseUntilMs = s.nowMs + run;
            m_strobeAccentUntilMs = -1;
            m_stormUntilBar = -1;
        }
    }
    while (spans.isEmpty() == false && s.nowMs - spans.first().second > 60000)
        spans.removeFirst();
    if (s.nowMs < m_budget.strobePauseUntilMs)
    {
        for (int r = 0; r < RoleCount; r++)
            p.roles[r].strobeHz = (r == RolePixel && p.look == LookBuild) ? p.roles[r].strobeHz : 0.0;
        for (int i = p.accents.size() - 1; i >= 0; i--)
        {
            if (p.accents.at(i).kind == AccStrobe && p.accents.at(i).durationBeats > 0.5)
                p.accents.removeAt(i);
        }
    }
}

void ShowDirector::handleAtmosphere(const MusicalState &s, const Rig &rig)
{
    ShowPlan &p = m_plan;
    const VenueProfile v = venue();
    double conf = 0;
    const int genre = effectiveGenre(m_settings, s, m_moment, &conf);
    const GenreProfile g = blendedGenreProfile(genre, conf, s.metal);
    bool hasHazer = false, hasFogger = false;
    for (const RigFixture &rf : rig.fixtures())
    {
        if (rf.fixtureClass == ClassHazer) hasHazer = true;
        if (rf.fixtureClass == ClassFogger) hasFogger = true;
    }
    const bool atmos = m_settings.atmosphereAvailable && m_safeMode == false
            && m_moment != MomentSpeech && m_moment != MomentFirstDance;
    const bool heated = m_engineStartMs < 0 || s.nowMs - m_engineStartMs >= qint64(m_settings.fogHeatupSec * 1000.0);

    // fog pre-fire so fog is visible on the DROP_HIT (T2+)
    if (hasFogger && s.planned && s.nextHitType == EvDropHit && s.beatsToNextHit > 0
            && s.beatsToNextHit * s.beatSec <= m_settings.fogLatencySec + 0.05
            && m_fogPrefired == false && canFog(s) && p.energyBand >= 3)
    {
        startFog(s, 2.0);
        m_fogPrefired = true;
    }

    // haze base level (never pulsed)
    p.haze = 0;
    if (hasHazer && atmos)
    {
        double h = v.hazeBase * (0.5 + g.haze);
        if (p.look == LookBreakdown) h *= 1.2;
        if (p.look == LookTechnoTunnel || p.look == LookDrop) h = qMax(h, v.hazeBase * 1.3);
        if (calmGenre(genre)) h *= 0.6;
        p.haze = clamp01(h);
    }
    // haze emulation with the fog machine (9.8)
    if (hasFogger && hasHazer == false && atmos && heated && (v.fogBursts || m_settings.fogEnabled))
    {
        const bool calm = p.energyBand <= 1 || calmGenre(genre) || p.look == LookIdle;
        double interval = m_settings.hazeIntervalSec;
        if (s.planned && s.beatsToNextHit > 0 && s.beatsToNextHit <= 32.0 * s.beatsPerBar)
            interval *= 0.5; // denser before planned drops
        if (calm == false && (m_lastHazeMs < 0 || s.nowMs - m_lastHazeMs >= qint64(interval * 1000.0))
                && (m_budget.lastFogMs < 0 || s.nowMs - m_budget.lastFogMs > 10000))
        {
            m_lastHazeMs = s.nowMs;
            m_hazeUntilMs = s.nowMs + qint64(m_settings.hazeBurstSec * 1000.0);
        }
    }
    double fog = 0;
    if (s.nowMs < m_budget.fogUntilMs && atmos)
        fog = 1.0;
    else if (s.nowMs < m_hazeUntilMs && atmos)
        fog = 0.6;
    if (m_fogHeld && m_settings.atmosphereAvailable)
        fog = 1.0; // operator overrides moments but not "no atmosphere"
    p.fog = fog;
    if (p.fog <= 0 && s.nowMs >= m_budget.fogUntilMs)
        m_budget.fogUntilMs = -1;

    // beam looks need atmosphere (24.4)
    const bool beams = m_settings.atmosphereAvailable && (hasHazer || (hasFogger && (v.fogBursts || m_settings.fogEnabled)));
    p.move.surface = beams == false;
    if (p.move.surface)
    {
        if (p.move.preset == PosSky) p.move.preset = PosCeiling;
        if (p.move.preset == PosCrowdCenter || p.move.preset == PosAudienceSweep) p.move.preset = PosFloor;
        if (p.move.formation == FormParallel) p.move.formation = FormSharedShape;
        for (int i = 0; i < p.move.steps.size(); i++)
        {
            if (p.move.steps[i] == PosSky) p.move.steps[i] = PosCeiling;
            if (p.move.steps[i] == PosCrowdCenter) p.move.steps[i] = PosFloor;
        }
        if (p.move.gobo == GoboOpen && p.look != LookDrop)
            p.move.gobo = GoboGeometric;
    }
}

/*****************************************************************************
 * Frame update
 *****************************************************************************/

const ShowPlan &ShowDirector::update(const MusicalState &s, const Rig &rig)
{
    ShowPlan &p = m_plan;
    p.accents.clear();
    p.notes.clear();
    p.lookChanged = false;
    p.paletteChanged = false;
    if (m_engineStartMs < 0)
        m_engineStartMs = s.nowMs;
    if (m_momentSinceMs < 0)
    {
        m_momentSinceMs = s.nowMs;
        m_momentStartBeat = s.beat;
    }

    if (s.trackId != m_trackId || s.trackChanged)
        onTrackChange(s);
    else if (s.tier >= T2 && m_trackTier < T2 && s.isPhraseStart)
    {
        // analysis arrived mid-track: switch to plan mode at a phrase start
        m_trackTier = s.tier;
        if (m_colorLock == false && m_settings.paletteLock.isEmpty())
        {
            const QString tid = m_trackId;
            m_trackId.clear();
            onTrackChange(s);
            m_trackId = tid;
            p.blendBeats = 4.0 * s.beatsPerBar;
        }
    }

    // effective band and escalation
    int bias = m_settings.energyBias + s.annotations.energyBias;
    p.energyBand = qBound(0, s.energyBand + bias, 5);
    if (m_moment == MomentSlowSong || m_moment == MomentFirstDance)
        p.energyBand = qMin(p.energyBand, 2);
    p.beatCoupled = s.hasClock && s.clockConfidence >= 0.5;
    int esc = 1;
    if (m_moment == MomentLastSong)
        esc = 3;
    else if (s.sectionOccurrence >= 2)
        esc = (s.isLastOccurrence == 1 && s.tier >= T2) ? 3 : 2;
    else if (s.isLastOccurrence == 1 && s.tier >= T2 && isPeakSection(s.section))
        esc = 2;
    if (s.section == SecChorus && m_prevSectionForEsc == SecBridge)
        esc = 3; // return from the bridge: final chorus level
    if (s.section != m_prevSectionForEsc && s.sectionChanged)
        m_prevSectionForEsc = s.section;
    p.escalation = esc;

    // palette with key-change shift and rainbow step
    p.palette = m_trackPalette.isValid() ? m_trackPalette : paletteById("SUNSET");
    if (m_hueShift != 0 && p.palette.p1.isWhite() == false)
    {
        p.palette.p1.hue = wrapHue(p.palette.p1.hue + m_hueShift);
        p.palette.p2.hue = wrapHue(p.palette.p2.hue + m_hueShift);
        p.palette.p3.hue = wrapHue(p.palette.p3.hue + m_hueShift);
    }
    p.rainbowStep = qMax(0, s.phraseIndex);

    updateVariationCounters(s);

    const bool frozen = (m_holdLook || m_auto == false) && m_heldLook >= 0;
    int look = frozen ? m_heldLook : chooseLook(s, rig);
    if (look != m_lastLook)
    {
        p.lookChanged = true;
        m_lastLook = look;
        m_lookSinceMs = s.nowMs;
        m_lookSinceBeat = s.beat;
        if (look == LookCountdown)
            m_momentSinceMs = s.nowMs;
    }
    p.look = look;

    if (frozen)
    {
        for (int r = 0; r < RoleCount; r++)
            p.roles[r] = m_heldRoles[r];
        p.move = m_heldMove;
    }
    else
    {
        buildCard(look, s, rig);
        applyGenreVenue(s);
        if (look != LookIdle && look != LookPunt && look != LookSpeech && look != LookFirstDance
                && look != LookCake && look != LookCountdown && look != LookHouseLights)
            applyBandLimits(s);
        applyVariation(s);
        applySpatial(s, rig);
        applyDjFx(s);
        if (p.lookChanged && p.blendBeats > 0.0 && isPeakSection(s.section) && s.sectionChanged)
            p.blendBeats = 0.0; // peak entries snap
    }

    // countdown end: biggest hit + CELEBRATION for 32 bars (18.3)
    if (look == LookCountdown && m_momentSinceMs >= 0
            && s.nowMs - m_momentSinceMs >= qint64(m_countdownSec * 1000.0))
    {
        m_moment = MomentNone;
        m_celebrationUntilBar = s.barIndex + 32;
        p.energyBand = 5;
        p.escalation = 3;
        fireDropHit(s, rig, 1.0);
    }

    // hit move snap (FAN_OUT etc. for 2 beats after a hit)
    if (s.beat < m_hitMoveUntilBeat && frozen == false)
    {
        p.move.preset = m_hitMovePreset;
        p.move.formation = m_hitMovePreset == PosFanOut ? FormFan : p.move.formation;
        p.move.shape = ShapeStatic;
        p.move.prism = true;
    }

    handleEvents(s, rig);
    handleOverrides(s, rig);
    handleAtmosphere(s, rig);

    p.lookLabel = lookName(p.look);
    if (p.look == LookDrop && p.variant >= 0 && s.beat < m_hitMoveUntilBeat)
        p.lookLabel = QStringLiteral("DROP_HIT_%1").arg(QChar('A' + p.variant));
    else if (p.look == LookDrop)
        p.lookLabel = QStringLiteral("DROP_DRIVE");
    return p;
}

QJsonObject ShowDirector::showStateJson(const MusicalState &s) const
{
    QJsonObject o;
    o.insert("tier", s.tier);
    o.insert("section", sectionName(s.section));
    o.insert("energy", s.energy);
    o.insert("energyBand", m_plan.energyBand);
    o.insert("look", m_plan.lookLabel);
    o.insert("escalation", m_plan.escalation);
    QJsonObject pal;
    pal.insert("id", m_plan.palette.id);
    QJsonArray cols;
    cols << m_plan.palette.p1.toRgb().name() << m_plan.palette.p2.toRgb().name()
         << m_plan.palette.p3.toRgb().name() << m_plan.palette.acc.toRgb().name();
    pal.insert("colors", cols);
    o.insert("palette", pal);
    o.insert("lightingMaster", s.lightingMaster.deck);
    o.insert("rhythmMaster", s.rhythmMaster.deck);
    o.insert("bpm", s.bpm);
    o.insert("beatInBar", s.beatInBar);
    o.insert("barInPhrase", s.barInPhrase);
    o.insert("genre", genreName(s.genre));
    o.insert("moment", momentName(m_moment));
    o.insert("blackout", m_blackout);
    o.insert("safeMode", m_safeMode);
    o.insert("venue", venueName(m_settings.venue));
    return o;
}

} // namespace MusicMode
