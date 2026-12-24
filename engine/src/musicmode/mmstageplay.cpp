/*
  Q Light Controller Plus
  mmstageplay.cpp

  The parts of the show director that play with the stage itself: pictures on
  small matrices, the moments the moving heads give to the DJ, and gobos.

  Licensed under the Apache License, Version 2.0
*/

#include "mmdirector.h"

#include <cmath>

namespace MusicMode
{

QString djMomentName(int moment)
{
    static const char *names[] = { "NONE", "GATHER", "ENTRY", "CROWN", "BUTTON" };
    return moment >= DjNone && moment <= DjButton ? QString::fromLatin1(names[moment]) : QString();
}

/*****************************************************************************
 * Small matrices
 *****************************************************************************/

/** The segments of a strobe are 2 x 6 lights: the pictures of a long LED row
 *  look like noise on them. They get their own ones, in the same colours. */
void ShowDirector::applyPanelShow(const MusicalState &s, const Rig &rig)
{
    ShowPlan &p = m_plan;
    if (rig.hasPanels() == false || p.pixelShow.type == ShowNone)
        return;

    struct Show { int type; double beats; double density; };
    typedef QList<Show> Pool;
    static const Pool calm = Pool() << Show{ PanelFade, 16, 0.5 } << Show{ PanelSine, 16, 0.5 } << Show{ ShowTwinkle, 4, 0.4 }
            << Show{ PanelOrbit, 16, 0.2 } << Show{ ShowBreath, 8, 0.5 };
    static const Pool easy = Pool() << Show{ PanelSine, 8, 0.5 } << Show{ PanelOrbit, 8, 0.2 } << Show{ PanelFade, 8, 0.5 }
            << Show{ PanelDrums, 1, 0.5 } << Show{ PanelZigzag, 8, 0.5 } << Show{ PanelColumns, 1, 0.5 };
    static const Pool groove = Pool() << Show{ PanelOrbit, 4, 0.2 } << Show{ PanelDrums, 1, 0.5 } << Show{ PanelSeesaw, 1, 0.5 }
            << Show{ PanelHeart, 1, 0.5 } << Show{ PanelZigzag, 4, 0.5 } << Show{ PanelColumns, 1, 0.5 }
            << Show{ PanelTurn, 1, 0.5 } << Show{ PanelDiagonal, 4, 0.5 } << Show{ PanelRain, 4, 0.4 };
    static const Pool chorus = Pool() << Show{ PanelOrbit, 4, 0.8 } << Show{ PanelHeart, 1, 0.5 } << Show{ PanelDiagonal, 2, 0.5 }
            << Show{ PanelTurn, 1, 0.5 } << Show{ PanelPinch, 4, 0.5 } << Show{ PanelColumns, 1, 0.5 }
            << Show{ PanelRain, 2, 0.6 } << Show{ PanelChecker, 1, 0.5 } << Show{ PanelSine, 4, 0.5 };
    static const Pool drop = Pool() << Show{ PanelHeart, 1, 0.5 } << Show{ PanelChecker, 0.5, 0.5 } << Show{ PanelOrbit, 2, 0.9 }
            << Show{ PanelPinch, 2, 0.5 } << Show{ PanelTurn, 0.5, 0.5 } << Show{ PanelRain, 1, 0.9 }
            << Show{ PanelZigzag, 2, 0.5 } << Show{ PanelSeesaw, 0.5, 0.5 } << Show{ PanelDrums, 1, 0.5 };

    const int style = styleOf(s);
    const int bpb = qMax(1, s.beatsPerBar);
    const double leds = control(CtlLedBars);
    const bool climbing = p.pixelShow.type == ShowRise || p.pixelShow.type == ShowSwarm;
    Pool pool;
    int bars = 4;
    double fade = 0.25;
    switch (p.look)
    {
    case LookIntro: case LookOutro: case LookBreakdown: case LookSingalong: case LookLightning:
        pool = calm; bars = 8; fade = bpb;
        break;
    case LookVerse: case LookVocalFocus: case LookBridge:
        pool = easy; fade = 1.0;
        break;
    case LookGroove: case LookRetroDisco: case LookSolo:
        pool = p.energyBand <= 2 ? easy : groove;
        break;
    case LookChorus:
        pool = p.energyBand <= 2 ? easy : chorus;
        break;
    case LookPreChorus: case LookBuild:
        pool << Show{ PanelPinch, 4, 0.5 } << Show{ PanelTurn, 1, 0.5 } << Show{ PanelZigzag, 2, 0.5 } << Show{ PanelOrbit, 2, 0.8 };
        break;
    case LookDrop: case LookCelebration: case LookTechnoTunnel: case LookStrobeStorm:
        pool = drop; fade = 0.0;
        break;
    default:
        return;
    }
    if (style == StyleCalm || p.beatCoupled == false)
    {
        pool = calm;
        bars = 8;
        fade = bpb;
    }

    const double barStart = std::floor(s.beat + 1e-6) - (s.beatInBar - 1);
    const int barsIn = qMax(0, int(std::lround((barStart - m_groupKeys[GroupRows].startBeat) / bpb)));
    bars = patternBars(bars);
    quint32 key = hashMix(hashMix(m_seed, 0x504cu), quint32(p.look * 64 + s.section));
    key = hashMix(hashMix(key, m_groupKeys[GroupRows].key), quint32(barsIn / bars + 1000 * m_pickBump) + (climbing ? 500u : 0u));
    if (key != m_panel.key || m_panel.now.type == ShowNone)
    {
        Pool fitting;
        for (const Show &show : pool)
        {
            const bool hard = show.type == PanelChecker || show.type == PanelSeesaw || show.type == PanelRain || show.type == PanelTurn;
            if (pixelShowFits(show.type, style) && (hard == false || leds > 0.35))
                fitting << show;
        }
        if (fitting.isEmpty())
            fitting = calm;
        fitting = fitting.mid(0, patternPool(int(fitting.size())));
        int best = 0;
        double bestAge = -1.0;
        for (int i = 0; i < fitting.size(); i++)
        {
            const int type = fitting.at(i).type;
            const double age = qMin(16, m_panel.count - m_panel.used.value(type, -1000)) + 3.0 * hashUnit(hashMix(key, quint32(i)));
            if (type != m_panel.now.type && age > bestAge)
            {
                bestAge = age;
                best = i;
            }
        }
        const Show show = fitting.at(best);
        const quint32 h = hashMix(key, 0x5078u);
        m_panel.before = m_panel.now;
        m_panel.key = key;
        m_panel.sinceBeat = s.beat;
        m_panel.fade = m_panel.before.type == ShowNone ? 0.0 : fade;
        PixelCard card;
        card.type = show.type;
        card.density = show.density;
        card.beats = show.beats * speedStep(control(CtlSpeed)) / speedStep(controlAuto(CtlSpeed));
        while (card.beats * qMax(0.1, s.beatSec) < pixelShowMinSec(show.type) * lerp(2.2, 1.0, leds))
            card.beats *= 2.0;
        card.reverse = (h & 1u) != 0;
        card.origin = barStart - (barsIn % bars) * bpb;
        card.seed = h;
        // music that comes back shows the same picture again
        if (m_panel.memory.contains(key))
        {
            card = m_panel.memory.value(key);
            card.origin = barStart - (barsIn % bars) * bpb;
        }
        else
            m_panel.memory.insert(key, card);
        m_panel.used.insert(card.type, m_panel.count++);
        m_panel.now = card;
    }
    PixelCard &now = m_panel.now;
    now.slotA = p.pixelShow.slotA;
    now.slotB = p.pixelShow.slotB;
    now.slotC = p.pixelShow.slotC;
    now.black = p.pixelShow.black;
    now.depth = p.pixelShow.depth;
    p.panelShow = now;
    p.panelFrom = m_panel.before;
    p.panelBlend = m_panel.fade > 0.0 ? smooth01((s.beat - m_panel.sinceBeat) / m_panel.fade) : 1.0;
}

/*****************************************************************************
 * The DJ
 *****************************************************************************/

/** Not every song and not every drop: the heads only leave their picture when
 *  the song has a moment that is worth it. */
int ShowDirector::chooseDjMoment(const MusicalState &s, const Rig &rig, double *progress) const
{
    const ShowPlan &p = m_plan;
    *progress = 0.0;
    if (rig.layoutLevel() < LayoutL2 || rig.stageWidth() <= 0.5 || rig.moverCount() < 2)
        return DjNone;
    const int bpb = qMax(1, s.beatsPerBar);
    const int style = styleOf(s);
    // bands, ballads and classical music have nobody at the decks to show
    const bool fits = (isClubStyle(style) || style == StylePop || style == StyleUrban)
            && s.planned && p.beatCoupled && m_moment == MomentNone;
    if (fits == false)
        return DjNone;

    // the build closes on the DJ, the drop breaks out of him
    if ((p.look == LookBuild || p.look == LookPredropSuck) && s.nextHitType == EvDropHit && s.beatsToNextHit > 0.0)
    {
        const double window = (4.0 * bpb * s.beatSec > 6.0 ? 4.0 : 8.0) * bpb;
        int role = DropMain;
        const double power = s.song.powers.isEmpty() ? 1.0
                : s.song.powerAt(s.positionSec + s.beatsToNextHit * s.beatSec + 0.5, &role);
        const int drop = int(std::lround(s.beat + s.beatsToNextHit));
        const bool worth = role == DropFinal
                || (role == DropMain && power >= 0.86 && hashUnit(hashMix(m_seed, quint32(drop) + 0x444au)) < 0.5);
        if (worth && s.beatsToNextHit <= window)
        {
            *progress = clamp01(1.0 - (s.beatsToNextHit - 1.0) / qMax(1.0, window - 1.0));
            return DjGather;
        }
    }

    // a new song takes over: four bars for the one who put it on
    const double since = s.beat - m_trackSinceBeat;
    if (since >= 0.0 && since < 4.0 * bpb && isPeakSection(s.section) == false && s.section != SecSilence
            && p.look != LookBuild && p.energyBand >= 1 && s.song.powers.isEmpty() == false
            && hashUnit(hashMix(m_seed, 0x494eu)) < 0.6)
    {
        *progress = since / (4.0 * bpb);
        return DjEntry;
    }

    // the final drop: first the crowd, then the DJ gets his crown
    if (p.look == LookDrop && s.dropRole == DropFinal && s.barsToBoundary >= 0.0)
    {
        const double bars = (s.beat - s.sectionStartBeat) / bpb;
        const double length = bars + s.barsToBoundary;
        if (length >= 15.0 && bars >= 8.0 && bars < 12.0)
        {
            *progress = (bars - 8.0) / 4.0;
            return DjCrown;
        }
    }
    return DjNone;
}

void ShowDirector::applyDjMoment(int moment, double progress, const MusicalState &s, const Rig &rig)
{
    ShowPlan &p = m_plan;
    p.djMoment = moment;
    if (moment == DjNone || rig.moverCount() == 0)
        return;

    MoveCard &mv = p.move;
    RoleCard &air = p.roles[RoleAir];
    mv.freeze = false;
    mv.ramp = false;
    mv.prism = false;
    mv.zoom = 0.15;
    switch (moment)
    {
    case DjGather:
        // the ring closes; in the dark beat before the drop the heads are already there
        mv.path = PathCircles;
        mv.zone = ZoneDj;
        mv.size = 1.0 - smooth01(progress);
        mv.cycleBeats = 8;
        mv.ramp = true;
        if (p.look == LookBuild)
            air.intensity = qMax(air.intensity, lerp(0.55, 0.95, progress));
        break;
    case DjEntry:
        mv.path = PathWave;
        mv.zone = ZoneDj;
        mv.size = lerp(0.7, 0.25, smooth01(1.5 * progress));
        mv.cycleBeats = 16;
        mv.ramp = true;
        air.intensity = qMax(air.intensity, 0.80);
        air.pulseDepth = qMin(air.pulseDepth, 0.25);
        // the others leave him the stage
        p.groupLevel[GroupLamps] = qMin(p.groupLevel[GroupLamps], 0.65);
        p.groupLevel[GroupRows] = qMin(p.groupLevel[GroupRows], 0.75);
        break;
    case DjCrown:
        mv.path = PathFan;
        mv.zone = ZoneCrown;
        mv.size = 1.0;
        mv.cycleBeats = 8;
        air.intensity = qMax(air.intensity, 0.95);
        break;
    case DjButton:
    {
        // the operator can hold it as long as he likes: ring and crown take turns
        const bool crown = s.hasClock && (int(std::floor(s.beat / (4.0 * qMax(1, s.beatsPerBar)))) & 1) == 1;
        mv.path = crown ? PathFan : PathCircles;
        mv.zone = crown ? ZoneCrown : ZoneDj;
        mv.size = 0.35;
        mv.cycleBeats = 8;
        air.intensity = qMax(air.intensity, 0.90);
        air.pulseDepth = qMin(air.pulseDepth, 0.35);
        p.groupLevel[GroupLamps] = qMin(p.groupLevel[GroupLamps], 0.8);
        break;
    }
    default:
        break;
    }
    p.groupLevel[GroupHeads] = qMax(p.groupLevel[GroupHeads], 1.0);
    // nobody of them leaves for the performer: they are all there
    p.roles[RoleFocus].intensity = 0.0;
}

/*****************************************************************************
 * Gobos
 *****************************************************************************/

/** A gobo needs something to land on, or haze that shows its rays. The place
 *  the heads point to decides which wheel and which pictures can be seen. */
void ShowDirector::applyGobos(const MusicalState &s, const Rig &rig)
{
    MoveCard &mv = m_plan.move;
    const ShowPlan &p = m_plan;
    mv.goboUse = GoboNoUse;
    if (rig.moverCount() == 0 || p.look == LookIdle || p.look == LookStopped || p.look == LookPaused)
        return;

    int zone = mv.zone;
    if (mv.path == PathNone)
        zone = mv.preset == PosFloor || mv.preset == PosHome || mv.preset == PosDj ? int(ZoneStage)
             : (mv.preset == PosWalls ? int(ZoneSides) : (mv.preset == PosCeiling ? int(ZoneRoom) : int(ZoneAudience)));
    // without haze the beams above the crowd still end on a wall or the ceiling.
    // The operator tells whether there is haze: the hazer need not be patched here
    const bool air = m_settings.atmosphereAvailable && m_safeMode == false
            && (zone == ZoneAudience || zone == ZoneSky || zone == ZoneSplit || zone == ZoneCrown);

    double share = 0.0, speed = 0.2;
    bool calm = false;
    switch (p.look)
    {
    case LookIntro: case LookOutro: share = 0.75; speed = 0.12; calm = true; break;
    case LookBreakdown: case LookSingalong: case LookLightning: share = 0.85; speed = 0.10; calm = true; break;
    case LookVerse: case LookBridge: case LookVocalFocus: share = 0.60; speed = 0.18; break;
    case LookGroove: case LookRetroDisco: case LookSolo: share = 0.50; speed = 0.35; break;
    case LookChorus: share = 0.40; speed = 0.45; break;
    case LookDrop: case LookCelebration: case LookTechnoTunnel: share = air ? 0.35 : 0.20; speed = 0.80; break;
    default: break;     // builds and hits: narrow open beams have the most power
    }
    const int style = styleOf(s);
    switch (style)
    {
    case StyleMelodic: case StyleConcert: case StyleCalm: share *= 1.15; break;
    case StyleDark: case StyleFestival: share *= 0.85; break;
    default: break;
    }
    if (p.djMoment == DjEntry || p.djMoment == DjButton)
        share = 1.0;                // a pattern around the booth
    else if (p.djMoment != DjNone)
        share = 0.0;
    if (zone == ZoneCrowd)
        share = 0.0;                // through the crowd: soft and open

    const quint32 key = hashMix(hashMix(hashMix(m_seed, 0x474fu + quint32(p.look)), m_groupKeys[GroupHeads].key),
                                quint32(slotOf(s, 8, GroupHeads)));
    if (hashUnit(key) >= share)
    {
        mv.gobo = GoboOpen;
        mv.goboRotate = false;
        return;
    }
    mv.goboUse = air ? GoboAir : GoboSurface;
    // in the air only a turning picture looks alive; on the floor both have their place
    const bool rotate = air || hashUnit(hashMix(key, 1u)) < (calm ? 0.60 : 0.40);
    switch (style)
    {
    case StyleDark: case StyleFestival: mv.goboMood = GoboEdgy; break;
    case StyleCalm: case StyleMelodic: case StyleUrban: mv.goboMood = GoboSoft; break;
    default: mv.goboMood = hashUnit(hashMix(key, 2u)) < 0.5 ? GoboSoft : GoboEdgy; break;
    }
    double conf = 0;
    const int genre = effectiveGenre(m_settings, s, m_moment, &conf);
    if ((genre == GenreRock || genre == GenreHard || s.metal) && air == false && isPeakSection(s.section))
        mv.goboMood |= GoboFlames;
    mv.gobo = rotate ? GoboRotating : (mv.goboMood & GoboEdgy ? GoboGeometric : GoboBreakup);
    mv.goboRotate = rotate;
    mv.goboSpeed = speed;
    mv.goboPick = hashMix(key, 3u);
    mv.goboPairs = hashUnit(hashMix(key, 4u)) < 0.25;
    if (air == false)
        mv.prism = false;           // three pictures on top of each other are no picture
}

} // namespace MusicMode
