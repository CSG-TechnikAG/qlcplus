/*
  Q Light Controller Plus
  mmprofiles.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmprofiles.h"

#include <cmath>

namespace MusicMode
{

LightColor Palette::slot(int s, int rainbowStep) const
{
    if (rainbow && (s == SlotP1 || s == SlotP2 || s == SlotP3))
    {
        const double base = (rainbowStep % 6) * 60.0;
        if (s == SlotP1) return LightColor(base, 1.0);
        if (s == SlotP2) return LightColor(base + 180.0, 1.0);
        return LightColor(base + 60.0, 1.0);
    }
    switch (s)
    {
    case SlotP1: return p1;
    case SlotP2: return p2;
    case SlotP3: return p3;
    case SlotAcc: return acc;
    case SlotFloor:
    {
        LightColor f = p1;
        if (f.isWhite() == false)
            f.sat *= 0.55;
        return f;
    }
    case SlotWarmWhite: return LightColor::white(3200);
    default: return p1;
    }
}

static Palette mk(const char *id, LightColor p1, LightColor p2, LightColor p3, LightColor acc,
                  double v, double a, QList<int> genres)
{
    Palette p;
    p.id = QString::fromLatin1(id);
    p.p1 = p1;
    p.p2 = p2;
    p.p3 = p3;
    p.acc = acc;
    p.valence = v;
    p.arousal = a;
    p.genres = genres;
    return p;
}

const QList<Palette> &paletteLibrary()
{
    static QList<Palette> lib;
    if (lib.isEmpty())
    {
        typedef LightColor C;
        lib << mk("ICE_BLUE", C(210, .8), C(185, .9), C(260, .7), C::white(6500), .40, .55,
                  { GenreTechno, GenreTrance, GenreDnb });
        lib << mk("DEEP_OCEAN", C(225, 1), C(175, .8), C(280, .8), C::white(5600), .35, .35,
                  { GenreAmbient, GenreTrance, GenreBallad });
        lib << mk("SUNSET", C(30, 1), C(330, .9), C(270, .7), C::white(3200), .75, .60,
                  { GenreHouse, GenrePop, GenreTrance });
        lib << mk("GOLDEN_HOUR", C(38, .7), C(20, .9), C(0, .6), C::white(2700), .80, .30,
                  { GenreRnbSoul, GenreBallad, GenreAmbient });
        lib << mk("INFERNO", C(0, 1), C(20, 1), C(40, 1), C::white(5600), .30, .90,
                  { GenreRock, GenreHard, GenreHipHop, GenreBass });
        lib << mk("RED_MONO", C(0, 1), C(0, 1), C(350, 1), C::white(6500), .20, .80,
                  { GenreTechno, GenreHard });
        lib << mk("PURE_WHITE", C::white(5600), C::white(6500), C::white(3200), C::white(6500),
                  .50, .70, { GenreTechno, GenreRock });
        lib << mk("ACID", C(95, 1), C(280, 1), C(180, 1), C::white(6500), .60, .85,
                  { GenreBass, GenreEdm, GenreTrance });
        lib << mk("ROYAL", C(275, .9), C(45, .9), C(220, .8), C::white(3200), .60, .60,
                  { GenreHipHop, GenreRnbSoul });
        lib << mk("CANDY", C(320, .7), C(185, .7), C(50, .6), C::white(5600), .90, .70,
                  { GenrePop, GenreHouse, GenreEdm });
        lib << mk("TROPICAL", C(160, .9), C(35, 1), C(320, .9), C::white(3200), .85, .70,
                  { GenreLatinAfro, GenrePop });
        lib << mk("FOREST", C(130, .8), C(60, .7), C(30, .9), C::white(4000), .60, .40,
                  { GenreLatinAfro, GenreAmbient });
        Palette uv = mk("UV_NIGHT", C(265, 1), C(300, 1), C(200, .9), C::uvColor(), .40, .60,
                        { GenreHouse, GenreTechno, GenreBass, GenreHipHop });
        uv.uvAccent = true;
        lib << uv;
        lib << mk("NEON_CLASH", C(300, 1), C(120, 1), C(200, 1), C::white(6500), .70, .90,
                  { GenreEdm, GenreBass, GenreHard, GenreDnb, GenrePop });
        Palette rb = mk("RAINBOW_PARTY", C(0, 1), C(180, 1), C(60, 1), C::white(5600), .95, .80,
                        { GenreParty, GenreHouse });
        rb.rainbow = true;
        lib << rb;
        lib << mk("MIDNIGHT_ROSE", C(345, .8), C(260, .7), C(220, .7), C::white(3200), .35, .30,
                  { GenreBallad, GenreRnbSoul, GenreHipHop });
    }
    return lib;
}

int paletteIndex(const QString &id)
{
    const QString u = id.trimmed().toUpper();
    const QList<Palette> &lib = paletteLibrary();
    for (int i = 0; i < lib.size(); i++)
    {
        if (lib.at(i).id == u)
            return i;
    }
    return -1;
}

Palette paletteById(const QString &id)
{
    const int i = paletteIndex(id);
    return i >= 0 ? paletteLibrary().at(i) : Palette();
}

Palette harmonicPalette(const QString &camelot, double valence, double arousal)
{
    Palette p;
    p.id = QStringLiteral("HARMONIC");
    bool ok = false;
    const int n = camelot.left(camelot.size() - 1).toInt(&ok);
    const bool minor = camelot.endsWith('A');
    const double h1 = ok ? (n - 1) * 30.0 : 210.0;
    const double sat = qBound(0.5, 0.75 + 0.25 * arousal - (minor ? 0.1 : 0.0), 1.0);
    p.p1 = LightColor(h1, sat);
    p.p2 = LightColor(h1 + 150.0, sat);
    p.p3 = LightColor(h1 + 60.0, sat * 0.9);
    p.acc = LightColor::white(minor ? 4000 : 6500);
    p.valence = valence;
    p.arousal = arousal;
    return p;
}

QStringList bankPaletteHint(int bank)
{
    switch (bank)
    {
    case 1: return QStringList() << "ICE_BLUE" << "DEEP_OCEAN";
    case 2: return QStringList() << "FOREST" << "GOLDEN_HOUR";
    case 3: return QStringList() << "INFERNO" << "SUNSET";
    case 5: return QStringList() << "GOLDEN_HOUR" << "SUNSET";
    case 6: return QStringList() << "NEON_CLASH" << "CANDY";
    case 7: return QStringList() << "UV_NIGHT";
    case 8: return QStringList() << "RED_MONO" << "PURE_WHITE";
    default: return QStringList();
    }
}

int choosePalette(double valence, double arousal, int genre, double genreConfidence,
                  const QStringList &recent, quint32 seed, int rbBank)
{
    const QList<Palette> &lib = paletteLibrary();
    const QStringList preferred = genrePalettes(genre);
    const QStringList bank = bankPaletteHint(rbBank);

    QVector<double> score(lib.size());
    for (int i = 0; i < lib.size(); i++)
    {
        const Palette &p = lib.at(i);
        const double dv = p.valence - valence;
        const double da = p.arousal - arousal;
        const double dist = std::sqrt(dv * dv + da * da) / 1.4142;
        double affinity = 0.0;
        if (p.genres.contains(genre))
            affinity = 0.6;
        const int pref = preferred.indexOf(p.id);
        if (pref >= 0)
            affinity = qMax(affinity, 1.0 - pref * 0.15);
        affinity *= qMax(0.3, genreConfidence);
        double variety = 0.0;
        const int r = recent.indexOf(p.id);
        if (r >= 0 && r < 2)
            variety = 1.0;
        double s = 0.6 * dist + 0.3 * (1.0 - affinity) + 0.1 * variety;
        if (bank.contains(p.id))
            s -= 0.25; // strong user hint
        // deterministic tie-break per track
        s += hashUnit(hashMix(seed, quint32(i))) * 0.02;
        score[i] = s;
    }
    int best = 0;
    for (int i = 1; i < lib.size(); i++)
    {
        if (score.at(i) < score.at(best))
            best = i;
    }
    // hard exclusion of a recently used palette when an alternative is close
    if (recent.mid(0, 2).contains(lib.at(best).id))
    {
        int alt = -1;
        for (int i = 0; i < lib.size(); i++)
        {
            if (recent.mid(0, 2).contains(lib.at(i).id))
                continue;
            if (alt < 0 || score.at(i) < score.at(alt))
                alt = i;
        }
        if (alt >= 0 && score.at(alt) - score.at(best) <= 0.15)
            best = alt;
    }
    return best;
}

/** Smallest distance between two hues of the palettes; white goes with everything. */
static double hueKinship(const Palette &a, const Palette &b)
{
    double best = 180.0;
    for (const LightColor &x : { a.p1, a.p2, a.p3 })
        for (const LightColor &y : { b.p1, b.p2, b.p3 })
            best = qMin(best, x.isWhite() || y.isWhite() ? 30.0 : qAbs(hueDelta(x.hue, y.hue)));
    return best;
}

static double leadDistance(const LightColor &a, const LightColor &b)
{
    if (a.isWhite() || b.isWhite())
        return a.isWhite() && b.isWhite() ? 0.0 : 90.0;
    return qAbs(hueDelta(a.hue, b.hue));
}

/** A palette of the library that shares a colour with the song, but looks
 *  different at first sight. `peak`: the second colour leads (drop, chorus). */
static Palette relatedPalette(const Palette &song, double valence, double arousal, int genre, double confidence,
                              quint32 seed, bool peak, QStringList &used)
{
    const QStringList preferred = genrePalettes(genre);
    Palette best = song;
    double bestScore = 1e9;
    for (const Palette &p : paletteLibrary())
    {
        // several minutes of white or of rainbow are not a colour scheme
        if (used.contains(p.id) || p.rainbow || p.id == "PURE_WHITE")
            continue;
        const double dv = p.valence - clamp01(valence), da = p.arousal - clamp01(arousal);
        const int pref = preferred.indexOf(p.id);
        double affinity = p.genres.contains(genre) ? 0.6 : 0.0;
        if (pref >= 0)
            affinity = qMax(affinity, 1.0 - pref * 0.15);
        affinity *= qMax(0.3, confidence);
        const double kin = clamp01(hueKinship(p, song) / 60.0);
        const double same = 1.0 - clamp01(leadDistance(peak ? p.p2 : p.p1, song.p1) / 60.0);
        const double score = 0.45 * std::sqrt(dv * dv + da * da) / 1.4142 + 0.25 * (1.0 - affinity) + 0.35 * kin
                + 0.30 * same + 0.03 * hashUnit(hashMix(seed, hashString(p.id)));
        if (score < bestScore)
        {
            bestScore = score;
            best = p;
        }
    }
    used << best.id;
    // no colour in common: the song lends its own
    if (hueKinship(best, song) > 40.0)
        (peak ? best.p3 : best.p2) = song.p1;
    return best;
}

QVector<Palette> sectionPalettes(const Palette &song, double valence, double arousal, int genre,
                                 double genreConfidence, quint32 seed)
{
    QVector<Palette> out(SecCount, song);
    Palette intro = song, calm = song, chorus = song, drop = song, bridge = song;
    if (song.id == "HARMONIC")
    {
        // around the colour of the key: the neighbour that is closer to blue
        // for the quiet parts, the opposite side of the circle for the peaks
        const double h = song.p1.hue, sat = song.p1.sat;
        const double side = qAbs(hueDelta(h - 60.0, 235.0)) <= qAbs(hueDelta(h + 60.0, 235.0)) ? -1.0 : 1.0;
        intro.p2 = LightColor(h + side * 60.0, sat * 0.95);
        intro.p3 = LightColor(h + side * 30.0, sat * 0.9);
        calm.p1 = LightColor(h + side * 60.0, sat * 0.9);
        calm.p2 = LightColor(h, sat * 0.9);
        calm.p3 = LightColor(h + side * 100.0, sat * 0.85);
        chorus.p3 = LightColor(h + 210.0, sat);
        drop.p2 = LightColor(h + 180.0, qMax(0.95, sat));
        drop.p1 = LightColor(h + 240.0, qMax(0.95, sat));
        drop.p3 = LightColor(h, sat);
        bridge.p3 = LightColor(h - 90.0, sat);
        bridge.p1 = LightColor(h - 120.0, sat * 0.9);
        bridge.p2 = LightColor(h, sat);
    }
    else
    {
        QStringList used;
        used << song.id;
        if (song.rainbow == false)
        {
            drop = relatedPalette(song, valence, arousal + 0.25, genre, genreConfidence, seed, true, used);
            chorus = relatedPalette(song, valence + 0.1, arousal + 0.1, genre, genreConfidence, seed, true, used);
        }
        calm = relatedPalette(song, valence, qMax(0.2, arousal - 0.35), genre, genreConfidence, seed, false, used);
        bridge = relatedPalette(song, valence - 0.1, arousal - 0.1, genre, genreConfidence, seed, false, used);
        qSwap(bridge.p1, bridge.p3);    // the third colour leads a bridge
        if (song.rainbow == false)
            intro.p3 = calm.p1;
    }
    out[SecIntro] = out[SecOutro] = intro;
    out[SecBreakdown] = calm;
    out[SecChorus] = chorus;
    out[SecDrop] = drop;
    out[SecBridge] = bridge;
    // tension: from the colour of the song to the one that follows
    for (int section : { int(SecPreChorus), int(SecBuild) })
    {
        const Palette &next = section == SecBuild ? drop : chorus;
        if (song.rainbow == false)
        {
            out[section].p2 = next.p2;
            out[section].acc = next.acc;
        }
    }
    return out;
}

GenreProfile genreProfile(int genre, bool metal)
{
    GenreProfile g;
    auto set = [&g](double ms, double sz, double pd, double ad, double st, int mh, double wh,
                    double ca, double hz, double wa)
    {
        g.moveSpeed = ms; g.moveSize = sz; g.pulseDepth = pd; g.accentDensity = ad;
        g.strobe = st; g.maxHues = mh; g.white = wh; g.cadence = ca; g.haze = hz; g.warm = wa;
    };
    switch (genre)
    {
    case GenreHouse:      set(1.0, 0.9, 0.9, 1.0, 0.4, 2, 0.3, 1.0, 0.5, 0.5); break;
    case GenreTechno:     set(0.8, 1.0, 1.0, 0.8, 0.9, 1, 0.7, 2.0, 0.8, 0.1); break;
    case GenreTrance:     set(0.9, 1.0, 0.7, 0.7, 0.6, 2, 0.4, 2.0, 0.8, 0.2); break;
    case GenreEdm:        set(1.2, 1.0, 1.0, 1.2, 0.8, 3, 0.5, 0.5, 0.7, 0.2); break;
    case GenreBass:       set(0.7, 1.0, 1.0, 1.3, 0.9, 2, 0.5, 0.5, 0.7, 0.1); break;
    case GenreDnb:        set(1.0, 1.0, 0.9, 1.1, 0.7, 2, 0.4, 1.0, 0.7, 0.1); break;
    case GenreHard:       set(1.2, 1.0, 1.2, 1.2, 0.9, 2, 0.6, 0.5, 0.8, 0.1); break;
    case GenreHipHop:     set(0.6, 0.8, 1.0, 1.0, 0.5, 2, 0.3, 1.0, 0.4, 0.6); break;
    case GenreRnbSoul:    set(0.6, 0.7, 0.6, 0.6, 0.1, 2, 0.2, 1.0, 0.3, 0.8); break;
    case GenrePop:        set(1.0, 0.9, 0.9, 1.0, 0.5, 3, 0.4, 1.0, 0.5, 0.4); break;
    case GenreRock:       set(metal ? 1.2 : 0.9, 1.0, 1.0, 1.2, metal ? 0.9 : 0.6, 2, 0.7, 1.0, 0.6, 0.8); break;
    case GenreLatinAfro:  set(1.0, 0.9, 0.9, 0.9, 0.3, 3, 0.3, 1.0, 0.4, 0.6); break;
    case GenreParty:      set(1.0, 1.0, 1.0, 0.8, 0.3, 4, 0.3, 1.0, 0.3, 0.6); break;
    case GenreBallad:     set(0.3, 0.6, 0.1, 0.2, 0.0, 2, 0.2, 2.0, 0.4, 0.9); break;
    case GenreAmbient:    set(0.3, 0.7, 0.2, 0.2, 0.0, 2, 0.1, 2.0, 0.5, 0.5); break;
    case GenreOrchestral: set(0.4, 0.8, 0.0, 0.3, 0.0, 2, 0.3, 2.0, 0.5, 0.6); break;
    default:              set(0.8, 0.8, 0.8, 0.8, 0.4, 2, 0.4, 1.0, 0.5, 0.4); break;
    }
    return g;
}

GenreProfile blendedGenreProfile(int genre, double confidence, bool metal)
{
    const GenreProfile u = genreProfile(GenreUniversal, false);
    const GenreProfile f = genreProfile(genre, metal);
    const double c = clamp01(confidence);
    GenreProfile g;
    g.moveSpeed = lerp(u.moveSpeed, f.moveSpeed, c);
    g.moveSize = lerp(u.moveSize, f.moveSize, c);
    g.pulseDepth = lerp(u.pulseDepth, f.pulseDepth, c);
    g.accentDensity = lerp(u.accentDensity, f.accentDensity, c);
    g.strobe = lerp(u.strobe, f.strobe, c);
    g.maxHues = c >= 0.5 ? f.maxHues : u.maxHues;
    g.white = lerp(u.white, f.white, c);
    g.cadence = lerp(u.cadence, f.cadence, c);
    g.haze = lerp(u.haze, f.haze, c);
    g.warm = lerp(u.warm, f.warm, c);
    return g;
}

QStringList genrePalettes(int genre)
{
    switch (genre)
    {
    case GenreHouse: return { "SUNSET", "UV_NIGHT", "CANDY", "GOLDEN_HOUR", "RAINBOW_PARTY" };
    case GenreTechno: return { "RED_MONO", "PURE_WHITE", "ICE_BLUE", "UV_NIGHT" };
    case GenreTrance: return { "ICE_BLUE", "DEEP_OCEAN", "SUNSET", "MIDNIGHT_ROSE" };
    case GenreEdm: return { "NEON_CLASH", "ACID", "CANDY", "INFERNO" };
    case GenreBass: return { "ACID", "INFERNO", "NEON_CLASH", "UV_NIGHT" };
    case GenreDnb: return { "ACID", "ICE_BLUE", "INFERNO", "NEON_CLASH" };
    case GenreHard: return { "INFERNO", "RED_MONO", "NEON_CLASH" };
    case GenreHipHop: return { "ROYAL", "GOLDEN_HOUR", "UV_NIGHT", "INFERNO", "MIDNIGHT_ROSE" };
    case GenreRnbSoul: return { "GOLDEN_HOUR", "ROYAL", "MIDNIGHT_ROSE", "SUNSET" };
    case GenrePop: return { "CANDY", "SUNSET", "NEON_CLASH", "TROPICAL" };
    case GenreRock: return { "INFERNO", "PURE_WHITE", "ICE_BLUE", "GOLDEN_HOUR" };
    case GenreLatinAfro: return { "TROPICAL", "SUNSET", "FOREST", "CANDY" };
    case GenreParty: return { "RAINBOW_PARTY", "CANDY", "SUNSET", "GOLDEN_HOUR" };
    case GenreBallad: return { "GOLDEN_HOUR", "MIDNIGHT_ROSE", "DEEP_OCEAN", "SUNSET" };
    case GenreAmbient: return { "DEEP_OCEAN", "FOREST", "GOLDEN_HOUR", "ICE_BLUE" };
    default: return QStringList();
    }
}

VenueProfile::VenueProfile()
    : maxIntensity(1.0), flashCap(3.0), expertAllowed(false), maxContinuousStrobe(4.0)
    , strobePerMinute(10.0), blinders(true), blinderMax(1.0), blinderHitsPerMinute(4)
    , audienceSweepMax(1.0), audienceSweepNarrow(true), hazeBase(0.5), fogBursts(true)
    , ambientFloor(0.05), maxBlackout(4.0), moveSizeLimit(1.0), budgetFactor(1.0)
{
}

VenueProfile venueProfile(int venue)
{
    VenueProfile v;
    switch (venue)
    {
    case VenueHome:
        v.maxIntensity = 0.7; v.flashCap = 3.0; v.expertAllowed = false;
        v.maxContinuousStrobe = 2.0; v.strobePerMinute = 4.0;
        v.blinders = false; v.blinderMax = 0.5; v.blinderHitsPerMinute = 2;
        v.audienceSweepMax = 0.4; v.audienceSweepNarrow = false;
        v.hazeBase = 0.1; v.fogBursts = false; v.ambientFloor = 0.03;
        v.maxBlackout = 4.0; v.moveSizeLimit = 0.6; v.budgetFactor = 0.5;
        break;
    case VenueEvent:
        v.maxIntensity = 0.9; v.flashCap = 3.0; v.expertAllowed = false;
        v.maxContinuousStrobe = 2.0; v.strobePerMinute = 6.0;
        v.blinders = true; v.blinderMax = 0.5; v.blinderHitsPerMinute = 2;
        v.audienceSweepMax = 0.5; v.audienceSweepNarrow = false;
        v.hazeBase = 0.25; v.fogBursts = false; v.ambientFloor = 0.05;
        v.maxBlackout = 2.0; v.moveSizeLimit = 0.8; v.budgetFactor = 0.7;
        break;
    case VenueStage:
        v.maxIntensity = 1.0; v.flashCap = 3.0; v.expertAllowed = true;
        v.maxContinuousStrobe = 6.0; v.strobePerMinute = 15.0;
        v.blinders = true; v.blinderMax = 1.0; v.blinderHitsPerMinute = 6;
        v.audienceSweepMax = 1.0; v.audienceSweepNarrow = true;
        v.hazeBase = 0.7; v.fogBursts = true; v.ambientFloor = 0.05;
        v.maxBlackout = 4.0; v.moveSizeLimit = 1.0; v.budgetFactor = 1.2;
        break;
    case VenueClub:
    default:
        v.maxIntensity = 1.0; v.flashCap = 3.0; v.expertAllowed = true;
        v.maxContinuousStrobe = 4.0; v.strobePerMinute = 10.0;
        v.blinders = true; v.blinderMax = 1.0; v.blinderHitsPerMinute = 4;
        v.audienceSweepMax = 1.0; v.audienceSweepNarrow = true;
        v.hazeBase = 0.5; v.fogBursts = true; v.ambientFloor = 0.05;
        v.maxBlackout = 4.0; v.moveSizeLimit = 1.0; v.budgetFactor = 1.0;
        break;
    }
    return v;
}

} // namespace MusicMode
