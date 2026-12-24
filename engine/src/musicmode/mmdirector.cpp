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
    , snareBoost(0), bassFollow(0), melodyFollow(0), pixel(PixStatic), pixelBeats(4), pixelMix(1), pixelParam(0)
    , field(FieldNone), fieldBeats(8), fieldDepth(0), breathBars(0), breathDepth(0)
    , strobeHz(0), sparkle(0), dimToWarm(false), fixedColor(false)
{
}

MoveCard::MoveCard()
    : path(PathNone), zone(ZoneStage), ramp(false), preset(PosHome), shape(ShapeStatic), formation(FormNone), cycleBeats(16), phaseShift(0), size(0.5)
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
    : venue(VenueClub), genreOverride(-1), harmonic(false), expertFlash(false), expertFlashHz(3.0), riserFlashLimit(true)
    , atmosphereAvailable(true), allowFog(true), fogEnabled(false), excitement(0.5), energyBias(0)
    , grandMaster(1.0), movementSize(1.0), headSpeed(80), fogLatencySec(1.0), fogHeatupSec(480)
    , hazeIntervalSec(180), hazeBurstSec(1.5), fullBlackout(false), allowStrobe(true), maxStrobeSec(30.0), variety(false)
{
    for (double &c : controls)
        c = -1.0;
}

ShowPlan::ShowPlan()
    : look(LookIdle), variant(-1), escalation(1), energyBand(0), rainbowStep(0), pixelBlend(1.0), pixelAttack(0), pixelDecay(0)
    , pixelWhite(1), rowPulse(0.35), headSpeed(80), headTest(false), blendBeats(4)
    , lookChanged(false), paletteChanged(false), reverse(false), focusTarget(-1)
    , grandMaster(1), maxIntensity(1), ambientFloor(0.05), restFloor(0.05), flashCapHz(3), maxBlackoutSec(4)
    , blackout(false), fullBlackout(false), houseLights(false), punt(false), safeMode(false)
    , beatCoupled(false), extentMeters(-1), radialIn(-1), heightRise(-1), stutter(false)
    , stutterBeats(1), tension(0), underwater(0), afterglowMul(1), brake(0), fog(0), haze(0)
    , audienceNarrowAllowed(true), audienceSweepMax(1), moment(MomentNone)
{
    for (double &g : groupLevel)
        g = 1.0;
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

int effectiveGenre(const DirectorSettings &st, const MusicalState &s, int moment,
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

int ShowDirector::styleOf(const MusicalState &s) const
{
    if (m_moment == MomentSlowSong || m_moment == MomentFirstDance)
        return StyleCalm;
    if (m_settings.genreOverride >= 0)
        return styleOfGenre(m_settings.genreOverride);
    return s.song.valid ? s.song.style : styleOfGenre(s.genre);
}

quint32 ShowDirector::styleMaskOf(const MusicalState &s) const
{
    const int style = styleOf(s);
    const bool own = s.song.valid && style == s.song.style;
    return styleMask(style, own ? s.song.second : style, own ? s.song.secondShare : 0.0);
}

bool ShowDirector::reserved(const MusicalState &s) const
{
    return isPeakSection(s.section) && s.planned && s.power < 0.95;
}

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
    m_schemes.clear();
    m_schemeSection = SecUnknown;
    m_show = m_showBefore = PixelCard();
    m_panel = PanelState();
    m_showKey = 0;
    m_showSinceBeat = -1e9;
    m_showFade = 0.0;
    m_showUsed.clear();
    m_showCount = 0;
    m_showMemory.clear();
    for (double &c : m_autoControls)
        c = 0.5;
    m_autoControls[CtlFlashLimit] = 3.0;
    m_controlSection = -1;
    for (double &g : m_groupLevel)
        g = 1.0;
    m_patternIndex = -1;
    m_patternSteps = 0;
    m_patternMemory.clear();
    for (GroupKey &k : m_groupKeys)
        k = GroupKey();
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
    m_djButton = false;
    m_focusTest = FocusTest();
    m_trackSinceBeat = 0.0;
    m_headTest = false;
    m_riserHitBeat = -1e9;
    m_riserPlanCap = 0.0;
    m_riserFlashes.clear();
    m_riserCapUntilMs = -1;
    m_pickBump = 0;
    m_moveSpeedMul = m_moveSizeMul = 1.0;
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
    m_settings.headSpeed = qBound(10.0, m_settings.headSpeed, 300.0);
}

VenueProfile ShowDirector::venue() const
{
    VenueProfile v = venueProfile(m_settings.venue);
    v.maxContinuousStrobe = qMin(v.maxContinuousStrobe, qMax(0.0, m_settings.maxStrobeSec));
    return v;
}

double ShowDirector::flashCap() const
{
    return control(CtlFlashLimit);
}

/** What the safety settings allow. */
double ShowDirector::baseFlashCap() const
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
    if (action == "dj_moment") { m_djButton = jsonBool(value); return true; }
    if (action == "focus_test")
    {
        // {"fixture":38,"wheel":1,"spot":0,"value":120}; anything else ends it
        const QJsonObject o = value.toObject();
        m_focusTest = FocusTest();
        m_focusTest.on = o.contains("fixture");
        m_focusTest.fixture = quint32(o.value("fixture").toDouble());
        m_focusTest.wheel = qBound(1, o.value("wheel").toInt(1), 2);
        m_focusTest.spot = qMax(0, o.value("spot").toInt());
        m_focusTest.value = qBound(0, o.value("value").toInt(127), 255);
        return true;
    }
    if (action == "head_test") { m_headTest = jsonBool(value); return true; }
    if (action == "head_speed") { m_settings.headSpeed = qBound(10.0, value.toDouble(80), 300.0); return true; }
    if (action == "controls_auto")
    {
        for (double &c : m_settings.controls)
            c = -1.0;
        return true;
    }
    if (liveControlFromName(action) >= 0)
        return setControl(liveControlFromName(action), value);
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
        m_pickBump++;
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
        while (m_recentPalettes.size() > 6)
            m_recentPalettes.removeLast();
        if (m_firstDropVariant >= 0)
        {
            m_recentVariants.prepend(m_firstDropVariant);
            while (m_recentVariants.size() > 3)
                m_recentVariants.removeLast();
        }
    }
    // the analysis of a running song may arrive later: that is no new song
    if (m_trackId.isEmpty() == false || s.trackChanged || m_trackTier < 0)
        m_trackSinceBeat = s.beat;
    m_trackId = s.trackId;
    m_trackTier = s.tier;
    m_panel.memory.clear();
    // deterministic per track at T2+ (unless variety mode), else seeded by time
    m_seed = hashString(s.trackId.isEmpty() ? QStringLiteral("live") : s.trackId);
    if (s.tier < T2 || m_settings.variety)
        m_seed = hashMix(m_seed, quint32(s.nowMs & 0xffffffff));

    const Palette previous = m_trackPalette;
    const int style = styleOf(s);
    // another genre chosen by hand: its warmth instead of the one of the analysis
    const SongProfile song = m_settings.genreOverride >= 0 ? profileGenre(m_settings.genreOverride, s.bpm) : s.song;
    const double valence = s.analysis.character.valence >= 0 ? s.song.valence : s.valence;
    const double arousal = s.analysis.character.arousal >= 0 ? s.song.arousal : s.arousal;
    const double warmth = song.warmth;

    if (m_colorLock && previous.isValid())
        m_trackPalette = previous;
    else if (m_settings.paletteLock.isEmpty() == false && paletteIndex(m_settings.paletteLock) >= 0)
        m_trackPalette = paletteById(m_settings.paletteLock);
    else if (s.annotations.palette.isEmpty() == false && paletteIndex(s.annotations.palette) >= 0)
        m_trackPalette = paletteById(s.annotations.palette);
    else if (m_moment == MomentFirstDance)
        m_trackPalette = paletteById(valence < 0.5 ? "MIDNIGHT_ROSE" : "GOLDEN_HOUR");
    else
    {
        const int idx = choosePalette(valence, arousal, warmth, style, song.second, song.secondShare, m_recentPalettes,
                                      m_seed, s.rbBank, m_settings.harmonic ? keyHue(s.key) : -1.0);
        m_trackPalette = paletteLibrary().at(idx);
    }
    // the operator's or the user's choice stands; everything else gets its own
    // colours for every kind of section
    const bool fixed = m_settings.paletteLock.isEmpty() == false || s.annotations.palette.isEmpty() == false
            || m_moment == MomentFirstDance;
    if (m_colorLock == false || m_schemes.isEmpty())
        m_schemes = fixed ? QVector<Palette>(SecCount, m_trackPalette)
                          : sectionPalettes(m_trackPalette, valence, arousal, warmth, style, m_seed);
    m_plan.paletteChanged = previous.id != m_trackPalette.id || previous.p1.hue != m_trackPalette.p1.hue;

    m_trackVariants.clear();
    m_firstDropVariant = -1;
    m_budget.stormsThisTrack = 0;
    m_hueShift = 0;
    m_var = VarState();
    m_var.altIdx = int(m_seed % 3);
    m_var.posFamily = int((m_seed >> 3) % 3);
    m_patternIndex = -1;
    m_patternMemory.clear();
    m_showMemory.clear();
    for (Choice &choice : m_choices)
    {
        choice.key = 0;
        choice.memory.clear();
    }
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
    Q_UNUSED(g)
    const bool pattern = hasPattern(s);
    double mul = std::pow(2.0, 2.0 * (0.5 - control(CtlPatternVariance)));
    if (m_plan.escalation >= 2 && pattern == false)
        mul *= 0.5;
    if (s.section == SecGroove && genre == GenreTechno)
        big = 32;
    const int smallBars = qMax(2, int(std::lround(small * qBound(0.5, mul, 4.0))));
    const int bigBars = big > 0 ? qMax(4, int(std::lround(big * qBound(0.5, mul, 4.0)))) : 0;

    const int barsSince = s.barIndex - m_lastBigBar;
    bool bigStep = (bigBars > 0 && barsSince >= bigBars) || m_forcedBig > 0;
    bool smallStep = s.barIndex - m_lastSmallBar >= smallBars || m_forcedSmall > 0;

    if (bigStep)
    {
        m_forcedBig = qMax(0, m_forcedBig - 1);
        m_bigCount++;
        m_lastBigBar = s.barIndex;
        m_lastSmallBar = s.barIndex;
        const quint32 h = pattern ? hashMix(hashMix(m_seed, m_groupKeys[GroupLamps].key), quint32(1000 + m_patternSteps++))
                                  : hashMix(m_seed, quint32(1000 + m_bigCount));
        switch (h % 5)
        {
        case 0: m_var.stepFamily = !m_var.stepFamily; break;
        case 1: m_var.posFamily = (m_var.posFamily + 1) % 3; break;
        case 2: m_var.splitSwap = !m_var.splitSwap; break;
        case 3: m_var.pixelAlt = (m_var.pixelAlt + 1) % 3; break;
        default:
            if (s.section == SecGroove)
                m_stillUntilBar = s.barIndex + qMin(4, s.phraseLen); // STILLNESS, half a phrase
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
        const quint32 h = pattern ? hashMix(hashMix(m_seed, m_groupKeys[GroupLamps].key), quint32(m_patternSteps++))
                                  : hashMix(m_seed, quint32(m_smallCount));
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
    if (m_moment == MomentNone && s.transport == TransportPaused)
        return LookPaused;
    // nothing plays: the show ends with the song
    if (m_moment == MomentNone && (s.sourcesLost || s.silence || s.transport == TransportStopped))
        return LookStopped;
    // the silent tail of a song belongs to its end
    if (m_moment == MomentNone && s.section == SecSilence && s.planned && s.durationSec > 0
            && s.durationSec - s.positionSec < 15.0)
        return LookStopped;
    if (s.sourcesLost)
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
        const int style = styleOf(s);
        const bool technoish = style == StyleDark || (style == StyleFestival && genre == GenreHard && conf >= 0.4);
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
                && m_plan.escalation >= 2 && g.strobe >= 0.4 && styleTraits(style).strobe >= 0.7 && strobeAllowed(s)
                && rig.hasRole(RoleStrobe)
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
    if (s.section == SecGroove && (genre == GenreParty || (styleOf(s) == StyleClub && (m_trackPalette.rainbow || m_trackPalette.id == "DISCO_GOLD"))))
        return LookRetroDisco;
    // thunder needs a dark, angry song: a ballad part of a rock song is none
    if ((s.section == SecBreakdown && (s.metal || ((genre == GenreRock || genre == GenreHard) && s.aggressiveness > 0.45)) && band <= 1)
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

    case LookStopped:
        mv.freeze = true;
        p.blendBeats = 1.5 / qMax(0.05, s.beatSec);
        break;

    case LookPaused:
        // calm static picture in the colours of the song until it goes on
        wash.intensity = 0.28; wash.satMul = 0.9;
        back.intensity = 0.20; back.slot = SlotP3;
        pix.intensity = 0.18; pix.slot = SlotP3;
        amb.intensity = 0.25;
        warm.intensity = 0.20;
        air.intensity = 0.15;
        for (int r = 0; r < RoleCount; r++)
            p.roles[r].pulseOn = -1;
        mv.freeze = true;
        p.blendBeats = 1.5 / qMax(0.05, s.beatSec);
        break;

    case LookIntro:
    {
        // progressive reveal (11.2): the whole rig is there from the start,
        // every phrase lifts another layer to its full level
        amb.intensity = 0.35; amb.slot = SlotFloor;
        back.intensity = 0.50; back.slot = SlotP1;
        wash.intensity = 0.35; wash.slot = SlotP3;
        air.intensity = 0.30;
        mv.shape = ShapeTiltSweep; mv.cycleBeats = 24; mv.size = 0.4; mv.preset = PosCeiling;
        mv.gobo = GoboGeometric;
        mv.formation = rig.layoutLevel() >= LayoutL2 ? FormSharedShape : FormNone;
        pix.intensity = 0.30; pix.pixel = PixBreath; pix.pixelBeats = 2.0 * bpb;
        if (beatIntro)
        {
            back.pulseDepth = 0.45; back.pulseOn = EvKick;
        }
        else
        {
            back.breathBars = 2; back.breathDepth = 0.35;
            wash.breathBars = 4; wash.breathDepth = 0.35;
            back.melodyFollow = 0.6; wash.melodyFollow = 0.4; pix.melodyFollow = 0.5;
        }
        warm.intensity = beatIntro ? 0.30 : 0.45;
        if (beatIntro == false)
        {
            warm.breathBars = 2;
            warm.breathDepth = 0.3;
        }
        if (phraseIn >= 1 || beatIntro == false)
        {
            pix.intensity = 0.50;
            pix.pixel = beatIntro ? PixChase : PixBreath;
            pix.pixelBeats = 1.0;
            pix.pulseOn = beatIntro ? EvKick : -1;
        }
        if (phraseIn >= 2)
        {
            air.intensity = 0.55;
            mv.cycleBeats = 16;
            mv.size = 0.5;
        }
        if (phraseIn >= 3)
        {
            wash.intensity = 0.60;
            wash.pulseDepth = beatIntro ? 0.35 : 0.0;
        }
        if (vocal > 0.5 && beatIntro == false)
            focus.intensity = 0.4;
        amb.field = FieldGradient;
        p.blendBeats = bpb;
        break;
    }

    case LookVerse:
        air.intensity = 0.60 * escMul; air.slot = SlotP3;
        mv.shape = ShapeFigure8; mv.cycleBeats = 12; mv.size = esc >= 2 ? 0.6 : 0.4;
        mv.spread = 0.25; mv.preset = PosFloor; mv.gobo = GoboGeometric; mv.formation = FormZoneSweep;
        wash.intensity = 0.65 * escMul; wash.pulseDepth = 0.40;
        back.intensity = 0.65 * escMul; back.slot = SlotP3; back.pulseDepth = 0.50; back.pulseOn = EvBeat;
        back.snareBoost = 0.15; back.alternation = AltLeftRight;
        pix.intensity = 0.60 * escMul; pix.pixel = PixChase; pix.pixelBeats = esc >= 2 ? 0.5 : 1.0;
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
        p.blendBeats = bpb;
        break;

    case LookPreChorus:
        air.intensity = lerp(0.6, 0.85, prog); air.slot2 = SlotP2;
        air.split = prog >= 0.5 ? SplitAlternate : SplitNone;
        mv.shape = ShapeFanBreath; mv.formation = FormFan; mv.preset = PosCrowdCenter;
        mv.cycleBeats = lerp(8, 4, prog); mv.size = 0.5; mv.zoom = lerp(0.5, 0.2, prog);
        wash.intensity = lerp(0.65, 0.85, prog); wash.slot = prog > 0.66 ? SlotP2 : SlotP1;
        wash.pulseDepth = 0.45; wash.pulseOn = EvKick;
        back.intensity = lerp(0.65, 0.8, prog); back.slot = SlotP3; back.pulseDepth = 0.45;
        back.pulseOn = EvBeat; back.alternation = AltLeftRight; back.snareBoost = 0.2;
        pix.intensity = 0.5; pix.pixel = PixFillProgress; pix.pixelParam = 0.7 * prog;
        pix.slot = prog > 0.5 ? SlotP2 : SlotP1; pix.pulseOn = EvSnare; pix.pulseDepth = 0.3;
        amb.intensity = 0.4;
        warm.intensity = lerp(0.4, 0.6, prog);
        p.heightRise = 0.6 * prog;
        p.blendBeats = 0.5 * bpb;
        break;

    case LookBuild:
    {
        // the show goes on with its normal effects, faster and paler towards
        // the drop; only the last bars step back a little for the strobes
        double bp = s.buildProgress >= 0 ? s.buildProgress : prog;
        if (s.planned == false)
            bp = qMin(0.45, barsIn / 16.0); // T0/T1: phase A only (R1)
        air.intensity = lerp(0.72, 0.80, bp); air.slot = bp > 0.5 ? SlotP2 : SlotP1;
        wash.intensity = lerp(0.70, 0.78, bp); wash.slot = bp > 0.3 ? SlotP2 : SlotP1;
        wash.pulseDepth = 0.40; wash.pulseOn = EvKick;
        back.intensity = lerp(0.70, 0.78, bp); back.slot = SlotP3;
        back.pulseDepth = 0.40; back.pulseOn = EvBeat; back.alternation = AltLeftRight;
        pix.intensity = lerp(0.70, 0.78, bp); pix.slot = bp > 0.3 ? SlotP2 : SlotP1;
        pix.pixel = PixFillProgress; pix.pixelParam = bp;
        amb.intensity = 0.4; amb.slot = bp > 0.3 ? SlotP2 : SlotP1;
        warm.intensity = lerp(0.25, 0.5, bp);
        for (int r : { int(RoleWash), int(RoleBack), int(RolePixel), int(RoleAmbient) })
            p.roles[r].satMul = lerp(1.0, 0.7, bp * bp);

        mv.ramp = true; mv.shape = ShapeCircle;
        mv.zoom = lerp(0.5, 0.1, bp);
        if (bp < 0.5)
        {
            mv.formation = FormConverge; mv.preset = PosCrowdCenter;
            mv.cycleBeats = lerp(12, 8, bp / 0.5); mv.size = lerp(0.5, 0.25, bp / 0.5);
        }
        else
        {
            mv.formation = FormFollowTarget; mv.preset = PosSky;
            mv.cycleBeats = lerp(8, 4, (bp - 0.5) / 0.5); mv.size = 0.2; mv.tiltBias = (bp - 0.5) / 0.5;
        }

        const double last = finale(s);
        if (last >= 0.0 && strobeAllowed(s))
        {
            for (int r : { int(RoleAir), int(RoleWash), int(RoleBack), int(RolePixel), int(RoleAmbient), int(RoleWarm) })
            {
                p.roles[r].intensity *= lerp(0.82, 0.66, last);
                p.roles[r].pulseDepth *= 0.6;
            }
        }
        else if (last >= 0.0 && esc >= 2)
        {
            blind.intensity = 0.3 * last; // BLINDER_SWELL
            blind.white = true;
            blind.cct = 3200;
        }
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
        air.intensity = escMul; air.slot = SlotP2;
        mv.shape = ShapeBallyhoo; mv.cycleBeats = halfTime ? 6 : 3; mv.size = 0.8; mv.spread = 0.25;
        mv.zoom = 0.1; mv.gobo = GoboOpen; mv.preset = PosCrowdCenter; mv.formation = FormCrossfire;
        mv.steps << PosFanOut << PosCrowdLeft << PosSky << PosCrowdRight;
        mv.stepBeats = halfTime ? bpb : 0.5 * bpb;
        if (esc >= 2)
            mv.steps.prepend(PosFanIn);
        wash.intensity = escMul; wash.slot = SlotP2; wash.slot2 = SlotP1;
        wash.split = (s.phraseIndex % 2) ? SplitSide : SplitNone;
        wash.pulseDepth = 0.5; wash.pulseOn = EvKick; wash.pulseEnv = EnvPulse;
        wash.snareBoost = 0.2; wash.alternation = AltUnison;
        wash.bassFollow = halfTime ? 0.7 : 0.0;
        // call and response: the back row answers on the snare
        back.intensity = 0.95; back.slot = SlotP1; back.slot2 = SlotP2; back.pulseDepth = 0.5;
        back.pulseOn = EvSnare; back.split = (s.phraseIndex % 2) ? SplitNone : SplitSide;
        pix.intensity = 1.0; pix.slot = SlotP2; pix.slot2 = SlotAcc;
        pix.pixel = PixChase; pix.pixelBeats = 0.25; pix.pulseOn = EvKick; pix.pulseDepth = 0.4;
        pix.sparkle = 0.3;
        amb.intensity = 0.65; amb.slot = (m_bigCount % 2) ? SlotP3 : SlotP2;
        warm.intensity = 0.5; warm.pulseDepth = 0.5; warm.pulseEnv = EnvPunch;
        if (s.bpm <= 110.0) warm.pulseOn = EvKick;
        else { warm.pulseOn = EvBeat; warm.pulseDiv = 2; }
        fx.intensity = (genre == GenreEdm || partyGenre(genre) || genre == GenreHouse) ? 0.9 : 0.0;
        wash.field = FieldPlaneWave; wash.fieldBeats = bpb; wash.fieldDepth = 0.12;
        if (s.reducedDrive)
        {
            for (int r = 0; r < RoleCount; r++)
                p.roles[r].pulseDepth *= 0.8;
        }
        p.blendBeats = 0.0;
        break;
    }

    case LookChorus:
        air.intensity = 0.9 * escMul; air.slot = SlotP2; air.slot2 = SlotP1; air.split = SplitAlternate;
        mv.shape = (m_bigCount % 2) ? ShapeCircle : ShapeFigure8; mv.cycleBeats = 6; mv.size = 0.8;
        mv.mirror = true; mv.zoom = 0.6; mv.preset = PosAudienceSweep; mv.formation = FormZoneSweep;
        wash.intensity = 0.95 * escMul; wash.slot = SlotP2; wash.pulseDepth = 0.45; wash.pulseOn = EvKick;
        wash.snareBoost = 0.2;
        back.intensity = 0.9; back.slot = SlotP1; back.slot2 = SlotP3; back.pulseOn = EvSnare;
        back.split = (s.phraseIndex % 2) ? SplitSide : SplitNone; back.pulseDepth = 0.45;
        if (partyGenre(genre) == false)
            back.slot2 = SlotP2; // two hues and white, a third one only at a party (9.2.5)
        pix.intensity = 0.85; pix.slot = SlotP2; pix.slot2 = SlotP1; pix.pixel = PixWave;
        pix.pixelBeats = 2.0 * bpb; pix.sparkle = 0.3;
        amb.intensity = 0.6; amb.slot = SlotP2;
        warm.intensity = 0.7; warm.pulseOn = EvBeat; warm.pulseDiv = bpb; warm.pulseDepth = 0.4;
        // at full energy every head stays in the big picture
        focus.intensity = vocal > 0.45 && p.energyBand <= 3 ? 0.6 : 0.0;
        fx.intensity = partyGenre(genre) ? 0.7 : 0.0;
        if (esc >= 3)
        {
            wash.slot2 = SlotAcc; // audience light on the final chorus
            wash.intensity = qMin(1.0, wash.intensity + 0.1);
        }
        p.blendBeats = 0.25;
        break;

    case LookGroove:
        air.intensity = 0.75; air.slot = SlotP1;
        mv.shape = (m_bigCount % 2) ? ShapePanSweep : ShapeTiltSweep; mv.cycleBeats = 12; mv.size = 0.5;
        mv.spread = 0.12; mv.formation = (m_bigCount % 2) ? FormSharedShape : FormParallel;
        mv.preset = PosSky; mv.gobo = GoboRotating;
        mv.steps << PosSky << PosCrowdCenter << PosFanOut;
        mv.stepBeats = 3.0 * bpb;
        wash.intensity = 0.8; wash.pulseDepth = 0.5; wash.pulseOn = EvKick;
        back.intensity = 0.8; back.slot = SlotP2; back.pulseDepth = 0.5; back.pulseOn = EvBeat;
        back.alternation = AltSequential;
        pix.intensity = 0.75; pix.pixel = (m_bigCount % 2) ? PixComet : PixChase; pix.pixelBeats = 0.5;
        pix.sparkle = 0.35; pix.slot2 = SlotAcc;
        amb.intensity = 0.45;
        amb.bassFollow = 0.3;
        warm.intensity = 0.35; warm.pulseOn = EvBeat; warm.pulseDiv = 1; warm.pulseDepth = 0.3;
        warm.alternation = AltSequential;
        fx.intensity = (genre == GenreHouse || partyGenre(genre)) ? 0.6 : 0.0;
        // evolution: every 16 bars add or remove one layer
        if ((m_bigCount % 3) == 1) pix.sparkle = 0.0;
        if ((m_bigCount % 3) == 2) air.intensity = 0.6;
        p.blendBeats = bpb;
        break;

    case LookBreakdown:
    {
        const bool sad = s.valence < 0.45;
        air.intensity = 0.55; air.slot = sad ? SlotP1 : SlotP3; air.satMul = sad ? 0.7 : 1.0;
        mv.shape = ShapeCircle; mv.cycleBeats = 24; mv.size = 0.8; mv.zoom = 0.8;
        mv.gobo = GoboBreakup; mv.goboRotate = true; mv.preset = PosCeiling;
        mv.formation = rig.layoutLevel() >= LayoutL2 ? FormSharedShape : FormNone;
        wash.intensity = 0.40; wash.slot = SlotP1; wash.slot2 = SlotP3; wash.split = SplitSide;
        wash.breathBars = 4; wash.breathDepth = 0.45; wash.pulseOn = -1;
        back.intensity = 0.42; back.slot = SlotP3; back.pulseOn = -1;
        back.breathBars = 2; back.breathDepth = 0.35;
        // piano, pads and voices play the lights while the drums rest
        wash.melodyFollow = 0.8; back.melodyFollow = 0.5; warm.melodyFollow = 0.6; pix.melodyFollow = 0.5;
        pix.intensity = 0.40; pix.slot2 = SlotP3; pix.pixel = PixGradientRoll; pix.pixelBeats = 8.0 * bpb;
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
        air.intensity = 0.6; air.slot = SlotP1;
        mv.shape = ShapeLissajous; mv.cycleBeats = 12; mv.size = 0.6; mv.preset = PosWalls;
        mv.gobo = GoboGeometric;
        wash.intensity = 0.6; wash.slot = SlotP3; wash.pulseDepth = 0.35;
        back.intensity = 0.6; back.slot = SlotP1; back.pulseDepth = 0.4; back.pulseOn = EvBeat;
        back.alternation = AltLeftRight;
        pix.intensity = 0.55; pix.slot = SlotP3; pix.pixel = PixBounce; pix.pixelBeats = 0.5;
        amb.intensity = 0.4; amb.slot = SlotP3;
        warm.intensity = 0.4;
        wash.melodyFollow = 0.4; pix.melodyFollow = 0.5;
        wash.field = FieldHeightRise; // new direction family: vertical
        p.blendBeats = bpb;
        break;

    case LookSolo:
        focus.intensity = 0.8; p.focusTarget = PosDj;
        air.intensity = 0.7; air.slot = SlotP2;
        mv.shape = ShapePanSweep; mv.cycleBeats = 16; mv.size = 0.3; mv.preset = PosSky;
        wash.intensity = 0.7; wash.slot = SlotP2; wash.pulseDepth = 0.45;
        back.intensity = 0.7; back.slot = SlotP3; back.pulseDepth = 0.45; back.pulseOn = EvSnare;
        pix.intensity = 0.65; pix.slot = SlotP2; pix.pixel = PixWave; pix.pixelBeats = bpb;
        pix.melodyFollow = 0.7; back.melodyFollow = 0.4; // the lead instrument
        warm.intensity = 0.4;
        if (genre == GenreRock) { warm.pulseOn = EvKick; warm.pulseDepth = 0.5; warm.pulseEnv = EnvPunch; }
        amb.intensity = 0.35; amb.slot = SlotP2;
        p.blendBeats = bpb;
        break;

    case LookOutro:
    {
        // reverse reveal: rhythm first, then AIR, then PIXEL
        const double f = qMax(0.4, 1.0 - 0.15 * phraseIn);
        air.intensity = phraseIn >= 3 ? 0.0 : 0.55 * f;
        mv.shape = ShapeTiltSweep; mv.cycleBeats = qMin(32.0, 12.0 * std::pow(2.0, phraseIn));
        mv.size = 0.4; mv.preset = PosCeiling;
        wash.intensity = 0.6 * f; wash.pulseDepth = phraseIn >= 1 ? 0.0 : 0.3;
        back.intensity = 0.6 * f; back.slot = SlotP3; back.pulseDepth = phraseIn >= 1 ? 0.0 : 0.25;
        pix.intensity = phraseIn >= 3 ? 0.0 : 0.4 * f; pix.pixel = PixWave; pix.pixelBeats = 2.0 * bpb;
        amb.intensity = 0.4;
        warm.intensity = 0.35;
        wash.melodyFollow = back.melodyFollow = phraseIn >= 1 ? 0.4 : 0.0;
        p.blendBeats = bpb;
        break;
    }

    case LookTechnoTunnel:
        air.intensity = 0.9; air.slot = SlotP1; air.white = (m_bigCount % 2) == 1;
        mv.formation = FormConverge; mv.preset = PosFanIn; mv.shape = ShapeTiltSweep; mv.cycleBeats = 16;
        mv.size = 0.25; mv.spread = 0.0; mv.zoom = 0.05;
        wash.intensity = 0.7; wash.pulseDepth = 0.85; wash.pulseOn = EvKick; wash.alternation = AltUnison;
        back.intensity = 0.45; back.pulseDepth = 0.7; back.pulseOn = EvBeat; back.pulseDiv = 1.0;
        back.alternation = AltSequential;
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
        wash.intensity = 0.8; wash.slot = SlotP2; wash.pulseDepth = 0.7; wash.pulseOn = EvKick;
        back.intensity = 0.7; back.slot = SlotP1; back.pulseDepth = 0.6; back.pulseOn = EvSnare;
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
            p.roles[r].intensity = r == RoleAir ? 0.40 : 0.30;
            p.roles[r].pulseOn = -1;
            p.roles[r].breathBars = 4;
            p.roles[r].breathDepth = 0.3;
            p.roles[r].melodyFollow = r == RoleAir ? 0.0 : 0.4;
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
    const bool calm = styleOf(s) == StyleCalm;

    for (int r = 0; r < RoleCount; r++)
    {
        RoleCard &c = p.roles[r];
        c.snareBoost *= g.accentDensity;
        if (g.strobe < 0.15 || calm)
            c.strobeHz = (r == RolePixel && c.strobeHz > 0) ? 0.0 : (r == RoleStrobe ? 0.0 : c.strobeHz);
        if (calm)
            c.sparkle *= 0.3;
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
    m_moveSpeedMul = qBound(0.5, speed, 1.5) * (s.halfTime ? 0.5 : 1.0);
    m_moveSizeMul = clamp01((0.5 + 0.5 * g.moveSize) * v.moveSizeLimit) * m_settings.movementSize;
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
    const double depthCap[] = { 0.0, 0.5, 0.8, 1.0, 1.0, 1.0 };

    const bool build = p.look == LookBuild; // its run-up is planned, not energy driven
    auto unlocked = [band, build](int role) -> bool
    {
        switch (role)
        {
        case RoleAmbient: case RoleWarm: case RoleBack: case RoleAtmos: return true;
        case RoleAir: case RoleFocus: return band >= 1;
        case RoleWash: case RolePixel: case RoleFx: return band >= 2;
        case RoleBlinder: case RoleStrobe: return band >= 4 || (build && band >= 3);
        default: return true;
        }
    };

    // within the band: base intensities 80..120 % (10)
    const double lo[] = { 0.0, 0.10, 0.30, 0.50, 0.70, 0.85 };
    const double hi[] = { 0.10, 0.30, 0.50, 0.70, 0.85, 1.00 };
    const double inBand = clamp01((s.energy - lo[band]) / qMax(0.01, hi[band] - lo[band]));
    const double scale = build ? 1.0 : 0.88 + 0.24 * inBand;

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
            else if (build == false)
                c.intensity *= 0.7;
        }
        c.intensity = clamp01(c.intensity * scale);
        c.pulseDepth *= controlManual(CtlPulse) ? 1.0 : depthCap[band];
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
    const int maxGroups = controlManual(CtlPulse) ? int(RoleCount) : band <= 1 ? 1 : (band == 2 ? 2 : int(RoleCount));
    for (const QPair<double, int> &pr : pulses)
    {
        leadGroups++;
        if (leadGroups > maxGroups)
            p.roles[pr.second].pulseDepth *= leadGroups == maxGroups + 1 ? 0.6 : 0.0;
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
            if (r == RoleWash || r == RoleBack || r == RolePixel)
                c.melodyFollow = qMax(c.melodyFollow, 0.5);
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
        // share of the rig, so that it fits a small room and a large stage alike
        const double share[] = { 0.45, 0.60, 0.85, -1.0, -1.0, -1.0 };
        p.extentMeters = share[p.energyBand] > 0 ? share[p.energyBand] * rig.extent() : -1.0;
    }
    else if (p.extentMeters > 0 && p.energyBand >= 5)
        p.extentMeters = -1;
    Q_UNUSED(s)
}

/** How big a section is meant to look. */
static int sectionSize(int section)
{
    switch (section)
    {
    case SecBreakdown: return 0;
    case SecIntro: case SecOutro: return 1;
    case SecVerse: case SecBridge: return 2;
    case SecPreChorus: case SecBuild: case SecGroove: case SecSolo: return 3;
    case SecChorus: case SecDrop: return 4;
    default: return 5;
    }
}

void ShowDirector::applyDynamics(const MusicalState &s)
{
    ShowPlan &p = m_plan;
    switch (p.look)
    {
    case LookIntro: case LookVerse: case LookPreChorus: case LookChorus: case LookDrop: case LookGroove:
    case LookBreakdown: case LookBridge: case LookSolo: case LookOutro: case LookRetroDisco:
        break;
    default:
        return;
    }
    double level = 1.0;

    // the last phrase before a bigger section prepares it (13.2)
    if (s.planned && s.barsToBoundary >= 0 && s.barsToBoundary < s.phraseLen && s.section != SecPreChorus
            && s.nextSection < SecUnknown && sectionSize(s.nextSection) > sectionSize(s.section))
        level += 0.15 * (1.0 - s.barsToBoundary / s.phraseLen);

    // risers lift the beams and the light, downlifters let them sink (12.4)
    if (s.riser >= 0.0)
    {
        const double r = smooth01(s.riser);
        level += 0.1 * r;
        p.move.tiltBias += 0.8 * r;
        if (r > 0.1 && isPeakSection(s.section) == false)
        {
            p.roles[RolePixel].pixel = PixFillProgress;
            p.roles[RolePixel].pixelParam = r;
        }
    }
    else if (s.downlifter >= 0.0)
    {
        const double d = std::sin(M_PI * s.downlifter);
        p.move.tiltBias -= 0.8 * d;
        if (isPeakSection(s.section) == false)
            level -= 0.25 * d;
    }
    for (int r : { int(RoleAir), int(RoleWash), int(RoleBack), int(RolePixel), int(RoleAmbient), int(RoleWarm) })
        p.roles[r].intensity = clamp01(p.roles[r].intensity * level);

    // turnaround: the chases double their speed into the next phrase
    if (s.barInPhrase == s.phraseLen && s.beatInBar > s.beatsPerBar / 2)
    {
        RoleCard &pix = p.roles[RolePixel];
        if (pix.pixel == PixChase || pix.pixel == PixComet || pix.pixel == PixBounce)
            pix.pixelBeats = qMax(0.25, 0.5 * pix.pixelBeats);
    }
}

/** The playbook is written for a complete rig. What the missing roles would do
 *  goes to the lights that are there (8.6), so that every rig, down to a single
 *  light, plays the whole song. */
void ShowDirector::adaptToRig(const Rig &rig)
{
    ShowPlan &p = m_plan;
    const int nWash = rig.emitterCount(RoleWash), nBack = rig.emitterCount(RoleBack);
    const int nPix = rig.emitterCount(RolePixel);
    const bool peak = p.look == LookDrop || p.look == LookStrobeStorm || p.look == LookTechnoTunnel;
    const RoleCard wash = p.roles[RoleWash], back = p.roles[RoleBack];
    const RoleCard strobe = p.roles[RoleStrobe];

    // the lights that carry the beat
    int lead = -1;
    for (int r : { int(RoleWash), int(RoleBack), int(RolePixel), int(RoleAir), int(RoleAmbient) })
    {
        if (lead < 0 && rig.emitterCount(r) > 0)
            lead = r;
    }
    if (lead < 0)
        return;
    RoleCard &l = p.roles[lead];
    if (lead != RoleWash)
    {
        l.intensity = qMax(l.intensity, 0.9 * wash.intensity);
        l.snareBoost = qMax(l.snareBoost, wash.snareBoost);
        l.melodyFollow = qMax(l.melodyFollow, 0.7 * wash.melodyFollow);
        if (wash.pulseOn >= 0 && wash.pulseDepth > l.pulseDepth)
        {
            // these lights still carry their own part: the beat shapes it, no more
            l.pulseDepth = qMin(wash.pulseDepth, lead == RoleAir ? 0.75 : 0.9);
            l.pulseOn = wash.pulseOn;
            l.pulseEnv = wash.pulseEnv;
            l.pulseDiv = wash.pulseDiv;
            l.alternation = wash.alternation;
        }
        if (lead == RolePixel)
            l.pixelMix = qMin(l.pixelMix, 0.65); // the segments are the wash as well
        if (lead == RoleAmbient)
        {
            l.slot = wash.slot;
            l.slot2 = wash.slot2;
            l.split = wash.split;
            l.white = wash.white;
            l.cct = wash.cct;
            l.fixedColor = wash.fixedColor;
            l.color = wash.color;
        }
    }

    // only one group of colour lights: its halves answer each other in two
    // colours, as WASH and BACK would
    if ((nWash > 0) + (nBack > 0) < 2 && rig.emitterCount(lead) >= 2)
    {
        const RoleCard &other = lead == RoleWash ? back : wash;
        if (peak == false && l.pulseDepth > 0.0 && l.pulseOn == EvKick && l.alternation == AltUnison)
        {
            l.pulseOn = EvBeat;
            l.pulseDiv = 1.0;
            l.alternation = rig.onBothSides(lead) ? AltLeftRight : AltOddEven;
        }
        if (l.alternation != AltUnison && l.pulseDepth > 0.0)
        {
            // half of the lights rest on every beat: keep the power of the picture
            l.pulseDepth = qMin(l.pulseDepth, 0.5 + 0.4 * control(CtlDarkness));
            l.intensity = clamp01(l.intensity * 1.25);
        }
        if (l.slot2 < 0 && l.white == false && l.fixedColor == false && other.white == false
                && other.fixedColor == false && other.intensity > 0.0 && other.slot != l.slot)
        {
            l.slot2 = other.slot;
            l.split = rig.emitterCount(lead) >= 4 ? SplitAlternate : SplitSide;
        }
    }

    // no strobe: the segments or the back lights flash, under the same caps
    if (rig.emitterCount(RoleStrobe) == 0 && strobe.intensity > 0.0 && strobe.strobeHz > 0.0)
    {
        RoleCard &c = p.roles[nPix > 0 ? int(RolePixel) : (nBack > 0 ? int(RoleBack) : lead)];
        c.strobeHz = strobe.strobeHz;
        c.intensity = qMax(c.intensity, strobe.intensity);
        c.pulseDepth = 0.0;
    }
}

int ShowDirector::slotOf(const MusicalState &s, int bars, int group) const
{
    return int(std::floor(groupBars(s, group) / patternBars(qMax(1, bars)) + 1e-6)) + m_pickBump;
}

int ShowDirector::choose(const MusicalState &s, int kind, const QVector<int> &ids, int bars, int group)
{
    if (ids.isEmpty())
        return -1;
    Choice &choice = m_choices[kind];
    const quint32 part = quint32(kind * 64 + m_plan.look);
    const quint32 key = hashMix(hashMix(hashMix(m_seed, part), m_groupKeys[group].key), quint32(slotOf(s, bars, group)));
    if (choice.key == key && ids.contains(choice.id))
        return choice.id;
    int best = -1;
    if (choice.memory.contains(key) && ids.contains(choice.memory.value(key)))
        best = choice.memory.value(key);
    else
    {
        // little variety: only a few of the effects take part, the same ones all the time
        QVector<int> pool = ids;
        std::sort(pool.begin(), pool.end(), [&](int a, int b)
        {
            const quint32 x = hashMix(hashMix(m_seed, part), quint32(a)), y = hashMix(hashMix(m_seed, part), quint32(b));
            return x != y ? x < y : a < b;
        });
        pool = pool.mid(0, patternPool(int(pool.size())));
        double bestAge = -1e9;
        for (int id : pool)
        {
            double age = qMin(60, choice.count - choice.used.value(id, -1000)) + 5.0 * hashUnit(hashMix(key, quint32(id)));
            if (id == choice.id && pool.size() > 1)
                age = -1e6;
            if (age > bestAge)
            {
                bestAge = age;
                best = id;
            }
        }
        choice.memory.insert(key, best);
    }
    choice.key = key;
    choice.id = best;
    choice.used.insert(best, choice.count++);
    return best;
}

/** Moving heads draw pictures on the real stage. The renderer slows every
 *  movement down until the heads can follow it. */
void ShowDirector::applyStagePaths(const MusicalState &s, const Rig &rig)
{
    ShowPlan &p = m_plan;
    MoveCard &mv = p.move;
    if (rig.layoutLevel() < LayoutL2 || rig.stageWidth() <= 0.5 || rig.moverCount() == 0)
        return;

    const int part = partOfLook(p.look);
    MoveEffect m = { PathNone, ZoneStage, 8, 1.0, 0, 0 };
    const double prog = s.sectionProgress >= 0 ? s.sectionProgress : 0.5;
    const StyleTraits &style = styleTraits(styleOf(s));
    // tension: a wide picture that closes. Not always the same one
    const int closing[] = { PathRing, PathTwist, PathFan, PathCircles, PathCross };
    const int gather = closing[hashMix(hashMix(m_seed, 0x4252u), quint32(s.section * 16 + s.sectionOccurrence)) % 5u];
    if (p.look == LookPreChorus)
    {
        m = { gather, ZoneStage, lerp(16, 8, prog), lerp(1.0, 0.5, prog), 0, 0 };
        mv.ramp = true;
    }
    else if (p.look == LookBuild)
    {
        // the circle of spots closes, then the bundled beams rise over the audience
        const double bp = s.planned && s.buildProgress >= 0 ? s.buildProgress : 0.4 * prog;
        if (bp < 0.75)
            m = { gather, ZoneStage, lerp(16, 6, bp / 0.75), lerp(1.0, 0.12, bp / 0.75), 0, 0 };
        else
            m = { gather, ZoneAudience, 6, 0.15, 0, 0 };
        mv.ramp = true;
    }
    else if (part >= 0)
    {
        int bars = 8;
        if (p.look == LookDrop && p.escalation >= 2 && hasPattern(s) == false)
            bars = 4;
        const QVector<MoveEffect> &all = moveEffects();
        const quint32 mask = styleMaskOf(s);
        QVector<int> ids;
        for (int i = 0; i < all.size(); i++)
            if ((all.at(i).parts & (1u << part)) != 0 && (all.at(i).styles & mask) != 0)
                ids << i;
        const int id = choose(s, ChooseMoves, ids, qMax(bars, style.bars), GroupHeads);
        if (id < 0)
            return;
        m = all.at(id);
        // now and then, at the biggest moments, the beams run through the crowd
        const int bar = int(groupBars(s, GroupHeads) + 1e-6) % 16;
        if (isPeakSection(s.section) && s.planned && reserved(s) == false && venue().audienceSweepMax > 0.0
                && p.energyBand >= 4 && style.softness < 0.9 && (bar == 6 || bar == 7))
        {
            // from side to side: that is what is seen, also in a small room
            const int sweeps[] = { PathSway, PathPendulum, PathCross };
            m = { sweeps[hashMix(m_seed, quint32(slotOf(s, 16, GroupHeads))) % 3u], ZoneCrowd, 8, 1.0, 0, 0 };
        }
    }
    else
        return;
    mv.path = m.path;
    mv.zone = m_safeMode ? int(ZoneStage) : m.zone;
    mv.size = m.size * m_moveSizeMul;
    // half time, normal, double time: the auto value of the part is what the pools are written for
    const double tempo = std::pow(2.0, 2.0 * (control(CtlSpeed) - controlAuto(CtlSpeed)));
    if (isStepPath(m.path))
        mv.stepBeats = qMax(1.0, m.beats * std::pow(2.0, std::round(-std::log2(tempo))));
    else
        mv.cycleBeats = m.beats / m_moveSpeedMul / tempo;
}

/** Animations through all lamps, changing every few bars: which one, how fast
 *  and how deep follows the part of the song. */
void ShowDirector::applyPixelShow(const MusicalState &s, const Rig &rig)
{
    ShowPlan &p = m_plan;
    if (rig.pixelFields().isEmpty())
        return;

    struct Show { int type; double beats; double density; bool mirror; };
    typedef QList<Show> Pool;
    static const Pool calm = Pool() << Show{ ShowAurora, 16, 0.5, false } << Show{ ShowGradient, 16, 0.5, false }
            << Show{ ShowBreath, 8, 0.5, false } << Show{ ShowTwinkle, 4, 0.4, false } << Show{ ShowSwell, 8, 0.5, false }
            << Show{ ShowWeave, 16, 0.6, false } << Show{ ShowCandles, 4, 0.5, false } << Show{ ShowDuet, 16, 0.5, false };
    static const Pool easy = Pool() << Show{ ShowWeave, 8, 0.4, false } << Show{ ShowScanner, 4, 0.5, false }
            << Show{ ShowSwell, 4, 0.5, false } << Show{ ShowWipe, 8, 0.3, false } << Show{ ShowTwinkle, 2, 0.6, false }
            << Show{ ShowGradient, 8, 0.5, false } << Show{ ShowComet, 4, 0.2, false } << Show{ ShowBreath, 4, 0.5, false }
            << Show{ ShowStems, 1, 0.5, false } << Show{ ShowCurtain, 8, 0.5, false } << Show{ ShowDuet, 8, 0.5, false }
            << Show{ ShowCandles, 2, 0.5, false };
    static const Pool groove = Pool() << Show{ ShowWipe, 4, 0.6, false } << Show{ ShowRipple, 2, 0.3, false }
            << Show{ ShowBlocks, 1, 0.3, false } << Show{ ShowScanner, 2, 0.5, false } << Show{ ShowCrossing, 4, 0.5, false }
            << Show{ ShowMeter, 1, 0.5, false } << Show{ ShowTheatre, 0.5, 0.5, true } << Show{ ShowStems, 1, 0.5, false }
            << Show{ ShowPiston, 2, 0.5, false } << Show{ ShowStack, 8, 0.5, false } << Show{ ShowComet, 2, 0.5, false }
            << Show{ ShowCurtain, 4, 0.5, false } << Show{ ShowSteps, 4, 0.5, false } << Show{ ShowWeave, 4, 0.8, false }
            << Show{ ShowTide, 1, 0.5, false } << Show{ ShowDuet, 4, 0.5, false };
    static const Pool chorus = Pool() << Show{ ShowCurtain, 2, 0.5, false } << Show{ ShowCrossing, 2, 0.5, false }
            << Show{ ShowWipe, 2, 0.3, false } << Show{ ShowRipple, 2, 0.8, false } << Show{ ShowMeteors, 4, 0.5, false }
            << Show{ ShowPiston, 1, 0.5, false } << Show{ ShowStems, 1, 0.5, false } << Show{ ShowBlocks, 1, 0.8, false }
            << Show{ ShowComet, 2, 0.8, false } << Show{ ShowMeter, 1, 0.5, false } << Show{ ShowWeave, 4, 0.9, false }
            << Show{ ShowWarp, 4, 0.5, false } << Show{ ShowSteps, 4, 0.5, true } << Show{ ShowStack, 4, 0.5, true }
            << Show{ ShowTide, 1, 0.5, false } << Show{ ShowDuet, 4, 0.5, false };
    static const Pool drop = Pool() << Show{ ShowBurst, 1, 0.5, false } << Show{ ShowMeteors, 2, 0.9, false }
            << Show{ ShowGlitch, 0.5, 0.6, false } << Show{ ShowWarp, 2, 0.8, false } << Show{ ShowCrossing, 1, 0.5, false }
            << Show{ ShowDissolve, 2, 0.5, false } << Show{ ShowBlocks, 0.5, 0.9, false } << Show{ ShowPiston, 1, 0.5, false }
            << Show{ ShowRipple, 1, 0.9, false } << Show{ ShowCurtain, 2, 0.5, false } << Show{ ShowTheatre, 0.25, 0.5, true }
            << Show{ ShowComet, 1, 0.9, true } << Show{ ShowWipe, 2, 0.3, false } << Show{ ShowMeter, 1, 0.9, false }
            << Show{ ShowTide, 1, 0.9, false };
    // how restless a picture is: calm LED bars leave the wild ones out
    auto wild = [](int type)
    {
        switch (type)
        {
        case ShowGlitch: return 0.95;
        case ShowDissolve: return 0.90;
        case ShowTheatre: case ShowWarp: return 0.80;
        case ShowMeteors: case ShowSwarm: return 0.75;
        case ShowFire: return 0.70;
        case ShowBlocks: return 0.60;
        case ShowTwinkle: return 0.45;
        case ShowMeter: case ShowBurst: case ShowStems: case ShowNotes: return 0.50;
        default: return 0.0;
        }
    };
    const double leds = control(CtlLedBars);
    static const Pool turn = Pool() << Show{ ShowTheatre, 0.25, 0.5, true } << Show{ ShowDissolve, 2, 0.5, false }
            << Show{ ShowCrossing, 1, 0.5, false } << Show{ ShowGlitch, 0.5, 0.9, false } << Show{ ShowBlocks, 0.5, 0.9, false }
            << Show{ ShowPiston, 1, 0.5, false } << Show{ ShowCurtain, 1, 0.5, false };

    double conf = 0;
    const int genre = effectiveGenre(m_settings, s, m_moment, &conf);
    const int style = styleOf(s);
    const bool quiet = style == StyleCalm;
    const bool hot = genre == GenreRock || genre == GenreHard || genre == GenreBass;
    const int bpb = qMax(1, s.beatsPerBar);
    const double progress = s.planned && s.buildProgress >= 0 ? s.buildProgress : 0.3;

    Pool pool;
    int bars = 4;
    double depth = 0.92, fade = 0.25;
    bool fills = false;
    switch (p.look)
    {
    case LookIntro: case LookOutro:
        pool = calm; bars = 8; depth = 0.85; fade = bpb;
        if (p.beatCoupled && s.lowPresence > 0.3)
            pool << Show{ ShowComet, 8, 0.2, false } << Show{ ShowScanner, 8, 0.5, false } << Show{ ShowWipe, 8, 0.3, false };
        break;
    case LookBreakdown: case LookSingalong: case LookLightning:
        pool = calm; bars = 8; depth = 0.85; fade = bpb;
        break;
    case LookVerse: case LookVocalFocus: case LookBridge:
        pool = easy; depth = 0.90; fade = 1.0;
        if (p.look == LookBridge)
            pool << calm.at(0) << calm.at(3);
        break;
    case LookPreChorus:
        pool << Show{ ShowSteps, 4, 0.5, false } << Show{ ShowStack, 4, 0.5, false } << Show{ ShowCurtain, 4, 0.5, false }
             << Show{ ShowCrossing, 2, 0.5, false } << Show{ ShowRise, 2, 0.5, false };
        break;
    case LookGroove: case LookRetroDisco: case LookSolo:
        pool = groove; fills = true;
        if (hot || p.look == LookSolo)
            pool << Show{ ShowFire, 2, 0.5, false };
        break;
    case LookChorus:
        pool = chorus; fills = true;
        if (hot)
            pool << Show{ ShowFire, 1, 0.5, false };
        break;
    case LookDrop: case LookCelebration: case LookTechnoTunnel: case LookStrobeStorm:
        pool = drop; fills = true; depth = 0.95; fade = 0.0;
        bars = 4;
        if (hot)
            pool << Show{ ShowFire, 1, 0.9, false };
        break;
    case LookBuild:
    {
        // first normal effects, then the light climbs towards the drop
        const double beats = progress < 0.3 ? 4.0 : (progress < 0.7 ? 2.0 : 1.0);
        if (progress < 0.5)
            pool << Show{ ShowCrossing, beats, 0.5, false } << Show{ ShowComet, beats, 0.6, false }
                 << Show{ ShowBlocks, 1, 0.8, false } << Show{ ShowMeteors, 4, 0.6, false } << Show{ ShowPiston, 2, 0.5, false }
                 << Show{ ShowStack, 4, 0.5, true };
        else
            pool << Show{ ShowRise, 2, 0.5, false } << Show{ ShowSwarm, 1, 0.5, false };
        bars = progress < 0.5 ? 4 : 64;
        break;
    }
    default:
        return;
    }
    if (p.palette.rainbow || (p.look == LookCelebration && partyGenre(genre)))
        pool << Show{ ShowRainbow, isPeakSection(s.section) ? 4.0 : 8.0, 0.5, false };
    if (quiet || p.beatCoupled == false)
    {
        pool = calm;
        bars = 8; depth = 0.85; fade = bpb; fills = false;
    }

    bars = bars >= 64 ? bars : patternBars(bars);
    fills = fills && leds > 0.42;
    p.pixelAttack = lerp(0.14, 0.015, smooth01(leds));
    p.pixelDecay = lerp(0.45, 0.07, smooth01(leds));
    p.pixelWhite = lerp(0.10, 1.0, clamp01(1.25 * leds - 0.1));
    const double dark = control(CtlDarkness);

    // which picture is it? The last beats of a phrase get a fill
    const double barStart = std::floor(s.beat + 1e-6) - (s.beatInBar - 1);
    const int barsIn = qMax(0, int(std::lround((barStart - m_groupKeys[GroupRows].startBeat) / bpb)));
    const bool fill = fills && s.phraseLen >= 4 && s.barInPhrase == s.phraseLen && 2 * (s.beatInBar - 1) >= bpb;
    quint32 key = hashMix(m_seed, quint32(p.look * 64 + s.section));
    key = hashMix(hashMix(key, m_groupKeys[GroupRows].key), quint32(barsIn / bars + 1000 * m_pickBump + 100000 * int(10.0 * leds)));
    key = hashMix(key, (fill ? 1u : 0u) + (p.look == LookBuild && progress >= 0.5 ? 2u : 0u)
                  + (p.hook.depth > 0.0 && p.hook.vocals == false ? 4u : 0u));
    if (key != m_showKey || m_show.type == ShowNone)
    {
        // sections with little energy stay with the easy pictures
        if ((p.look == LookGroove || p.look == LookChorus) && p.energyBand <= 2)
            pool = easy;
        if (fill)
            pool = turn;
        Pool tame;
        for (const Show &show : pool)
            if (wild(show.type) <= leds + 0.12 && pixelShowFits(show.type, style))
                tame << show;
        // the hook of the song plays its own notes on the LEDs
        if (p.hook.depth > 0.0 && p.hook.vocals == false && fill == false)
            tame = Pool() << Show{ ShowNotes, 4, 0.5, false };
        if (tame.isEmpty() == false)
            pool = tame;
        pool = pool.mid(0, patternPool(pool.size()));
        // the one that has not been seen for the longest time
        int best = 0;
        double bestAge = -1.0;
        for (int i = 0; i < pool.size(); i++)
        {
            const int type = pool.at(i).type;
            const double age = qMin(24, m_showCount - m_showUsed.value(type, -1000)) + 3.0 * hashUnit(hashMix(key, quint32(i)));
            if (type != m_show.type && age > bestAge)
            {
                bestAge = age;
                best = i;
            }
        }
        Show show = pool.at(best);
        // a drop begins with the explosion
        if (p.look == LookDrop && s.beat - s.sectionStartBeat < bars * bpb && quiet == false && p.beatCoupled && leds > 0.3
                && isClubStyle(style) && m_show.type != ShowBurst)
            show = drop.first();
        const quint32 h = hashMix(key, 0x5078u);
        m_showBefore = m_show;
        m_showKey = key;
        m_showSinceBeat = s.beat;
        m_showFade = m_showBefore.type == ShowNone ? 0.0 : (fill ? 0.0 : fade);
        m_show = PixelCard();
        m_show.type = show.type;
        m_show.density = clamp01(show.density + (p.energyBand >= 5 ? 0.15 : 0.0));
        m_show.beats = show.beats * speedStep(control(CtlSpeed)) / speedStep(controlAuto(CtlSpeed));
        const bool rush = control(CtlSpeed) > 0.67 && controlManual(CtlSpeed);
        while (m_show.beats * qMax(0.1, s.beatSec) < pixelShowMinSec(show.type) * (rush ? 1.0 : lerp(2.6, 1.0, leds)))
            m_show.beats *= 2.0;
        m_show.mirror = show.mirror;
        m_show.reverse = show.type != ShowSteps && (h & 1u) != 0;
        m_show.origin = barStart - (barsIn % bars) * bpb;
        m_show.seed = h;
        m_showUsed.insert(show.type, m_showCount++);

        // the colour that leads the section, its partner and a third one
        const bool second = p.look == LookDrop || p.look == LookChorus || p.look == LookCelebration
                || p.look == LookStrobeStorm || p.look == LookTechnoTunnel;
        int a = second ? SlotP2 : SlotP1, b = second ? SlotP1 : SlotP2, c = SlotP3;
        if (blendedGenreProfile(genre, conf, s.metal).maxHues <= 1 && p.look != LookBreakdown)
            c = SlotAcc;
        const int turnBy = p.look == LookBuild ? 0 : int((h >> 4) % 3);
        if (turnBy == 1)
            qSwap(b, c);
        else if (turnBy == 2)
            qSwap(a, b);
        m_show.slotA = a;
        m_show.slotB = b;
        m_show.slotC = c;
        // the same music shows the same picture again, only the colours may differ
        if (m_showMemory.contains(key))
        {
            const PixelCard now = m_show;
            m_show = m_showMemory.value(key);
            m_show.origin = now.origin;
        }
        else
            m_showMemory.insert(key, m_show);
    }
    m_show.black = (bars >= 8 ? 0.18 : 0.30) * smooth01(1.3 * dark);
    m_show.depth = lerp(depth, 1.0, smooth01(1.5 * dark));
    m_show.progress = p.look == LookBuild ? smooth01((progress - 0.5) / 0.5)
                                          : (p.look == LookPreChorus ? qMax(0.0, s.sectionProgress) : 0.0);
    if (finale(s) >= 0.0)
        m_show.depth *= 0.9;
    // the effect speeds up with the build
    if (m_show.type == ShowRise || m_show.type == ShowSwarm)
        m_show.beats = m_show.progress < 0.5 ? 2.0 : 1.0;

    p.pixelShow = m_show;
    p.pixelFrom = m_showBefore;
    p.pixelBlend = m_showFade > 0.0 ? smooth01((s.beat - m_showSinceBeat) / m_showFade) : 1.0;
}

void ShowDirector::applyAnimations(const MusicalState &s, const Rig &rig)
{
    ShowPlan &p = m_plan;
    if (p.beatCoupled == false)
        return;

    struct Anim { int type; double step; bool mirror; bool duotone; double soft; };
    typedef QList<Anim> Pool;
    const StyleTraits &style = styleTraits(styleOf(s));
    const quint32 mask = styleMaskOf(s);
    Pool lamps, heads, pixels;
    double depth = 0.0, headDepth = 0.0, pixelDepth = 0.7;
    int bars = 4;
    double pixelStep = 1.0;
    const bool esc = p.escalation >= 2 && hasPattern(s) == false;
    const Pool fast = Pool() << Anim{ AnimChase, 0.25, false, true, 0 } << Anim{ AnimCenterOut, 0.25, false, false, 0 }
                             << Anim{ AnimEvenOdd, 0.5, false, true, 0 } << Anim{ AnimBounce, 0.25, false, true, 0 }
                             << Anim{ AnimSnake, 0.25, false, false, 0 } << Anim{ AnimRandom, 0.25, false, true, 0 }
                             << Anim{ AnimTheatre, 0.25, false, true, 0 } << Anim{ AnimFill, 0.25, false, true, 0 }
                             << Anim{ AnimCollapse, 0.25, false, true, 0.2 } << Anim{ AnimComet, 0.25, false, true, 0.2 };
    const Pool gentle = Pool() << Anim{ AnimWave, 0.5, false, true, 0.5 } << Anim{ AnimComet, 0.5, false, true, 0.5 }
                               << Anim{ AnimRipple, 0.5, false, true, 0.5 } << Anim{ AnimBreathe, 1, false, true, 1 }
                               << Anim{ AnimCrossfade, 2, false, true, 1 };
    switch (p.look)
    {
    case LookIntro: case LookOutro:
        depth = p.look == LookIntro ? 0.6 : 0.5; bars = 8;
        break;
    case LookVerse: case LookBridge:
        pixels = fast; pixelStep = 2.0;
        depth = 0.65; headDepth = 0.5;
        break;
    case LookPreChorus:
        lamps << Anim{ AnimEvenOdd, 1, false, true, 0 } << Anim{ AnimFill, 0.5, true, true, 0 } << Anim{ AnimHalves, 1, false, true, 0 }
              << Anim{ AnimQuarters, 1, false, true, 0.2 };
        depth = 0.7; bars = 2;
        break;
    case LookBuild:
    {
        const double bp = s.planned && s.buildProgress >= 0 ? s.buildProgress : 0.3;
        const double step = bp < 0.4 ? 1.0 : 0.5;
        lamps << Anim{ AnimSnake, step, false, true, 0 } << Anim{ AnimEvenOdd, 1, false, true, 0 } << Anim{ AnimChase, step, true, true, 0 }
              << Anim{ AnimTheatre, step, false, true, 0 } << Anim{ AnimCenterOut, step, false, true, 0 }
              << Anim{ AnimCollapse, step, false, true, 0.1 } << Anim{ AnimQuarters, step, false, true, 0 };
        heads << Anim{ AnimEvenOdd, bp < 0.5 ? 2.0 : 1.0, false, false, 0 };
        pixels = fast; pixelStep = bp < 0.5 ? 2.0 : 1.0;
        depth = 0.75; headDepth = 0.55;
        if (finale(s) >= 0.0)
        {
            depth = 0.65; headDepth = 0.45; pixelDepth = 0.6;
        }
        break;
    }
    case LookDrop: case LookCelebration: case LookTechnoTunnel:
        pixels = fast;
        depth = 0.9; headDepth = 0.8; pixelDepth = 0.8; bars = esc ? 2 : 4;
        break;
    case LookChorus: case LookSolo:
        pixels = fast;
        depth = 0.75; headDepth = 0.6;
        break;
    case LookGroove: case LookRetroDisco:
        pixels = fast; pixelStep = 1.0;
        depth = 0.8; headDepth = 0.7;
        break;
    case LookBreakdown:
        depth = 0.6; headDepth = 0.45; bars = 8;
        break;
    default:
        return;
    }
    if (style.softness >= 0.4 && pixels.isEmpty() == false)
        pixels = gentle;
    depth *= 1.0 - 0.25 * style.softness;
    if (isPeakSection(s.section) == false)
        bars = qMax(bars, style.bars);

    // the effects of this part of the song that suit its style
    const int part = partOfLook(p.look);
    auto suited = [&](const QVector<AnimEffect> &all, int kind, int barCount, int group)
    {
        QVector<int> ids;
        for (int i = 0; i < all.size(); i++)
            if ((all.at(i).parts & (1u << part)) != 0 && (all.at(i).styles & mask) != 0)
                ids << i;
        const int id = choose(s, kind, ids, barCount, group);
        Pool one;
        if (id >= 0)
        {
            const AnimEffect &e = all.at(id);
            one << Anim{ e.type, e.step, e.mirror, e.duotone, e.soft };
        }
        return one;
    };
    if (part >= 0 && part != PartBuild)
        lamps = suited(lampEffects(), ChooseLamps, bars, GroupLamps);
    if (part >= 0 && part != PartBuild && headDepth > 0.0)
        heads = suited(headEffects(), ChooseHeads, bars, GroupHeads);

    // how many steps per second a picture may have: large areas count as flashes
    const double beatSec = qMax(0.1, s.beatSec);
    const double mood = lerp(0.75, 1.05, m_settings.excitement);
    // the pools are written for what the software chooses for this part
    const double tempo = speedStep(control(CtlSpeed)) / speedStep(controlAuto(CtlSpeed));
    const double dark = control(CtlDarkness);
    auto deal = [&](const Pool &pool, int count, int barCount, double wantedDepth, double stepMul, quint32 salt, bool small, int group)
    {
        AnimCard card;
        if (pool.isEmpty() || count < 2)
            return card;
        const int index = int((hashMix(hashMix(m_seed, salt), m_groupKeys[group].key) + quint32(slotOf(s, barCount, group)) * 3u)
                              % quint32(pool.size()));
        const Anim &a = pool.at(index);
        card.type = a.type;
        card.mirror = a.mirror;
        card.duotone = a.duotone;
        card.soft = qMax(a.soft, 0.9 * style.softness);
        card.depth = clamp01(wantedDepth * mood);
        card.seed = hashMix(m_seed, salt);
        card.slotOn = SlotP2;
        card.slotOff = SlotP1;
        card.cut = lerp(0.30, 0.80, dark);
        // two colours, or real light and darkness?
        const int turn = int(groupBars(s, group) / patternBars(barCount) + 1e-6);
        const bool power = isPeakSection(s.section) || s.section == SecGroove || s.section == SecBuild;
        // the whole stage at once is kept for the final drop, unless the operator wants it dark or without flashes
        const bool biggest = isPeakSection(s.section) && s.planned && s.dropRole == DropFinal
                && controlManual(CtlDarkness) == false && control(CtlFlashLimit) >= 1.0;
        // a single lamp in the dark is a picture for the quiet parts
        const bool sparse = power && animLit(card.type, count) < 0.3 && dark < 0.8;
        const bool off = sparse == false && hashUnit(hashMix(hashMix(card.seed, m_groupKeys[group].key), quint32(turn + 900))) < (1.2 * dark - 0.08) * (1.0 - 0.7 * style.softness)
                * (biggest ? (isClubStyle(styleOf(s)) ? 0.35 : 0.0) : 1.0);
        if (off)
        {
            card.cut = 1.0;
            card.off = true;
            card.depth = qMax(card.depth, lerp(0.75, 1.0, smooth01(1.6 * dark)));
        }
        else if (sparse)
            card.cut = lerp(0.25, 0.45, dark);  // one bright lamp among many: the others keep the power
        else if (card.duotone == false && dark < 0.2)
            card.depth *= 0.5 + 2.5 * dark;
        if (biggest && off == false)
            card.cut *= 0.5;        // the other lamps show their colour, too
        if (isPeakSection(s.section) && (card.type + turn) % 3 == 2)
            card.slotOn = SlotAcc;
        // a single lamp needs less room around it than half of the rig
        if (card.duotone && off == false && animShare(card.type, count) < 0.25)
            card.depth *= 0.75;
        const double change = card.duotone ? card.cut * card.depth : card.depth;
        const bool large = small == false && animShare(card.type, count) >= 0.25;
        const double minSec = large ? (change >= 0.45 ? 0.34 : 0.22) : (small ? 0.09 : (tempo < 1.0 ? 0.11 : 0.16));
        card.stepBeats = qMax(0.125, a.step * stepMul * tempo);
        while (card.stepBeats * beatSec < minSec)
            card.stepBeats *= 2.0;
        return card;
    };
    p.lampAnim = deal(lamps, rig.lampCount(), bars, depth, 1.0, 0x4c41u, false, GroupLamps);
    if (p.move.path != PathJump)
        p.headAnim = deal(heads, rig.moverCount(), bars, headDepth, 1.0, 0x4844u, false, GroupHeads);
    p.headAnim.duotone = false;     // their colour wheel is too slow for this
    p.pixelAnim = deal(pixels, 8, bars, pixelDepth, pixelStep, 0x5058u, true, GroupLamps);
    if (p.pixelAnim.type != AnimNone && p.look != LookPreChorus)
        p.roles[RolePixel].pixel = PixStatic;

    // heads that rest take power away as well, most of all without other lamps
    if (p.headAnim.type != AnimNone)
    {
        if (rig.lampCount() < 2)
            p.headAnim.depth *= 0.65;
        if (isPeakSection(s.section) && s.planned && s.dropRole == DropFinal && controlManual(CtlDarkness) == false)
            p.headAnim.depth *= 0.70;
        RoleCard &air = p.roles[RoleAir];
        air.intensity = clamp01(air.intensity * (1.0 + 0.5 * p.headAnim.depth));
        air.pulseDepth *= 1.0 - 0.4 * p.headAnim.depth;
        air.alternation = AltUnison;
    }

    // the animation carries the rhythm now: the pulse only underlines it
    if (p.lampAnim.type != AnimNone)
    {
        const double keep = 1.0 - (p.lampAnim.off || p.lampAnim.duotone == false ? 0.45 : 0.15) * p.lampAnim.depth;
        // lamps that rest take power away: the others give it back
        const double boost = 1.0 + 0.5 * (p.lampAnim.duotone ? p.lampAnim.cut : 1.0) * p.lampAnim.depth;
        for (int r : { int(RoleWash), int(RoleBack), int(RolePixel), int(RoleAmbient) })
        {
            RoleCard &c = p.roles[r];
            c.pulseDepth *= keep;
            c.intensity = clamp01(c.intensity * boost);
            c.alternation = AltUnison;
            c.field = FieldNone;
        }
    }
}

void ShowDirector::applyHook(const MusicalState &s, const Rig &rig)
{
    ShowPlan &p = m_plan;
    if (s.hook < 0 || s.hook >= s.song.hooks.size() || p.beatCoupled == false)
        return;
    const HookSpan &hook = s.song.hooks.at(s.hook);
    const int part = partOfLook(p.look);
    if (part < 0 || rig.lampCount() < 3)
        return;
    // a peak starts with everything there is
    if (isPeakSection(s.section) && s.beat - s.sectionStartBeat < 4.0 * s.beatsPerBar - 0.01)
        return;
    if (p.look == LookBuild && (hook.analysed == false || s.sectionProgress > 0.5))
        return;     // the second half of a build belongs to the tension
    // the drums rest: the melody is all there is. In a full groove it takes turns
    double chance = part == PartBreak || part == PartIntro ? 0.85 : (part == PartVerse ? 0.62 : 0.55);
    if (styleOf(s) == StyleDark)
        chance -= 0.20;
    chance += 0.5 * (hook.prominence - 0.65);
    // what never pauses is no highlight
    if (hook.analysed)
    {
        // the analyzer picked these bars because they stand out: show them, long ones with a rest
        const double phrase = 4.0 * s.beatsPerBar;
        const int turn = int((s.beat - hook.start) / phrase), turns = int(std::ceil((hook.end - hook.start) / phrase - 0.25));
        if (turns > 3 && turn % 4 == 3)
            return;
        chance += 0.30;
        // long ones may play in one phrase and leave the next one to the drums
        const quint32 which = turns > 8 ? quint32(turn / 2) : 0u;
        // the best ones are always seen
        bool best = true;
        for (const HookSpan &h : s.song.hooks)
            best = best && h.prominence <= hook.prominence + 0.05;
        if (best == false && hashUnit(hashMix(hashMix(m_seed, 0x484fu), hashMix(quint32(s.hook), which))) > chance)
            return;
    }
    else
    {
        const int slot = slotOf(s, 4, GroupLamps);
        if (slot % 3 == int(m_seed % 3u))
            return;
        if (hashUnit(hashMix(hashMix(m_seed, 0x484fu), hashMix(m_groupKeys[GroupLamps].key, quint32(slot)))) > chance)
            return;
    }
    p.hook.vocals = hook.vocals;
    p.hook.depth = clamp01(lerp(0.55, 0.95, hook.prominence) * (isPeakSection(s.section) == false ? 1.0 : (s.planned && s.dropRole == DropFinal ? 0.40 : 0.85)));
    p.hook.slot = hook.vocals ? int(SlotP3) : (p.palette.acc.isWhite() && whiteAllowed(s) && isPeakSection(s.section) ? int(SlotAcc) : int(SlotP2));
    // one thing at a time
    p.lampAnim = AnimCard();
    for (int r : { int(RoleWash), int(RoleBack) })
    {
        RoleCard &c = p.roles[r];
        c.pulseDepth *= 0.45;
        c.snareBoost *= 0.4;
        c.alternation = AltUnison;
        c.slot = SlotP1;
        c.slot2 = -1;
    }
}

/** Real bulbs: warm, slow and rare. They never follow the beat. */
void ShowDirector::applyBulbs(const MusicalState &s, const Rig &rig)
{
    ShowPlan &p = m_plan;
    p.bulbs = 0.0;
    if (rig.bulbCount() == 0)
        return;
    switch (p.look)
    {
    case LookHouseLights: p.bulbs = 1.0; p.bulbPattern = BulbGlow; return;
    case LookPunt: case LookCelebration: p.bulbs = 0.6; p.bulbPattern = BulbGlow; return;
    case LookSpeech: case LookCake: p.bulbs = 0.35; p.bulbPattern = BulbGlow; return;
    case LookFirstDance: p.bulbs = 0.5; p.bulbPattern = BulbTurns; return;
    case LookIdle: case LookPaused: p.bulbs = 0.2; p.bulbPattern = BulbGlow; return;
    default: break;
    }
    double fit = s.song.bulbs, part = 0.0;
    if (m_settings.genreOverride >= 0)
        fit = profileGenre(m_settings.genreOverride, s.bpm).bulbs;
    if (styleOf(s) == StyleCalm)
        fit = qMax(fit, 0.9);
    const bool club = isClubStyle(styleOf(s));
    switch (p.look)
    {
    case LookIntro: part = 0.75; break;
    case LookOutro: part = 0.85; break;
    case LookVerse: part = club ? 0.45 : 0.70; break;
    case LookBridge: part = 0.80; break;
    case LookBreakdown: case LookVocalFocus: part = 0.90; break;
    case LookSingalong: part = 1.0; break;
    case LookChorus: part = club ? 0.25 : 0.70; break;
    case LookSolo: part = 0.55; break;
    case LookGroove: case LookRetroDisco: part = club ? 0.30 : 0.50; break;
    case LookPreChorus: part = 0.50; break;
    default: break;     // drops and builds belong to the others
    }
    // not in every part: what is always there is no accent
    const quint32 h = hashMix(hashMix(m_seed, 0x424cu), m_groupKeys[GroupLamps].key);
    if (hashUnit(h) > (styleOf(s) == StyleCalm ? 0.75 : 0.15 + 0.42 * fit))
        part = 0.0;
    // hip-hop keeps them for its quieter parts, and only ballads may have them all the time
    if (styleOf(s) == StyleUrban && (p.look == LookChorus || p.look == LookPreChorus))
        part = 0.0;
    if (styleOf(s) != StyleCalm && s.sectionOccurrence % 3 == 2)
        part = 0.0;     // the second verse does without
    p.bulbs = fit * part;
    if (p.bulbs < 0.12)
        p.bulbs = 0.0;
    p.bulbPattern = int((h >> 6) % quint32(BulbPatternCount));
    if (p.look == LookOutro && p.bulbPattern == BulbRise)
        p.bulbPattern = BulbGlow;
}

/** Hits meant for lights this rig does not have go to the next best ones. */
void ShowDirector::routeAccents(const Rig &rig)
{
    const RoleMask there = rig.renderedRoles() | (rig.roles() & roleBit(RoleBlinder));
    for (Accent &a : m_plan.accents)
    {
        if ((a.roles & there) != 0)
            continue;
        const int flash[] = { RolePixel, RoleBack, RoleWash, RoleAir, RoleAmbient };
        const int blinder[] = { RoleWash, RoleBack, RolePixel, RoleAir, RoleAmbient };
        for (int i = 0; i < 5; i++)
        {
            const int r = a.kind == AccBlinder ? blinder[i] : flash[i];
            if ((there & roleBit(r)) == 0)
                continue;
            a.roles = roleBit(r);
            break;
        }
    }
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

bool ShowDirector::strobeAllowed(const MusicalState &s) const
{
    // most songs that are no club music do without, or save it for their biggest moment
    const double style = styleTraits(styleOf(s)).strobe;
    if (style < 0.1 || (style < 0.5 && (isPeakSection(s.section) == false || reserved(s))) || reserved(s))
        return false;
    return m_settings.allowStrobe && control(CtlFlashLimit) >= 1.0 && m_settings.maxStrobeSec > 0.001 && m_safeMode == false && s.annotations.noStrobe == false;
}

bool ShowDirector::whiteAllowed(const MusicalState &s) const
{
    double sum = 0;
    for (const QPair<qint64, double> &w : m_budget.whiteSamples)
    {
        if (s.nowMs - w.first <= 600000)
            sum += w.second;
    }
    if (styleTraits(styleOf(s)).white < 0.4 || reserved(s))
        return false;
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
    if (strobeAllowed(s) == false || g.strobe < 0.15 || m_plan.energyBand < 4)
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

double ShowDirector::riserCap() const
{
    if (controlManual(CtlFlashLimit) || m_safeMode || m_settings.riserFlashLimit || venue().expertAllowed == false)
        return flashCap();
    return 10.0;
}

/** Beats before the drop that a riser effect of \a bars may take, 0 = there is no riser. */
double ShowDirector::riserBeats(const MusicalState &s, int bars) const
{
    if (s.hasClock == false || s.beatsToNextHit <= 0.0)
        return 0.0;
    const bool build = s.section == SecBuild && s.buildEndsInDrop == 1;
    const bool other = (s.section == SecBreakdown || s.section == SecPreChorus) && s.nextHitType == EvDropHit;
    if (build == false && other == false)
        return 0.0;
    // the first half of a build is always left alone
    const int bpb = qMax(1, s.beatsPerBar);
    const double length = s.beat - s.sectionStartBeat + s.beatsToNextHit;
    return qMin(double(bars * bpb), qMax(double(bpb), std::floor(0.5 * length / bpb + 0.01) * bpb));
}

double ShowDirector::finale(const MusicalState &s) const
{
    const int bpb = qMax(1, s.beatsPerBar);
    const double beats = riserBeats(s, 2.0 * bpb * s.beatSec < 3.0 ? 4 : 2);
    if (beats <= 0.0 || s.beatsToNextHit > beats + 0.02)
        return -1.0;
    return clamp01((beats - s.beatsToNextHit) / qMax(1.0, beats - 1.0));
}

/** Lays down every flash between \a start and the drop: on the kicks of the
 *  riser, as fast as they get, and never faster than \a cap per second. */
void ShowDirector::planRiser(const MusicalState &s, double start, double hitBeat, double cap)
{
    m_riserFlashes.clear();
    const double beatSec = qMax(0.1, s.beatSec);
    const int bpb = qMax(1, s.beatsPerBar);
    const double gap = 1.03 / cap / beatSec;    // in beats, a little reserve for the frame rate
    const double end = hitBeat - 1.0;           // the last beat belongs to the darkness

    const TrackAnalysis &a = s.analysis;
    auto inBeats = [&](const QVector<double> &times)
    {
        QVector<double> beats;
        for (double t : times)
        {
            const double b = s.beat + (a.grid.valid ? a.grid.beatAt(t) - a.grid.beatAt(s.positionSec)
                                                    : (t - s.positionSec) / beatSec);
            if (b > start - 0.1 && b < end - 0.1)
                beats << b;
        }
        std::sort(beats.begin(), beats.end());
        return beats;
    };
    auto near = [](const QVector<double> &beats, double b)
    {
        const QVector<double>::const_iterator it = std::lower_bound(beats.constBegin(), beats.constEnd(), b - 0.15);
        return it != beats.constEnd() && *it <= b + 0.15;
    };
    // kicks on every beat; a break right before the drop is part of the song
    auto steady = [&](const QVector<double> &beats)
    {
        int found = 0, all = 0;
        for (double b = end - 1.0; b > start - 0.1; b -= 1.0, all++)
        {
            if (near(beats, b))
                found++;
            else if (found > 0)
                return false;
        }
        return all > 0 && found >= 0.6 * all;
    };
    auto doubled = [&](const QVector<double> &beats)
    {
        int found = 0;
        for (int k = 0; k < bpb; k++)
            found += near(beats, end - 0.5 - k) ? 1 : 0;
        return found >= 0.6 * bpb;
    };

    QVector<double> hits = inBeats(a.kicks);
    if (steady(hits) == false)
        hits = inBeats(a.kicks + a.snares);
    const bool onGrid = steady(hits) == false;
    if (onGrid)
    {
        // no steady kicks: the beat of the song leads
        hits.clear();
        for (double b = hitBeat - std::round(hitBeat - start); b < end - 0.1; b += 1.0)
            hits << b;
    }
    if (hits.isEmpty())
        return;
    // the kicks stay on the beat, but the rest of the drums doubles (or nothing is known)
    if (doubled(hits) == false && (onGrid || doubled(inBeats(a.kicks + a.snares + a.hats + a.percs))))
    {
        for (int k = 0; k < bpb; k++)
        {
            const double b = end - 0.5 - k;
            if (b > start && b < hits.last() + 0.6 && near(hits, b) == false)
                hits << b;
        }
        std::sort(hits.begin(), hits.end());
    }

    // where the kicks get faster than the beat, up to the end
    int first = hits.size() - 1;
    while (first > 0 && hits.at(first) - hits.at(first - 1) < 0.8)
        first--;
    const double last = hits.last();
    const double longest = venue().maxContinuousStrobe / beatSec;
    double fast = hits.at(first);
    if (last - fast > longest)
        fast = hitBeat - std::floor(longest + (hitBeat - last) + 1e-6);

    bool even = m_settings.riserFlashLimit || cap < 10.0;
    if (even)
    {
        // with a limit: all of it, unless the kicks already fit
        bool fits = last - fast >= 1.0;
        for (int i = 1; i < hits.size(); i++)
            if (hits.at(i - 1) >= fast - 0.1 && hits.at(i) - hits.at(i - 1) < gap)
                fits = false;
        even = fits == false;
        if (even)
            fast = hitBeat - qMin(std::floor(longest + 1.0 + 1e-6), std::round(hitBeat - start));
    }

    QVector<double> plan;
    for (double b : hits)
    {
        const double beat = hitBeat - std::round(hitBeat - b);
        const bool onBeat = qAbs(b - beat) < 0.15;
        if (b < fast - 0.1)
        {
            // it begins slowly: with a limit only every other beat in the first bar of four
            const int back = int(std::round(hitBeat - b));
            if (onBeat && (m_settings.riserFlashLimit == false || back <= 3 * bpb || back % 2 == 0))
                plan << b;
        }
        else if (even == false)
            plan << b;
    }
    if (even)
    {
        double step = 1.0;
        for (double candidate : { 0.5, 2.0 / 3.0, 0.75 })
            if (candidate >= gap && candidate < step)
                step = candidate;
        const double most = std::floor(bpb / gap + 1e-6);
        if (step > 0.5 && most > std::floor((bpb - gap) / step + 1e-6) + 1.0)
            step = bpb / most;
        // every bar starts again on its downbeat
        for (int bar = int(std::ceil((hitBeat - fast) / bpb - 1e-6)); bar > 0; bar--)
        {
            const double down = hitBeat - bar * bpb;
            // the rest of a bar that has already begun is divided without a hole
            const double left = down + bpb - fast;
            const double by = fast > down + 0.05 ? left / qMax(1.0, std::floor(left / gap + 1e-6)) : step;
            for (double b = qMax(down, fast); b <= down + bpb - gap + 1e-6; b += by)
                if (b < qMin(end - 0.1, last + 0.6))
                    plan << b;
        }
    }
    for (double b : plan)
    {
        if (m_riserFlashes.isEmpty() || b - m_riserFlashes.last() >= gap - 1e-6)
            m_riserFlashes << b;
    }
}

void ShowDirector::strobeOnKicks(const MusicalState &s)
{
    // four bars, two if they are long
    const double beats = riserBeats(s, 4.0 * qMax(1, s.beatsPerBar) * s.beatSec <= 8.5 ? 4 : 2);
    if (beats <= 0.0 || s.beatsToNextHit > beats + 0.02 || strobeAllowed(s) == false
            || s.nowMs < m_budget.strobePauseUntilMs)
        return;
    double conf = 0;
    const int genre = effectiveGenre(m_settings, s, m_moment, &conf);
    if (blendedGenreProfile(genre, conf, s.metal).strobe < 0.15)
        return;

    const double cap = riserCap();
    const double hitBeat = s.beat + s.beatsToNextHit;
    if (qAbs(hitBeat - m_riserHitBeat) > 0.5 || qAbs(cap - m_riserPlanCap) > 0.01)
    {
        m_riserHitBeat = hitBeat;
        m_riserPlanCap = cap;
        planRiser(s, hitBeat - beats, hitBeat, cap);
    }
    bool now = false;
    while (m_riserFlashes.isEmpty() == false && m_riserFlashes.first() <= s.beat)
        now = s.beat - m_riserFlashes.takeFirst() < 0.15;
    if (now == false || s.beatsToNextHit < 1.0)
        return;

    // it grows: first the strobes alone, then the back lights and bars join in
    const double in = clamp01((beats - s.beatsToNextHit) / qMax(1.0, beats - 1.0));
    RoleMask roles = roleBit(RoleStrobe);
    if (in >= 0.5)
        roles |= roleBit(RoleBack) | roleBit(RolePixel);
    const double beatSec = qMax(0.1, s.beatSec);
    Accent a = makeAccent(AccStrobe, roles, s, lerp(0.8, 1.0, in), EnvSnap, qMin(0.07, 0.5 / cap) / beatSec);
    a.useColor = true;
    a.color = LightColor::white(6500);
    a.name = QStringLiteral("RISER_KICK");
    m_plan.accents << a;
    // the safety limiter looks one second back: the drop must not pay for the riser
    if (cap > flashCap())
        m_riserCapUntilMs = s.nowMs + 1000;
}

bool ShowDirector::canFog(const MusicalState &s) const
{
    const VenueProfile v = venue();
    if (m_settings.atmosphereAvailable == false || m_safeMode || s.annotations.noFog)
        return false;
    if (m_settings.allowFog == false || (v.fogBursts == false && m_settings.fogEnabled == false))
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
    // a drop that holds back explodes in colour, without white and blinders
    if (reserved(s) == false)
        cand << 0;
    cand << 1 << 2;
    strength *= s.dropRole == DropFake ? 0.75 : (reserved(s) ? 0.9 : 1.0);
    const bool dOk = p.energyBand >= 5 && m_budget.dropsSinceD >= 2 && strobeAllowed(s)
            && v.blinders && rig.hasRole(RoleStrobe);
    if (dOk)
        cand << 3;
    if (m_trackVariants.isEmpty() == false && cand.size() > 1)
        cand.removeAll(m_trackVariants.last());
    if (m_trackVariants.isEmpty() && m_recentVariants.isEmpty() == false && cand.size() > 1)
        cand.removeAll(m_recentVariants.first());
    int variant = cand.at(int(hashMix(m_seed, quint32(7 + m_dropCount)) % quint32(cand.size())));
    if (p.escalation >= 3)
        variant = dOk ? 3 : (cand.contains(0) ? 0 : variant);
    if (hasPattern(s))
    {
        // the same drop explodes the same way
        PatternMemory &memory = m_patternMemory[hashString(s.patterns[PatOverall].id)];
        if (memory.dropVariant >= 0 && (memory.dropVariant < 3 || dOk) && cand.contains(memory.dropVariant))
            variant = memory.dropVariant;
        memory.dropVariant = variant;
    }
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
        fireBlinder(s, reserved(s) ? 0.55 : 0.8, false);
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
                if ((p.escalation >= 2 || s.barInPhrase % 4 == 0) && (s.beatInBar == 2 || s.beatInBar == 4))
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
            if (finale(s) < 0.0 && accentSlot(s, 3))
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
            && finale(s) < 0.0 && accentSlot(s, 3))
    {
        Accent a = makeAccent(AccChase, roleBit(RoleBack) | roleBit(RolePixel), s, 0.8, EnvSnap,
                              qMax(1.0, s.barsToBoundary * s.beatsPerBar));
        a.name = QStringLiteral("FILL");
        p.accents << a;
    }

    strobeOnKicks(s);

    // phrase start accent at E3+ (13.2)
    if (s.isPhraseStart && band >= 3 && hitFired == false && finale(s) < 0.0 && p.look != LookBuild && m_lastPhraseAccentBar != s.barIndex
            && p.look != LookPredropSuck && p.look != LookCutBlack && accentSlot(s, 4))
    {
        m_lastPhraseAccentBar = s.barIndex;
        Accent a = makeAccent(AccFlash, roleBit((s.phraseIndex % 2) ? RolePixel : RoleAir), s, 0.3,
                              EnvPunch, 1.0);
        a.name = QStringLiteral("PHRASE");
        p.accents << a;
        // blinder hits on drop drive phrase starts / groove 32-bar starts
        if (p.look == LookDrop && reserved(s) == false)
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
    if (p.look == LookDrop && band >= 4 && s.isDownbeat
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
        const double minBeats = (1.0 / qMax(0.5, flashCap())) / s.beatSec;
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
    p.flashCapHz = s.nowMs < m_riserCapUntilMs ? qMax(flashCap(), riserCap()) : flashCap();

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
        else if (s.nowMs >= m_strobeLockUntilMs && p.flashCapHz >= 1.0)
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
    if (hasFogger && hasHazer == false && atmos && heated && m_settings.allowFog && (v.fogBursts || m_settings.fogEnabled))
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
    const bool beams = m_settings.atmosphereAvailable && (hasHazer || (hasFogger && m_settings.allowFog && (v.fogBursts || m_settings.fogEnabled)));
    p.move.surface = beams == false;
    if (p.move.surface)
    {
        // the paths may go on: without haze they draw on the walls, the ceiling and the crowd
        if (p.move.preset == PosSky) p.move.preset = PosCeiling;
        if (p.move.preset == PosCrowdCenter || p.move.preset == PosAudienceSweep) p.move.preset = PosFloor;
        if (p.move.formation == FormParallel) p.move.formation = FormSharedShape;
        for (int i = 0; i < p.move.steps.size(); i++)
        {
            if (p.move.steps[i] == PosSky) p.move.steps[i] = PosCeiling;
            if (p.move.steps[i] == PosCrowdCenter) p.move.steps[i] = PosFloor;
        }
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
    p.djMoment = DjNone;
    p.lookChanged = false;
    p.paletteChanged = false;
    if (m_engineStartMs < 0)
        m_engineStartMs = s.nowMs;
    if (m_momentSinceMs < 0)
    {
        m_momentSinceMs = s.nowMs;
        m_momentStartBeat = s.beat;
    }

    // nothing plays: keep the colours of the last song for the fade-out
    if (s.transport == TransportStopped && s.trackId.isEmpty())
        m_deferredDrop = false;
    else if (s.trackId != m_trackId || s.trackChanged)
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
    double genreConfidence = 0;
    const int genre = effectiveGenre(m_settings, s, m_moment, &genreConfidence);
    updateControls(s, genre, genreConfidence);
    if (controlManual(CtlEnergy))
    {
        const double e = showEnergy();
        p.energyBand = e < 0.10 ? 0 : (e < 0.30 ? 1 : (e < 0.50 ? 2 : (e < 0.70 ? 3 : (e < 0.85 ? 4 : 5))));
    }
    if (m_moment == MomentSlowSong || m_moment == MomentFirstDance)
        p.energyBand = qMin(p.energyBand, 2);
    p.style = styleOf(s);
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
    // what the song really does counts more than how often a part came before
    if (isPeakSection(s.section) && s.planned && s.song.powers.isEmpty() == false && m_moment != MomentLastSong)
        esc = s.dropRole == DropFinal ? (s.song.powers.size() > 1 ? 3 : 2) : (s.power >= 0.86 ? 2 : 1);
    if (reserved(s))
        p.energyBand = qMin(p.energyBand, s.dropRole == DropFake ? 3 : 4);
    if (s.section != m_prevSectionForEsc && s.sectionChanged)
        m_prevSectionForEsc = s.section;
    p.escalation = esc;

    // palette with key-change shift and rainbow step
    const bool frozen = (m_holdLook || m_auto == false) && m_heldLook >= 0;
    const int scheme = m_schemeSection;
    if (frozen == false && m_colorLock == false && s.section != SecSilence)
        m_schemeSection = s.section;
    p.palette = m_schemes.size() == SecCount ? m_schemes.at(qBound(0, m_schemeSection, int(SecUnknown)))
                                             : (m_trackPalette.isValid() ? m_trackPalette : paletteById("SUNSET"));
    if (m_hueShift != 0 && p.palette.p1.isWhite() == false)
    {
        p.palette.p1.hue = wrapHue(p.palette.p1.hue + m_hueShift);
        p.palette.p2.hue = wrapHue(p.palette.p2.hue + m_hueShift);
        p.palette.p3.hue = wrapHue(p.palette.p3.hue + m_hueShift);
    }
    p.rainbowStep = qMax(0, s.phraseIndex);
    if (frozen == false)
        applyColourVariance(s);

    updatePatterns(s);
    updateVariationCounters(s);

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
    // new colours without a new look fade in; peaks start with them at once
    if (scheme != m_schemeSection && p.lookChanged == false && isPeakSection(s.section) == false
            && m_schemes.size() == SecCount && (m_schemes.at(scheme).p1.hue != m_schemes.at(m_schemeSection).p1.hue
                                                || m_schemes.at(scheme).p2.hue != m_schemes.at(m_schemeSection).p2.hue))
        p.paletteChanged = true;

    if (frozen)
    {
        p.pixelBlend = 1.0;
        for (int r = 0; r < RoleCount; r++)
            p.roles[r] = m_heldRoles[r];
        p.move = m_heldMove;
    }
    else
    {
        buildCard(look, s, rig);
        p.lampAnim = p.headAnim = p.pixelAnim = AnimCard();
        p.pixelShow = p.pixelFrom = p.panelShow = p.panelFrom = PixelCard();
        p.pixelBlend = p.panelBlend = 1.0;
        p.hook = HookCard();
        applyGenreVenue(s);
        bool contrast = false;
        if (look != LookIdle && look != LookStopped && look != LookPaused && look != LookPunt && look != LookSpeech && look != LookFirstDance
                && look != LookCake && look != LookCountdown && look != LookHouseLights)
        {
            applyBandLimits(s);
            applyPulse();
            contrast = true;
        }
        if (look != LookStopped && look != LookPaused)
        {
            applyVariation(s);
            applyDynamics(s);
            applySpatial(s, rig);
            applyDjFx(s);
            adaptToRig(rig);
            if (p.move.freeze == false)
                applyStagePaths(s, rig);
            applyAnimations(s, rig);
            applyHook(s, rig);
            applyPixelShow(s, rig);
            applyPanelShow(s, rig);
        }
        if (contrast)
            applyContrast(s);   // last: the energy is the ceiling of everything before
        applyRests(s, rig);
        if (look != LookStopped && look != LookPaused && m_djButton == false)
        {
            double progress = 0.0;
            const int moment = chooseDjMoment(s, rig, &progress);
            applyDjMoment(moment, progress, s, rig);
        }
        applyBulbs(s, rig);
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
    // (slow heads would not get there in time: they go on with their picture)
    if (s.beat < m_hitMoveUntilBeat && frozen == false && look != LookStopped && look != LookPaused
            && (p.move.path == PathNone || m_settings.headSpeed >= 150.0))
    {
        p.move.path = PathNone;
        p.move.preset = m_hitMovePreset;
        p.move.formation = m_hitMovePreset == PosFanOut ? FormFan : p.move.formation;
        p.move.shape = ShapeStatic;
        p.move.prism = true;
    }

    if (m_djButton && look != LookStopped && look != LookPaused && rig.layoutLevel() >= LayoutL2)
        applyDjMoment(DjButton, 1.0, s, rig);

    if (look != LookStopped && look != LookPaused)
        handleEvents(s, rig);
    handleOverrides(s, rig);
    routeAccents(rig);
    handleAtmosphere(s, rig);
    if (m_houseLights == false)
        applyGobos(s, rig);

    p.headSpeed = m_settings.headSpeed;
    p.headTest = m_headTest;
    p.focusTest = m_focusTest;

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
    o.insert("style", lightStyleName(m_plan.style));
    o.insert("power", s.power);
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
    o.insert("djMoment", djMomentName(m_plan.djMoment));
    QJsonObject controls;
    for (int c = 0; c < CtlCount; c++)
    {
        QJsonObject v;
        v.insert("value", control(c));
        v.insert("auto", controlAuto(c));
        v.insert("max", controlMax(c));
        v.insert("manual", controlManual(c));
        controls.insert(liveControlName(c), v);
    }
    o.insert("controls", controls);
    if (hasPattern(s))
        o.insert("pattern", s.patterns[PatOverall].id);
    o.insert("venue", venueName(m_settings.venue));
    return o;
}

} // namespace MusicMode
