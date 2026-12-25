/*
  Q Light Controller Plus
  mmvisualdirector.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmvisualdirector.h"
#include "mmvisualcatalog.h"

#include <algorithm>
#include <cmath>

namespace MusicMode
{

static const VisualCatalog &catalog() { return VisualCatalog::instance(); }

/** Short interruptions: the world behind them stays. */
static bool interrupts(int look)
{
    return look == LookPredropSuck || look == LookCutBlack || look == LookStrobeStorm || look == LookPaused
            || look == LookStopped || look == LookHouseLights || look == LookPunt || look == LookLightning;
}

int VisualDirector::worldOfLook(int look)
{
    switch (look)
    {
    case LookIdle:
    case LookStopped:
    case LookHouseLights:
    case LookPunt:
    case LookSpeech:
        return WorldIdle;
    case LookBuild:
    case LookPredropSuck:
        return WorldBuild;
    case LookDrop:
    case LookChorus:
    case LookCelebration:
    case LookStrobeStorm:
    case LookSingalong:
        return WorldPeak;
    case LookGroove:
    case LookSolo:
    case LookTechnoTunnel:
    case LookRetroDisco:
        return WorldGroove;
    case LookBreakdown:
    case LookBridge:
    case LookFirstDance:
    case LookLightning:
        return WorldBreak;
    default:
        return WorldMain;
    }
}

/*****************************************************************************
 * VisualDirector
 *****************************************************************************/

VisualDirector::VisualDirector()
    : m_blackout(false), m_cameraHold(false), m_safeMode(false), m_follow(-1), m_master(-1.0), m_sceneLock(-1)
{
    reset();
}

/** Like the controls of the lights: a bare trigger means "on". */
static bool switchedOn(const QJsonValue &v)
{
    if (v.isBool())
        return v.toBool();
    if (v.isDouble())
        return v.toDouble() != 0.0;
    if (v.isString())
        return QStringList{ "true", "on", "1", "yes" }.contains(v.toString().trimmed().toLower());
    return v.isNull() || v.isUndefined();
}

bool VisualDirector::applyControl(const QString &name, const QJsonValue &value)
{
    const QString action = name.trimmed().toLower();
    if (action == "screens_blackout")
        m_blackout = switchedOn(value);
    else if (action == "follow_light_blackout")
        m_follow = switchedOn(value) ? 1 : 0;
    else if (action == "visual_safe_mode")
        m_safeMode = switchedOn(value);
    else if (action == "camera_hold")
        m_cameraHold = switchedOn(value);
    else if (action == "visual_master")
        m_master = value.isDouble() ? clamp01(value.toDouble()) : m_master;
    else if (action == "scene_lock")
    {
        const int family = sceneFamilyFromName(value.toString());
        if (family < 0 && value.toString().isEmpty() == false && value.toString().toUpper() != "NONE")
            return true;        // a world nobody knows changes nothing
        if (family >= 0 && m_settings.textInfo == 0 && (wordScenes() & sceneBit(family)) && (family != SceneLogo || m_settings.logo == false))
            return true;        // nor does one that has nothing to show
        m_newWorld = m_newWorld || family != m_sceneLock;
        m_sceneLock = family;
    }
    else if (action == "next_variation")
        m_forcedVariations++;
    else if (action == "auto")
    {
        if (switchedOn(value))
        {
            m_newWorld = m_newWorld || m_sceneLock >= 0;
            m_sceneLock = -1;
            m_cameraHold = false;
        }
    }
    else
        return false;
    return true;
}

void VisualDirector::dropAdjustments()
{
    m_follow = -1;
    m_master = -1.0;
}

void VisualDirector::reset()
{
    m_hasPending = false;
    m_plan = VisualPlan();
    m_clock.reset();
    m_trackId.clear();
    m_seed = 0x9e3779b9u;
    m_group = -1;
    m_look = -1;
    m_steady = LookIdle;
    m_voiceSinceBeat = -1e9;
    m_output = -1;
    m_pattern.clear();
    m_occurrence = 0;
    m_worlds.clear();
    m_recentPeaks.clear();
    m_peaks.clear();
    m_recentScenes.clear();
    m_songScenes.clear();
    m_part = -1;
    m_vlook = VLookNone;
    m_partBar = m_lastAngleBar = m_variations = 0;
    m_shortOver = m_whiteUsed = m_dollyZoomUsed = m_invertUsed = false;
    m_lastGlitchBar = m_lastFlashCutBar = m_lastShakeBar = -1000;
    m_liftUntilBeat = m_doubleUntilBeat = m_openedBeat = -1e9;
    m_nextKey.clear();
    m_blendFrom = -1.0;
    m_blendWipe = false;
    m_hookBar = -1;
    m_hooksUsed = 0;
    m_curvesOf.clear();
    std::fill(m_curveMax, m_curveMax + 9, 0.0);
    m_waveMax = QVector<float>{ 1.0f, 1.0f, 1.0f };
    m_announcedBeat = -1e9;
    m_announcedFlash = false;
    m_lastHitBeat = -1e9;
    m_lastVariationBar = 0;
    m_forcedVariations = 0;
    m_newWorld = false;
    m_room = 0.0;
}

void VisualDirector::setSettings(const VisualSettings &settings)
{
    m_pending = settings;
    m_hasPending = true;
    // facts about the outputs are no matter of taste
    m_settings.screenLatencyMs = settings.screenLatencyMs;
}

bool VisualDirector::isRed(const LightColor &c)
{
    return c.isWhite() == false && c.sat > 0.7 && (c.hue <= 20.0 || c.hue >= 340.0);
}

void VisualDirector::onTrack(const VisualSnapshot &v)
{
    // the last three songs count (LC 14.4)
    m_recentPeaks = (m_peaks + m_recentPeaks).mid(0, 3);
    m_recentScenes = (m_songScenes + m_recentScenes).mid(0, 9);
    m_peaks.clear();
    m_songScenes.clear();
    m_trackId = v.state.trackId;
    // the same song looks the same every time, unless variety is wanted
    m_seed = hashMix(hashString(m_trackId.isEmpty() ? QStringLiteral("live") : m_trackId), 0x76697375u);
    if (v.state.tier < T2 || v.variety)
        m_seed = hashMix(m_seed, quint32(v.nowMs() & 0xffffffff));
    m_worlds.clear();
    m_group = -1;
    m_part = -1;
    m_announcedBeat = m_lastHitBeat = -1e9;
    m_liftUntilBeat = m_doubleUntilBeat = m_openedBeat = -1e9;
    m_dollyZoomUsed = m_invertUsed = m_solarizeUsed = m_lampsFlash = false;
    m_zoomSection = m_fillBeat = m_stopBeat = m_moshUntilBeat = m_lowPassBeat = -1e9;
    m_dive = false;
    m_lastGlitchBar = m_lastFlashCutBar = m_lastShakeBar = -1000;
    m_nextKey.clear();
}

/** The lamps take a break for a few sung words; the picture only follows when
 *  that lasts, or it would flip all the time. */
int VisualDirector::steadyLook(const VisualSnapshot &v)
{
    const int look = v.plan.look;
    if (look != LookSingalong && look != LookVocalFocus)
    {
        m_voiceSinceBeat = -1e9;
        return look;
    }
    if (m_voiceSinceBeat < -1e8 || v.state.beat < m_voiceSinceBeat)
        m_voiceSinceBeat = v.state.beat;
    return v.state.beat - m_voiceSinceBeat >= 2 * qMax(1, v.state.beatsPerBar) ? look : lookForSection(v.state.section);
}

/** What the audience surfaces show at all (15, 22, 25.3). */
int VisualDirector::chooseOutput(const VisualSnapshot &v) const
{
    if (v.output == false || v.plan.focusTest.on || v.plan.headTest || m_blackout)
        return OutBlack;
    if (v.show == false)
        return m_settings.idleWithoutShow ? OutIdle : OutBlack;
    if (v.plan.houseLights)
        return OutIdle;
    if (v.plan.blackout && followsBlackout())
        return OutBlack;
    if (v.plan.punt)
        return OutPunt;
    switch (v.plan.look)
    {
    case LookPunt: return OutPunt;
    case LookIdle: return OutIdle;
    case LookHouseLights: return OutIdle;
    case LookStopped: return m_settings.stoppedIdleCard ? OutIdle : OutBlack;
    case LookPredropSuck:
    case LookCutBlack: return OutBlack;
    default: return OutShow;
    }
}

int VisualDirector::chooseCoupling(const VisualSnapshot &v) const
{
    // one of the two rests while the other one has its moment
    if (v.djSpot || v.strobeHeld || v.blinderHeld)
        return CoupleCounterpoint;
    switch (m_steady)
    {
    case LookStrobeStorm:
    case LookLightning:
    case LookSpeech:
        return CoupleCounterpoint;
    case LookCountdown:
    case LookEntrance:
    case LookSingalong:
    case LookVocalFocus:
        return CoupleSpotlight;
    case LookVerse:
    case LookGroove:
    case LookSolo:
    case LookTechnoTunnel:
    case LookRetroDisco:
        return CoupleComplement;
    case LookDrop:
        // the hit together, then each with its own rhythm
        return v.state.beat - m_lastHitBeat < 2.0 ? CoupleUnison : CoupleComplement;
    default:
        return v.plan.djMoment == DjCrown || v.plan.djMoment == DjButton ? CoupleComplement : CoupleUnison;
    }
}

/*****************************************************************************
 * What is known, and what fits (catalog 1 and 2)
 *****************************************************************************/

int VisualDirector::partOf(const VisualSnapshot &v, int look)
{
    switch (look)
    {
    case LookIdle: case LookStopped: case LookHouseLights: case LookPunt: case LookSpeech: return CPartSilence;
    case LookIntro: return CPartIntro;
    case LookVerse: case LookVocalFocus: return v.state.section == SecUnknown ? CPartUnknown : CPartVerse;
    case LookPreChorus: return CPartPreChorus;
    case LookBuild: return v.state.section == SecBuild && v.state.buildPhase >= 2 ? CPartBuildB : CPartBuildA;
    case LookPredropSuck: return CPartBuildC;
    case LookDrop: case LookCelebration: case LookStrobeStorm: return CPartDrop;
    case LookChorus: case LookSingalong: return CPartChorus;
    case LookGroove: case LookTechnoTunnel: case LookRetroDisco: return CPartGroove;
    case LookBreakdown: case LookFirstDance: case LookLightning: return CPartBreakdown;
    case LookBridge: return CPartBridge;
    case LookSolo: return CPartSolo;
    case LookOutro: return CPartOutro;
    default: return CPartUnknown;
    }
}

/** Energy a part usually has. */
static int partBand(int part)
{
    static const int bands[CatalogPartCount] = { 0, 1, 2, 3, 3, 4, 1, 4, 4, 3, 1, 2, 3, 1, 2 };
    return bands[qBound(0, part, int(CatalogPartCount) - 1)];
}

quint64 VisualDirector::known(const VisualSnapshot &v) const
{
    const MusicalState &s = v.state;
    const TrackAnalysis &a = s.analysis;
    InfoMask k = infoBit(InfoNRG) | infoBit(InfoPAL) | infoBit(InfoARC) | infoBit(InfoVEN) | InfoMask(m_settings.textInfo);
    auto add = [&k](int code, bool on) { if (on) k |= infoBit(code); };
    add(InfoCLK, s.hasClock && s.clockConfidence >= 0.5);
    add(InfoPHR, s.hasClock && s.clockConfidence >= 0.5);
    // the curves of an analysis say the same as listening does
    add(InfoBND, v.live.valid || a.low.isEmpty() == false);
    add(InfoONS, v.live.valid || a.kicks.isEmpty() == false);
    add(InfoSEC, s.planned || (s.section != SecUnknown && s.sectionConfidence >= 0.5));
    add(InfoEVT, s.planned || v.live.valid);
    add(InfoWAV, a.beatEnergy.isEmpty() == false || a.energy.isEmpty() == false);
    add(InfoCUE, a.cues.isEmpty() == false);
    add(InfoKEY, s.key.isEmpty() == false || s.mode >= 0);
    add(InfoSTM, a.hasStems());
    add(InfoSON, a.kicks.isEmpty() == false);
    add(InfoHKS, s.song.hooks.isEmpty() == false);
    add(InfoPAT, a.hasPatterns());
    add(InfoROL, s.planned && s.song.powers.isEmpty() == false);
    add(InfoCHR, s.tier >= T3);
    add(InfoVOC, v.live.valid || a.vocals.isEmpty() == false);
    add(InfoGEN, v.genre > GenreUniversal && v.genreConfidence >= 0.3);
    add(InfoMET, s.track.title.isEmpty() == false);
    add(InfoANN, s.annotations.hasAny);
    add(InfoMIX, s.decks.isEmpty() == false);
    add(InfoDFX, s.decks.isEmpty() == false);
    add(InfoXFD, s.transitionState != TransNone);
    add(InfoLFB, v.lightsOn && v.lights > 0);
    add(InfoPIX, v.lightsOn && v.lights > 0);
    add(InfoPOS, m_settings.surfacesPlaced);
    add(InfoATM, v.haze);
    add(InfoART, m_settings.cover);
    // what the operator says about the evening is information as well
    add(InfoOPS, m_settings.logo || m_settings.event != VisualSettings::EventNone || v.plan.moment != MomentNone);
    return k;
}

ChoiceContext VisualDirector::context(const VisualSnapshot &v, int part, int band) const
{
    ChoiceContext c;
    c.part = part;
    c.band = band;
    c.known = known(v);
    c.genre = visualGenreFor(v.genre, v.genreConfidence, v.plan.style);
    c.arousal = v.state.arousal;
    c.valence = v.state.valence;
    c.warmth = v.state.song.valid ? v.state.song.warmth : v.state.valence;
    c.aggressiveness = v.state.aggressiveness;
    c.year = v.state.track.year;
    c.safe = m_plan.safeMode;
    c.venue = v.venue;
    c.coupling = m_plan.coupling;
    c.allowed = m_settings.families;
    if (m_settings.textInfo == 0)
        c.allowed &= ~(wordScenes() & ~(m_settings.logo ? sceneBit(SceneLogo) : SceneMask(0)));
    c.seed = m_seed;
    return c;
}

/** Words of the player's tags and comment (3). */
static bool tagged(const TrackInfo &track, const QStringList &words)
{
    const QString text = (track.tags.join(' ') + ' ' + track.comment + ' ' + track.genre).toLower();
    for (const QString &word : words)
        if (text.contains(word))
            return true;
    return false;
}

/*****************************************************************************
 * Looks (catalog 14)
 *****************************************************************************/

int VisualDirector::chooseLook(const VisualSnapshot &v, int part) const
{
    const MusicalState &s = v.state;
    const ChoiceContext c = context(v, part, m_plan.energyBand);
    auto may = [&c](int look) { return catalog().fits(CatLook, look, c); };
    const bool warmGenre = c.genre == GenrePop || c.genre == GenreParty || c.genre == GenreRock || c.genre == GenreRnbSoul || c.genre == GenreHipHop;

    // what the lights do has a partner here
    switch (m_steady)
    {
    case LookTechnoTunnel: return VLookTechnoTunnel;
    case LookStrobeStorm: return VLookStrobeStorm;
    case LookCelebration: case LookCountdown: return m_settings.event == VisualSettings::EventNewYear ? VLookNewYear : VLookCelebration;
    case LookCake: return m_settings.event == VisualSettings::EventBirthday ? VLookBirthday : VLookCelebration;
    case LookSingalong: return VLookSingalong;
    case LookVocalFocus: return VLookVocalFocus;
    case LookPunt: return VLookPunt;
    case LookIdle: return m_settings.night == VisualSettings::NightClosing ? VLookClosing : VLookIdleCard;
    case LookLightning: return VLookLightning;
    case LookRetroDisco: return VLookRetroDisco;
    case LookHouseLights: return VLookHouseLights;
    case LookCutBlack: return VLookCutBlack;
    case LookStopped: return VLookStopped;
    case LookPaused: return VLookPaused;
    case LookFirstDance: return VLookSlowDance;
    default: break;
    }
    if (isPeakSection(s.section) && s.planned && s.dropRole == DropFake)
        return VLookTease;
    if (v.plan.djMoment == DjGather)
        return VLookGather;
    if (v.plan.djMoment == DjCrown || v.plan.djMoment == DjButton)
        return VLookCrown;
    if (s.beat < m_doubleUntilBeat && may(VLookDoubleDrop))
        return VLookDoubleDrop;
    if (s.beat < m_liftUntilBeat && may(VLookKeyChange))
        return VLookKeyChange;
    if (part == CPartSolo && may(VLookSoloSpot))
        return c.genre == GenreRock && may(VLookRockStage) && hashUnit(m_seed ^ 0x50u) < 0.5 ? VLookRockStage : VLookSoloSpot;

    // what the operator says about the evening
    if (m_settings.karaoke && may(VLookKaraoke))
        return VLookKaraoke;
    if (v.plan.moment == MomentLastSong && s.arousal < 0.5 && may(VLookSunrise))
        return VLookSunrise;
    if (c.genre == GenreBallad || v.plan.moment == MomentSlowSong || (v.venue == VenueEvent && s.hasClock && s.feelBpm > 1.0 && s.feelBpm < 80.0))
    {
        if (may(VLookSlowDance))
            return VLookSlowDance;
    }
    if (m_settings.event == VisualSettings::EventWedding && m_plan.energyBand <= 2)
        return VLookWedding;
    if (m_settings.night == VisualSettings::NightAfterhours && (c.genre == GenreTechno || c.genre == GenreHouse) && may(VLookAfterhours))
        return VLookAfterhours;
    if (tagged(s.track, { "afterhour", "after hour" }) && may(VLookAfterhours))
        return VLookAfterhours;
    if ((m_settings.night == VisualSettings::NightWarmup || tagged(s.track, { "warm up", "warmup", "warm-up" })) && may(VLookWarmup))
        return VLookWarmup;
    if ((v.venue == VenueHome || v.venue == VenueEvent) && tagged(s.track, { "lounge", "chill", "dinner" }) && may(VLookLounge))
        return VLookLounge;

    // what the music is
    if (part == CPartVerse && c.genre == GenreHipHop && s.vocalPresence > 0.4 && may(VLookRapVerse))
        return VLookRapVerse;
    if (c.genre == GenreBass && s.bassEnvelope > 0.4 && may(VLookBassWobble))
        return VLookBassWobble;
    if (c.genre == GenreHard && may(VLookHardKick))
        return VLookHardKick;
    if ((c.genre == GenreTrance || c.genre == GenreTechno || c.genre == GenreOrchestral) && may(VLookCathedral) && hashUnit(m_seed ^ 0xca7u) < 0.6)
        return VLookCathedral;
    if (part == CPartChorus && c.genre == GenreRock && may(VLookRockStage) && hashUnit(m_seed ^ 0x51u) < 0.6)
        return VLookRockStage;
    const int year = c.year;
    if (warmGenre || c.genre == GenreHouse || c.genre == GenreTechno)
    {
        const bool acid = tagged(s.track, { "acid", "303" }) || (year >= 1987 && year <= 1999);
        if (acid && (c.genre == GenreHouse || c.genre == GenreTechno || c.genre == GenreParty) && part == CPartGroove && may(VLookAcidLines))
            return VLookAcidLines;
    }
    if (warmGenre && year > 0)
    {
        if (year <= 1979 && c.genre != GenreHipHop && may(VLookVintageFilm))
            return VLookVintageFilm;
        if (year >= 1980 && year <= 1989 && (c.genre == GenrePop || c.genre == GenreParty || c.genre == GenreRock) && may(VLookEighties))
            return VLookEighties;
        if (year >= 2000 && year <= 2009 && c.genre != GenreRock && may(VLookY2k))
            return VLookY2k;
    }
    if (c.genre == GenreLatinAfro && may(VLookLatinSway))
        return VLookLatinSway;
    if (m_settings.event == VisualSettings::EventBirthday && isPeakSection(s.section))
        return VLookBirthday;
    if ((m_settings.night == VisualSettings::NightPeak || tagged(s.track, { "peak time", "peaktime", "peak-time" })) && may(VLookPeakTime))
        return VLookPeakTime;
    return VLookNone;
}

/*****************************************************************************
 * The world of a part (7.1, 12.3, catalog 4, 9, 10, 11)
 *****************************************************************************/

/** Big things that only show for a short time (7.1, 14.2). */
static bool isShort(int family)
{
    return family == SceneSpectrum || family == SceneFireworks;
}

int VisualDirector::chooseScene(const VisualSnapshot &v, int part, int look, int band, quint32 seed) const
{
    ChoiceContext c = context(v, part, band);
    c.seed = seed;
    c.recent = m_recentScenes;
    // words need words: a title alone is for the beginning and the end
    const bool words = m_settings.textInfo & (infoBit(InfoLYR) | infoBit(InfoOPS));
    if (words == false && part != CPartIntro && part != CPartOutro && part != CPartSilence)
        c.allowed &= ~sceneBit(SceneTypo);
    if (m_shortOver)
        c.allowed &= ~(sceneBit(SceneSpectrum) | sceneBit(SceneFireworks));
    // notes that fly by need notes
    if (melodyAhead(v.state, 32.0) == false)
        c.allowed &= ~sceneBit(ScenePianoRoll);
    // a logo is a greeting, not the picture of a drop
    if (part != CPartIntro && part != CPartOutro && part != CPartSilence)
        c.allowed &= ~sceneBit(SceneLogo);
    if (part == CPartDrop || part == CPartChorus)
    {
        // no two songs in a row with the same big world, no two peaks of a song either
        for (int used : m_recentPeaks + m_peaks)
            if (c.recent.contains(used) == false)
                c.recent.prepend(used);
    }
    // the logo of the operator greets and says good-bye (13.4), not in every song
    if (m_settings.logo && (c.allowed & sceneBit(SceneLogo)) && c.recent.contains(SceneLogo) == false && hashUnit(seed ^ 0x1060u) < 0.4)
        return SceneLogo;
    if (look >= 0)
    {
        c.anyPart = true;
        // an era colours the whole song, but its picture belongs to the big parts: a song is more than one world
        const bool era = look == VLookEighties || look == VLookVintageFilm || look == VLookY2k || look == VLookAcidLines;
        const bool big = part == CPartChorus || part == CPartDrop;
        const int own = era && big == false && hashUnit(seed ^ 0xe7au) > 0.35 ? -1
                      : catalog().choose(CatScene, c, catalog().recipe(look).scenes.isEmpty() ? QVector<int>{ -1 } : catalog().recipe(look).scenes);
        if (own >= 0)
            return own;
        c.anyPart = false;
    }
    // the literal picture of the sound is a short extra, never the rule (7.1)
    const bool retro = c.genre == GenreParty || tagged(v.state.track, { "retro", "80s", "synth" });
    if (retro && (part == CPartGroove || part == CPartChorus) && hashUnit(seed ^ 0x5bec7u) < 0.15 && catalog().fits(CatScene, SceneSpectrum, c))
        return SceneSpectrum;
    int family = catalog().choose(CatScene, c);
    if (family < 0)
    {
        // the user allows little: anything that suits the energy
        c.anyPart = true;
        family = catalog().choose(CatScene, c);
    }
    return family >= 0 ? family : int(SceneVoid);
}

/** Which of its faces a world shows: what the music says comes before the seed. */
static int chooseVariant(int family, const ChoiceContext &c, int look, quint32 seed)
{
    const int variants = qMax(1, catalog().option(CatScene, family).variants);
    const int free = int((seed >> 8) % quint32(variants));
    switch (family)
    {
    case SceneHorizon: return look == VLookSunrise ? 0 : (c.valence >= 0.55 ? 0 : 1 + int(seed % 2));
    case SceneBokeh: return look == VLookSlowDance || look == VLookWedding || c.genre == GenreBallad ? 0 : free;
    case SceneLiquid: return look == VLookY2k ? 0 : (look == VLookBassWobble ? 1 : free);
    case SceneParticles: return look == VLookCelebration || look == VLookBirthday || look == VLookNewYear || c.genre == GenreParty ? 2 : free;
    case SceneFluid: return c.genre == GenreRock ? 1 : free;
    case SceneRain: return c.genre == GenreHipHop ? 2 : free;
    case SceneTunnel: return look == VLookTechnoTunnel ? 3 : free;
    case SceneRigEcho: return look == VLookRockStage ? 1 : free;
    case SceneCrystal: return c.valence > 0.55 ? int(seed % 2) : 2;
    case SceneSpiral: return int(seed % 2);     // the hypnotic one is left to the operator
    case SceneSynthwave: return c.year >= 1980 && c.year <= 1989 && c.valence > 0.6 ? 2 * int(seed % 2) : free;
    default: return free;
    }
}

void VisualDirector::furnish(const VisualSnapshot &v, int part, int look, int band, SceneCard &card) const
{
    const VisualCatalog &cat = catalog();
    const LookRecipe &recipe = cat.recipe(qMax(0, look));
    const bool special = look >= 0;
    ChoiceContext c = context(v, part, band);
    auto pick = [&](int category, const QVector<int> &own, const QVector<int> &from, quint32 salt)
    {
        c.seed = hashMix(card.seed, salt);
        if (special && own.isEmpty() == false)
        {
            c.anyPart = true;
            const int i = cat.choose(category, c, own);
            c.anyPart = false;
            if (i >= 0)
                return i;
        }
        return from.isEmpty() ? -1 : cat.choose(category, c, from);
    };

    // 9: how the frame is arranged
    switch (card.family)
    {
    case SceneLattice: case SceneSynthwave: case SceneHorizon: case SceneCanyon: card.composition = CompHorizon; break;
    case SceneMonolith: case SceneStemOrbs: case SceneDiscoBall: card.composition = CompCenter; break;
    case SceneKaleido: card.composition = CompSymmetryN; break;
    case SceneLogo: card.composition = card.seed % 3u == 0 ? CompFrameInFrame : CompCenter; break;
    default:
    {
        QVector<int> from{ CompCenter, CompFullBleed, CompThirds };
        if (m_settings.surfaces >= 3)
            from << CompTriptych;
        if (c.genre == GenreParty || c.genre == GenreEdm || (c.known & infoBit(InfoPOS)))
            from << CompSymmetry2;
        if (c.genre == GenreParty)
            from << CompSymmetryN;
        const int i = pick(CatComposition, recipe.compositions, from, 0xc0u);
        card.composition = i >= 0 ? i : int(CompCenter);
        break;
    }
    }

    // 10: the colours of the song stay, the treatment says which of them are used
    static const int banks[9] = { -1, TreatCold, TreatFull, TreatAccentOnBlack, TreatMono, TreatWarm, TreatFull, -1, -1 };
    const int bank = qBound(0, v.state.rbBank, 8);
    QVector<int> colours{ TreatFull, TreatMono, TreatDuo, TreatAccentOnBlack, TreatWarm, TreatCold, TreatBlackWhite };
    if (c.genre == GenrePop && c.year >= 1980 && c.year <= 1989)
        colours << TreatPastel;
    // the colour of the cover, where it fits the colours of the show (10)
    bool cover = m_settings.cover && m_settings.coverSat > 0.12 && (part == CPartIntro || part == CPartVerse || part == CPartOutro);
    if (cover)
    {
        cover = false;
        for (int slot : { SlotP1, SlotFloor })
        {
            const LightColor x = v.plan.palette.slot(slot, v.plan.rainbowStep);
            const double away = std::fabs(std::remainder(x.hue - m_settings.coverHue, 360.0));
            cover = cover || (x.isWhite() == false && away <= 30.0);
        }
    }
    if (cover)
        card.treatment = TreatArtwork;
    else if (v.plan.palette.rainbow)
        card.treatment = TreatRainbow;
    else if (card.family == SceneRigEcho)
        card.treatment = TreatLightMatch;
    else if (banks[bank] >= 0 && special == false && (banks[bank] != TreatAccentOnBlack || band >= 4))
        card.treatment = banks[bank];
    else
    {
        c.arousal = v.state.arousal;
        const int i = pick(CatTreatment, recipe.treatments, colours, 0xc1u);
        card.treatment = i >= 0 ? i : int(TreatFull);
    }

    // 11: four bindings at most
    card.bindings = 0;
    int bound = 0;
    QVector<int> left;
    if (special)
        left = recipe.bindings;
    if (part == CPartBuildA || part == CPartBuildB || part == CPartPreChorus)
        left.prepend(BindBuildAccel);
    if (v.state.halfTime && left.contains(BindHalfTime) == false)
        left << BindHalfTime;
    QVector<int> others;
    for (int b = 0; b < MotionBindingCount; b++)
        if (left.contains(b) == false && cat.fits(CatBinding, b, c))
            others << b;
    std::stable_sort(others.begin(), others.end(), [&](int a, int b) { return cat.score(CatBinding, a, c) > cat.score(CatBinding, b, c); });
    c.anyPart = true;
    for (int b : left + others)
    {
        // half and double time exclude each other
        if (bound >= 4 || cat.fits(CatBinding, b, c) == false || ((b == BindDoubleTime) && (card.bindings & (1u << BindHalfTime)))
                || (b == BindHalfTime && left.contains(b) == false && cat.genrePool(c.genre, CatBinding).contains(b) == false && v.state.halfTime == false
                    && c.genre != GenreHipHop && c.genre != GenreBass && c.genre != GenreBallad))
            continue;
        card.bindings |= 1u << b;
        bound++;
    }
    c.anyPart = false;

    // 7: two states at most; accents and answers to the DJ come on top for a moment
    card.effects[0] = card.effects[1] = -1;
    const int count = recipe.calm && special ? 1 : (v.plan.escalation >= 2 || part == CPartDrop ? 2 : 1);
    QVector<int> from;
    for (int e : cat.partPool(part, CatEffect) + cat.genrePool(c.genre, CatEffect))
    {
        // folding suits flat pictures and the music that is made for it: anywhere else nobody recognizes the world
        const bool folds = e == FxKaleido || e == FxMirror;
        if (folds && ((c.genre != GenreParty && c.genre != GenreEdm && tagged(v.state.track, { "psy", "psytrance" }) == false)
                      || VisualCatalog::hasDepth(card.family)))
            continue;
        const bool moment = e == FxGrade || e == FxChroma || e == FxZoomBlur || e == FxInvert || e == FxSolarize || e == FxPixelSort
                || e == FxDatamosh || e == FxFisheye || e == FxIris;
        if (moment == false && from.contains(e) == false)
            from << e;
    }
    // the ones no pool names, where the catalog wants them
    if (c.year > 0 && c.year <= 1999 && (c.genre == GenrePop || c.genre == GenreRock || c.genre == GenreParty || c.genre == GenreRnbSoul))
        from << FxHalftone;
    if (c.year >= 1980 && c.year <= 1999)
        from << FxCrt;
    if (c.digital() > 0.4 || card.family == SceneGlitch || card.family == ScenePadGrid || card.family == SceneSynthwave)
        from << FxDither;
    // retro pictures belong to retro music, a second mirror would be too much
    if (card.family == SceneKaleido || card.composition == CompSymmetry2 || card.composition == CompSymmetryN)
    {
        from.removeAll(FxKaleido);
        from.removeAll(FxMirror);
    }
    if (VisualCatalog::hasDepth(card.family) == false)
        from.removeAll(FxGodRays);
    QVector<int> own = special ? recipe.effects : QVector<int>();
    // some pictures bring their own air or their own screen
    const quint32 fate = hashMix(card.seed, 0xa1u);
    if (card.family == SceneFire || (tagged(v.state.track, { "summer", "sommer" }) && special == false))
        own.prepend(FxHeatHaze);
    else if ((card.family == SceneAscii || card.family == SceneDataStream) && hashUnit(fate) < 0.6)
        own = { hashUnit(fate ^ 3u) < 0.7 ? int(FxCrt) : int(FxScanlines) };
    else if (card.treatment == TreatPastel && special == false && hashUnit(fate) < 0.4)
        own.prepend(FxHalftone);
    // outlines need something with edges
    switch (card.family)
    {
    case SceneFire: case SceneEmbers: case SceneFluid: case SceneBokeh: case SceneOrganic: case SceneCosmos: case SceneParticles: case SceneRain:
    case SceneUnderwater: case SceneVoid: case ScenePlasma: case SceneOilLights: case SceneFireworks:
        own.removeAll(FxEdge);
        from.removeAll(FxEdge);
        break;
    default:
        break;
    }
    c.anyPart = card.family == SceneFire || card.family == SceneAscii || card.family == SceneDataStream;
    if (c.anyPart && own.isEmpty() == false && band >= cat.option(CatEffect, own.first()).from)
    {
        card.effects[0] = own.takeFirst();
        from.removeAll(card.effects[0]);
    }
    c.anyPart = false;
    for (int i = card.effects[0] >= 0 ? 1 : 0; i < count; i++)
    {
        const int e = pick(CatEffect, own, from, 0xe0u + quint32(i));
        card.effects[i] = e;
        own.removeAll(e);
        from.removeAll(e);
    }
    chooseCamera(v, part, look, band, card, 0);
}

/** Worlds without depth have a camera of their own (catalog 6). */
void VisualDirector::chooseCamera(const VisualSnapshot &v, int part, int look, int band, SceneCard &card, int turn) const
{
    const VisualCatalog &cat = catalog();
    ChoiceContext c = context(v, part, band);
    c.seed = hashMix(card.seed, 0xca0u + quint32(turn));
    const bool depth = VisualCatalog::hasDepth(card.family);
    auto usable = [&](const QVector<int> &list)
    {
        QVector<int> out;
        for (int m : list)
        {
            // cuts, shakes and pans are moments (updateAccents)
            if (m == CamSnap || m == CamShake || m == CamWhipPan || (m == CamDollyZoom && m_dollyZoomUsed))
                continue;
            if (m == CamRoll && (m_plan.strictComfort || c.genre != GenreTrance))
                continue;
            // a horizon stays level (20.4)
            if ((m == CamRoll || m == CamSpiralIn) && (card.family == SceneHorizon || card.family == SceneSynthwave || card.family == SceneLattice
                                                       || card.family == SceneCityFly || card.family == SceneCanyon || card.family == SceneCubeField
                                                       || card.family == SceneOrganic || card.family == SceneRain || card.family == SceneRigEcho))
                continue;
            // from above only what looks like something from there
            if (m == CamTopDown && card.family != SceneDanceFloor && card.family != SceneCubeField && card.family != SceneCityFly)
                continue;
            // what the camera follows are notes or the light of a stem
            if (m == CamFollow && depth == false && (card.family == ScenePianoRoll || card.family == SceneOrbitals || card.family == SceneStemOrbs
                                                     || card.family == SceneParticles || card.family == SceneOscilloscope))
            {
                out << m;
                continue;
            }
            if (depth || m == CamStatic || m == CamDrift || m == CamZoom2D || m == CamBreathe || m == CamBeatStep || m == CamHandheld)
                out << m;
        }
        return out;
    };
    int mode = -1;
    if (look >= 0 && turn == 0)
    {
        c.anyPart = true;
        const QVector<int> own = usable(cat.recipe(look).cameras);
        if (own.isEmpty() == false)
            mode = cat.choose(CatCamera, c, own);
        c.anyPart = false;
    }
    if (mode < 0)
    {
        QVector<int> wanted = cat.partPool(part, CatCamera);
        if (c.genre == GenreTrance)
            wanted << CamRoll;
        if (card.family == ScenePadGrid || card.family == SceneWaveform || card.family == ScenePianoRoll || card.family == SceneSpectrum
                || card.family == SceneDataStream)
            wanted << CamStatic;    // graphic pictures may simply stand
        QVector<int> list = usable(wanted);
        if (depth == false)
            list << CamZoom2D << CamBreathe;
        if (turn > 0 && list.size() > 1)
            list.removeAll(card.cameraWish);
        mode = list.isEmpty() ? -1 : cat.choose(CatCamera, c, list);
    }
    card.camera = card.cameraWish = mode >= 0 ? mode : int(CamDrift);
}

SceneCard VisualDirector::world(const VisualSnapshot &v, int part, int look, int section, const QString &pattern, int band)
{
    const QString base = QStringLiteral("part:%1:%2").arg(part).arg((look < 0 || catalog().recipe(look).scenes.isEmpty()) ? -1 : look)
            + (m_shortOver ? "+" : "");
    const QString key = pattern.isEmpty() ? base : QStringLiteral("pattern:%1:%2").arg(part).arg(pattern) + (m_shortOver ? "+" : "");
    if (m_worlds.contains(key))
        return m_worlds.value(key);
    Q_UNUSED(section)

    SceneCard card;
    if (m_worlds.contains(base))
    {
        // same world, but other music: another variant of it
        card = m_worlds.value(base);
        card.variant = (card.variant + 1) % qMax(1, catalog().option(CatScene, card.family).variants);
        card.seed = hashMix(m_seed, hashString(key));
    }
    else
    {
        const quint32 pick = hashMix(m_seed, hashString(base));
        const QString intro = QStringLiteral("part:%1:-1").arg(int(CPartIntro));
        const bool peak = part == CPartDrop || part == CPartChorus;
        if (part == CPartBuildA && m_group >= 0 && hashUnit(pick) < 0.5)
        {
            // a build starts in the world that is there (16)
            card.family = m_plan.scene.family;
            card.variant = m_plan.scene.variant;
            card.seed = m_plan.scene.seed;
        }
        else if (part == CPartOutro && m_worlds.contains(intro) && hashUnit(pick) < 0.6)
        {
            // the way back to where the song began
            card = m_worlds.value(intro);
        }
        else
        {
            card.family = chooseScene(v, part, look, band, pick);
            card.seed = hashMix(pick, 0x5ce4eu);
            card.variant = chooseVariant(card.family, context(v, part, band), look, card.seed);
        }
        furnish(v, part, look, band, card);
        card.flow = hashUnit(card.seed ^ 0xf1u) < 0.5 ? 1 : -1;
        m_worlds.insert(base, card);
        if (peak && m_peaks.contains(card.family) == false)
            m_peaks << card.family;
    }
    m_worlds.insert(key, card);
    if (m_songScenes.contains(card.family) == false)
        m_songScenes << card.family;
    return card;
}

/** Everything about a world that follows the music: density, camera, speed. */
void VisualDirector::dress(const VisualSnapshot &v, int look, SceneCard &c) const
{
    const ShowPlan &p = v.plan;
    const MusicalState &s = v.state;
    const VisualGenre &genre = visualGenre(visualGenreFor(v.genre, v.genreConfidence, p.style));
    const double esc = 0.1 * (p.escalation - 1), bpb = qMax(1, s.beatsPerBar);

    double beatDepth = 0.0;
    switch (look)
    {
    case LookIntro:
    {
        // the world opens phrase by phrase, like the lamps
        const double phrase = qMax(0.0, s.beat - s.sectionStartBeat) / (bpb * qMax(1, s.phraseLen));
        c.density = 0.2 + 0.12 * qMin(3.0, std::floor(phrase));
        c.cameraBeats = 4 * bpb;
        beatDepth = 0.1;
        break;
    }
    case LookVerse:
        c.density = 0.45 + esc;
        c.cameraBeats = 2 * bpb;
        beatDepth = 0.2;
        break;
    case LookPreChorus:
        c.density = 0.45 + 0.25 * qMax(0.0, s.sectionProgress);
        c.cameraBeats = 2 * bpb;
        beatDepth = 0.2 + 0.1 * qMax(0.0, s.sectionProgress);
        break;
    case LookBuild:
    case LookPredropSuck:
        c.density = 0.4 + 0.5 * qMax(0.0, s.buildProgress);
        // one segment per bar at first, one per beat in the end
        c.cameraBeats = qMax(1.0, bpb * std::pow(1.0 / bpb, qMax(0.0, s.buildProgress)));
        beatDepth = 0.3;
        break;
    case LookDrop:
    case LookCelebration:
        c.density = 0.8 + esc;
        c.cameraBeats = 1;
        beatDepth = 0.5;
        break;
    case LookChorus:
    case LookSingalong:
        c.density = 0.65 + esc;
        c.cameraBeats = 4 * bpb;
        beatDepth = 0.3;
        break;
    case LookBreakdown:
    case LookBridge:
    case LookFirstDance:
        c.density = 0.35;
        c.cameraBeats = 8 * bpb;
        break;
    case LookOutro:
    {
        const double phrase = qMax(0.0, s.beat - s.sectionStartBeat) / (bpb * qMax(1, s.phraseLen));
        c.density = qMax(0.15, 0.5 - 0.12 * std::floor(phrase));
        c.cameraBeats = 4 * bpb;
        beatDepth = 0.1;
        break;
    }
    case LookIdle:
    case LookSpeech:
    case LookHouseLights:
    case LookStopped:
        c.density = 0.2;
        c.cameraBeats = 16 * bpb;
        break;
    default:
        c.density = 0.6 + esc;
        c.cameraBeats = 2 * bpb;
        beatDepth = 0.25;
        break;
    }
    // calm bands keep a calm camera (9)
    c.camera = c.cameraWish;
    if (m_cameraHold || v.freeze)
        c.camera = CamStatic;
    else if (p.energyBand == 0 && c.camera != CamStatic && c.camera != CamBreathe && c.camera != CamPullBack && c.camera != CamTilt)
        c.camera = CamDrift;

    c.density = clamp01(c.density * (1.25 - 0.5 * v.controls[CtlDarkness]));
    c.speed = genre.cameraSpeed / speedStep(v.controls[CtlSpeed]);
    if (c.bindings & (1u << BindHalfTime))
        c.speed *= 0.5;
    if (c.bindings & (1u << BindDoubleTime))
        c.speed *= 2.0;
    c.beatDepth = p.beatCoupled ? qMin(0.6, 2.0 * v.controls[CtlPulse] * beatDepth) : 0.0;
    c.complexity = clamp01(0.3 + 0.1 * p.energyBand);
    c.symmetry = hashUnit(c.seed ^ 0x51u);
    c.glow = clamp01(0.2 + 0.12 * p.energyBand);
}

/*****************************************************************************
 * From one picture to the next (7.5, catalog 8)
 *****************************************************************************/

double VisualDirector::transitionLength(int transition, int bpb, bool calm)
{
    switch (transition)
    {
    case TransitionCut: return 0.0;
    case TransitionDissolve: return calm ? 2.0 * bpb : bpb;
    case TransitionBlackDip: return 2.0;
    case TransitionFlashCut: return 0.25;
    case TransitionWipeField: case TransitionMatchCut: case TransitionWhip: return 0.5;
    case TransitionGlitchCut: return 0.25;
    case TransitionZoomThrough: case TransitionPush: case TransitionLightSweep: case TransitionBlinds: case TransitionSpin:
    case TransitionFreezeCut: return 1.0;
    case TransitionIrisWipe: return calm ? double(bpb) : 1.0;
    case TransitionShatter: return 1.5;
    case TransitionSlide: case TransitionPixelDissolve: return 2.0;
    case TransitionDisintegrate: case TransitionInkReveal: case TransitionEchoFade: return 2.0 * bpb;
    case TransitionFadeWhite: return 4.0;
    default: return bpb;        // MORPH, LUMA_WIPE, BEAT_SWAP
    }
}

/** Worlds with something round, or with rings, in the middle: one can become the other. */
static int shapeOf(int family)
{
    switch (family)
    {
    case SceneMonolith: case SceneOrbitals: case SceneDiscoBall: case SceneStemOrbs: case SceneHorizon: case SceneLiquid:
    case SceneSynthwave: return 1;
    case SceneTunnel: case SceneKaleido: case SceneSpiral: case SceneWarp: case SceneFractal: return 2;
    default: return 0;
    }
}

int VisualDirector::chooseTransition(const VisualSnapshot &v, int part, int look, int band, const SceneCard &from, const SceneCard &to,
                                     bool opens) const
{
    const VisualCatalog &cat = catalog();
    const MusicalState &s = v.state;
    ChoiceContext c = context(v, part, band);
    c.seed = hashMix(to.seed, 0x7a0u + quint32(s.barIndex));
    const bool xfd = c.known & infoBit(InfoXFD), onBeat = s.isBeat || opens;
    if (from.family == to.family && opens == false)
        return TransitionMorph;
    QVector<int> list = look >= 0 ? cat.recipe(look).transitions : QVector<int>();
    const bool own = list.isEmpty() == false;
    if (own == false)
        list = cat.partPool(part, CatTransition);
    if (own == false)
    {
        // moments that are not in the pool of a part
        for (int t : { TransitionSpin, TransitionBeatSwap, TransitionFreezeCut, TransitionFadeWhite, TransitionBlinds, TransitionPixelDissolve })
            if (list.contains(t) == false)
                list << t;
        // the nave of light opens like an eye (14.2)
        if (opens && m_vlook == VLookCathedral)
            return TransitionIrisWipe;
    }
    for (int t : cat.genrePool(c.genre, CatTransition))
        if (own == false && list.contains(t) == false)
            list << t;
    QVector<int> usable;
    for (int t : list)
    {
        bool ok = true;
        switch (t)
        {
        case TransitionMorph: ok = false; break;                    // another family can not
        case TransitionMatchCut: ok = shapeOf(from.family) != 0 && shapeOf(from.family) == shapeOf(to.family); break;
        case TransitionFlashCut: ok = opens && band >= 5 && s.barIndex - m_lastFlashCutBar >= 32; break;
        case TransitionFadeWhite: ok = m_whiteUsed == false && m_plan.safeMode == false
                && (look == VLookNewYear || (opens && v.plan.moment == MomentLastSong)); break;
        case TransitionGlitchCut: ok = s.barIndex - m_lastGlitchBar >= 8; break;
        case TransitionEchoFade: ok = s.echo || xfd || part == CPartOutro; break;
        case TransitionFreezeCut: ok = s.brake || s.inCut || c.genre == GenreHipHop; break;
        case TransitionBeatSwap: ok = m_plan.safeMode == false && (s.fillStartBeat >= 0.0 || s.beat - m_fillBeat < 2.0 * qMax(1, s.beatsPerBar)); break;
        case TransitionBlackDip: ok = opens == false; break;
        case TransitionSpin: ok = m_plan.strictComfort == false && (c.genre == GenreTrance || tagged(s.track, { "psy" })); break;
        case TransitionWhip: ok = m_plan.strictComfort == false; break;
        case TransitionBlinds: ok = c.year > 0 && c.year <= 1999; break;
        case TransitionPixelDissolve: ok = c.digital() > 0.3 || (c.year >= 1980 && c.year <= 1999); break;
        case TransitionLightSweep: ok = v.lightLevel() > 0.15; break;
        default: break;
        }
        // hard changes only on the beat, and not in calm music (16)
        const double beats = transitionLength(t, 4, false);
        const double rate = visualGenre(c.genre).cutRate;
        if (beats <= 0.5 && (onBeat == false || rate < 0.2))
            ok = false;
        if (ok)
            usable << t;
    }
    c.anyPart = own;
    const int t = usable.isEmpty() ? -1 : cat.choose(CatTransition, c, usable);
    return t >= 0 ? t : int(TransitionDissolve);
}

void VisualDirector::updateScene(const VisualSnapshot &v)
{
    const MusicalState &s = v.state;
    const int look = m_steady;
    VisualPlan &p = m_plan;
    p.transitionDrive = -1.0;
    if (v.holdLook && m_group >= 0)
        return;

    const int group = worldOfLook(look), part = partOf(v, look), band = qBound(0, v.plan.energyBand, 5);
    const bool cut = p.jumped;
    const int bpb = qMax(1, s.beatsPerBar);
    if (interrupts(look) == false || m_group < 0)
    {
        const int vlook = chooseLook(v, part);
        const bool lookNow = part != m_part || s.sectionChanged || s.isPhraseStart || look != m_look || m_group < 0;
        const int before = m_vlook;
        if (lookNow || vlook == VLookKeyChange || vlook == VLookDoubleDrop || vlook == VLookGather || m_vlook == VLookGather)
            m_vlook = vlook;
        auto scenes = [](int l) { return l >= 0 ? catalog().recipe(l).scenes : QVector<int>(); };
        const bool otherLook = m_vlook != before && scenes(m_vlook) != scenes(before)
                && (scenes(m_vlook).isEmpty() || scenes(m_vlook).contains(p.scene.family) == false);

        // the energy has left the range of this world for good, or a short one has had its time
        const VisualOption &now = catalog().option(CatScene, p.scene.family);
        const bool outside = s.isPhraseStart && m_group >= 0 && part == m_part && s.sectionChanged == false && s.barIndex - m_partBar >= 4 && (band < now.from || band > now.to)
                && m_sceneLock < 0;
        const bool worn = isShort(p.scene.family) && m_group >= 0 && s.isDownbeat && s.barIndex - m_partBar >= 8 && m_sceneLock < 0
                && m_vlook != VLookCelebration && m_vlook != VLookNewYear;
        const bool changed = part != m_part || s.sectionChanged || cut || m_newWorld || otherLook || outside || worn;
        // the second half of a build goes on in the same world if that one can do it
        const bool stays = part == CPartBuildB && m_part == CPartBuildA && s.sectionChanged == false && cut == false && m_newWorld == false
                && (now.parts & (1u << CPartBuildB)) && band >= now.from && band <= now.to;
        if (changed && stays == false)
        {
            m_shortOver = worn;
            const SceneCard old = p.scene;
            // the energy follows a new part a little later than the part itself
            const int expected = partBand(part), wanted = outside || worn ? band : qBound(expected - 1, band, qMin(5, expected + 1));
            if (outside)
            {
                m_worlds.remove(QStringLiteral("part:%1:-1").arg(part));
                m_worlds.remove(QStringLiteral("pattern:%1:%2").arg(part).arg(s.patterns[PatOverall].id));
            }
            SceneCard card = world(v, part, m_vlook, s.section, s.patterns[PatOverall].id, wanted);
            m_shortOver = false;
            if (m_dive && m_sceneLock < 0)
            {
                card.family = SceneUnderwater;
                card.variant = int(card.seed % 3u);
                card.camera = card.cameraWish = CamDrift;
                card.composition = CompFullBleed;
            }
            if (m_sceneLock >= 0 && card.family != m_sceneLock)
            {
                card.family = m_sceneLock;
                card.variant = int(card.seed % quint32(qMax(1, catalog().option(CatScene, m_sceneLock).variants)));
            }
            const bool first = m_group < 0;
            m_newWorld = false;
            m_lastVariationBar = m_partBar = m_lastAngleBar = s.barIndex;
            m_variations = 0;
            p.sceneChanged = first || card.sameWorld(old) == false;
            const bool jumpIn = m_openedBeat > s.beat - 2.0 && isPeakSection(s.section);
            if (cut || first)
            {
                p.transition = TransitionCut;
                p.transitionBeats = 0.0;
            }
            else if (jumpIn && p.sceneChanged)
            {
                // the hit has opened this world already (VisualAccent::opens)
                p.transition = p.nextTransition;
                p.transitionBeats = p.nextTransitionBeats;
            }
            else
            {
                p.transition = chooseTransition(v, part, m_vlook, band, old, card, false);
                p.transitionBeats = transitionLength(p.transition, bpb, group == WorldBreak || group == WorldIdle);
            }
            if (p.transition == TransitionGlitchCut)
                m_lastGlitchBar = s.barIndex;
            if (p.transition == TransitionFlashCut)
                m_lastFlashCutBar = s.barIndex;
            if (p.transition == TransitionFadeWhite)
                m_whiteUsed = true;
            const int genre = visualGenreFor(v.genre, v.genreConfidence, v.plan.style);
            if (p.sceneChanged && first == false && cut == false && p.energyBand >= 3 && p.safeMode == false
                    && (p.transition == TransitionGlitchCut || (p.transition == TransitionCut && (genre == GenreBass || genre == GenreHipHop
                                                                                                 || (s.aggressiveness > 0.6 && hashUnit(card.seed ^ 0xda7au) < 0.4)))))
                m_moshUntilBeat = s.beat + bpb;
            if (p.sceneChanged && s.transitionState == TransBlending && s.transitionProgress >= 0.0 && s.trackChanged)
            {
                // two songs overlap: the border between their worlds follows the crossfader (18)
                m_blendFrom = s.transitionProgress;
                m_blendWipe = hashUnit(card.seed ^ 0xb1u) < 0.5;
            }
            p.scene = card;
            m_group = group;
        }
        else
        {
            vary(v);
        }
        m_part = part;
        m_look = look;
    }
    p.look = m_vlook;
    p.part = m_part;
    if (m_blendFrom >= 0.0)
    {
        if (s.transitionState == TransBlending && s.transitionProgress >= 0.0)
        {
            p.transition = m_blendWipe ? TransitionLumaWipe : TransitionPush;
            p.transitionDrive = clamp01((s.transitionProgress - m_blendFrom) / qMax(0.05, 1.0 - m_blendFrom));
        }
        else
        {
            m_blendFrom = -1.0;
        }
    }
    dress(v, m_look >= 0 ? m_look : look, p.scene);
}

double VisualDirector::variationBars(const VisualSnapshot &v) const
{
    double bars = 16.0;
    switch (m_group)
    {
    case WorldIdle:
    case WorldBuild: return 0.0;        // a build changes all the time as it is
    case WorldPeak: bars = v.state.section == SecDrop ? 8.0 : 16.0; break;
    default: break;
    }
    // the slider of the lamps counts for the screens as well
    bars *= std::pow(2.0, 2.0 * (0.5 - v.controls[CtlPatternVariance]));
    bars *= blendedGenreProfile(v.genre, v.genreConfidence, v.state.metal).cadence;
    if (v.plan.escalation >= 2)
        bars *= 0.7;
    return qBound(4.0, bars, 64.0);
}

/** Variations on the grid (12.2): other angles often, one big change now and then. */
void VisualDirector::vary(const VisualSnapshot &v)
{
    const MusicalState &s = v.state;
    VisualPlan &p = m_plan;
    if (s.isDownbeat == false || p.running == false)
        return;
    const double bars = variationBars(v);
    const bool ending = s.planned && s.barsToBoundary >= 0.0 && s.barsToBoundary < 2.0;
    const bool due = bars > 0.0 && ending == false && s.barIndex - m_lastVariationBar >= int(std::lround(bars));
    const bool calm = m_vlook >= 0 && catalog().recipe(m_vlook).calm;
    const int band = qBound(0, v.plan.energyBand, 5);
    if (due == false && m_forcedVariations == 0)
    {
        // cuts to another angle of the same world, by energy and genre (9)
        static const double every[6] = { 0, 0, 4, 2, 1, 1 };
        const double rate = visualGenre(visualGenreFor(v.genre, v.genreConfidence, v.plan.style)).cutRate * visualVenue(v.venue).cutFactor;
        const bool may = calm == false && band >= 3 && rate >= 0.2 && ending == false && m_cameraHold == false && v.freeze == false
                && (m_group == WorldPeak || m_group == WorldGroove);
        if (may && s.barIndex - m_lastAngleBar >= int(std::ceil(2.0 * every[band] / rate)))
        {
            m_lastAngleBar = s.barIndex;
            p.scene.angle++;
            p.cameraMove = CamSnap;
            // at the start of a phrase the camera may also be thrown there
            const int genre = visualGenreFor(v.genre, v.genreConfidence, v.plan.style);
            if (s.isPhraseStart && band == 4 && p.strictComfort == false && VisualCatalog::hasDepth(p.scene.family)
                    && hashUnit(hashMix(m_seed, quint32(s.barIndex))) < (genre == GenreDnb ? 0.8 : 0.35))
            {
                p.cameraMove = CamWhipPan;
                p.sceneChanged = true;
                p.transition = TransitionWhip;
                p.transitionBeats = 0.5;
            }
        }
        // the small ones at phrase starts
        if (s.isPhraseStart && band >= 2 && calm == false && s.barIndex - m_partBar >= 4)
            p.scene.flow = -p.scene.flow;
        return;
    }
    m_forcedVariations = qMax(0, m_forcedVariations - 1);
    m_lastVariationBar = m_lastAngleBar = s.barIndex;
    // one big change at a time: another face of the world and with it, in turns, another camera, colours, frame or effects
    const int turn = m_variations++;
    p.scene.variant = (p.scene.variant + 1) % qMax(1, catalog().option(CatScene, p.scene.family).variants);
    p.scene.seed = hashMix(p.scene.seed, quint32(p.scene.variant + 1));
    switch (turn % 3)
    {
    case 0: chooseCamera(v, m_part, m_vlook, band, p.scene, turn + 1); break;
    case 1: p.scene.swap = p.scene.swap == false; break;
    default:
    {
        SceneCard other = p.scene;
        other.seed = hashMix(p.scene.seed, 0xefu);
        furnish(v, m_part, m_vlook, band, other);
        p.scene.composition = other.composition;
        p.scene.effects[0] = other.effects[0];
        p.scene.effects[1] = other.effects[1];
        break;
    }
    }
    p.sceneChanged = true;
    p.transition = TransitionMorph;
    p.transitionBeats = qMax(1, s.beatsPerBar);
}

/** The world of the next part, so that it is ready in time. */
void VisualDirector::updateNext(const VisualSnapshot &v)
{
    const MusicalState &s = v.state;
    VisualPlan &p = m_plan;
    p.hasNext = false;
    p.nextInBeats = -1.0;
    if (s.planned == false || s.nextSection == SecUnknown || s.barsToBoundary < 0.0
            || s.barsToBoundary > m_settings.scenePrepareBars || v.holdLook)
    {
        if (s.beat - m_openedBeat > 2.0)
            m_nextKey.clear();
        return;
    }
    const int look = lookForSection(s.nextSection);
    int part = partOf(v, look);
    if (look == LookBuild)
        part = CPartBuildA;
    p.nextInBeats = s.barsToBoundary * qMax(1, s.beatsPerBar);
    const double at = s.positionSec + p.nextInBeats * s.beatSec + 0.1;
    const PatternSpan *span = s.analysis.patternAt(PatOverall, at);
    const QString pattern = span != NULL ? span->id : QString();
    // a look that belongs to the music of that part counts already
    const int vlook = chooseLook(v, part);
    const bool forMusic = vlook >= VLookWarmup && vlook != VLookKeyChange && vlook != VLookDoubleDrop;
    p.next = world(v, part, forMusic ? vlook : int(VLookNone), s.nextSection, pattern, partBand(part));
    if (m_sceneLock >= 0)
        p.next.family = m_sceneLock;
    const QString key = QStringLiteral("%1/%2").arg(part).arg(pattern);
    if (key != m_nextKey)
    {
        m_nextKey = key;
        const int band = isPeakSection(s.nextSection) ? qMax(int(p.energyBand), v.plan.escalation >= 2 || s.nextSection == SecDrop ? 5 : 4) : partBand(part);
        p.nextTransition = chooseTransition(v, part, forMusic ? vlook : int(VLookNone), band, p.scene, p.next, true);
        p.nextTransitionBeats = transitionLength(p.nextTransition, qMax(1, s.beatsPerBar), false);
    }
    dress(v, look, p.next);
    p.hasNext = true;
}

/*****************************************************************************
 * Effects and answers to the DJ (catalog 7 and 15)
 *****************************************************************************/

void VisualDirector::updateEffects(const VisualSnapshot &v)
{
    const MusicalState &s = v.state;
    VisualPlan &p = m_plan;
    QVector<double> fx(VisualEffectCount, 0.0);
    fx[FxGrade] = 1.0;
    const int band = p.energyBand;
    const double strength = 0.35 + 0.12 * band;

    // what the DJ does comes first
    auto answer = [&fx](int effect, double amount) { fx[effect] = qMax(fx[effect], clamp01(amount)); };
    if (p.tension > 0.02)
    {
        answer(FxThin, p.tension);
        answer(FxEdge, 0.6 * p.tension);
    }
    if (p.underwater > 0.02)
        answer(FxDefocus, p.underwater);
    if (s.echo)
        answer(FxFeedback, 0.85);
    if (s.reverb)
    {
        answer(FxBloom, 0.7);
        answer(FxGodRays, 0.5);
    }
    switch (s.otherFx)
    {
    case FxFlanger: answer(FxWaveWarp, s.otherFxAmount); answer(FxColorCycle, 0.5 * s.otherFxAmount); break;
    case FxPitch: answer(FxColorCycle, s.otherFxAmount); break;
    case FxNoise: answer(FxGrain, s.otherFxAmount); answer(FxDither, 0.6 * s.otherFxAmount); break;
    case FxCrush: answer(FxPixelate, s.otherFxAmount); answer(FxPosterize, 0.7 * s.otherFxAmount); answer(FxDither, 0.5 * s.otherFxAmount); break;
    default: break;
    }
    p.effectBeats = s.otherFxBeats > 0.0 ? s.otherFxBeats : s.echoBeats;
    bool dj = false;
    for (int e = 1; e < VisualEffectCount; e++)
        dj = dj || fx[e] > 0.05;
    if (v.plan.stutter || (s.fillStartBeat >= 0.0 && s.beat >= s.fillStartBeat && band >= 3 && (m_vlook < 0 || catalog().recipe(m_vlook).calm == false)))
        fx[FxStutter] = 1.0;
    fx[FxTimeStretch] = clamp01(v.plan.brake);

    // the two effects of the world, as long as the DJ leaves room for them
    if (dj == false && p.output == OutShow)
    {
        for (int e : p.scene.effects)
        {
            if (e < 0)
                continue;
            const VisualOption &o = catalog().option(CatEffect, e);
            // outside of its energy it fades out
            const double fits = band >= o.from && band <= o.to ? 1.0 : 0.3;
            answer(e, strength * fits * (p.safeMode && (o.flags & (FlagPattern | FlagMotion)) ? 0.5 : 1.0));
        }
        if (p.buildProgress >= 0.0)
        {
            // a build closes in: only one of its own effects stays beside that
            if (p.scene.effects[1] >= 0)
                fx[p.scene.effects[1]] = 0.0;
            answer(m_part == CPartBuildB ? int(FxIris) : int(FxVignette), smooth01(p.buildProgress));
        }
    }
    // the old world runs into the new one (DATAMOSH)
    if (s.beat < m_moshUntilBeat && dj == false)
    {
        // never more than two at a time: only the strongest one stays beside it
        int keep = -1;
        for (int e = 1; e < VisualEffectCount; e++)
            if (e != FxStutter && e != FxTimeStretch && (keep < 0 || fx[e] > fx[keep]))
                keep = e;
        for (int e = 1; e < VisualEffectCount; e++)
            if (e != FxStutter && e != FxTimeStretch && e != keep)
                fx[e] = 0.0;
        answer(FxDatamosh, 0.25 + 0.75 * clamp01((m_moshUntilBeat - s.beat) / qMax(1, s.beatsPerBar)));
    }
    p.effects = fx;
}

/** The numbers behind the pictures (5.2, 8). */
void VisualDirector::updateMods(const VisualSnapshot &v)
{
    const MusicalState &s = v.state;
    const TrackAnalysis &a = s.analysis;
    VisualMods &m = m_plan.mods;
    if (m_curvesOf != a.trackId)
    {
        m_curvesOf = a.trackId;
        const Curve *curves[9] = { &a.low, &a.mid, &a.high, &a.energy, &a.drums, &a.bass, &a.vocals, &a.other, &a.energy };
        for (int i = 0; i < 9; i++)
            m_curveMax[i] = curves[i]->isEmpty() ? 0.0 : qMax(1e-6, curves[i]->maxValue());
        m_waveMax = QVector<float>{ 1e-6f, 1e-6f, 1e-6f };
        for (const QVector<float> &b : a.beatEnergy)
            for (int i = 0; i < 3; i++)
                m_waveMax[i] = qMax(m_waveMax.at(i), b.value(i));
    }
    const double sec = s.positionSec;
    auto level = [&](const Curve &c, int i) { return m_curveMax[i] <= 0.0 ? 0.0 : clamp01(c.at(sec) / m_curveMax[i]); };

    m.drums = v.live.valid || a.kicks.isEmpty() == false;
    for (const StateEvent &e : s.events)
    {
        VisualPulse *pulse = e.type == EvKick ? &m.kick : e.type == EvSnare ? &m.snare : e.type == EvHat ? &m.hat : e.type == EvPerc ? &m.perc : NULL;
        if (pulse != NULL && e.confidence >= 0.4)
        {
            pulse->ms = double(s.nowMs) - e.lateBeats * s.beatSec * 1000.0;
            pulse->strength = clamp01(e.strength);
        }
    }
    if (a.low.isEmpty() == false)
    {
        m.low = level(a.low, 0);
        m.sub = m.low * m.low;
        m.mid = level(a.mid, 1);
        m.high = level(a.high, 2);
        m.loud = level(a.energy, 3);
    }
    else if (v.live.valid)
    {
        m.sub = clamp01(v.live.sub);
        m.low = clamp01(v.live.low);
        m.mid = clamp01(v.live.mid);
        m.high = clamp01(v.live.high);
        m.loud = clamp01(v.live.rms);
    }
    else
    {
        // only the energy is known: all bands follow it
        m.sub = m.low = clamp01(s.lowPresence * s.energy);
        m.mid = m.high = m.loud = clamp01(s.energy);
    }
    m.energy = clamp01(s.energy);
    m.vocal = clamp01(s.vocalPresence);
    m.arousal = s.arousal;
    m.valence = s.valence;
    m.aggressive = s.aggressiveness;
    m.dance = a.character.danceability >= 0.0 ? a.character.danceability : 0.6;
    m.major = s.mode == 1 ? 1 : (s.mode == 0 ? -1 : 0);
    m.riser = qMax(0.0, s.riser);
    m.downlifter = qMax(0.0, s.downlifter);
    m.haze = v.haze;
    m.coverHue = m_settings.coverHue;
    m.coverSat = m_settings.coverSat;
    m.stemsKnown = a.hasStems();
    if (m.stemsKnown)
    {
        m.stems[0] = level(a.drums, 4);
        m.stems[1] = level(a.bass, 5);
        m.stems[2] = level(a.vocals, 6);
        m.stems[3] = level(a.other, 7);
    }
    else
    {
        m.stems[0] = m.high;
        m.stems[1] = m.low;
        m.stems[2] = m.vocal;
        m.stems[3] = m.mid;
    }
    m.hookSince = s.hook >= 0 ? s.hookSince : 99.0;
    m.hookPlace = s.hookPlace >= 0.0 ? s.hookPlace : 0.5;
    m.hookStrength = s.hook >= 0 ? s.hookStrength : 0.0;

    // the way ahead: 32 beats back, 96 beats on
    const double first = std::floor(s.beat) - 32.0;
    if (first != m.waveBeat || s.trackChanged || m.wave.isEmpty())
    {
        m.waveBeat = first;
        m.wave.clear();
        const double beatSec = s.beatSec > 0.01 ? s.beatSec : 0.5;
        const double shift = s.beat - sec / beatSec;        // beat counter and seconds of the song
        if (a.beatEnergy.isEmpty() == false || a.energy.isEmpty() == false)
        {
            m.wave.reserve(128 * 4);
            for (int i = 0; i < 128; i++)
            {
                const double at = (first + i - shift + 0.25) * beatSec;
                const int beat = a.grid.valid ? int(std::floor(a.grid.beatAt(at))) : -1;
                const QVector<float> b = a.beatEnergy.value(beat);
                const bool inside = at >= 0.0 && at < qMax(s.durationSec, 1.0);
                const float e = inside && m_curveMax[3] > 0.0 ? float(clamp01(a.energy.at(at) / m_curveMax[3])) : 0.0f;
                for (int k = 0; k < 3; k++)
                    m.wave << (inside ? (b.isEmpty() ? e : b.value(k) / m_waveMax.at(k)) : 0.0f);
                m.wave << e;
            }
        }
    }
    m.notes.clear();
    for (const HookSpan &h : s.song.hooks)
    {
        if (h.end < s.beat - 6.0 || h.start > s.beat + 10.0)
            continue;
        for (const HookSpan::Note &n : h.notes)
            if (n.beat > s.beat - 6.0 && n.beat < s.beat + 10.0 && m.notes.size() < 64 * 4)
                m.notes << float(n.beat) << float(n.length) << float(n.place >= 0.0 ? n.place : 0.5) << float(n.strength);
    }
    m.rays = v.rays;
    m.djX = v.djX;
}

/** How the screens share the picture (6.3, catalog 12). */
int VisualDirector::chooseDistribution(const VisualSnapshot &v) const
{
    if (m_settings.surfaces < 2)
        return DistClone;
    const VisualCatalog &cat = catalog();
    ChoiceContext c = context(v, qMax(0, m_part), m_plan.energyBand);
    if ((v.state.transitionState == TransBlending) && cat.fits(CatDistribution, DistDeckSplit, c))
        return DistDeckSplit;
    if (v.djSpot || v.plan.look == LookSpeech)
        return DistHero;
    if (m_plan.scene.family == SceneLightningArc && m_settings.surfacesPlaced)
        return DistSpan;            // arcs jump from screen to screen
    QVector<int> list{ DistClone };
    if (m_settings.surfacesPlaced)
        list << DistSpan << DistMirror << DistSpatial << DistDistanceDelay;
    if (m_settings.surfacesMixed)
        list << DistRoleSplit;
    if (m_settings.surfaces >= 3)
        list << DistChase;
    if (VisualCatalog::hasDepth(m_plan.scene.family))
        list << DistMultiCamera;
    c.seed = hashMix(m_plan.scene.seed, 0xd15u);
    if (m_vlook >= 0 && cat.recipe(m_vlook).distributions.isEmpty() == false)
    {
        QVector<int> own;
        for (int d : cat.recipe(m_vlook).distributions)
            if (d == DistHero || list.contains(d))
                own << d;
        const int d = own.isEmpty() ? -1 : cat.choose(CatDistribution, c, own);
        if (d >= 0)
            return d;
    }
    if (m_plan.energyBand <= 2 && m_plan.energyBand >= 1 && hashUnit(c.seed ^ 0x3u) < 0.25)
        return DistHero;
    const int d = cat.choose(CatDistribution, c, list);
    return d >= 0 ? d : int(DistClone);
}

/** Colours and brightness (7.6, 7.7). */
void VisualDirector::updateLight(const VisualSnapshot &v)
{
    const ShowPlan &l = v.plan;
    const MusicalState &s = v.state;
    VisualPlan &p = m_plan;
    const VisualVenue venue = visualVenue(v.venue);

    p.palette = l.palette;
    p.rainbowStep = l.rainbowStep;
    p.warm = clamp01(l.bulbs);
    p.strictComfort = venue.strictComfort || p.safeMode;
    p.flashCapHz = l.flashCapHz;
    p.tension = l.tension;
    p.underwater = l.underwater;
    p.stutterBeats = l.stutter ? l.stutterBeats : 0.0;
    p.buildProgress = l.look == LookBuild ? clamp01(s.buildProgress) : -1.0;
    p.pulse = v.controls[CtlPulse];
    p.darkness = v.controls[CtlDarkness];
    p.energyBand = qBound(0, l.energyBand, 5);

    const int group = worldOfLook(l.look);
    p.mainMix = group == WorldPeak ? 1.0
              : l.look == LookPreChorus ? 0.6 * qMax(0.0, s.sectionProgress)
              : l.look == LookBuild ? qMax(0.0, s.buildProgress) : 0.0;

    // the image rests while the lights, the DJ or a speaker have their moment
    int band = p.energyBand;
    if (p.output != OutShow)
        band = 0;
    else if (p.coupling == CoupleCounterpoint || l.look == LookPaused)
        band = qMin(band, 1);
    double cap = m_settings.aplCaps[band], peak = m_settings.aplPeakCaps[band];
    if (l.djMoment == DjGather)
    {
        cap = qMin(cap, m_settings.aplCaps[2]);
        peak = qMin(peak, m_settings.aplPeakCaps[2]);
    }

    double factor = venue.aplFactor * qMin(1.0, 1.3 - 0.6 * v.controls[CtlDarkness]);
    // in a dark room the screens must not become the room light
    const double target = v.lights == 0 ? 1.0 : smooth01((v.lightLevel() - 0.1) / 0.2);
    m_room += (target - m_room) * clamp01(s.dt / 1.0);
    if (band <= 2)
        factor *= 0.5 + 0.5 * m_room;
    if (p.safeMode)
        factor *= 0.7;
    if (l.djMoment == DjCrown || l.djMoment == DjButton)
        factor *= 0.7;
    if (m_vlook >= 0)
        factor *= catalog().recipe(m_vlook).aplFactor;

    p.level = master() * clamp01(l.grandMaster);
    // a breath before the chorus
    if (l.look == LookPreChorus && s.planned && s.beatsToNextHit >= 0.0 && s.beatsToNextHit < 0.5)
        p.level *= 0.7;
    p.aplCap = clamp01(cap * factor * p.level);
    p.aplPeak = p.safeMode ? p.aplCap : clamp01(peak * factor * p.level);
}

/** A place in the list of flashes: only together with the lights. */
bool VisualDirector::flash(const VisualSnapshot &v, FlashLedger &ledger, qint64 whenMs, bool planned) const
{
    if (v.lightsOn == false || m_plan.safeMode || m_plan.flashCapHz < 1.0)
        return false;
    return ledger.addScreens(whenMs, v.state.nowMs, isRed(v.plan.palette.p2), m_plan.flashCapHz, planned);
}

void VisualDirector::updateAccents(const VisualSnapshot &v, FlashLedger &ledger)
{
    const MusicalState &s = v.state;
    VisualPlan &p = m_plan;
    p.accents.clear();
    const bool visible = v.output && v.show && v.plan.houseLights == false && v.plan.focusTest.on == false
            && (v.plan.blackout == false || followsBlackout() == false) && m_blackout == false;
    if (visible == false || p.running == false)
        return;

    // a screen needs time: announce a planned hit shortly before it happens
    const double msToHit = s.beatsToNextHit * s.beatSec * 1000.0;
    if (s.planned && s.beatsToNextHit > 0.0 && msToHit <= m_settings.screenLatencyMs + 80.0
            && s.beat + s.beatsToNextHit > m_announcedBeat + 1.0)
    {
        m_announcedBeat = s.beat + s.beatsToNextHit;
        int role = DropMain;
        s.song.powerAt(s.positionSec + msToHit / 1000.0 + 0.05, &role);
        if (role != DropFake)
        {
            VisualAccent a;
            a.hook = HookHit;
            a.beat = m_announcedBeat;
            a.ms = s.nowMs + qint64(std::lround(msToHit));
            a.opens = true;
            a.name = s.nextHitType == EvChorusHit ? QStringLiteral("CHORUS_HIT") : QStringLiteral("DROP_HIT");
            a.strength = s.nextHitType == EvChorusHit ? 0.7 : 1.0;
            a.beats = s.nextHitType == EvChorusHit ? 2.0 : 1.0;
            a.envelope = s.nextHitType == EvChorusHit ? EnvAfterglow : EnvPunch;
            // only out of the dark moment before a drop the lamps are sure to
            // flash; otherwise the screen waits until they really do
            const bool sure = v.lights > 0 && v.plan.look == LookPredropSuck;
            a.flash = flash(v, ledger, a.ms, sure);
            m_announcedFlash = a.flash;
            dressHit(v, a);
            p.accents << a;
            m_lastHitBeat = m_openedBeat = m_announcedBeat;
        }
    }

    // what the lights do in this very frame
    for (const Accent &light : v.plan.accents)
    {
        const bool drop = light.name.startsWith(QLatin1String("DROP_HIT")), chorus = light.name == QLatin1String("CHORUS_HIT");
        const bool impact = light.name == QLatin1String("IMPACT"), tease = light.name == QLatin1String("TEASE");
        const bool soft = light.name == QLatin1String("EQ_LOW_BACK") || light.name == QLatin1String("LOOP_EXIT")
                || light.name == QLatin1String("PHRASE");
        if (drop == false && chorus == false && impact == false && tease == false && soft == false)
            continue;
        const bool onItsWay = (drop || chorus) && qAbs(s.beat - m_announcedBeat) < 1.0;
        if (onItsWay && m_announcedFlash)
            continue;
        VisualAccent a;
        a.beat = s.beat;
        a.ms = s.nowMs;
        a.strength = light.strength;
        a.beats = qMax(0.5, light.durationBeats);
        a.envelope = light.envelope;
        if (onItsWay)
        {
            // the hit is there already, now the lamps have flashed as well
            m_announcedFlash = flash(v, ledger, s.nowMs, false);
            if (m_announcedFlash == false)
                continue;
            a.hook = HookPulse;
            a.flash = true;
            a.name = QStringLiteral("FLASH");
            a.effect = rareFlash(v, drop);
            p.accents << a;
            continue;
        }
        const bool fake = drop && s.dropRole == DropFake && isPeakSection(s.section) && s.planned;
        if (tease || soft || fake)
        {
            // a small sign, never a jump in brightness
            a.hook = HookPulse;
            a.strength = tease || fake ? 0.5 : 0.3;
            a.name = fake ? QStringLiteral("TEASE") : light.name;
        }
        else
        {
            a.hook = HookHit;
            a.name = drop ? QStringLiteral("DROP_HIT") : light.name;
            a.flash = flash(v, ledger, s.nowMs, false);
            if (drop || chorus)
            {
                a.opens = true;
                m_lastHitBeat = m_openedBeat = s.beat;
                dressHit(v, a);
            }
            else if (a.flash)
            {
                a.effect = rareFlash(v, false);
            }
        }
        p.accents << a;
    }
}

/** What flares up with a big hit (10.6): one effect, and only at high energy. */
int VisualDirector::rareFlash(const VisualSnapshot &v, bool drop)
{
    const int genre = visualGenreFor(v.genre, v.genreConfidence, v.plan.style);
    m_lampsFlash = true;
    // the big moments only (E5): a drop from the second one on, or a hit at full energy
    if (m_plan.safeMode || (drop ? v.plan.escalation < 2 : v.plan.energyBand < 5))
        return -1;
    const bool last = v.state.dropRole == DropFinal || v.plan.escalation >= 3;
    if (last && m_invertUsed == false && (genre == GenreHard || genre == GenreEdm))
    {
        m_invertUsed = true;
        return FxInvert;
    }
    if (m_solarizeUsed == false && v.state.aggressiveness > 0.4 && hashUnit(m_seed ^ 0x501au) < 0.6)
    {
        m_solarizeUsed = true;
        return FxSolarize;
    }
    return -1;
}

void VisualDirector::dressHit(const VisualSnapshot &v, VisualAccent &a)
{
    const int band = v.plan.energyBand;
    if (a.hook != HookHit || band < 4 || m_plan.safeMode)
        return;
    const int rare = a.flash ? rareFlash(v, a.name == QLatin1String("DROP_HIT")) : -1;
    if (rare >= 0)
    {
        a.effect = rare;
        return;
    }
    const int genre = visualGenreFor(v.genre, v.genreConfidence, v.plan.style);
    const double dice = hashUnit(hashMix(m_seed, quint32(v.state.barIndex)));
    if (m_part == CPartChorus && (genre == GenreTrance || genre == GenrePop || genre == GenreParty || genre == GenreEdm || dice < 0.35))
        a.effect = FxLensFlare;         // the hit lets go, the light spills over
    else
        a.effect = dice < 0.5 ? FxChroma : FxZoomBlur;
}

void VisualDirector::updateHooks(const VisualSnapshot &v)
{
    const MusicalState &s = v.state;
    VisualPlan &p = m_plan;
    const LookRecipe &recipe = catalog().recipe(qMax(0, m_vlook));
    if (p.output != OutShow || p.running == false || (m_vlook >= 0 && recipe.calm) || p.coupling == CoupleCounterpoint)
        return;
    const int band = p.energyBand;
    if (s.barIndex != m_hookBar)
    {
        m_hookBar = s.barIndex;
        m_hooksUsed = 0;
    }
    // accents per bar (9)
    static const int most[6] = { 0, 0, 1, 2, 4, 8 };
    ChoiceContext c = context(v, qMax(0, m_part), band);
    auto fire = [&](int hook, double strength, double beats, int envelope, const char *name, int effect = -1)
    {
        if (m_hooksUsed >= most[qBound(0, band, 5)] || catalog().fits(CatHook, hook, c) == false)
            return;
        m_hooksUsed++;
        VisualAccent a;
        a.hook = hook;
        a.beat = s.beat;
        a.ms = s.nowMs;
        a.strength = strength;
        a.beats = beats;
        a.envelope = envelope;
        a.name = QLatin1String(name);
        a.effect = effect;
        p.accents << a;
    };
    const quint32 turn = hashMix(p.scene.seed, quint32(s.phraseIndex));
    const bool real = p.mods.drums;
    const bool kick = real ? s.hasEvent(EvKick) : s.isBeat;
    const bool snare = real ? s.hasEvent(EvSnare) : (s.isBeat && s.beatsPerBar == 4 && (s.beatInBar == 2 || s.beatInBar == 4));
    const int genre = c.genre;

    // the moments between the parts first: they are rare
    if (s.hasEvent(EvCut))
        fire(hashUnit(turn) < 0.5 ? HookGap : HookFreeze, 1.0, 0.25, EnvSnap, "CUT");
    if (s.masterSwitched && s.transitionState == TransBlending)
        fire(HookSplit, 1.0, 1.0, EnvPunch, "BASS_SWAP");
    if (s.hasEvent(EvVocalIn))
        fire(HookColorPop, 0.8, 0.5, EnvPunch, "VOCAL_IN");
    if (s.hasEvent(EvKeyChange))
    {
        m_liftUntilBeat = s.beat + 4.0 * p.beatsPerBar;
        fire(HookColorPop, 1.0, 1.0, EnvAfterglow, "KEY_CHANGE");
    }
    if (s.isPhraseStart && band >= 3 && s.sectionChanged == false)
        fire(hashUnit(turn ^ 0x5u) < 0.35 ? HookStamp : HookColorPop, 0.8, 1.0, EnvPunch, "PHRASE_START");

    if (s.scratching && s.isOffbeat)
        fire(HookSlice, 0.7, 0.5, EnvSnap, "SCRATCH");
    if (s.isOffbeat && s.hasEvent(EvHat) && p.mods.high > 0.55 && hashUnit(hashMix(turn, quint32(s.beatIndex))) < 0.12)
        fire(HookSparkle, 0.8, 1.0, EnvAfterglow, "HAT");
    if (kick)
    {
        const bool wet = p.scene.family == SceneLiquid || p.scene.family == SceneOrganic || p.scene.family == SceneUnderwater
                || p.scene.family == SceneRain || p.scene.family == SceneOilLights;
        if (s.isDownbeat && band >= 4 && genre != GenreHipHop)
            fire(HookZoomPunch, 0.8, 1.0, EnvPunch, "KICK");
        else if (s.isDownbeat && band >= 4 && s.barInPhrase % 2 == 1)
            fire(HookShockwave, 0.7, 1.0, EnvPunch, "KICK");
        else if (wet && s.beatInBar == 1)
            fire(HookRipple, 0.8, 2.0, EnvAfterglow, "KICK");
        else if (band >= 4 && s.beatInBar == 3)
            fire(HookBurst, 0.7, 1.0, EnvPunch, "KICK");
        else if (band >= 2 && band <= 4)
            fire(HookBounce, clamp01(p.mods.dance / 0.6), 0.5, EnvPunch, "KICK");
    }
    if (snare)
    {
        const bool raw = genre == GenreBass || genre == GenreHipHop || genre == GenreHard || genre == GenreDnb;
        if (genre == GenreHipHop && band >= 4)
            fire(HookZoomPunch, 0.8, 0.5, EnvPunch, "SNARE", hashUnit(turn) < 0.4 ? int(FxFisheye) : -1);
        else if (raw && band >= 3)
            fire(HookSlice, 0.5 + 0.5 * s.aggressiveness, 0.5, EnvSnap, "SNARE",
                 band >= 4 && s.aggressiveness > 0.5 && hashUnit(turn) < 0.4 ? int(genre == GenreBass || genre == GenreHard ? FxPixelSort : FxChroma) : -1);
        else if (band >= 4 && hashUnit(turn ^ 0x9u) < 0.3)
            fire(HookSplit, 0.6, 0.5, EnvPunch, "SNARE");
        else if (band >= 3 && hashUnit(turn ^ 0x7u) < 0.6)
            fire(HookEdgeFlash, 0.7, 0.5, EnvPunch, "SNARE");
        else if (band >= 2)
            fire(HookColorPop, 0.5, 0.5, EnvPunch, "SNARE");
    }
}

bool VisualDirector::melodyAhead(const MusicalState &s, double beats)
{
    double sung = 0.0;
    for (const HookSpan &h : s.song.hooks)
        sung += qMax(0.0, qMin(h.end, s.beat + beats) - qMax(h.start, s.beat));
    return sung >= 0.4 * beats;
}

void VisualDirector::updateMoments(const VisualSnapshot &v)
{
    const MusicalState &s = v.state;
    VisualPlan &p = m_plan;
    const int bpb = qMax(1, s.beatsPerBar), band = p.energyBand;
    if (s.fillStartBeat >= 0.0 && s.beat >= s.fillStartBeat)
        m_fillBeat = s.beat;
    const bool calm = m_vlook >= 0 && catalog().recipe(m_vlook).calm;

    // The last bars of a build, once per song: closer and wider at the same time (DOLLY_ZOOM).
    if (p.buildProgress >= 0.72 && band >= 3 && calm == false && VisualCatalog::hasDepth(p.scene.family) && s.sectionStartBeat != m_zoomSection
            && m_dollyZoomUsed == false && m_cameraHold == false && s.buildEndsInDrop != 0)
    {
        m_zoomSection = s.sectionStartBeat;
        m_dollyZoomUsed = true;
    }
    if (p.buildProgress >= 0.0 && s.sectionStartBeat == m_zoomSection && m_cameraHold == false && v.freeze == false)
        p.scene.camera = CamDollyZoom;

    // The end of a fill: everything stops for a moment. Black only where the lamps let the picture jump back.
    const double left = s.planned && s.barsToBoundary >= 0.0 ? s.barsToBoundary * bpb : -1.0;
    if (left > 0.0 && left <= 0.30 && s.beat - m_fillBeat < 1.0 && s.beat - m_stopBeat > 4.0 && band >= 3 && calm == false && p.running
            && p.output == OutShow && p.safeMode == false)
    {
        m_stopBeat = s.beat;
        VisualAccent a;
        const bool gap = v.lightsOn && m_lampsFlash && isPeakSection(s.nextSection) && hashUnit(hashMix(m_seed, quint32(s.barIndex))) < 0.65;
        a.hook = gap ? HookGap : HookFreeze;
        a.beat = s.beat;
        a.ms = s.nowMs;
        a.beats = qMin(0.25, left);
        a.envelope = EnvSnap;
        a.name = QStringLiteral("FILL_END");
        p.accents << a;
    }

    // A filter that stays closed takes the show under water, and up again when it opens (15).
    const bool low = v.plan.underwater > 0.45 || s.lpf > 0.45;
    if (low == false)
        m_lowPassBeat = -1e9;
    else if (m_lowPassBeat < -1e8)
        m_lowPassBeat = s.beat;
    const bool deep = low && s.beat - m_lowPassBeat >= 2.0 * bpb;
    if (deep != m_dive && s.isDownbeat && m_sceneLock < 0 && (m_settings.families & sceneBit(SceneUnderwater)))
    {
        m_dive = deep;
        m_newWorld = true;
    }
}

const VisualPlan &VisualDirector::update(const VisualSnapshot &v, FlashLedger &ledger)
{
    const MusicalState &s = v.state;
    VisualPlan &p = m_plan;
    if (m_hasPending && (s.playing == false || s.isPhraseStart || v.show == false || m_group < 0))
    {
        if (m_settings.families != m_pending.families)
        {
            m_worlds.clear();
            m_newWorld = true;
        }
        m_settings = m_pending;
        m_hasPending = false;
    }
    ledger.setSequenceLimit(int(m_settings.flashSequenceSec * 1000.0));

    p.serial = v.serial;
    p.nowMs = s.nowMs;
    p.beat = s.beat;
    p.bpm = s.bpm;
    p.feelBpm = s.feelBpm;
    p.beatsPerBar = qMax(1, s.beatsPerBar);
    p.running = s.playing && v.plan.beatCoupled;
    p.sceneChanged = false;
    p.cameraMove = -1;
    p.safeMode = v.plan.safeMode || safeMode();

    const bool newTrack = v.show && s.trackId.isEmpty() == false && s.trackId != m_trackId;
    p.jumped = m_clock.sync(s.beat, s.bpm, p.running, s.trackChanged || newTrack, s.nowMs, m_settings.clockCorrectionMs);
    if (newTrack)
        onTrack(v);

    m_steady = steadyLook(v);
    const int output = chooseOutput(v);
    if (output != m_output)
    {
        const double barSec = p.beatsPerBar * qBound(0.2, s.beatSec, 2.0);
        const bool atOnce = output == OutBlack && v.output && (m_blackout || v.plan.blackout || v.plan.look == LookPredropSuck
                                                               || v.plan.look == LookCutBlack);
        const bool back = output == OutShow && m_output == OutBlack && isPeakSection(s.section);
        p.fadeSec = atOnce || back || m_output < 0 ? 0.0 : (output == OutBlack ? 0.8 : barSec);
        if (output == OutPunt)
            p.fadeSec = 0.5;
    }
    p.output = output;
    p.coupling = chooseCoupling(v);

    if (p.jumped)
        m_openedBeat = m_liftUntilBeat = m_doubleUntilBeat = -1e9;
    if (s.hasEvent(EvDropHit) && s.transitionState == TransBlending)
    {
        int loud = 0;
        for (const DeckView &d : s.decks)
            loud += d.playing && d.weight > 0.3 ? 1 : 0;
        if (loud >= 2)
            m_doubleUntilBeat = s.beat + 2.0 * p.beatsPerBar;
    }
    updateMods(v);
    updateScene(v);
    updateNext(v);
    updateAccents(v, ledger);
    updateHooks(v);
    updateLight(v);
    updateMoments(v);
    updateEffects(v);
    p.distribution = chooseDistribution(v);

    if (output != m_output && output == OutShow && m_output == OutBlack && p.fadeSec <= 0.0)
    {
        // out of the dark with the lights, or gently without them
        bool lit = qAbs(s.beat - m_announcedBeat) < 1.0;
        for (const VisualAccent &a : p.accents)
            lit = lit || a.flash;
        if (lit == false)
            p.fadeSec = qBound(0.2, s.beatSec, 1.0);
    }
    m_output = output;

    p.timeScale = v.plan.look == LookPaused || v.plan.look == LookStopped ? 0.0
                : (v.freeze ? 0.25 : 1.0) * (1.0 - clamp01(v.plan.brake)) * (1.0 - 0.4 * clamp01(v.plan.underwater));

    p.label = p.output == OutShow ? QStringLiteral("%1 %2").arg(sceneFamilyName(p.scene.family)).arg(QChar('A' + p.scene.variant))
                                  : visualOutputName(p.output);
    return p;
}

} // namespace MusicMode
