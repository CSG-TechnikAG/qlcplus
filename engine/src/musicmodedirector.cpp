/*
  Q Light Controller Plus
  musicmodedirector.cpp

  Licensed under the Apache License, Version 2.0
*/

#include <QJsonArray>
#include <QJsonObject>
#include <QtMath>

#include <algorithm>

#include "musicmodedirector.h"
#include "musicmoderig.h"

namespace MusicMode
{

static double clamp01(double v)
{
    return qBound(0.0, v, 1.0);
}

static double lerp(double a, double b, double t)
{
    return a + (b - a) * t;
}

static quint32 hashStr(const QString &s)
{
    quint32 h = 2166136261u;
    for (const QChar c : s)
    {
        h ^= c.unicode();
        h *= 16777619u;
    }
    return h ? h : 1u;
}

static quint32 roleBit(Role r)
{
    return 1u << quint32(r);
}

static const double kBandEdges[7] = { 0.0, 0.10, 0.30, 0.50, 0.70, 0.85, 1.0 };

static bool isPeak(SectionType t)
{
    return t == SectionType::Drop || t == SectionType::Chorus;
}

/*****************************************************************************
 * Plain data
 *****************************************************************************/

RoleLook::RoleLook()
    : active(false), intensity(0), slot(Slot::P1), slot2(Slot::P2), split(SplitMode::None),
      tint(0), satScale(1.0), breathDepth(0), breathBars(2), ramp(0), kickDepth(0),
      kickEnv(Envelope::Pulse), kickPattern(AltPattern::Unison), kickHalf(false),
      snareAccent(0), snareAlternate(false), hatSparkle(0), bassFollow(0),
      downbeatBump(false), shape(MoveShape::Static), formation(Formation::None),
      preset(PositionPreset::Home), cycleBeats(16), size(0.3), phaseSpread(0),
      mirror(true), stepBeats(2), pixel(PixelEffect::Static), pixelBeats(4), fill(0),
      gobo(GoboCategory::Open), goboRotate(false), prism(false), narrow(false),
      softFocus(false), motor(0), whiteMix(0)
{
}

FieldSpec::FieldSpec()
    : type(FieldType::None), dir(WaveDir::LeftToRight), traverseBeats(4), width(0.3),
      depth(0.0), level(0), turnBars(4), arms(2), quantize(false), slotA(Slot::P1),
      slotB(Slot::P2), axis(0), inward(false), roleMask(0)
{
}

Accent::Accent()
    : startMs(0), env(Envelope::Punch), level(1.0), roleMask(0), slot(Slot::Acc),
      white(false), cct(0), delayByDistance(false), traverseBeats(0.25),
      pattern(AltPattern::Unison), patternStep(0), source(EventType::Impact),
      flash(false), pixelBurst(false)
{
}

ShowIntent::ShowIntent()
    : look(Look::Idle), lookSerial(0), fadeSec(1.0), hueShift(0), escalation(1),
      extent(1.0), buildProgress(0), buildPhase(0), pattern(AltPattern::Unison),
      waveDir(WaveDir::LeftToRight), blinderHold(false), blinderLevel(0), fogBurstSec(0),
      fogHold(false), hazeLevel(0), freeRunning(false), rhythmOff(false),
      freezeMovement(false), movementScale(1.0), speedScale(1.0), suck(false),
      cutBlack(false), houseLights(false), blackout(false), fullBlackout(false),
      punt(false), moveInDark(false), djSpot(false), grandMaster(1.0),
      maxIntensity(1.0), ambientFloor(0.05), flashCapHz(3.0), redFlashCapHz(3.0),
      maxBlackoutSec(4.0), safeMode(false), blindersAllowed(true), blinderMax(1.0),
      audienceBeams(false), audienceSweepMax(1.0), atmosphere(false),
      movementSizeLimit(1.0), energy(0), band(0), accentDensity(2),
      venue(VenueProfile::Club), genre(GenreFamily::Universal), genreConfidence(0),
      arousal(0.5), valence(0.5), transitionSplit(false), splitProgress(0),
      tungstenEmulation(true), envelopeScale(1.0), stutter(false), stutterBeats(1),
      tiltBias(0), wideBeams(false), freqToHeight(false), sectionBars(0)
{
}

OverrideState::OverrideState()
    : autoOn(true), grandMaster(1.0), blackout(false), fullBlackout(false),
      houseLights(false), strobe(false), strobeSinceMs(0), strobePauseUntilMs(0),
      blinder(false), blinderSinceMs(0), fog(false), fogSinceMs(0),
      colorLockActive(false), holdLook(false), energyBias(0), excitement(0.5),
      forceBuildBars(0), forceBuildStartBeat(-1), armDrop(false), nextVariation(-1),
      djSpot(false), movementFreeze(false), movementSize(1.0), safeMode(false),
      genreOverride(false), genre(GenreFamily::Universal), venue(VenueProfile::Club),
      expertUnlock(false), expertFlashHz(3.0), atmosphereAvailable(true),
      harmonicColor(false), moment(Moment::None), momentStartMs(0),
      momentLengthSec(0), nightPhase(-1)
{
}

/*****************************************************************************
 * Director
 *****************************************************************************/

Director::Director()
    : m_rig(NULL)
{
    reset();
}

void Director::reset()
{
    m_intent = ShowIntent();
    m_look = Look::Idle;
    m_lookSerial = 1;
    m_lookStartMs = 0;
    m_lookStartBeat = 0;
    m_section = SectionType::Silence;
    m_sectionOccurrence = 0;
    m_sectionStartBeat = 0;
    m_sectionStartMs = 0;
    m_trackKey.clear();
    m_trackStartMs = 0;
    m_trackStartBeat = 0;
    m_palette = *paletteById(QStringLiteral("SUNSET"));
    m_paletteId = m_palette.id;
    m_escalation = 1;
    m_bridgeBeforeChorus = false;
    m_peakCount = 0;
    m_lastDropVariant = -1;
    m_dropsSinceVariantD = 2;
    m_signature = Look::Count;
    m_signatureUntilBeat = -1;
    m_lastTunnelBeat = -1e9;
    m_lastStormBeat = -1e9;
    m_stormThisTrack = false;
    m_lastSignalMs = -1e12;
    m_idle = true;
    m_firstSignalMs = -1;
    m_lastDecisionMs = -1;
    m_buildStartBeat = 0;
    m_riserConfirmed = false;
    m_lastRiserMs = -1e12;
    m_inCut = false;
    m_cutStartMs = 0;
    m_pendingDropAtBeat = -1;
    m_plannedHitMs = -1;
    m_lastHitMs = -1e12;
    m_suckUntilMs = -1;
    m_lastBarCounted = -1e9;
    m_accentsThisBar = 0;
    m_lastFullWhiteBeat = -1e9;
    m_lastAudienceSweepBeat = -1e9;
    m_trackEnergyPeak = 0;
    m_rng = 0x9E3779B9u;
    m_lastSmallVarBar = -1;
    m_lastBigVarBar = -1;
    m_varDir = 0;
    m_varMirrorSwap = false;
    m_varPattern = 0;
    m_varStepScale = 1.0;
    m_varPrism = false;
    m_varSparkle = 1.0;
    m_varStepMode = true;
    m_varPosFamily = 0;
    m_varSplitSwap = false;
    m_varPixelFamily = 0;
    m_varStill = false;
    m_varStillUntilBar = -1;
    m_varGobo = 0;
    m_varShape = 0;
    m_phraseBigUsed = -1;
    m_blinderHits.clear();
    m_lastBlinderMs = -1e12;
    m_lastBlinderPhrase = -1;
    m_strobeIntervals.clear();
    m_strobePauseUntilMs = 0;
    m_lastFogMs = -1e12;
    m_fogUntilMs = 0;
    m_lastHazeBurstMs = -1e12;
    m_engineStartMs = -1;
    m_fullWhite.clear();
    m_memory.clear();
    m_lastMaster.clear();
    m_lastTransitionMs = -1e12;
    m_log.clear();
}

double Director::variationRandom()
{
    // xorshift32
    quint32 x = m_rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    m_rng = x ? x : 0x9E3779B9u;
    return double(m_rng & 0xFFFFFF) / double(0x1000000);
}

void Director::logDecision(const QString &text, double nowMs)
{
    m_log.prepend(QStringLiteral("%1s %2").arg(nowMs / 1000.0, 0, 'f', 1).arg(text));
    while (m_log.size() > 40)
        m_log.removeLast();
}

/*****************************************************************************
 * Controls (concept 18)
 *****************************************************************************/

bool Director::control(const ControlCommand &cmd, double nowMs, QString *error)
{
    const QString c = cmd.control;
    if (c == "GRAND_MASTER")
        m_ov.grandMaster = clamp01(cmd.value > 1.0 ? cmd.value / 100.0 : cmd.value);
    else if (c == "BLACKOUT")
    {
        m_ov.blackout = cmd.state;
        m_ov.fullBlackout = cmd.state && cmd.text.compare("full", Qt::CaseInsensitive) == 0;
    }
    else if (c == "HOUSE_LIGHTS")
        m_ov.houseLights = cmd.state;
    else if (c == "STROBE")
    {
        if (cmd.state && m_ov.strobe == false)
            m_ov.strobeSinceMs = nowMs;
        m_ov.strobe = cmd.state;
    }
    else if (c == "BLINDER")
    {
        if (cmd.state && m_ov.blinder == false)
            m_ov.blinderSinceMs = nowMs;
        m_ov.blinder = cmd.state;
    }
    else if (c == "FOG")
    {
        if (cmd.state && m_ov.fog == false)
            m_ov.fogSinceMs = nowMs;
        m_ov.fog = cmd.state;
    }
    else if (c == "COLOR_LOCK")
    {
        m_ov.colorLockActive = cmd.state;
        m_ov.colorLock = cmd.text.trimmed().toUpper();
        if (m_ov.colorLock.isEmpty())
            m_ov.colorLock = m_paletteId;
    }
    else if (c == "HOLD_LOOK")
        m_ov.holdLook = cmd.state;
    else if (c == "ENERGY_BIAS")
        m_ov.energyBias = qBound(-2, int(std::round(cmd.value)), 2);
    else if (c == "EXCITEMENT")
        m_ov.excitement = clamp01(cmd.value > 1.0 ? cmd.value / 100.0 : cmd.value);
    else if (c == "FORCE_BUILD")
    {
        const int bars = int(cmd.value);
        m_ov.forceBuildBars = (bars == 4 || bars == 8 || bars == 16) ? bars : 8;
        m_ov.forceBuildStartBeat = cmd.state ? -2 : -1; // -2: start on the next downbeat
        if (cmd.state == false)
            m_ov.forceBuildBars = 0;
    }
    else if (c == "ARM_DROP")
        m_ov.armDrop = cmd.state;
    else if (c == "NEXT_VARIATION")
        m_ov.nextVariation = cmd.value >= 0.5 ? 1 : 0;
    else if (c == "DJ_SPOT")
        m_ov.djSpot = cmd.state;
    else if (c == "MOVEMENT_FREEZE")
        m_ov.movementFreeze = cmd.state;
    else if (c == "MOVEMENT_SIZE")
        m_ov.movementSize = clamp01(cmd.value > 1.0 ? cmd.value / 100.0 : cmd.value);
    else if (c == "SAFE_MODE")
        m_ov.safeMode = cmd.state;
    else if (c == "GENRE_OVERRIDE")
    {
        m_ov.genreOverride = cmd.state && cmd.text.isEmpty() == false
                && cmd.text.compare("auto", Qt::CaseInsensitive) != 0;
        if (m_ov.genreOverride)
            m_ov.genre = genreFromString(cmd.text);
    }
    else if (c == "VENUE_PROFILE")
        m_ov.venue = venueFromString(cmd.text);
    else if (c == "AUTO")
        m_ov.autoOn = cmd.state;
    else if (c == "MOMENT")
    {
        const Moment m = momentFromString(cmd.text);
        if (cmd.state && m != Moment::None)
        {
            m_ov.moment = m;
            m_ov.momentStartMs = nowMs;
            m_ov.momentLengthSec = cmd.value > 1.0 ? cmd.value : 0.0;
        }
        else
            m_ov.moment = Moment::None;
        logDecision(QStringLiteral("moment %1 %2").arg(momentName(m), cmd.state ? "on" : "off"), nowMs);
    }
    else if (c == "EXPERT_UNLOCK")
    {
        m_ov.expertUnlock = cmd.state;
        m_ov.expertFlashHz = qBound(3.0, cmd.value > 3.0 ? cmd.value : 10.0, 10.0);
    }
    else if (c == "ATMOSPHERE")
        m_ov.atmosphereAvailable = cmd.state;
    else if (c == "HARMONIC_COLOR")
        m_ov.harmonicColor = cmd.state;
    else if (c == "NIGHT_PHASE")
    {
        const QString t = cmd.text.toLower();
        m_ov.nightPhase = t.startsWith("warm") ? 0 : t.startsWith("peak") ? 1
                        : t.startsWith("clos") ? 2 : -1;
    }
    else
    {
        if (error != NULL)
            *error = QStringLiteral("unknown control '%1'").arg(c);
        return false;
    }
    return true;
}

/*****************************************************************************
 * Track level: palette, freshness
 *****************************************************************************/

Palette Director::choosePalette(const MusicState &s, const QString &trackKey) const
{
    if (m_ov.colorLockActive)
    {
        const Palette *p = paletteById(m_ov.colorLock);
        if (p != NULL)
            return *p;
    }
    if (s.annotations.palette.isEmpty() == false)
    {
        const Palette *p = paletteById(s.annotations.palette);
        if (p != NULL)
            return *p;
    }
    if (m_ov.moment == Moment::FirstDance)
        return *paletteById(QStringLiteral("GOLDEN_HOUR"));

    const double arousal = s.character.arousal >= 0.0 ? s.character.arousal : 0.5;
    double valence = s.character.valence >= 0.0 ? s.character.valence : 0.5;
    if (s.character.mode != 0 && s.character.valence < 0.0)
        valence = 0.5 + 0.12 * s.character.mode;
    GenreFamily genre = s.character.genre;
    if (m_ov.genreOverride)
        genre = m_ov.genre;
    if (s.annotations.hasGenre)
        genre = s.annotations.genre;
    const GenreParams gp = genreParams(genre);
    const QStringList bankHint = paletteIdsForBank(s.character.lightingBank);

    QStringList recent;
    for (int i = 0; i < qMin(2, m_memory.size()); i++)
        recent << m_memory.at(i).palette;

    struct Scored { const Palette *p; double score; double dist; };
    QList<Scored> scored;
    const quint32 seed = hashStr(trackKey);
    for (const Palette &p : paletteLibrary())
    {
        const double dist = qSqrt((p.valence - valence) * (p.valence - valence)
                                  + (p.arousal - arousal) * (p.arousal - arousal));
        double genreScore = gp.palettes.contains(p.id) ? 0.0
                          : (p.affinity.contains(genre) ? 0.2 : 1.0);
        if (bankHint.contains(p.id))
            genreScore -= 0.8;
        const double variety = recent.contains(p.id) ? 1.0 : 0.0;
        // deterministic tie-break per track
        const double jitter = double((seed ^ hashStr(p.id)) & 0xFF) / 255.0 * 0.01;
        Scored sc = { &p, 0.6 * dist + 0.3 * genreScore + 0.1 * variety + jitter, dist };
        scored.append(sc);
    }
    std::sort(scored.begin(), scored.end(), [](const Scored &a, const Scored &b)
    { return a.score < b.score; });

    // Hard exclusion of recent palettes when an alternative is close enough
    const Scored *best = &scored.first();
    if (recent.contains(best->p->id))
    {
        for (const Scored &sc : scored)
        {
            if (recent.contains(sc.p->id) == false && sc.score - best->score <= 0.15)
            {
                best = &sc;
                break;
            }
        }
    }
    Palette chosen = *best->p;
    if (m_ov.harmonicColor && s.character.key.isEmpty() == false)
        chosen = harmonicPalette(s.character.key, chosen);
    return chosen;
}

void Director::onTrackChange(const MusicState &s, double nowMs)
{
    // freshness memory of the previous track
    if (m_trackKey.isEmpty() == false)
    {
        TrackMemory mem;
        mem.palette = m_paletteId;
        if (m_lastDropVariant >= 0)
            mem.dropVariants << m_lastDropVariant;
        if (m_stormThisTrack)
            mem.signatures << QStringLiteral("STROBE_STORM");
        m_memory.prepend(mem);
        while (m_memory.size() > qMax(1, m_params.freshnessMemory))
            m_memory.removeLast();
    }
    m_trackKey = s.trackKey;
    m_trackStartMs = nowMs;
    m_trackStartBeat = s.clock.beatPos;
    m_palette = choosePalette(s, s.trackKey);
    m_paletteId = m_palette.id;
    m_peakCount = 0;
    m_stormThisTrack = false;
    m_bridgeBeforeChorus = false;
    m_signature = Look::Count;
    m_signatureUntilBeat = -1;
    m_trackEnergyPeak = 0;
    m_pendingDropAtBeat = -1;
    m_plannedHitMs = -1;
    if (m_ov.moment == Moment::SlowSong || m_ov.moment == Moment::LastSong)
    {
        // track-scoped moments end with the track they started in
        if (nowMs - m_ov.momentStartMs > 5000.0)
            m_ov.moment = Moment::None;
    }
    // Variation: deterministic per track at T2+, random otherwise.
    m_rng = s.tier >= 2 ? hashStr(s.trackKey) : (hashStr(s.trackKey) ^ quint32(nowMs));
    m_varDir = 0;
    m_varPattern = 0;
    m_varPosFamily = 0;
    m_varPixelFamily = 0;
    m_varGobo = 0;
    m_varShape = int(variationRandom() * 3.0);
    if (m_ov.colorLockActive == false)
        m_ov.colorLock.clear();
    logDecision(QStringLiteral("track '%1' palette %2 tier T%3 genre %4")
                .arg(s.track.title, m_paletteId).arg(s.tier).arg(genreName(s.character.genre)), nowMs);
}

/*****************************************************************************
 * Look selection
 *****************************************************************************/

Look Director::lookForState(const MusicState &s, int band, bool &reduced)
{
    reduced = false;
    if (s.signal == false)
        return Look::Idle;
    if (m_inCut)
        return Look::CutBlack;

    const double beat = s.clock.beatPos;
    const int bpb = qMax(1, s.clock.beatsPerBar);

    // forced build / armed drop sequences
    if (m_ov.forceBuildBars > 0 && m_ov.forceBuildStartBeat >= 0)
        return Look::Build;

    // running signature look
    if (m_signature != Look::Count && beat < m_signatureUntilBeat)
        return m_signature;
    m_signature = Look::Count;

    Look look;
    switch (s.section.type)
    {
    case SectionType::Silence: look = Look::Idle; break;
    case SectionType::Intro: look = Look::Intro; break;
    case SectionType::Verse: look = Look::Verse; break;
    case SectionType::PreChorus: look = Look::PreChorus; break;
    case SectionType::Build: look = Look::Build; break;
    case SectionType::Drop: look = Look::DropDrive; break;
    case SectionType::Chorus: look = Look::Chorus; break;
    case SectionType::Groove: look = Look::Groove; break;
    case SectionType::Breakdown: look = Look::Breakdown; break;
    case SectionType::Bridge: look = Look::Bridge; break;
    case SectionType::Solo: look = Look::Solo; break;
    case SectionType::Outro: look = Look::Outro; break;
    case SectionType::Unknown:
    default:
        // energy-band looks (20.2)
        if (band <= 1) look = s.energy.lowPresence < 0.3 ? Look::Breakdown : Look::Intro;
        else if (band == 2) look = Look::Verse;
        else if (band == 3) look = Look::Groove;
        else if (band == 4) look = s.vocalPresence > 0.6 ? Look::Chorus : Look::DropDrive;
        else look = Look::DropDrive;
        break;
    }
    if (s.section.inferred && look == Look::DropDrive && band <= 4)
        reduced = true;

    GenreFamily genre = m_ov.genreOverride ? m_ov.genre : s.character.genre;
    if (s.annotations.hasGenre)
        genre = s.annotations.genre;
    if (m_ov.moment == Moment::SlowSong)
        genre = GenreFamily::Ballad;

    // Vocal-only passage (11.13) and sing-along (11.7, T3)
    if (s.vocalPresence > 0.75 && s.energy.lowPresence < 0.15 && band <= 2
            && (look == Look::Verse || look == Look::Breakdown || look == Look::Intro))
        look = Look::VocalFocus;
    if (s.tier >= 3 && look == Look::Chorus && s.vocalPresence > 0.6 && s.energy.lowPresence < 0.2)
        look = Look::Singalong;

    // Signature looks
    const double barBeats = bpb;
    if ((look == Look::Groove || look == Look::DropDrive) && band >= 4
            && (genre == GenreFamily::Techno || genre == GenreFamily::Hard)
            && s.clock.isPhraseStart && beat - m_lastTunnelBeat >= 48 * barBeats
            && m_ov.atmosphereAvailable && (m_intent.atmosphere || m_rig == NULL))
    {
        m_signature = Look::TechnoTunnel;
        m_signatureUntilBeat = beat + (variationRandom() < 0.5 ? 8 : 16) * barBeats;
        m_lastTunnelBeat = beat;
        return m_signature;
    }
    const GenreParams gp = blendGenre(genre, m_ov.genreOverride ? 1.0 : s.character.genreConfidence);
    if (look == Look::DropDrive && band >= 5 && m_stormThisTrack == false
            && s.clock.isPhraseStart && s.section.occurrence >= 2 && gp.strobe >= 0.5
            && beat - m_lastStormBeat >= 32 * barBeats && s.annotations.noStrobe == false
            && m_ov.safeMode == false)
    {
        const VenueParams vp = venueParams(m_ov.venue);
        if (strobeAvailable(vp.maxContinuousStrobe, s.nowMs, band, s))
        {
            m_signature = Look::StrobeStorm;
            const double beats = vp.maxContinuousStrobe / s.clock.beatSec();
            m_signatureUntilBeat = beat + qMax(2.0, std::floor(beats));
            m_lastStormBeat = beat;
            m_stormThisTrack = true;
            return m_signature;
        }
    }
    if ((look == Look::Breakdown && band <= 1 && (genre == GenreFamily::Rock))
            || (look == Look::Intro && genre == GenreFamily::Rock && s.energy.lowPresence < 0.2
                && band <= 1))
        look = Look::Lightning;
    if (look == Look::Groove && band >= 3
            && (genre == GenreFamily::Party
                || (genre == GenreFamily::House && s.character.tags.join(" ").toLower().contains("disco"))))
        look = Look::RetroDisco;
    return look;
}

/*****************************************************************************
 * Look cards (section 11, 21, 24.6)
 *****************************************************************************/

void Director::buildLook(ShowIntent &in, Look look, const MusicState &s, int band, bool reduced)
{
    for (int r = 0; r < RoleCount; r++)
        in.roles[r] = RoleLook();
    auto R = [&in](Role role) -> RoleLook & { return in.roles[int(role)]; };
    auto set = [&in](Role role, double intensity, Slot slot) -> RoleLook &
    {
        RoleLook &l = in.roles[int(role)];
        l.active = true;
        l.intensity = intensity;
        l.slot = slot;
        return l;
    };

    const int esc = in.escalation;
    const double escGain = esc >= 3 ? 1.2 : (esc == 2 ? 1.1 : 1.0);
    const double vocal = s.vocalPresence;
    const bool vocalOn = vocal > 0.5;
    const double beatSec = s.clock.beatSec();
    const int bpb = qMax(1, s.clock.beatsPerBar);
    const double bars = in.sectionBars;
    const int phraseLen = qMax(1, s.clock.phraseLen);
    const int phraseIdx = int(bars / phraseLen);
    const bool beatIntro = s.energy.lowPresence >= 0.3 && s.clock.confidence >= 0.5;
    const GenreFamily genre = in.genre;
    const bool rock = genre == GenreFamily::Rock;
    const bool party = genre == GenreFamily::Party || genre == GenreFamily::Pop
            || genre == GenreFamily::House;
    double progress = s.section.progress;
    if (progress < 0.0)
        progress = clamp01(bars / 16.0);

    in.rhythmOff = false;
    in.freqToHeight = band >= 2;

    switch (look)
    {
    case Look::Idle:
    {
        RoleLook &air = set(Role::Air, 0.1, Slot::P1);
        air.preset = in.atmosphere ? PositionPreset::Sky : PositionPreset::Walls;
        air.gobo = GoboCategory::Breakup;
        air.goboRotate = true;
        air.softFocus = true;
        set(Role::Wash, 0.2, Slot::P1).satScale = 0.6;
        set(Role::Back, 0.18, Slot::P1);
        RoleLook &px = set(Role::Pixel, 0.22, Slot::P1);
        px.pixel = PixelEffect::GradientRoll;
        px.slot2 = Slot::P3;
        px.pixelBeats = 30.0 / beatSec;
        RoleLook &amb = set(Role::Ambient, 0.4, Slot::P1);
        amb.slot2 = Slot::P3;
        amb.split = SplitMode::Side;
        RoleLook &warm = set(Role::Warm, 0.25, Slot::WarmWhite);
        warm.breathDepth = 0.15;
        warm.breathBars = 4;
        in.rhythmOff = true;
        break;
    }
    case Look::Intro:
    {
        // progressive reveal: one layer per phrase (beat intro)
        const int layers = beatIntro ? phraseIdx : 3;
        RoleLook &amb = set(Role::Ambient, 0.3, Slot::P1);
        Q_UNUSED(amb)
        RoleLook &back = set(Role::Back, 0.5, Slot::P1);
        if (beatIntro && layers >= 3)
            back.kickDepth = 0.25;
        RoleLook &warm = set(Role::Warm, beatIntro ? 0.3 : 0.45, Slot::WarmWhite);
        if (beatIntro == false)
        {
            warm.breathDepth = 0.25;
            warm.breathBars = 2;
        }
        if (layers >= 1)
        {
            RoleLook &px = set(Role::Pixel, 0.35, Slot::P1);
            px.pixel = beatIntro ? PixelEffect::Chase : PixelEffect::Breath;
            px.pixelBeats = beatIntro ? 1.0 : 8.0;
        }
        if (layers >= 2)
        {
            RoleLook &air = set(Role::Air, 0.35, Slot::P1);
            air.shape = (m_varShape % 2) ? MoveShape::PanSweep : MoveShape::TiltSweep;
            air.cycleBeats = 24;
            air.size = 0.4;
            air.mirror = true;
            air.preset = PositionPreset::CrowdCenter;
            air.gobo = GoboCategory::Geometric;
        }
        RoleLook &wash = set(Role::Wash, layers >= 2 ? 0.3 : 0.2, Slot::P1);
        if (beatIntro && layers >= 3)
            wash.kickDepth = 0.18;
        if (vocalOn && beatIntro == false)
            set(Role::Focus, 0.4, Slot::WarmWhite);
        break;
    }
    case Look::Verse:
    {
        RoleLook &air = set(Role::Air, 0.5 * escGain, Slot::P1);
        air.shape = (m_varShape % 2) ? MoveShape::Figure8 : MoveShape::PanSweep;
        air.cycleBeats = 12;
        air.size = esc >= 2 ? 0.48 : 0.4;
        air.phaseSpread = 0.5;
        air.preset = PositionPreset::CrowdCenter;
        air.gobo = GoboCategory::Geometric;
        RoleLook &wash = set(Role::Wash, 0.5 * escGain, Slot::P1);
        if (esc >= 2)
            wash.kickDepth = 0.15;
        RoleLook &back = set(Role::Back, 0.5 * escGain, Slot::P1);
        back.kickDepth = 0.3;
        back.snareAccent = 0.15;
        RoleLook &px = set(Role::Pixel, 0.4 * escGain, Slot::P1);
        px.pixel = (m_varPixelFamily % 2) ? PixelEffect::Wave : PixelEffect::Chase;
        px.pixelBeats = (esc >= 2 ? 4.0 : 8.0);
        px.hatSparkle = band >= 3 ? 0.2 : 0.0;
        set(Role::Ambient, 0.4, Slot::P1);
        RoleLook &warm = set(Role::Warm, 0.4, Slot::WarmWhite);
        if (rock)
            warm.downbeatBump = true;
        else
        {
            warm.breathDepth = 0.15;
            warm.breathBars = 2;
        }
        if (vocalOn)
            set(Role::Focus, 0.5, Slot::WarmWhite);
        if (party && band >= 3)
        {
            RoleLook &fx = set(Role::Fx, 0.6, Slot::P1);
            fx.motor = 1;
        }
        break;
    }
    case Look::PreChorus:
    {
        const double p = progress;
        RoleLook &air = set(Role::Air, lerp(0.5, 0.7, p), Slot::P1);
        air.shape = MoveShape::FanBreath;
        air.formation = Formation::Fan;
        air.size = lerp(0.5, 0.2, p);
        air.cycleBeats = lerp(8, 4, p);
        air.narrow = true;
        air.tint = p >= 0.5 ? 0.5 : 0.25;
        air.slot2 = Slot::P2;
        air.preset = PositionPreset::CrowdCenter;
        RoleLook &wash = set(Role::Wash, lerp(0.5, 0.7, p), Slot::P1);
        wash.tint = p * 0.6;
        wash.kickDepth = 0.35;
        RoleLook &back = set(Role::Back, 0.6, Slot::P1);
        back.kickDepth = 0.3;
        back.snareAccent = 0.2;
        RoleLook &px = set(Role::Pixel, 0.5, Slot::P1);
        px.pixel = PixelEffect::FillProgress;
        px.fill = 0.7 * p;
        px.tint = p;
        px.snareAccent = 0.25;
        set(Role::Ambient, 0.4, Slot::P1);
        RoleLook &warm = set(Role::Warm, lerp(0.4, 0.6, p), Slot::WarmWhite);
        warm.ramp = p;
        break;
    }
    case Look::Build:
    {
        // handled per phase in handleBuild; here the phase A/B cards
        const double p = in.buildProgress;
        const bool phaseB = in.buildPhase >= 2;
        RoleLook &air = set(Role::Air, phaseB ? lerp(0.7, 1.0, (p - 0.5) / 0.45) : lerp(0.5, 0.7, p / 0.5), Slot::P1);
        air.formation = phaseB ? Formation::FollowTarget : Formation::Converge;
        air.shape = MoveShape::TiltSweep;
        air.cycleBeats = phaseB ? lerp(4, 2, (p - 0.5) / 0.45) : lerp(8, 4, p / 0.5);
        air.size = phaseB ? 0.12 : 0.2;
        air.narrow = true;
        air.preset = phaseB ? PositionPreset::Sky : PositionPreset::CrowdCenter;
        air.tint = clamp01(p);
        air.slot2 = Slot::P2;
        RoleLook &wash = set(Role::Wash, phaseB ? lerp(0.4, 0.7, (p - 0.5) / 0.45) : 0.4, Slot::P1);
        wash.tint = phaseB ? clamp01((p - 0.5) / 0.4) : p;
        wash.slot2 = Slot::P2;
        RoleLook &back = set(Role::Back, 0.5, Slot::P1);
        if (s.energy.lowPresence > 0.35)
            back.kickDepth = 0.3;
        RoleLook &px = set(Role::Pixel, phaseB ? 0.8 : 0.6, Slot::P1);
        px.pixel = PixelEffect::FillProgress;
        px.fill = phaseB ? lerp(0.5, 1.0, (p - 0.5) / 0.45) : p;
        px.tint = p;
        // chase step halves every 4 bars
        const int halvings = qBound(0, int(bars / 4), 3);
        px.pixelBeats = 2.0 / std::pow(2.0, halvings);
        RoleLook &amb = set(Role::Ambient, 0.4, Slot::P1);
        amb.tint = p;
        RoleLook &warm = set(Role::Warm, phaseB ? lerp(0.4, 0.8, (p - 0.5) / 0.45) : lerp(0.2, 0.4, p / 0.5),
                             Slot::WarmWhite);
        warm.ramp = p;
        if (phaseB && esc >= 2 && (in.venue == VenueProfile::Club || in.venue == VenueProfile::Stage)
                && s.section.barsToBoundary >= 0 && s.section.barsToBoundary <= 2)
            set(Role::Blinder, 0.3 * (1.0 - s.section.barsToBoundary / 2.0), Slot::WarmWhite);
        if (party || genre == GenreFamily::Edm)
        {
            RoleLook &fx = set(Role::Fx, 0.0, Slot::P2);
            fx.motor = phaseB ? 3 : 2;
        }
        break;
    }
    case Look::PredropSuck:
    case Look::CutBlack:
    {
        // everything to the ambient floor; movers pre-position in the dark
        RoleLook &air = R(Role::Air);
        air.active = true;
        air.intensity = 0.0;
        air.formation = Formation::Fan;
        air.preset = PositionPreset::FanOut;
        air.prism = true;
        air.gobo = GoboCategory::Open;
        in.moveInDark = true;
        in.rhythmOff = true;
        break;
    }
    case Look::DropDrive:
    {
        const double depthScale = reduced ? 0.8 : 1.0;
        const bool halfTime = in.genreParams.halfTime;
        RoleLook &air = set(Role::Air, 0.9 * escGain, Slot::P2);
        if (m_varStepMode)
        {
            air.shape = MoveShape::Step;
            air.steps = { PositionPreset::FanOut, PositionPreset::FanIn, PositionPreset::Sky,
                          PositionPreset::CrowdCenter };
            air.stepBeats = halfTime ? 4.0 : (esc >= 2 ? bpb * 0.5 : bpb);
        }
        else
        {
            air.shape = (m_varShape % 2) ? MoveShape::Ballyhoo : MoveShape::Figure8;
            air.cycleBeats = halfTime ? 8 : 3;
            air.size = 0.6;
            air.phaseSpread = 0.5;
        }
        air.narrow = true;
        air.prism = m_varPrism;
        air.snareAccent = band >= 5 ? 0.8 : 0.0;
        air.gobo = GoboCategory::Open;
        RoleLook &wash = set(Role::Wash, 0.85 * escGain, Slot::P2);
        wash.kickDepth = (halfTime ? 0.5 : 0.7) * depthScale;
        wash.kickEnv = Envelope::Pulse;
        wash.snareAlternate = true;
        wash.snareAccent = 0.3;
        wash.slot2 = Slot::P1;
        wash.split = m_varSplitSwap ? SplitMode::Side : SplitMode::None;
        if (halfTime)
            wash.bassFollow = 0.7;
        RoleLook &back = set(Role::Back, 0.8 * escGain, Slot::P2);
        back.kickDepth = 0.5 * depthScale;
        back.kickPattern = AltPattern::LeftRight;
        back.pixel = PixelEffect::Bounce;
        back.pixelBeats = 1.0;
        RoleLook &px = set(Role::Pixel, 0.9 * escGain, Slot::P2);
        px.pixel = (m_varPixelFamily % 2) ? PixelEffect::Alternate : PixelEffect::Chase;
        px.pixelBeats = 0.25;
        px.kickDepth = 0.5 * depthScale;
        px.snareAccent = 0.6;
        px.hatSparkle = 0.4 * m_varSparkle;
        px.slot2 = Slot::Acc;
        RoleLook &amb = set(Role::Ambient, 0.65, Slot::P2);
        amb.kickDepth = in.freqToHeight ? 0.3 : 0.0; // uplights pulse (LOW)
        RoleLook &warm = set(Role::Warm, 0.5, Slot::WarmWhite);
        warm.kickDepth = 0.5;
        warm.kickEnv = Envelope::Afterglow;
        warm.kickHalf = s.clock.bpm > m_params.tungstenBumpMaxBpm;
        if (genre != GenreFamily::Techno && genre != GenreFamily::Hard)
        {
            RoleLook &fx = set(Role::Fx, 0.9, Slot::P2);
            fx.motor = band >= 5 ? 3 : 2;
        }
        if (reduced)
            in.blindersAllowed = false;
        if (esc >= 3)
            air.whiteMix = 0.1;
        break;
    }
    case Look::Chorus:
    {
        RoleLook &air = set(Role::Air, 0.8 * escGain, Slot::P2);
        air.shape = (m_varShape == 0) ? MoveShape::Figure8 : (m_varShape == 1 ? MoveShape::Circle : MoveShape::Ballyhoo);
        air.cycleBeats = 6;
        air.size = 0.6;
        air.mirror = true;
        air.preset = in.audienceBeams ? PositionPreset::AudienceSweep : PositionPreset::Sky;
        air.slot2 = Slot::P1;
        air.split = SplitMode::OddEven;
        if (esc >= 2)
            air.snareAccent = 0.5;
        RoleLook &wash = set(Role::Wash, 0.8 * escGain, Slot::P2);
        wash.kickDepth = 0.5;
        wash.snareAlternate = true;
        wash.snareAccent = 0.3;
        wash.preset = PositionPreset::CrowdCenter;
        RoleLook &back = set(Role::Back, 0.8, Slot::P2);
        back.slot2 = Slot::P1;
        back.split = SplitMode::Side;
        back.kickDepth = 0.4;
        RoleLook &px = set(Role::Pixel, 0.7 * escGain, Slot::P2);
        px.pixel = (m_varPixelFamily % 2) ? PixelEffect::SplitColor : PixelEffect::Wave;
        px.slot2 = Slot::P1;
        px.pixelBeats = 8;
        px.hatSparkle = 0.3 * m_varSparkle;
        set(Role::Ambient, 0.6, Slot::P2);
        RoleLook &warm = set(Role::Warm, 0.7, Slot::WarmWhite);
        warm.downbeatBump = true;
        if (vocalOn)
            set(Role::Focus, 0.6, Slot::WarmWhite);
        if (party)
        {
            RoleLook &fx = set(Role::Fx, 0.8, Slot::P2);
            fx.motor = 2;
        }
        // sing-along audience light: last 4 bars (STAGE/EVENT)
        if ((in.venue == VenueProfile::Stage || in.venue == VenueProfile::Event) && s.tier >= 2
                && s.section.barsToBoundary >= 0 && s.section.barsToBoundary <= 4 && esc >= 2)
            set(Role::Blinder, 0.35, Slot::WarmWhite);
        if (esc >= 3)
            in.hueShift += 30.0 * (s.hasEvent(EventType::KeyChange) || m_bridgeBeforeChorus ? 1.0 : 0.0);
        break;
    }
    case Look::Groove:
    {
        RoleLook &air = set(Role::Air, 0.7 * escGain, Slot::P1);
        if (m_varStepMode && band >= 3 && esc >= 2)
        {
            air.shape = MoveShape::Step;
            air.steps = { PositionPreset::CrowdCenter, PositionPreset::Sky, PositionPreset::FanOut };
            air.stepBeats = bpb * 2.0;
        }
        else
        {
            air.shape = (m_varShape % 2) ? MoveShape::TiltSweep : MoveShape::PanSweep;
            air.cycleBeats = 12;
            air.size = 0.45;
            air.phaseSpread = m_varMirrorSwap ? 0.0 : 0.3;
        }
        air.formation = in.atmosphere ? Formation::Parallel : Formation::None;
        air.snareAccent = band >= 4 ? 0.5 : 0.0;
        air.gobo = GoboCategory::Rotating;
        air.goboRotate = true;
        air.slot2 = Slot::Acc;
        RoleLook &wash = set(Role::Wash, 0.6, Slot::P1);
        wash.kickDepth = 0.5;
        RoleLook &back = set(Role::Back, 0.6, Slot::P1);
        back.kickDepth = 0.3;
        RoleLook &px = set(Role::Pixel, 0.6, Slot::P1);
        px.pixel = (m_varPixelFamily % 2) ? PixelEffect::Comet : PixelEffect::Chase;
        px.pixelBeats = 1.0;
        px.hatSparkle = 0.5 * m_varSparkle;
        px.slot2 = Slot::Acc;
        set(Role::Ambient, 0.45, Slot::P1);
        RoleLook &warm = set(Role::Warm, 0.35, Slot::WarmWhite);
        warm.pixel = PixelEffect::Chase;
        warm.pixelBeats = 1.0;
        if (genre == GenreFamily::House || party)
        {
            RoleLook &fx = set(Role::Fx, 0.7, Slot::P1);
            fx.motor = 1;
        }
        break;
    }
    case Look::Breakdown:
    {
        const bool sad = s.character.valence >= 0.0 && s.character.valence < 0.45;
        RoleLook &air = set(Role::Air, 0.4, sad ? Slot::P3 : Slot::P1);
        air.formation = Formation::SharedShape;
        air.shape = MoveShape::Circle;
        air.cycleBeats = 24;
        air.size = 0.7;
        air.preset = in.atmosphere ? PositionPreset::Sky : PositionPreset::Walls;
        air.gobo = GoboCategory::Breakup;
        air.goboRotate = true;
        air.softFocus = true;
        air.satScale = sad ? 0.75 : 1.0;
        RoleLook &wash = set(Role::Wash, 0.3, Slot::P1);
        wash.slot2 = Slot::P3;
        wash.split = SplitMode::Side;
        wash.breathDepth = 0.35;
        wash.breathBars = 2;
        set(Role::Back, 0.5, Slot::P3);
        RoleLook &px = set(Role::Pixel, 0.3, Slot::P1);
        px.pixel = PixelEffect::GradientRoll;
        px.slot2 = Slot::P3;
        px.pixelBeats = 16;
        px.hatSparkle = 0.1;
        set(Role::Ambient, 0.3, Slot::P3);
        RoleLook &warm = set(Role::Warm, 0.4, Slot::WarmWhite);
        warm.breathDepth = 0.4;
        warm.breathBars = 4;
        if (vocalOn)
            set(Role::Focus, 0.6, Slot::WarmWhite);
        if (in.venue == VenueProfile::Stage)
            set(Role::Blinder, 0.15, Slot::WarmWhite);
        in.rhythmOff = true;
        in.wideBeams = true;
        // exit to BUILD: the last 2 bars already gather (T2+)
        if (s.tier >= 2 && s.section.nextType == SectionType::Build
                && s.section.barsToBoundary >= 0 && s.section.barsToBoundary <= 2)
        {
            air.formation = Formation::Converge;
            air.preset = PositionPreset::CrowdCenter;
        }
        break;
    }
    case Look::Bridge:
    {
        RoleLook &air = set(Role::Air, 0.55, Slot::P3);
        air.shape = MoveShape::Lissajous;
        air.cycleBeats = 12;
        air.size = 0.5;
        air.preset = in.atmosphere ? PositionPreset::Walls : PositionPreset::Floor;
        air.formation = Formation::ZoneSweep;
        air.gobo = GoboCategory::Breakup;
        RoleLook &wash = set(Role::Wash, 0.5, Slot::P3);
        wash.kickDepth = 0.25;
        RoleLook &back = set(Role::Back, 0.5, Slot::P3);
        back.kickDepth = 0.2;
        RoleLook &px = set(Role::Pixel, 0.5, Slot::P3);
        px.pixel = PixelEffect::Bounce;
        px.pixelBeats = 2;
        set(Role::Ambient, 0.4, Slot::P3);
        set(Role::Warm, 0.4, Slot::WarmWhite);
        break;
    }
    case Look::Solo:
    {
        RoleLook &focus = set(Role::Focus, 0.8, Slot::WarmWhite);
        focus.formation = Formation::Converge;
        RoleLook &air = set(Role::Air, 0.3, Slot::P2);
        air.formation = Formation::Converge;
        air.narrow = true;
        RoleLook &wash = set(Role::Wash, 0.5, Slot::P2);
        wash.kickDepth = 0.3;
        RoleLook &back = set(Role::Back, 0.5, Slot::P2);
        back.kickDepth = 0.3;
        RoleLook &px = set(Role::Pixel, 0.5, Slot::P2);
        px.pixel = PixelEffect::Wave;
        px.pixelBeats = lerp(8, 2, s.energy.brightness);
        set(Role::Ambient, 0.3, Slot::P2);
        RoleLook &warm = set(Role::Warm, 0.4, Slot::WarmWhite);
        if (rock)
            warm.kickDepth = 0.5;
        in.focusPoint = m_rig != NULL ? m_rig->djHead() : QVector3D(0, -0.5f, 1.7f);
        break;
    }
    case Look::Outro:
    {
        // reverse progressive reveal: rhythm first, then AIR, then PIXEL
        const int removed = phraseIdx;
        RoleLook &air = set(Role::Air, removed >= 2 ? 0.0 : 0.4, Slot::P1);
        air.shape = MoveShape::PanSweep;
        air.cycleBeats = qMin(32.0, 8.0 * std::pow(2.0, removed));
        air.size = 0.3;
        air.preset = PositionPreset::Home;
        RoleLook &wash = set(Role::Wash, 0.4, Slot::P1);
        RoleLook &back = set(Role::Back, 0.45, Slot::P1);
        if (removed == 0)
        {
            wash.kickDepth = 0.25;
            back.kickDepth = 0.25;
        }
        RoleLook &px = set(Role::Pixel, removed >= 3 ? 0.0 : 0.35, Slot::P1);
        px.pixel = PixelEffect::GradientRoll;
        px.pixelBeats = 16;
        set(Role::Ambient, 0.35, Slot::P1);
        set(Role::Warm, 0.35, Slot::WarmWhite);
        break;
    }
    case Look::TechnoTunnel:
    {
        RoleLook &air = set(Role::Air, 0.9, Slot::P1);
        air.formation = Formation::Converge;
        air.shape = MoveShape::TiltSweep;
        air.cycleBeats = 16;
        air.size = 0.1;
        air.narrow = true;
        air.whiteMix = (m_varSplitSwap ? 1.0 : 0.0);
        air.phaseSpread = 0.0;
        RoleLook &wash = set(Role::Wash, 0.3, Slot::P1);
        wash.kickDepth = 0.8;
        wash.kickPattern = AltPattern::Unison;
        set(Role::Back, 0.15, Slot::P1);
        RoleLook &px = set(Role::Pixel, 0.7, Slot::P1);
        px.pixel = PixelEffect::Chase;
        px.pixelBeats = 1.0;
        px.kickDepth = 0.8;
        set(Role::Ambient, 0.08, Slot::P1);
        in.focusPoint = m_rig != NULL ? m_rig->danceFloorCenter() + QVector3D(0, 0, 2.5f)
                                      : QVector3D(0, 3, 2.5f);
        break;
    }
    case Look::StrobeStorm:
    {
        RoleLook &air = set(Role::Air, 0.9, Slot::Acc);
        air.shape = MoveShape::Step;
        air.steps = { PositionPreset::Sky, PositionPreset::FanIn };
        air.stepBeats = 1.0;
        air.whiteMix = 1.0;
        set(Role::Wash, 0.0, Slot::P2);
        set(Role::Back, 0.0, Slot::P2);
        RoleLook &px = set(Role::Pixel, 0.0, Slot::Acc);
        px.pixel = PixelEffect::SegmentStrobe;
        set(Role::Ambient, 0.15, Slot::P2);
        in.rhythmOff = true;
        break;
    }
    case Look::Lightning:
    {
        RoleLook &air = set(Role::Air, 0.15, Slot::P3);
        air.preset = PositionPreset::Sky;
        air.shape = MoveShape::PanSweep;
        air.cycleBeats = 32;
        air.size = 0.3;
        set(Role::Wash, 0.15, Slot::P3);
        set(Role::Back, 0.2, Slot::P3);
        set(Role::Pixel, 0.12, Slot::P3);
        set(Role::Ambient, 0.15, Slot::P3);
        set(Role::Warm, 0.1, Slot::WarmWhite);
        in.rhythmOff = true;
        break;
    }
    case Look::Singalong:
    {
        RoleLook &air = set(Role::Air, 0.5, Slot::P2);
        air.preset = PositionPreset::Sky;
        RoleLook &wash = set(Role::Wash, 0.45, Slot::WarmWhite);
        wash.preset = PositionPreset::CrowdCenter;
        set(Role::Blinder, 0.35, Slot::WarmWhite);
        RoleLook &px = set(Role::Pixel, 0.4, Slot::P2);
        px.pixel = PixelEffect::Wave;
        px.pixelBeats = 16;
        set(Role::Focus, 0.6, Slot::WarmWhite);
        set(Role::Ambient, 0.4, Slot::P2);
        set(Role::Warm, 0.5, Slot::WarmWhite);
        in.rhythmOff = true;
        break;
    }
    case Look::VocalFocus:
    {
        set(Role::Focus, 0.7, Slot::WarmWhite).formation = Formation::Converge;
        set(Role::Air, 0.15, Slot::P1);
        set(Role::Wash, 0.15, Slot::P1);
        set(Role::Back, 0.15, Slot::P1);
        set(Role::Pixel, 0.12, Slot::P1);
        set(Role::Ambient, 0.15, Slot::P1);
        set(Role::Warm, 0.2, Slot::WarmWhite);
        in.rhythmOff = true;
        in.freezeMovement = true;
        in.focusPoint = m_rig != NULL ? m_rig->djHead() : QVector3D(0, -0.5f, 1.7f);
        break;
    }
    case Look::RetroDisco:
    {
        RoleLook &air = set(Role::Air, 0.7, Slot::P1);
        air.gobo = GoboCategory::Rotating;
        air.goboRotate = true;
        air.shape = MoveShape::Circle;
        air.cycleBeats = 16;
        air.size = 0.5;
        RoleLook &px = set(Role::Pixel, 0.5, Slot::P1);
        px.pixel = PixelEffect::Sparkle;
        px.hatSparkle = 0.7;
        RoleLook &wash = set(Role::Wash, 0.7, Slot::P1);
        wash.kickDepth = 0.4;
        wash.tint = double(int(bars / phraseLen) % 3) / 3.0; // rotating hue per phrase
        wash.slot2 = Slot::P2;
        RoleLook &warm = set(Role::Warm, 0.5, Slot::WarmWhite);
        warm.pixel = PixelEffect::Chase;
        warm.pixelBeats = 1.0;
        set(Role::Back, 0.5, Slot::P2).kickDepth = 0.4;
        set(Role::Ambient, 0.5, Slot::P1);
        set(Role::Fx, 0.9, Slot::P1).motor = 2;
        break;
    }
    case Look::Celebration:
    {
        RoleLook &air = set(Role::Air, 0.9, Slot::P2);
        air.shape = MoveShape::Ballyhoo;
        air.cycleBeats = 4;
        air.size = 0.7;
        RoleLook &px = set(Role::Pixel, 0.8, Slot::P2);
        px.pixel = PixelEffect::CenterOut;
        px.pixelBeats = bpb;
        RoleLook &warm = set(Role::Warm, 0.8, Slot::WarmWhite);
        warm.downbeatBump = true;
        set(Role::Wash, 0.85, Slot::P2).kickDepth = 0.5;
        set(Role::Back, 0.8, Slot::P1).kickDepth = 0.4;
        set(Role::Ambient, 0.7, Slot::P2);
        set(Role::Fx, 0.9, Slot::P2).motor = 3;
        break;
    }
    case Look::Speech:
    {
        RoleLook &focus = set(Role::Focus, 0.7, Slot::WarmWhite);
        focus.formation = Formation::Converge;
        focus.gobo = GoboCategory::Open;
        set(Role::Wash, 0.3, Slot::WarmWhite);
        set(Role::Ambient, 0.3, Slot::P1);
        set(Role::Pixel, 0.2, Slot::P1);
        set(Role::Warm, 0.3, Slot::WarmWhite);
        in.rhythmOff = true;
        in.freezeMovement = true;
        in.focusPoint = m_rig != NULL ? m_rig->djHead() : QVector3D(0, -0.5f, 1.7f);
        break;
    }
    case Look::FirstDance:
    {
        RoleLook &air = set(Role::Focus, 0.5, Slot::WarmWhite);
        air.formation = Formation::Converge;
        air.gobo = GoboCategory::Breakup;
        air.goboRotate = true;
        RoleLook &wash = set(Role::Wash, 0.25, Slot::P1);
        wash.formation = Formation::Converge;
        RoleLook &px = set(Role::Pixel, 0.12, Slot::P1);
        px.pixel = PixelEffect::GradientRoll;
        px.slot2 = Slot::P2;
        px.pixelBeats = 32;
        RoleLook &warm = set(Role::Warm, 0.4, Slot::WarmWhite);
        warm.breathDepth = 0.3;
        warm.breathBars = 4;
        set(Role::Ambient, 0.3, Slot::P1);
        in.rhythmOff = true;
        in.focusPoint = m_rig != NULL ? m_rig->danceFloorCenter() : QVector3D(0, 3, 0);
        break;
    }
    case Look::Cake:
    {
        RoleLook &focus = set(Role::Focus, 0.6, Slot::WarmWhite);
        focus.formation = Formation::Converge;
        set(Role::Wash, 0.2, Slot::WarmWhite);
        RoleLook &px = set(Role::Pixel, 0.2, Slot::WarmWhite);
        px.pixel = PixelEffect::Sparkle;
        px.hatSparkle = 0.6;
        set(Role::Ambient, 0.2, Slot::WarmWhite);
        set(Role::Warm, 0.25, Slot::WarmWhite);
        in.rhythmOff = true;
        in.focusPoint = m_rig != NULL ? m_rig->danceFloorCenter() : QVector3D(0, 3, 0);
        break;
    }
    case Look::Countdown:
    case Look::Entrance:
    {
        const double p = in.buildProgress;
        RoleLook &air = set(Role::Air, lerp(0.5, 0.9, p), Slot::P1);
        air.formation = Formation::Converge;
        air.preset = PositionPreset::Sky;
        air.tint = p;
        RoleLook &px = set(Role::Pixel, 0.8, Slot::P2);
        px.pixel = PixelEffect::FillProgress;
        px.fill = p;
        RoleLook &warm = set(Role::Warm, lerp(0.2, 0.8, p), Slot::WarmWhite);
        warm.ramp = p;
        set(Role::Wash, lerp(0.3, 0.6, p), Slot::P1).tint = p;
        set(Role::Back, 0.4, Slot::P1);
        set(Role::Ambient, 0.4, Slot::P1);
        in.rhythmOff = true;
        break;
    }
    case Look::Punt:
    {
        set(Role::Wash, 0.5, Slot::WarmWhite);
        set(Role::Ambient, 0.4, Slot::P1);
        RoleLook &air = set(Role::Air, 0.3, Slot::WarmWhite);
        air.preset = PositionPreset::Home;
        set(Role::Back, 0.3, Slot::WarmWhite);
        set(Role::Warm, 0.3, Slot::WarmWhite);
        in.rhythmOff = true;
        in.freezeMovement = true;
        in.wideBeams = true;
        break;
    }
    case Look::HouseLights:
    {
        set(Role::Wash, 1.0, Slot::NeutralWhite);
        set(Role::Ambient, 1.0, Slot::NeutralWhite);
        set(Role::Back, 0.6, Slot::NeutralWhite);
        set(Role::Warm, 0.8, Slot::WarmWhite);
        set(Role::Pixel, 0.5, Slot::NeutralWhite);
        RoleLook &air = R(Role::Air);
        air.active = true;
        air.intensity = 0.0;
        air.preset = PositionPreset::Home;
        in.rhythmOff = true;
        in.freezeMovement = true;
        break;
    }
    default:
        break;
    }

    // Base intensities scale 80..120% by the energy position in the band (10)
    if (look != Look::Idle && look != Look::Speech && look != Look::HouseLights && look != Look::Punt
            && look != Look::FirstDance && look != Look::Cake && look != Look::CutBlack
            && look != Look::PredropSuck)
    {
        const int b = qBound(0, band, 5);
        const double lo = kBandEdges[b];
        const double hi = kBandEdges[b + 1];
        const double pos = clamp01((s.energy.energy - lo) / qMax(0.01, hi - lo));
        const double scale = 0.8 + 0.4 * pos;
        for (int r = 0; r < RoleCount; r++)
            if (Role(r) != Role::Atmos)
                in.roles[r].intensity = clamp01(in.roles[r].intensity * scale);
    }
    // Free running without a confident clock (7.2 rule 5)
    if (s.clock.confidence < 0.5)
    {
        in.freeRunning = true;
        for (int r = 0; r < RoleCount; r++)
        {
            RoleLook &l = in.roles[r];
            l.kickDepth = 0.0;
            l.snareAccent = 0.0;
            if (l.active && l.breathDepth <= 0.0 && (Role(r) == Role::Wash || Role(r) == Role::Back))
            {
                l.breathDepth = 0.2;
                l.breathBars = 2;
            }
            if (l.shape == MoveShape::Step)
            {
                l.shape = MoveShape::PanSweep;
                l.cycleBeats = 16;
            }
        }
    }
}

void Director::applyGenre(ShowIntent &in, const MusicState &s)
{
    Q_UNUSED(s)
    const GenreParams &g = in.genreParams;
    const double speed = qMax(0.2, g.moveSpeed);
    for (int r = 0; r < RoleCount; r++)
    {
        RoleLook &l = in.roles[r];
        l.cycleBeats = qBound(1.0, l.cycleBeats / speed, 64.0);
        l.size = clamp01(l.size * (0.6 + 0.5 * g.moveSize));
        l.kickDepth = clamp01(l.kickDepth * (0.4 + 0.75 * g.pulseDepth));
        if (Role(r) == Role::Warm)
            l.intensity = clamp01(l.intensity * (0.6 + 0.8 * g.warm));
        if (g.white > 0.6 && (Role(r) == Role::Air) && l.whiteMix < 0.3 && in.band >= 4)
            l.whiteMix = qMax(l.whiteMix, 0.25 * (g.white - 0.6) / 0.4);
    }
    // Ballad / ambient / orchestral: almost no beat coupling, long cycles
    if (in.genre == GenreFamily::Ballad || in.genre == GenreFamily::Ambient
            || in.genre == GenreFamily::Orchestral)
    {
        for (int r = 0; r < RoleCount; r++)
        {
            RoleLook &l = in.roles[r];
            l.kickDepth = qMin(l.kickDepth, 0.1);
            l.snareAccent = 0.0;
            l.cycleBeats = qMax(16.0, l.cycleBeats);
            if (l.shape == MoveShape::Step || l.shape == MoveShape::Ballyhoo)
                l.shape = MoveShape::PanSweep;
            if (Role(r) == Role::Warm && l.active)
            {
                l.breathDepth = qMax(l.breathDepth, 0.3);
                l.breathBars = 4;
            }
            if (Role(r) == Role::Air && l.active)
                l.gobo = GoboCategory::Breakup;
            if (Role(r) == Role::Fx)
                l.active = false;
        }
        in.roles[int(Role::Strobe)].active = false;
        in.roles[int(Role::Blinder)].active = false;
    }
    if (in.genre == GenreFamily::Techno)
    {
        // monochrome, unison
        for (int r = 0; r < RoleCount; r++)
        {
            RoleLook &l = in.roles[r];
            if (l.slot == Slot::P2 || l.slot == Slot::P3)
                l.slot = Slot::P1;
            l.split = SplitMode::None;
            if (l.kickPattern != AltPattern::Unison && l.kickDepth > 0)
                l.kickPattern = AltPattern::Unison;
        }
    }
}

void Director::applyBandLimits(ShowIntent &in, int band)
{
    // Section 10: the energy band can only restrict.
    const double maxDepth = band <= 0 ? 0.0 : band == 1 ? 0.15 : band == 2 ? 0.30
                          : band == 3 ? 0.50 : 1.0;
    for (int r = 0; r < RoleCount; r++)
    {
        RoleLook &l = in.roles[r];
        const Role role = Role(r);
        bool allowed = true;
        switch (role)
        {
        case Role::Ambient:
        case Role::Warm:
        case Role::Atmos:
            allowed = true;
            break;
        case Role::Back:
            if (band == 0) l.intensity = qMin(l.intensity, 0.3);
            break;
        case Role::Air:
            if (band == 0 && in.look != Look::Idle) allowed = false;
            if (band == 1) l.intensity = qMin(l.intensity, 0.45);
            break;
        case Role::Focus:
            if (band == 0 && in.look != Look::Speech && in.look != Look::VocalFocus) allowed = false;
            break;
        case Role::Wash:
        case Role::Pixel:
            if (band <= 1 && in.look != Look::Idle && in.look != Look::Intro && in.look != Look::Breakdown
                    && in.look != Look::Outro && in.look != Look::VocalFocus)
                l.intensity = qMin(l.intensity, 0.3);
            break;
        case Role::Blinder:
        case Role::Strobe:
            if (band < 4 && in.look != Look::Singalong && in.look != Look::Breakdown
                    && in.look != Look::Build && in.look != Look::Chorus)
                allowed = false;
            break;
        case Role::Fx:
            if (band < 3) allowed = false;
            break;
        default:
            break;
        }
        if (allowed == false)
            l.active = false;
        l.kickDepth = qMin(l.kickDepth, maxDepth);
        if (band < 3)
            l.snareAccent = band == 2 ? qMin(l.snareAccent, 0.15) : 0.0;
        if (band < 4)
            l.prism = false;
        if (band < 2)
            l.hatSparkle = 0.0;
    }
    // accents per bar (12.2)
    static const double cap[6] = { 0, 0, 1, 2, 4, 8 };
    in.accentDensity = cap[qBound(0, band, 5)] * (0.5 + m_ov.excitement);
}

void Director::applySpatialLayer(ShowIntent &in, Look look, const MusicState &s)
{
    Q_UNUSED(s)
    FieldSpec &fi = in.intensityField;
    FieldSpec &fc = in.colorField;
    fi = FieldSpec();
    fc = FieldSpec();
    const double extentMax = m_rig != NULL ? qMax(1.0, m_rig->extentMax()) : 8.0;
    const double nearDj = qMin(1.0, 2.0 / extentMax);
    const int band = in.band;
    double extent = band <= 1 ? nearDj : band <= 3 ? 0.6 : band == 4 ? 0.85 : 1.0;
    const int phraseLen = qMax(1, s.clock.phraseLen);
    const int phraseIdx = int(in.sectionBars / phraseLen);
    in.waveDir = WaveDir(m_varDir % 4);
    if (m_rig != NULL)
        fi.origin = m_rig->djHead();

    switch (look)
    {
    case Look::Idle:
        fi.type = FieldType::Noise;
        fi.depth = 0.3;
        fi.turnBars = 16;
        fc.type = FieldType::Gradient;
        fc.slotA = Slot::P1;
        fc.slotB = Slot::P3;
        fc.axis = 0;
        fc.depth = 0.6;
        extent = 0.35;
        break;
    case Look::Intro:
        extent = qMin(0.6, nearDj + 0.15 * phraseIdx);
        fc.type = FieldType::Gradient;
        fc.slotA = Slot::P1;
        fc.slotB = Slot::Floor;
        fc.axis = 1;
        fc.depth = 0.2;
        break;
    case Look::Verse:
        fi.type = FieldType::PlaneWave;
        fi.traverseBeats = 8;
        fi.width = 0.5;
        fi.depth = 0.25;
        fi.dir = in.waveDir;
        fc.type = FieldType::Gradient;
        fc.slotA = Slot::P1;
        fc.slotB = Slot::WarmWhite;
        fc.axis = 1;
        fc.depth = 0.18;
        extent = qMin(extent, 0.6);
        break;
    case Look::PreChorus:
        fi.type = FieldType::HeightRise;
        fi.level = 0.6 * clamp01(s.section.progress);
        fi.depth = 0.35;
        fc.type = FieldType::Gradient;
        fc.slotA = Slot::P1;
        fc.slotB = Slot::P2;
        fc.axis = 1;
        fc.depth = clamp01(s.section.progress);
        extent = lerp(0.6, 0.85, clamp01(s.section.progress));
        break;
    case Look::Build:
        fi.type = FieldType::RadialWave;
        fi.inward = true;
        fi.level = clamp01(in.buildProgress);
        fi.depth = 0.85;
        fc.type = FieldType::RadialWave;
        fc.inward = true;
        fc.level = clamp01(in.buildProgress);
        fc.slotA = Slot::P1;
        fc.slotB = Slot::P2;
        fc.depth = 1.0;
        extent = 1.0 - 0.8 * clamp01(in.buildProgress);
        in.tiltBias = clamp01((in.buildProgress - 0.5) * 2.0);
        break;
    case Look::PredropSuck:
    case Look::CutBlack:
        extent = 0.0;
        break;
    case Look::DropDrive:
        fi.type = FieldType::PlaneWave;
        fi.quantize = true;
        fi.traverseBeats = 1.0;
        fi.width = 0.5;
        fi.depth = 0.2;
        fi.dir = in.waveDir;
        if (m_varSplitSwap)
        {
            fc.type = FieldType::Split;
            fc.slotA = Slot::P2;
            fc.slotB = Slot::P1;
            fc.axis = 0;
            fc.depth = 1.0;
        }
        extent = 1.0;
        break;
    case Look::Chorus:
        fi.type = FieldType::PlaneWave;
        fi.traverseBeats = 8;
        fi.width = 0.7;
        fi.depth = 0.15;
        fi.dir = in.waveDir;
        fc.type = FieldType::Gradient;
        fc.slotA = m_varSplitSwap ? Slot::P2 : Slot::P1;
        fc.slotB = m_varSplitSwap ? Slot::P1 : Slot::P2;
        fc.axis = 0;
        fc.depth = 0.5;
        extent = 1.0;
        break;
    case Look::Groove:
    case Look::RetroDisco:
        fi.type = (m_varPixelFamily % 2) ? FieldType::PathChase : FieldType::PlaneWave;
        fi.traverseBeats = 16;
        fi.width = 0.4;
        fi.depth = 0.25;
        fi.dir = in.waveDir;
        extent = qMin(extent, 0.85);
        break;
    case Look::Breakdown:
        fi.type = (m_varPixelFamily % 2) ? FieldType::Noise : FieldType::RotarySweep;
        fi.turnBars = 6;
        fi.arms = 2;
        fi.depth = 0.4;
        fi.width = 0.35;
        extent = 0.45;
        break;
    case Look::Bridge:
        fi.type = FieldType::PlaneWave;
        fi.dir = WaveDir::BottomToTop;
        fi.traverseBeats = 8;
        fi.depth = 0.3;
        fi.width = 0.5;
        extent = 0.7;
        break;
    case Look::Solo:
    case Look::Speech:
    case Look::FirstDance:
    case Look::Cake:
    case Look::VocalFocus:
        fi.type = FieldType::ZoneHighlight;
        fi.origin = in.focusPoint;
        fi.width = 2.5;
        fi.depth = look == Look::Solo ? 0.4 : 0.6;
        extent = look == Look::Solo ? 0.7 : 1.0;
        break;
    case Look::Outro:
        extent = qMax(nearDj, 0.85 - 0.2 * phraseIdx);
        break;
    case Look::TechnoTunnel:
        fi.type = FieldType::PlaneWave;
        fi.dir = WaveDir::FrontToBack;
        fi.quantize = true;
        fi.traverseBeats = 1;
        fi.depth = 0.5;
        fi.width = 0.3;
        extent = 0.85;
        break;
    case Look::Lightning:
        fi.type = FieldType::Scatter;
        fi.depth = 0.0;
        extent = 1.0;
        break;
    default:
        extent = 1.0;
        break;
    }
    in.extent = clamp01(extent);
}

void Director::applyVariation(ShowIntent &in, const MusicState &s)
{
    const int bpb = qMax(1, s.clock.beatsPerBar);
    const double bar = std::floor((s.clock.beatPos - m_sectionStartBeat) / bpb + 1e-6);
    int small = 8;
    int big = 16;
    switch (in.look)
    {
    case Look::Intro: small = 8; big = 0; break;
    case Look::Verse: small = 8; big = 16; break;
    case Look::PreChorus: small = 4; big = 0; break;
    case Look::Build: small = 4; big = 0; break;
    case Look::DropDrive: small = 4; big = 8; break;
    case Look::Chorus: small = 8; big = 16; break;
    case Look::Groove:
    case Look::RetroDisco: small = 8; big = 16; break;
    case Look::Breakdown: small = 8; big = 16; break;
    case Look::Outro: small = 8; big = 0; break;
    default: small = 0; big = 0; break;
    }
    if (in.escalation >= 2)
    {
        small = qMax(2, small / 2);
        big = big > 0 ? qMax(4, big / 2) : 0;
    }
    const double cadence = 0.5 + m_ov.excitement; // 0.5 .. 1.5
    if (small > 0)
        small = qMax(2, int(std::round(small / cadence)));
    if (big > 0)
        big = qMax(4, int(std::round(big / cadence)));

    bool doSmall = false;
    bool doBig = false;
    if (s.clock.isDownbeat && bar > 0 && m_ov.holdLook == false)
    {
        if (small > 0 && int(bar) % small == 0 && bar != m_lastSmallVarBar)
            doSmall = true;
        if (big > 0 && int(bar) % big == 0 && bar != m_lastBigVarBar)
            doBig = true;
    }
    if (m_ov.nextVariation >= 0 && s.clock.isDownbeat)
    {
        doSmall = m_ov.nextVariation == 0;
        doBig = m_ov.nextVariation == 1;
        m_ov.nextVariation = -1;
    }
    // max one big operator per phrase
    const double phrase = std::floor(bar / qMax(1, s.clock.phraseLen));
    if (doBig && phrase == m_phraseBigUsed)
        doBig = false;

    if (doBig)
    {
        m_lastBigVarBar = bar;
        m_phraseBigUsed = phrase;
        const int op = int(variationRandom() * 6.0);
        switch (op)
        {
        case 0: m_varStepMode = !m_varStepMode; break;
        case 1: m_varPosFamily = (m_varPosFamily + 1) % 3; break;
        case 2: m_varSplitSwap = !m_varSplitSwap; break;
        case 3: m_varPixelFamily++; break;
        case 4:
            if (in.band >= 4 && in.look == Look::DropDrive)
            {
                m_varStill = true;
                m_varStillUntilBar = bar + s.clock.phraseLen;
            }
            else
                m_varShape = (m_varShape + 1) % 3;
            break;
        default: m_varGobo++; break;
        }
        logDecision(QStringLiteral("big variation %1 at bar %2").arg(op).arg(bar), s.nowMs);
    }
    else if (doSmall)
    {
        m_lastSmallVarBar = bar;
        const int op = int(variationRandom() * 5.0);
        switch (op)
        {
        case 0: m_varDir = (m_varDir + 1) % 4; break;
        case 1: m_varMirrorSwap = !m_varMirrorSwap; break;
        case 2: m_varPattern = (m_varPattern + 1) % 3; break;
        case 3: m_varStepScale = m_varStepScale > 1.0 ? 0.5 : (m_varStepScale < 1.0 ? 1.0 : 2.0); break;
        default:
            m_varPrism = !m_varPrism;
            m_varSparkle = m_varSparkle > 0.8 ? 0.6 : 1.0;
            break;
        }
        // groove evolution: every 16 bars add or remove a layer
        if ((in.look == Look::Groove) && int(bar) % 16 == 0)
            m_varSparkle = m_varSparkle > 0.8 ? 0.4 : 1.0;
    }
    if (m_varStill && bar >= m_varStillUntilBar)
        m_varStill = false;

    // Apply the variation state to the look
    static const AltPattern patterns[3] = { AltPattern::LeftRight, AltPattern::OddEven, AltPattern::Sequential };
    const bool strong = in.look == Look::DropDrive || in.look == Look::TechnoTunnel;
    in.pattern = strong ? AltPattern::Unison : patterns[m_varPattern % 3];
    for (int r = 0; r < RoleCount; r++)
    {
        RoleLook &l = in.roles[r];
        if (l.kickPattern == AltPattern::Unison && strong == false && l.kickDepth > 0.0
                && (Role(r) == Role::Back || Role(r) == Role::Pixel))
            l.kickPattern = in.pattern;
        if (m_varMirrorSwap)
            l.mirror = !l.mirror;
        if (l.pixelBeats > 0 && (Role(r) == Role::Pixel || Role(r) == Role::Back))
            l.pixelBeats = qBound(0.125, l.pixelBeats * m_varStepScale, 64.0);
        if (Role(r) == Role::Air && l.shape != MoveShape::Step && l.formation == Formation::None
                && in.look != Look::Build && in.look != Look::Idle && in.look != Look::Punt)
        {
            static const PositionPreset fam[3] = { PositionPreset::CrowdCenter, PositionPreset::Sky, PositionPreset::Walls };
            if (l.preset == PositionPreset::CrowdCenter || l.preset == PositionPreset::Sky
                    || l.preset == PositionPreset::Walls)
                l.preset = fam[(int(l.preset == PositionPreset::Sky) + m_varPosFamily) % 3];
        }
        if (Role(r) == Role::Air && m_varGobo % 2 == 1 && l.gobo == GoboCategory::Geometric)
            l.gobo = GoboCategory::Breakup;
    }
    if (m_varStill && in.band >= 4)
        in.freezeMovement = true;
}

void Director::applyDjFx(ShowIntent &in, const MusicState &s)
{
    const double amt = clamp01(s.djFxAmount);
    switch (s.djFx)
    {
    case DjFxType::HighPass:
    {
        RoleLook &w = in.roles[int(Role::Wash)];
        w.intensity *= 1.0 - 0.3 * amt;
        w.kickDepth *= 1.0 - amt;
        in.tiltBias = qMax(in.tiltBias, amt);
        RoleLook &px = in.roles[int(Role::Pixel)];
        if (px.active)
        {
            px.pixel = PixelEffect::FillProgress;
            px.fill = amt;
        }
        break;
    }
    case DjFxType::LowPass:
        for (int r = 0; r < RoleCount; r++)
        {
            RoleLook &l = in.roles[r];
            l.satScale *= 1.0 - 0.4 * amt;
            l.intensity *= 1.0 - 0.3 * amt;
            l.cycleBeats *= 1.0 + amt;
            if (l.slot == Slot::P2)
                l.slot = Slot::P3;
        }
        in.speedScale *= 1.0 - 0.5 * amt;
        in.hueShift += 15.0 * amt;
        break;
    case DjFxType::Echo:
        in.envelopeScale = 1.0 + 2.0 * amt;
        break;
    case DjFxType::LoopRoll:
        in.stutter = true;
        in.stutterBeats = 0.25 + 0.75 * (1.0 - amt);
        break;
    case DjFxType::Brake:
        in.speedScale *= 1.0 - amt;
        in.tiltBias = -amt;
        for (int r = 0; r < RoleCount; r++)
            in.roles[r].intensity *= 1.0 - 0.7 * amt;
        break;
    case DjFxType::EqLowKill:
        for (int r = 0; r < RoleCount; r++)
            in.roles[r].kickDepth = 0.0;
        in.roles[int(Role::Wash)].intensity *= 0.7;
        break;
    case DjFxType::Reverb:
        in.envelopeScale = qMax(in.envelopeScale, 1.0 + amt);
        in.wideBeams = true;
        break;
    case DjFxType::Loop:
    case DjFxType::Scratch:
    case DjFxType::None:
    default:
        break;
    }
}

/*****************************************************************************
 * Budgets (14.3)
 *****************************************************************************/

double Director::budgetFactor(const MusicState &s, int band) const
{
    const VenueParams vp = venueParams(m_ov.venue);
    double f = vp.budgetFactor * (0.5 + m_ov.excitement);
    int night = m_ov.nightPhase;
    if (night < 0 && vp.nightArc > 0 && m_firstSignalMs > 0)
        night = (s.nowMs - m_firstSignalMs < 45.0 * 60000.0) ? 0 : 1;
    if (night == 0 && vp.nightArc > 0)
        f *= vp.nightArc == 1 ? 0.75 : 0.5;
    else if (night == 2)
        f *= 0.7;
    if (s.tier <= 1 && band < 5)
        f *= 1.0 - m_params.t0BudgetReserve;
    return f;
}

bool Director::blinderAvailable(const MusicState &s, double nowMs, bool impactPair) const
{
    const VenueParams vp = venueParams(m_ov.venue);
    if (m_ov.safeMode || s.annotations.noBlinder)
        return false;
    if (vp.blindersDefault == false)
        return false;
    if (m_rig != NULL && m_rig->hasRole(Role::Blinder) == false && m_rig->hasRole(Role::Strobe) == false
            && m_rig->hasRole(Role::Wash) == false)
        return false;
    const double barMs = s.clock.beatSec() * 1000.0 * qMax(1, s.clock.beatsPerBar);
    if (impactPair == false && nowMs - m_lastBlinderMs < m_params.blinderCooldownBars * barMs)
        return false;
    int recent = 0;
    for (double t : m_blinderHits)
        if (nowMs - t < 60000.0)
            recent++;
    const double allowed = vp.blinderHitsPerMinute * budgetFactor(s, m_intent.band);
    return recent < qMax(1.0, std::floor(allowed + 0.5));
}

void Director::useBlinder(double nowMs, const MusicState &s)
{
    Q_UNUSED(s)
    m_blinderHits.append(nowMs);
    while (m_blinderHits.isEmpty() == false && nowMs - m_blinderHits.first() > 60000.0)
        m_blinderHits.removeFirst();
    m_lastBlinderMs = nowMs;
}

bool Director::strobeAvailable(double seconds, double nowMs, int band, const MusicState &s) const
{
    const VenueParams vp = venueParams(m_ov.venue);
    if (s.annotations.noStrobe || nowMs < m_strobePauseUntilMs)
        return false;
    if (m_rig != NULL && m_rig->hasRole(Role::Strobe) == false && m_rig->hasRole(Role::Wash) == false
            && m_rig->hasRole(Role::Pixel) == false)
        return false;
    if (seconds > vp.maxContinuousStrobe)
        return false;
    double used = 0.0;
    for (const QPair<double, double> &iv : m_strobeIntervals)
    {
        const double a = qMax(iv.first, nowMs - 60000.0);
        const double b = qMin(iv.second, nowMs);
        if (b > a)
            used += (b - a) / 1000.0;
        if (iv.second > nowMs)
            used += (iv.second - qMax(nowMs, iv.first)) / 1000.0; // already planned
    }
    const double budget = vp.strobeSecondsPerMinute * budgetFactor(s, band);
    return used + seconds <= budget;
}

void Director::useStrobe(double startMs, double seconds)
{
    m_strobeIntervals.append(qMakePair(startMs, startMs + seconds * 1000.0));
    while (m_strobeIntervals.isEmpty() == false && startMs - m_strobeIntervals.first().second > 60000.0)
        m_strobeIntervals.removeFirst();
}

bool Director::fogAvailable(double nowMs) const
{
    if (m_engineStartMs >= 0.0 && nowMs - m_engineStartMs < m_params.fogHeatup * 1000.0)
        return false; // heating up
    if (nowMs < m_fogUntilMs + 2000.0)
        return false; // reheat pause after a burst
    return true;
}

/*****************************************************************************
 * Events, hits, build, strobe, atmosphere
 *****************************************************************************/

void Director::fireDropHit(ShowIntent &in, const MusicState &s, double atMs, bool chorus, double strength)
{
    if (atMs - m_lastHitMs < 400.0)
        return; // no doubling (SLAM / double drop)
    m_lastHitMs = atMs;
    m_peakCount++;
    const VenueParams vp = venueParams(m_ov.venue);
    const double beatMsV = beatMs(s);
    const bool e5 = in.band >= 5;

    Accent radial;
    radial.startMs = atMs;
    radial.delayByDistance = true;
    radial.traverseBeats = m_params.shockwaveTraverseBeats;
    radial.origin = m_rig != NULL ? m_rig->djHead() : QVector3D();
    radial.source = EventType::DropHit;

    if (chorus)
    {
        // CHORUS_HIT: ACC 70% with AFTERGLOW over 2 beats on WASH/BACK
        radial.env = Envelope::Afterglow;
        radial.level = 0.7 * strength;
        radial.roleMask = roleBit(Role::Wash) | roleBit(Role::Back) | roleBit(Role::Pixel);
        radial.white = true;
        radial.slot = Slot::Acc;
        radial.flash = true;
        in.accents.append(radial);
        if (in.escalation >= 2 && blinderAvailable(s, atMs, false) && in.genreParams.strobe >= 0.2)
        {
            Accent b;
            b.startMs = atMs;
            b.env = Envelope::Afterglow;
            b.level = vp.blinderMax;
            b.roleMask = roleBit(Role::Blinder);
            b.white = true;
            b.cct = 3200;
            b.flash = true;
            b.source = EventType::DropHit;
            in.accents.append(b);
            useBlinder(atMs, s);
        }
        logDecision(QStringLiteral("CHORUS_HIT esc L%1").arg(in.escalation), atMs);
        return;
    }

    // DROP_HIT variants rotated per drop (A white flash + fan, B colour snap,
    // C centre-out pixel burst + beams up, D strobe burst + blinders)
    QList<int> recentVariants;
    for (const TrackMemory &m : m_memory)
        recentVariants << m.dropVariants;
    int variant = (m_lastDropVariant + 1) % 3;
    if (e5 && m_dropsSinceVariantD >= 2 && in.escalation >= 2 && strobeAvailable(0.5, atMs, in.band, s)
            && blinderAvailable(s, atMs, false))
        variant = 3;
    if (variant != 3 && recentVariants.contains(variant) && m_lastDropVariant < 0)
        variant = (variant + 1) % 3;
    m_lastDropVariant = variant;
    m_dropsSinceVariantD = variant == 3 ? 0 : m_dropsSinceVariantD + 1;

    radial.env = Envelope::Afterglow;
    radial.roleMask = roleBit(Role::Wash) | roleBit(Role::Back) | roleBit(Role::Ambient)
            | roleBit(Role::Warm) | roleBit(Role::Air);
    radial.level = 1.0 * strength;
    radial.white = variant == 0;
    radial.slot = variant == 0 ? Slot::Acc : Slot::P2;
    radial.flash = true;
    in.accents.append(radial);

    Accent px;
    px.startMs = atMs;
    px.env = Envelope::Snap;
    px.level = 1.0;
    px.roleMask = roleBit(Role::Pixel);
    px.white = variant != 1;
    px.slot = Slot::Acc;
    px.pixelBurst = true;
    px.traverseBeats = 0.5;
    px.source = EventType::DropHit;
    px.flash = true;
    in.accents.append(px);

    if ((variant == 0 || variant == 3 || in.escalation >= 2) && blinderAvailable(s, atMs, false))
    {
        Accent b;
        b.startMs = atMs;
        b.env = Envelope::Afterglow;
        b.level = vp.blinderMax;
        b.roleMask = roleBit(Role::Blinder);
        b.white = true;
        b.cct = 3200;
        b.flash = true;
        b.source = EventType::DropHit;
        in.accents.append(b);
        useBlinder(atMs, s);
    }
    if (in.band >= 4 && in.genreParams.strobe >= 0.2 && m_ov.safeMode == false
            && s.annotations.noStrobe == false)
    {
        StrobeIntent st;
        st.startMs = atMs;
        if (variant == 3 && strobeAvailable(4 * 0.125 * beatMsV / 1000.0, atMs, in.band, s))
        {
            st.mode = StrobeMode::Burst;
            st.count = 4;
            st.noteBeats = 0.25;
            st.untilMs = atMs + 4 * 0.25 * beatMsV;
            useStrobe(atMs, (st.untilMs - atMs) / 1000.0);
        }
        else
        {
            st.mode = StrobeMode::Hit;
            st.untilMs = atMs + 60.0;
        }
        in.strobe = st;
    }
    // fog visible on the drop: T0 rule (first downbeat after a confirmed drop)
    if (s.tier <= 1 && (vp.fogDefault || m_ov.atmosphereAvailable) && in.band >= 5
            && (m_ov.venue == VenueProfile::Club || m_ov.venue == VenueProfile::Stage)
            && fogAvailable(atMs) && atMs - m_lastFogMs > m_params.fogCooldown * 1000.0
            && s.annotations.noFog == false)
    {
        in.fogBurstSec = qMin(2.0, m_params.fogMaxBurst);
        m_lastFogMs = atMs;
        m_fogUntilMs = atMs + in.fogBurstSec * 1000.0;
    }
    logDecision(QStringLiteral("DROP_HIT variant %1 esc L%2").arg(QChar('A' + variant)).arg(in.escalation), atMs);
}

void Director::fireImpact(ShowIntent &in, const MusicState &s, double atMs, double level)
{
    Accent a;
    a.startMs = atMs;
    a.env = Envelope::Punch;
    a.level = level;
    a.roleMask = roleBit(Role::Air) | roleBit(Role::Wash);
    a.white = true;
    a.slot = Slot::Acc;
    a.delayByDistance = true;
    a.traverseBeats = m_params.shockwaveTraverseBeats * 2.0;
    a.origin = m_rig != NULL ? m_rig->djHead() : QVector3D();
    a.source = EventType::Impact;
    a.flash = true;
    in.accents.append(a);
    if (in.band >= 4 && level >= 0.7)
    {
        if (blinderAvailable(s, atMs, true))
        {
            Accent b = a;
            b.roleMask = roleBit(Role::Blinder);
            b.env = Envelope::Afterglow;
            b.level = venueParams(m_ov.venue).blinderMax;
            b.cct = 3200;
            b.delayByDistance = false;
            in.accents.append(b);
            useBlinder(atMs, s);
        }
        if (in.genreParams.strobe >= 0.2 && m_ov.safeMode == false && s.annotations.noStrobe == false
                && in.strobe.mode == StrobeMode::Off)
        {
            in.strobe.mode = StrobeMode::Hit;
            in.strobe.startMs = atMs;
            in.strobe.untilMs = atMs + 60.0;
        }
    }
}

void Director::handleBuild(ShowIntent &in, const MusicState &s, double nowMs)
{
    in.buildPhase = 0;
    in.buildProgress = 0;
    const double beat = s.clock.beatPos;
    const int bpb = qMax(1, s.clock.beatsPerBar);

    // forced build (operator)
    if (m_ov.forceBuildBars > 0)
    {
        if (m_ov.forceBuildStartBeat == -2 && s.clock.isDownbeat)
            m_ov.forceBuildStartBeat = beat;
        if (m_ov.forceBuildStartBeat >= 0)
        {
            const double len = m_ov.forceBuildBars * bpb;
            const double p = clamp01((beat - m_ov.forceBuildStartBeat) / len);
            in.buildProgress = p;
            in.buildPhase = p < 0.5 ? 1 : (p < 0.97 ? 2 : 3);
            if (p >= 1.0)
            {
                // ends with ARMED_DROP on the bar boundary
                m_ov.forceBuildBars = 0;
                m_ov.forceBuildStartBeat = -1;
                fireDropHit(in, s, nowMs, false, 1.0);
                m_signature = Look::DropDrive;
                m_signatureUntilBeat = beat + 8 * bpb;
            }
            return;
        }
    }

    if (in.look != Look::Build)
    {
        m_riserConfirmed = false;
        return;
    }
    const bool planned = s.tier >= 2 && s.section.inferred == false;
    double p;
    if (planned && s.section.progress >= 0.0)
        p = s.section.progress;
    else
    {
        const double barsIn = (beat - m_sectionStartBeat) / bpb;
        if (s.clock.confidence >= 0.9 && s.section.barsToBoundary > 0.0)
            p = clamp01(barsIn / (barsIn + s.section.barsToBoundary));
        else
            p = clamp01(barsIn / 16.0);
        // T0/T1: only phase A unless a riser/roll is confirmed (>= 0.6)
        if (m_riserConfirmed == false)
            p = qMin(p, 0.49);
        else
            p = qMax(p, 0.5 + 0.45 * clamp01((nowMs - m_lastRiserMs) / (8.0 * beatMs(s))));
    }
    in.buildProgress = clamp01(p);
    in.buildPhase = p < 0.5 ? 1 : 2;

    // Phase C: PREDROP_SUCK on the last beat before a planned drop
    const bool nextPeak = isPeak(s.section.nextType);
    if (planned && nextPeak && s.loopActive == false && s.section.secondsToBoundary > 0.0
            && s.section.secondsToBoundary <= s.clock.beatSec() + 0.001)
    {
        in.buildPhase = 3;
        in.suck = true;
    }
    // Fake build: no suck, a tease at the boundary
    if (planned && nextPeak == false && s.section.secondsToBoundary > 0.0
            && s.section.secondsToBoundary < 0.03 + m_params.lateHitToleranceBeats * s.clock.beatSec() * 0.2)
    {
        Accent t;
        t.startMs = nowMs + s.section.secondsToBoundary * 1000.0;
        t.env = Envelope::Punch;
        t.level = 0.5;
        t.roleMask = roleBit(Role::Air) | roleBit(Role::Wash) | roleBit(Role::Pixel);
        t.white = true;
        t.source = EventType::Impact;
        in.accents.append(t);
    }
}

void Director::handleEvents(ShowIntent &in, const MusicState &s, int band, double nowMs)
{
    const double beatSecV = s.clock.beatSec();
    const int bpb = qMax(1, s.clock.beatsPerBar);
    const double bar = std::floor(s.clock.beatPos / bpb);
    if (bar != m_lastBarCounted)
    {
        m_lastBarCounted = bar;
        m_accentsThisBar = 0;
    }
    const bool autoAccents = m_ov.autoOn && in.look != Look::Speech && in.look != Look::FirstDance
            && in.look != Look::HouseLights && in.look != Look::Punt;

    // Scheduled drop / chorus hit with lookahead (T2+): fire exactly on time
    if (s.tier >= 2 && s.loopActive == false && s.secondsToDrop > 0.0 && m_plannedHitMs < 0.0
            && s.secondsToDrop * 1000.0 <= 45.0 && autoAccents)
    {
        const bool chorus = s.section.nextType == SectionType::Chorus
                && qAbs(s.section.secondsToBoundary - s.secondsToDrop) < 0.1;
        m_plannedHitMs = nowMs + s.secondsToDrop * 1000.0;
        fireDropHit(in, s, m_plannedHitMs, chorus, chorus ? 1.0 : 1.0);
        m_suckUntilMs = m_plannedHitMs;
    }
    if (m_plannedHitMs > 0.0 && nowMs - m_plannedHitMs > 1500.0)
        m_plannedHitMs = -1.0;

    // Pending next-downbeat drop (late-hit rule, ARM_DROP)
    if (m_ov.armDrop && m_pendingDropAtBeat < 0.0)
    {
        m_pendingDropAtBeat = std::floor(s.clock.beatPos / bpb + 1.0) * bpb;
        m_ov.armDrop = false;
    }
    if (m_pendingDropAtBeat >= 0.0 && s.clock.beatPos >= m_pendingDropAtBeat - 0.02)
    {
        const double phaseMs = (s.clock.beatPos - m_pendingDropAtBeat) * beatSecV * 1000.0;
        fireDropHit(in, s, nowMs - qMax(0.0, phaseMs), false, 1.0);
        m_pendingDropAtBeat = -1.0;
        if (s.section.type != SectionType::Drop && s.section.type != SectionType::Chorus)
        {
            m_signature = Look::DropDrive;
            m_signatureUntilBeat = s.clock.beatPos + 8 * bpb;
        }
    }

    for (const TimedEvent &e : s.events)
    {
        switch (e.type)
        {
        case EventType::DropHit:
        {
            if (autoAccents == false)
                break;
            if (m_plannedHitMs > 0.0 && qAbs(e.time - m_plannedHitMs) < 300.0)
                break; // already fired by the plan
            const bool r3 = e.confidence >= m_params.confidenceR3 || s.tier >= 2;
            if (r3 == false)
                break;
            const bool chorus = s.section.type == SectionType::Chorus || e.strength < 0.9;
            const double lateMs = nowMs - e.time;
            const bool late = lateMs > m_params.lateHitToleranceBeats * beatSecV * 1000.0
                    || (s.section.inferred && s.clock.beatPhase > m_params.lateHitToleranceBeats);
            if (late && s.clock.valid)
            {
                // never fire a late hit: next downbeat
                if (m_pendingDropAtBeat < 0.0)
                    m_pendingDropAtBeat = std::floor(s.clock.beatPos / bpb + 1.0) * bpb;
            }
            else if (late == false)
                fireDropHit(in, s, e.time, chorus, chorus ? 1.0 : 1.0);
            break;
        }
        case EventType::Cut:
            if (m_inCut == false)
            {
                m_inCut = true;
                m_cutStartMs = e.time;
                logDecision(QStringLiteral("CUT_BLACK"), nowMs);
            }
            break;
        case EventType::Impact:
            if (m_inCut)
            {
                m_inCut = false;
                // re-entry: DROP_HIT if a drop follows, else IMPACT
                if (s.section.type == SectionType::Drop && autoAccents)
                    fireDropHit(in, s, e.time, false, 1.0);
                else if (autoAccents)
                    fireImpact(in, s, e.time, 0.9);
                break;
            }
            if (autoAccents && band >= 2 && m_accentsThisBar < in.accentDensity + 1)
            {
                fireImpact(in, s, e.time, band >= 4 ? 1.0 : 0.6);
                m_accentsThisBar++;
            }
            break;
        case EventType::Riser:
            if (e.confidence >= 0.6)
            {
                m_riserConfirmed = true;
                m_lastRiserMs = nowMs;
            }
            break;
        case EventType::Fill:
            if (autoAccents && band >= 2 && m_accentsThisBar < in.accentDensity)
            {
                Accent a;
                a.startMs = e.time;
                a.env = Envelope::Snap;
                a.level = 0.8;
                a.roleMask = roleBit(Role::Back) | roleBit(Role::Pixel);
                a.pattern = AltPattern::Sequential;
                a.traverseBeats = qMax(0.5, e.duration / beatSecV);
                a.slot = Slot::Acc;
                a.source = EventType::Fill;
                in.accents.append(a);
                m_accentsThisBar++;
            }
            break;
        case EventType::Snare:
        {
            if (autoAccents == false || in.rhythmOff || band < 2)
                break;
            if (m_accentsThisBar >= in.accentDensity)
                break;
            quint32 mask = 0;
            double level = 0.0;
            bool alternate = false;
            for (int r = 0; r < RoleCount; r++)
            {
                const RoleLook &l = in.roles[r];
                if (l.active && l.snareAccent > 0.0)
                {
                    mask |= roleBit(Role(r));
                    level = qMax(level, l.snareAccent);
                    alternate = alternate || l.snareAlternate;
                }
            }
            if (mask == 0)
                break;
            Accent a;
            a.startMs = e.time;
            a.env = Envelope::Punch;
            a.level = clamp01(level * (0.6 + 0.4 * e.strength));
            a.roleMask = mask;
            a.slot = Slot::Acc;
            a.white = in.look == Look::DropDrive;
            a.pattern = alternate ? AltPattern::LeftRight : AltPattern::Unison;
            a.patternStep = int(std::floor(s.clock.beatPos));
            a.source = EventType::Snare;
            in.accents.append(a);
            m_accentsThisBar++;
            // strobe HIT on snare 2/4 at E5 in drops
            if (in.look == Look::DropDrive && band >= 5 && in.genreParams.strobe >= 0.4
                    && m_ov.safeMode == false && s.annotations.noStrobe == false
                    && (s.clock.beatInBar == 2 || s.clock.beatInBar == 4)
                    && in.strobe.mode == StrobeMode::Off)
            {
                in.strobe.mode = StrobeMode::Hit;
                in.strobe.startMs = e.time;
                in.strobe.untilMs = e.time + 60.0;
            }
            break;
        }
        case EventType::PhraseStart:
            if (autoAccents && band >= 3 && in.rhythmOff == false && m_accentsThisBar < in.accentDensity)
            {
                Accent a;
                a.startMs = e.time;
                a.env = Envelope::Punch;
                a.level = 0.3;
                a.roleMask = (int(s.clock.phrase) % 2) ? roleBit(Role::Air) : roleBit(Role::Pixel);
                a.slot = Slot::Acc;
                a.source = EventType::PhraseStart;
                in.accents.append(a);
                m_accentsThisBar++;
            }
            // BLINDER_HIT on 8-bar phrase starts in drives (budgeted)
            if (autoAccents && in.look == Look::DropDrive && band >= 4 && in.blindersAllowed
                    && blinderAvailable(s, nowMs, false) && s.clock.phrase != m_lastBlinderPhrase)
            {
                Accent b;
                b.startMs = e.time;
                b.env = Envelope::Afterglow;
                b.level = venueParams(m_ov.venue).blinderMax;
                b.roleMask = roleBit(Role::Blinder);
                b.white = true;
                b.cct = 3200;
                b.flash = true;
                b.source = EventType::PhraseStart;
                in.accents.append(b);
                useBlinder(nowMs, s);
                m_lastBlinderPhrase = s.clock.phrase;
            }
            if (autoAccents && in.look == Look::Groove && band >= 4 && in.blindersAllowed
                    && int(s.clock.phrase) % 4 == 0 && blinderAvailable(s, nowMs, false))
            {
                Accent b;
                b.startMs = e.time;
                b.env = Envelope::Afterglow;
                b.level = venueParams(m_ov.venue).blinderMax;
                b.roleMask = roleBit(Role::Blinder);
                b.white = true;
                b.cct = 3200;
                b.flash = true;
                b.source = EventType::PhraseStart;
                in.accents.append(b);
                useBlinder(nowMs, s);
            }
            break;
        case EventType::KeyChange:
            if (autoAccents && in.look == Look::Chorus)
            {
                in.hueShift += 30.0;
                fireImpact(in, s, e.time, 0.8);
            }
            break;
        case EventType::Downlifter:
            in.tiltBias = -0.6;
            break;
        default:
            break;
        }
    }

    // maximum blackout duration (9.9) for cuts
    if (m_inCut && nowMs - m_cutStartMs > in.maxBlackoutSec * 1000.0)
        m_inCut = false;
    if (m_inCut && s.signal == false)
        m_inCut = false;
}

void Director::handleStrobe(ShowIntent &in, const MusicState &s, int band, double nowMs)
{
    if (m_ov.autoOn == false || m_ov.safeMode || s.annotations.noStrobe || in.genreParams.strobe < 0.15)
        return;
    if (in.strobe.mode != StrobeMode::Off && in.strobe.untilMs > nowMs)
        return;
    // keep a running look-based strobe until it ends
    if (m_intent.strobe.mode == StrobeMode::Rate && m_intent.strobe.manual == false
            && m_intent.strobe.untilMs > nowMs && in.look == m_intent.look)
    {
        in.strobe = m_intent.strobe;
        return;
    }
    if (m_intent.strobe.mode == StrobeMode::Lightning && in.look == Look::Lightning)
    {
        in.strobe = m_intent.strobe;
        return;
    }
    const double beatSecV = s.clock.beatSec();
    const int bpb = qMax(1, s.clock.beatsPerBar);
    auto rate = [&](double noteBeats, double beats) -> bool
    {
        const double sec = beats * beatSecV;
        if (strobeAvailable(sec, nowMs, band, s) == false)
            return false;
        in.strobe.mode = StrobeMode::Rate;
        in.strobe.noteBeats = noteBeats;
        in.strobe.startMs = nowMs;
        in.strobe.untilMs = nowMs + sec * 1000.0;
        useStrobe(nowMs, sec);
        return true;
    };

    switch (in.look)
    {
    case Look::Build:
        // RAMP 1/4 -> 1/8 -> 1/16 over the last 4-8 bars (capped by the renderer)
        if (in.buildPhase == 2 && band >= 4 && s.clock.isBeat && (s.tier >= 2 || m_riserConfirmed))
        {
            const double barsLeft = s.section.barsToBoundary;
            const double rampBars = in.escalation >= 2 ? 8.0 : 4.0;
            if (barsLeft > 0.0 && barsLeft <= rampBars)
            {
                const double note = barsLeft > rampBars * 0.5 ? 1.0 : (barsLeft > rampBars * 0.25 ? 0.5 : 0.25);
                rate(note, 1.0);
            }
        }
        break;
    case Look::DropDrive:
        // RATE 1/16 capped for at most 1 bar at phrase ends (E5)
        if (band >= 5 && s.clock.isDownbeat && s.clock.barInPhrase == s.clock.phraseLen)
            rate(0.25, bpb);
        break;
    case Look::Groove:
    case Look::TechnoTunnel:
        if (band >= 4 && s.clock.isPhraseStart && variationRandom() < (in.look == Look::TechnoTunnel ? 1.0 : 0.5))
            rate(0.5, bpb);
        break;
    case Look::PreChorus:
        if (band >= 4 && (in.genre == GenreFamily::Pop || in.genre == GenreFamily::Edm)
                && s.tier >= 2 && s.section.barsToBoundary > 0.0 && s.section.barsToBoundary <= 0.5
                && s.clock.isBeat)
            rate(1.0, s.section.barsToBoundary * bpb);
        break;
    case Look::StrobeStorm:
        if (m_intent.strobe.mode != StrobeMode::Rate)
        {
            in.strobe.mode = StrobeMode::Rate;
            in.strobe.noteBeats = 0.25;
            in.strobe.startMs = nowMs;
            in.strobe.untilMs = nowMs + (m_signatureUntilBeat - s.clock.beatPos) * beatSecV * 1000.0;
            useStrobe(nowMs, (in.strobe.untilMs - nowMs) / 1000.0);
        }
        break;
    case Look::Lightning:
        in.strobe.mode = StrobeMode::Lightning;
        in.strobe.startMs = nowMs;
        in.strobe.untilMs = nowMs + 3600000.0;
        in.strobe.level = 0.8;
        break;
    default:
        break;
    }
}

void Director::handleAtmosphere(ShowIntent &in, const MusicState &s, double nowMs)
{
    const VenueParams vp = venueParams(m_ov.venue);
    const bool fogAllowed = (vp.fogDefault || m_ov.atmosphereAvailable) && m_ov.atmosphereAvailable
            && s.annotations.noFog == false && m_ov.safeMode == false
            && in.look != Look::Speech && in.look != Look::FirstDance
            && m_ov.moment != Moment::Speech && m_ov.moment != Moment::FirstDance;
    bool hazer = false;
    bool fogger = false;
    if (m_rig != NULL)
    {
        for (const RigFixture &f : m_rig->fixtures())
        {
            if (f.cls == FixtureClass::Hazer && f.role == Role::Atmos) hazer = true;
            if (f.cls == FixtureClass::Fogger && f.role == Role::Atmos) fogger = true;
        }
    }
    const bool heated = m_engineStartMs < 0.0 || nowMs - m_engineStartMs >= m_params.fogHeatup * 1000.0;
    in.atmosphere = fogAllowed && (hazer || (fogger && heated));

    // Haze: continuous, never pulsed (9.8)
    double haze = vp.hazeBase * (0.6 + 0.8 * in.genreParams.haze);
    if (in.look == Look::Breakdown || in.look == Look::TechnoTunnel) haze *= 1.3;
    if (in.look == Look::Idle || in.band <= 1) haze *= 0.5;
    in.hazeLevel = fogAllowed ? clamp01(haze) : 0.0;

    if (fogAllowed == false || fogger == false || m_ov.autoOn == false)
        return;

    // Haze emulation with the fog machine (9.8, 24.4)
    if (hazer == false && heated && fogAvailable(nowMs))
    {
        double interval = m_params.hazeEmulationInterval * 1000.0;
        if (s.tier >= 2 && s.secondsToDrop > 0.0
                && s.secondsToDrop < 32.0 * qMax(1, s.clock.beatsPerBar) * s.clock.beatSec())
            interval *= 0.5; // beam-heavy section ahead
        const bool calm = in.band <= 1 || in.look == Look::Idle || in.genre == GenreFamily::Ballad
                || m_ov.moment != Moment::None;
        if (calm == false && nowMs - m_lastHazeBurstMs >= interval && in.fogBurstSec <= 0.0)
        {
            in.fogBurstSec = m_params.hazeEmulationBurst;
            m_lastHazeBurstMs = nowMs;
            m_fogUntilMs = nowMs + in.fogBurstSec * 1000.0;
        }
    }
    // Drop fog pre-fire (T2+): visible on the DROP_HIT
    if (s.tier >= 2 && s.loopActive == false && s.secondsToDrop > 0.0
            && s.secondsToDrop <= m_params.fogLatency + 0.03 && s.section.nextType == SectionType::Drop
            && in.band >= 3 && heated && fogAvailable(nowMs)
            && nowMs - m_lastFogMs > m_params.fogCooldown * 1000.0
            && (m_ov.venue == VenueProfile::Club || m_ov.venue == VenueProfile::Stage
                || m_ov.atmosphereAvailable))
    {
        in.fogBurstSec = qMin(2.0, m_params.fogMaxBurst);
        m_lastFogMs = nowMs;
        m_fogUntilMs = nowMs + in.fogBurstSec * 1000.0;
        logDecision(QStringLiteral("fog pre-fire %1 s before drop").arg(s.secondsToDrop, 0, 'f', 2), nowMs);
    }
}

void Director::applyMoment(ShowIntent &in, const MusicState &s, double nowMs)
{
    const Moment m = m_ov.moment;
    if (m == Moment::None)
        return;
    const double elapsed = (nowMs - m_ov.momentStartMs) / 1000.0;
    Look look = in.look;
    switch (m)
    {
    case Moment::Speech: look = Look::Speech; break;
    case Moment::FirstDance: look = Look::FirstDance; break;
    case Moment::Cake: look = Look::Cake; break;
    case Moment::Entrance:
    case Moment::Countdown:
    {
        const double len = m_ov.momentLengthSec > 0.0 ? m_ov.momentLengthSec
                         : (m == Moment::Countdown ? 10.0 : 8.0 * qMax(1, s.clock.beatsPerBar) * s.clock.beatSec());
        if (elapsed < len)
        {
            look = m == Moment::Countdown ? Look::Countdown : Look::Entrance;
            in.buildProgress = clamp01(elapsed / len);
        }
        else
        {
            // zero: biggest hit, then CELEBRATION (32 bars) or the auto show
            fireDropHit(in, s, nowMs, m == Moment::Entrance, 1.0);
            if (m == Moment::Countdown)
            {
                m_signature = Look::Celebration;
                m_signatureUntilBeat = s.clock.beatPos + 32 * qMax(1, s.clock.beatsPerBar);
                m_palette = *paletteById(QStringLiteral("RAINBOW_PARTY"));
                if (fogAvailable(nowMs) && in.atmosphere)
                {
                    in.fogBurstSec = qMin(2.0, m_params.fogMaxBurst);
                    m_lastFogMs = nowMs;
                    m_fogUntilMs = nowMs + in.fogBurstSec * 1000.0;
                }
            }
            m_ov.moment = Moment::None;
            look = m == Moment::Countdown ? Look::Celebration : Look::Chorus;
        }
        break;
    }
    case Moment::LastSong:
        in.escalation = 3;
        return;
    case Moment::SlowSong:
        return; // genre forced to BALLAD in decide()
    default:
        return;
    }
    if (look != in.look)
    {
        in.look = look;
        buildLook(in, look, s, in.band, false);
        applySpatialLayer(in, look, s);
    }
}

void Director::applyOverrides(ShowIntent &in, const MusicState &s, double nowMs)
{
    const double beatSecV = s.clock.beatSec();
    // momentary FX: STROBE (max 4 s, then forced pause), BLINDER (2 s), FOG (3 s)
    if (m_ov.strobe)
    {
        const double held = (nowMs - m_ov.strobeSinceMs) / 1000.0;
        if (held > m_params.strobeOverrideMax)
        {
            m_ov.strobe = false;
            m_ov.strobePauseUntilMs = nowMs + m_params.strobeOverrideMax * 1000.0;
            m_strobePauseUntilMs = m_ov.strobePauseUntilMs;
            in.strobe = StrobeIntent();
            logDecision(QStringLiteral("STROBE override auto-released after %1 s").arg(held, 0, 'f', 1), nowMs);
        }
        else if (nowMs >= m_ov.strobePauseUntilMs)
        {
            in.strobe.mode = StrobeMode::Rate;
            in.strobe.noteBeats = 0.5;
            in.strobe.manual = true;
            in.strobe.startMs = m_ov.strobeSinceMs;
            in.strobe.untilMs = m_ov.strobeSinceMs + m_params.strobeOverrideMax * 1000.0;
            if (held < 0.03)
                useStrobe(nowMs, m_params.strobeOverrideMax);
        }
    }
    if (m_ov.blinder)
    {
        const double held = (nowMs - m_ov.blinderSinceMs) / 1000.0;
        if (held > m_params.blinderOverrideMax)
            m_ov.blinder = false;
        else
        {
            in.blinderHold = true;
            in.blinderLevel = venueParams(m_ov.venue).blinderMax;
            if (held < 0.03)
                useBlinder(nowMs, s);
        }
        if (m_ov.blinder == false)
        {
            Accent a;
            a.startMs = nowMs;
            a.env = Envelope::Afterglow;
            a.level = in.blinderLevel > 0 ? in.blinderLevel : venueParams(m_ov.venue).blinderMax;
            a.roleMask = roleBit(Role::Blinder);
            a.white = true;
            a.cct = 3200;
            in.accents.append(a);
        }
    }
    if (m_ov.fog)
    {
        const double held = (nowMs - m_ov.fogSinceMs) / 1000.0;
        if (held > m_params.fogOverrideMax)
            m_ov.fog = false;
        else
        {
            in.fogHold = true;
            m_lastFogMs = nowMs;
            m_fogUntilMs = nowMs;
        }
    }
    if (m_ov.movementFreeze)
        in.freezeMovement = true;
    in.movementScale = m_ov.movementSize;
    in.djSpot = m_ov.djSpot;
    if (m_ov.djSpot)
    {
        RoleLook &f = in.roles[int(Role::Focus)];
        f.active = true;
        f.intensity = qMax(f.intensity, 0.7);
        f.slot = Slot::WarmWhite;
        f.formation = Formation::Converge;
        in.focusPoint = m_rig != NULL ? m_rig->djHead() : QVector3D(0, -0.5f, 1.7f);
    }
    in.grandMaster = m_ov.grandMaster;
    in.blackout = m_ov.blackout;
    in.fullBlackout = m_ov.fullBlackout;
    if (m_ov.houseLights)
    {
        in.look = Look::HouseLights;
        buildLook(in, Look::HouseLights, s, in.band, false);
        in.houseLights = true;
        in.strobe = StrobeIntent();
        in.accents.clear();
        in.fogBurstSec = 0;
        in.fogHold = false;
        in.intensityField = FieldSpec();
        in.colorField = FieldSpec();
        in.extent = 1.0;
    }
    Q_UNUSED(beatSecV)
}

/*****************************************************************************
 * Main decision
 *****************************************************************************/

ShowIntent Director::decide(const MusicState &s, double nowMs)
{
    if (m_engineStartMs < 0.0)
        m_engineStartMs = nowMs;
    const double prevDecision = m_lastDecisionMs;
    m_lastDecisionMs = nowMs;

    ShowIntent in;
    in.lookSerial = m_lookSerial;
    in.venue = m_ov.venue;
    const VenueParams vp = venueParams(m_ov.venue);

    // Signal / idle (19.7)
    if (s.signal)
    {
        m_lastSignalMs = nowMs;
        if (m_firstSignalMs < 0.0)
            m_firstSignalMs = nowMs;
    }
    const bool signalLost = nowMs - m_lastSignalMs > m_params.signalLossSeconds * 1000.0;

    if (s.trackChanged || (m_trackKey.isEmpty() && s.trackKey.isEmpty() == false))
        onTrackChange(s, nowMs);
    if (m_ov.colorLockActive && m_paletteId != m_ov.colorLock)
    {
        const Palette *p = paletteById(m_ov.colorLock);
        if (p != NULL)
        {
            m_palette = *p;
            m_paletteId = p->id;
        }
    }

    // Section tracking
    if (s.section.type != m_section || s.section.occurrence != m_sectionOccurrence)
    {
        if (m_section == SectionType::Bridge && isPeak(s.section.type))
            m_bridgeBeforeChorus = true;
        else if (s.section.type != SectionType::Bridge && isPeak(s.section.type) == false)
            m_bridgeBeforeChorus = false;
        m_section = s.section.type;
        m_sectionOccurrence = s.section.occurrence;
        m_sectionStartBeat = s.clock.beatPos;
        m_sectionStartMs = nowMs;
        m_lastSmallVarBar = 0;
        m_lastBigVarBar = 0;
        m_phraseBigUsed = -1;
        if (s.section.type == SectionType::Build)
            m_buildStartBeat = s.clock.beatPos;
    }
    in.sectionBars = qMax(0.0, (s.clock.beatPos - m_sectionStartBeat) / qMax(1, s.clock.beatsPerBar));

    // Genre (15): override > annotation > detection, blended by confidence
    GenreFamily genre = s.character.genre;
    double conf = s.character.genreConfidence;
    if (s.annotations.hasGenre) { genre = s.annotations.genre; conf = 1.0; }
    if (m_ov.genreOverride) { genre = m_ov.genre; conf = 1.0; }
    if (m_ov.moment == Moment::SlowSong) { genre = GenreFamily::Ballad; conf = 1.0; }
    in.genre = genre;
    in.genreConfidence = conf;
    in.genreParams = blendGenre(genre, conf);
    in.arousal = s.character.arousal >= 0 ? s.character.arousal : 0.5;
    in.valence = s.character.valence >= 0 ? s.character.valence : 0.5;

    // Energy band with operator and annotation bias, night arc ceiling
    int band = s.energy.band + m_ov.energyBias + s.annotations.energyBias;
    int night = m_ov.nightPhase;
    if (night < 0 && vp.nightArc == 2 && m_firstSignalMs > 0 && nowMs - m_firstSignalMs < 45.0 * 60000.0)
        night = 0;
    if (night == 0 && vp.nightArc > 0)
        band = qMin(band, 4);
    band = qBound(0, band, 5);
    in.band = band;
    in.energy = s.energy.energy;

    // Escalation (14.1)
    int esc = 1;
    if (s.section.occurrence >= 2)
        esc = 2;
    if (s.tier >= 2 && s.section.inferred == false && s.section.isLast == 1 && s.section.occurrence >= 2)
        esc = 3;
    if (m_bridgeBeforeChorus && s.section.type == SectionType::Chorus)
        esc = 3;
    if (m_ov.moment == Moment::LastSong)
        esc = 3;
    in.escalation = esc;

    // Venue / safety parameters
    in.maxIntensity = vp.maxIntensity;
    in.ambientFloor = vp.ambientFloor;
    in.maxBlackoutSec = vp.maxBlackout;
    in.flashCapHz = m_params.flashCapHz;
    if (m_ov.expertUnlock && m_ov.safeMode == false && vp.expertFlashCapHz > 0.0)
        in.flashCapHz = qMin(qMin(10.0, vp.expertFlashCapHz), m_ov.expertFlashHz);
    in.redFlashCapHz = qMin(3.0, m_params.redFlashCapHz);
    in.safeMode = m_ov.safeMode;
    in.blindersAllowed = vp.blindersDefault && m_ov.safeMode == false && s.annotations.noBlinder == false;
    in.blinderMax = vp.blinderMax;
    in.audienceBeams = vp.narrowBeamsAudience && m_ov.safeMode == false;
    in.audienceSweepMax = vp.audienceSweepMax;
    in.movementSizeLimit = vp.movementSize;
    in.palette = m_palette;
    in.hueShift = s.character.mode < 0 ? 6.0 : (s.character.mode > 0 ? -4.0 : 0.0);
    // atmosphere decides beam vs surface looks; computed first with the
    // previous frame's knowledge, refined in handleAtmosphere
    in.atmosphere = m_intent.atmosphere;

    // Look selection
    bool reduced = false;
    Look look;
    if (signalLost || s.signal == false)
        look = Look::Idle;
    else
        look = lookForState(s, band, reduced);
    if (prevDecision > 0.0 && nowMs - prevDecision > 500.0)
    {
        // show logic stalled: cut peak tools, fade to PUNT within 2 s
        look = Look::Punt;
        m_signature = Look::Punt;
        m_signatureUntilBeat = s.clock.beatPos + 2.0 / s.clock.beatSec();
        logDecision(QStringLiteral("stall %1 ms -> PUNT").arg(nowMs - prevDecision, 0, 'f', 0), nowMs);
    }
    if ((m_ov.holdLook || m_ov.autoOn == false) && look != Look::Idle && m_look != Look::Idle)
        look = m_look;

    // Build state may turn the build into the suck
    in.look = look;
    handleBuild(in, s, nowMs);
    if (m_ov.forceBuildBars > 0 && m_ov.forceBuildStartBeat >= 0)
        look = in.look = Look::Build;
    if (in.suck || (m_suckUntilMs > nowMs && s.tier >= 2 && look == Look::Build))
    {
        look = in.look = Look::PredropSuck;
        in.suck = true;
    }

    // Look change -> fade time (9.2.5 rule 4)
    if (look != m_look)
    {
        double fade;
        const double bar = s.clock.beatSec() * qMax(1, s.clock.beatsPerBar);
        switch (look)
        {
        case Look::DropDrive:
        case Look::Chorus:
        case Look::StrobeStorm:
        case Look::Celebration:
            fade = m_look == Look::PredropSuck || m_look == Look::CutBlack ? 0.0 : s.clock.beatSec() * 0.25;
            break;
        case Look::PredropSuck:
        case Look::CutBlack:
            fade = s.clock.beatSec() / 16.0;
            break;
        case Look::Breakdown:
        case Look::Idle:
            fade = m_look == Look::Outro ? 4.0 * bar : 2.0 * bar;
            break;
        case Look::Punt:
            fade = 2.0;
            break;
        case Look::HouseLights:
            fade = 0.0;
            break;
        case Look::Intro:
            fade = m_look == Look::Idle ? (s.clock.valid ? bar : 1.0) : bar;
            break;
        default:
            fade = bar;
            break;
        }
        if (signalLost && look == Look::Idle)
            fade = qMin(2.0, bar);
        m_look = look;
        m_lookSerial++;
        m_lookStartMs = nowMs;
        m_lookStartBeat = s.clock.beatPos;
        in.fadeSec = fade;
        logDecision(QStringLiteral("look %1 (section %2, E%3, T%4)").arg(lookName(look),
                    sectionTypeName(s.section.type)).arg(band).arg(s.tier), nowMs);
    }
    else
        in.fadeSec = m_intent.fadeSec;
    in.lookSerial = m_lookSerial;
    in.look = look;

    // Compose
    buildLook(in, look, s, band, reduced);
    applyGenre(in, s);
    applySpatialLayer(in, look, s);
    applyVariation(in, s);
    applyBandLimits(in, band);
    applyDjFx(in, s);

    // inhale dip (11.4): last half beat before a peak at T2+
    if (s.tier >= 2 && s.section.inferred == false && look == Look::PreChorus && isPeak(s.section.nextType)
            && s.section.secondsToBoundary > 0.0 && s.section.secondsToBoundary <= s.clock.beatSec() * 0.5)
    {
        for (int r = 0; r < RoleCount; r++)
            in.roles[r].intensity *= 0.7;
    }
    // section boundary anticipation (13.2): subtle lift in the last phrase
    if (s.tier >= 2 && s.section.inferred == false && s.section.barsToBoundary > 0.0
            && s.section.barsToBoundary <= s.clock.phraseLen && isPeak(s.section.nextType)
            && (look == Look::Verse || look == Look::Groove))
    {
        for (int r = 0; r < RoleCount; r++)
            in.roles[r].intensity = clamp01(in.roles[r].intensity * 1.1);
    }

    if (s.signal && m_ov.autoOn)
    {
        handleEvents(in, s, band, nowMs);
        handleStrobe(in, s, band, nowMs);
    }
    else
    {
        m_inCut = false;
        in.strobe = StrobeIntent();
    }
    handleAtmosphere(in, s, nowMs);
    applyMoment(in, s, nowMs);
    applyOverrides(in, s, nowMs);

    // Atmosphere not available: beam-heavy looks become surface looks (24.4)
    if (in.atmosphere == false)
    {
        RoleLook &air = in.roles[int(Role::Air)];
        if (air.preset == PositionPreset::Sky)
            air.preset = PositionPreset::Floor;
        if (air.formation == Formation::Parallel)
            air.formation = Formation::ZoneSweep;
        if (air.gobo == GoboCategory::Open && in.look != Look::DropDrive)
            air.gobo = GoboCategory::Geometric;
        if (in.look == Look::Build && air.formation == Formation::FollowTarget)
            air.formation = Formation::Converge;
    }
    if (in.blindersAllowed == false)
        in.roles[int(Role::Blinder)].active = false;
    if (in.strobe.mode != StrobeMode::Off && m_rig != NULL && m_rig->hasRole(Role::Strobe) == false)
        in.strobe.useWashFallback = true;
    if (signalLost)
    {
        in.strobe = StrobeIntent();
        in.fogBurstSec = 0;
        in.blinderHold = false;
    }

    in.palette = m_palette;
    in.reason = QStringLiteral("%1 %2 E%3 L%4").arg(lookName(in.look), sectionTypeName(s.section.type))
                    .arg(band).arg(in.escalation);
    m_intent = in;
    return in;
}

QJsonObject Director::status() const
{
    QJsonObject o;
    o.insert("look", lookName(m_intent.look));
    o.insert("palette", m_paletteId);
    o.insert("escalation", m_intent.escalation);
    o.insert("band", m_intent.band);
    o.insert("genre", genreName(m_intent.genre));
    o.insert("genreConfidence", m_intent.genreConfidence);
    o.insert("venue", venueName(m_ov.venue));
    o.insert("buildProgress", m_intent.buildProgress);
    o.insert("atmosphere", m_intent.atmosphere);
    o.insert("flashCapHz", m_intent.flashCapHz);
    QJsonObject ov;
    ov.insert("auto", m_ov.autoOn);
    ov.insert("grandMaster", m_ov.grandMaster);
    ov.insert("blackout", m_ov.blackout);
    ov.insert("houseLights", m_ov.houseLights);
    ov.insert("strobe", m_ov.strobe);
    ov.insert("blinder", m_ov.blinder);
    ov.insert("fog", m_ov.fog);
    ov.insert("colorLock", m_ov.colorLockActive ? m_ov.colorLock : QString());
    ov.insert("holdLook", m_ov.holdLook);
    ov.insert("energyBias", m_ov.energyBias);
    ov.insert("excitement", m_ov.excitement);
    ov.insert("moment", momentName(m_ov.moment));
    ov.insert("safeMode", m_ov.safeMode);
    ov.insert("expertUnlock", m_ov.expertUnlock);
    ov.insert("movementFreeze", m_ov.movementFreeze);
    ov.insert("djSpot", m_ov.djSpot);
    o.insert("overrides", ov);
    QJsonArray log;
    for (int i = 0; i < qMin(10, m_log.size()); i++)
        log.append(m_log.at(i));
    o.insert("log", log);
    return o;
}

} // namespace MusicMode
