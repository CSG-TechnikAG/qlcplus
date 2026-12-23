/*
  Q Light Controller Plus
  mmsong.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmsong.h"

#include <algorithm>
#include <cmath>

namespace MusicMode
{

QString lightStyleName(int style)
{
    static const char *names[StyleCount] = { "CLUB", "DARK", "MELODIC", "FESTIVAL", "POP", "CONCERT", "URBAN", "CALM" };
    return style >= 0 && style < StyleCount ? QString::fromLatin1(names[style]) : QString();
}

struct FamilyTraits { double style[StyleCount]; double warmth; };

/** What a genre family looks like: shares of the styles and warmth. */
static const FamilyTraits &traits(int genre)
{
    //                                       club  dark  melo  fest  pop   conc  urban calm
    static const FamilyTraits table[GenreCount] = {
        /* universal */                  { { 0.20, 0.00, 0.00, 0.00, 0.80, 0.00, 0.00, 0.00 }, 0.50 },
        /* house */                      { { 1.00, 0.00, 0.00, 0.00, 0.00, 0.00, 0.00, 0.00 }, 0.58 },
        /* techno */                     { { 0.00, 1.00, 0.00, 0.00, 0.00, 0.00, 0.00, 0.00 }, 0.08 },
        /* trance */                     { { 0.00, 0.10, 0.90, 0.00, 0.00, 0.00, 0.00, 0.00 }, 0.22 },
        /* edm */                        { { 0.25, 0.00, 0.05, 0.70, 0.00, 0.00, 0.00, 0.00 }, 0.38 },
        /* bass */                       { { 0.15, 0.10, 0.00, 0.75, 0.00, 0.00, 0.00, 0.00 }, 0.15 },
        /* dnb */                        { { 0.00, 0.10, 0.00, 0.90, 0.00, 0.00, 0.00, 0.00 }, 0.15 },
        /* hard */                       { { 0.00, 0.10, 0.00, 0.90, 0.00, 0.00, 0.00, 0.00 }, 0.10 },
        /* hiphop */                     { { 0.00, 0.00, 0.00, 0.00, 0.00, 0.00, 1.00, 0.00 }, 0.58 },
        /* rnb */                        { { 0.00, 0.00, 0.00, 0.00, 0.10, 0.00, 0.80, 0.10 }, 0.88 },
        /* pop */                        { { 0.00, 0.00, 0.00, 0.00, 1.00, 0.00, 0.00, 0.00 }, 0.62 },
        /* rock */                       { { 0.00, 0.00, 0.00, 0.00, 0.00, 1.00, 0.00, 0.00 }, 0.78 },
        /* latin */                      { { 0.10, 0.00, 0.00, 0.00, 0.60, 0.00, 0.30, 0.00 }, 0.72 },
        /* party */                      { { 0.10, 0.00, 0.00, 0.00, 0.90, 0.00, 0.00, 0.00 }, 0.60 },
        /* ballad */                     { { 0.00, 0.00, 0.00, 0.00, 0.00, 0.00, 0.00, 1.00 }, 0.95 },
        /* ambient */                    { { 0.00, 0.00, 0.05, 0.00, 0.00, 0.00, 0.00, 0.95 }, 0.55 },
        /* orchestral */                 { { 0.00, 0.00, 0.00, 0.00, 0.00, 0.10, 0.00, 0.90 }, 0.78 },
    };
    return table[genre >= 0 && genre < GenreCount ? genre : int(GenreUniversal)];
}

int styleOfGenre(int genre)
{
    const FamilyTraits &t = traits(genre);
    return int(std::max_element(t.style, t.style + StyleCount) - t.style);
}

SongProfile::SongProfile()
    : valid(false), style(StylePop), second(StylePop), secondShare(0), valence(0.5), arousal(0.5)
    , warmth(0.5), bulbs(0)
{
    std::fill(families, families + GenreCount, 0.0);
}

double SongProfile::powerAt(double sec, int *role) const
{
    for (const Power &p : powers)
    {
        if (sec >= p.start && sec < p.end)
        {
            if (role != NULL)
                *role = p.role;
            return p.power;
        }
    }
    if (role != NULL)
        *role = DropMain;
    return 1.0;
}

double SongProfile::strengthAt(double sec) const
{
    for (const Power &p : strengths)
        if (sec >= p.start && sec < p.end)
            return p.power;
    return -1.0;
}

double SongProfile::levelAt(double sec) const
{
    if (barLevel.isEmpty() || sec < barStart.first())
        return 1.0;
    const int i = int(std::upper_bound(barStart.begin(), barStart.end(), sec) - barStart.begin()) - 1;
    return i < barLevel.size() ? barLevel.at(i) : 1.0;
}

const HookSpan *SongProfile::hookAt(double beat) const
{
    for (const HookSpan &h : hooks)
        if (beat >= h.start && beat < h.end)
            return &h;
    return NULL;
}

/** The models rate nearly every song between 0.45 and 0.75: spread that range. */
static double spread(double value, double centre)
{
    return value < 0.0 ? 0.5 : 0.5 + 0.5 * std::tanh(5.0 * (value - centre));
}

static void chooseStyle(SongProfile &p, const TrackAnalysis &a, bool byHand)
{
    double score[StyleCount] = { };
    p.warmth = 0.0;
    for (int g = 0; g < GenreCount; g++)
    {
        for (int s = 0; s < StyleCount; s++)
            score[s] += p.families[g] * traits(g).style[s];
        p.warmth += p.families[g] * traits(g).warmth;
    }

    const Character &c = a.character;
    if (byHand == false)
    {
        // a storm by Vivaldi is no candlelight dinner
        const double storm = p.families[GenreOrchestral] * qMax(smooth01((p.arousal - 0.25) / 0.20), smooth01((c.arousal - 0.42) / 0.12));
        score[StyleConcert] += 0.8 * storm;
        score[StyleCalm] -= 0.8 * storm;
        // what the ear hears besides the name of the genre
        bool drops = false, roles = false;
        for (const SectionSpan &s : a.sections)
        {
            drops = drops || s.type == SecDrop;
            roles = roles || s.role >= 0;
        }
        const bool electronic = c.moods.contains("electronic");
        if (c.danceability >= 0.0)
        {
            const bool club = drops || (electronic && c.danceability > 0.85);
            // choruses with a role but no drop at all: a song to dance to, the genre decides
            const bool song = roles && drops == false && club;
            for (int s = 0; s < StyleCount && song == false; s++)
                score[s] *= isClubStyle(s) ? (club ? 1.0 : 0.45) : (club ? 0.45 : 1.0);
            // nobody dances to it, nothing drives it: a calm song whatever it is called
            if (c.danceability < 0.35 && c.arousal >= 0.0 && c.arousal < 0.45 && drops == false)
                score[StyleCalm] += 0.35;
        }
        if (c.aggressiveness >= 0.0)
        {
            score[StyleDark] *= 0.8 + 0.7 * c.aggressiveness;
            score[StyleClub] *= 1.15 - 0.4 * c.aggressiveness;
            // hard and angry trance is lit like techno, not like a sunrise
            const double hard = smooth01((c.aggressiveness - 0.55) / 0.30);
            score[StyleDark] += 0.65 * hard * score[StyleMelodic];
            score[StyleFestival] += 0.55 * hard * score[StyleMelodic];
            score[StyleMelodic] *= 1.0 - hard;
        }
    }
    p.style = int(std::max_element(score, score + StyleCount) - score);
    // club music that is split between house and festival still beats a single vote for pop
    double club = 0.0, all = 0.0;
    for (int s = 0; s < StyleCount; s++)
    {
        all += qMax(0.0, score[s]);
        club += isClubStyle(s) ? score[s] : 0.0;
    }
    if (isClubStyle(p.style) == false && club > 0.55 * all)
        p.style = int(std::max_element(score, score + int(StyleFestival) + 1) - score);
    double sum = 0.0;
    for (double v : score)
        sum += v;
    double next = 0.0;
    for (int s = 0; s < StyleCount; s++)
    {
        if (s != p.style && score[s] > next)
        {
            next = score[s];
            p.second = s;
        }
    }
    if (next <= 0.0)
        p.second = p.style;
    p.secondShare = sum > 0.0 ? next / sum : 0.0;

    if (c.moods.contains("acoustic")) p.warmth += 0.15;
    if (c.moods.contains("relaxed")) p.warmth += 0.08;
    if (c.moods.contains("aggressive")) p.warmth -= 0.15;
    if (c.aggressiveness > 0.0) p.warmth -= 0.25 * c.aggressiveness;
    for (const QString &name : c.genres.mid(0, 3))
    {
        if (name.contains("deep house") || name.contains("tropical") || name.contains("disco") || name.contains("soul"))
            p.warmth += 0.08;
        else if (name.contains("tech house") || name.contains("bassline") || name.contains("electro"))
            p.warmth -= 0.05;
    }
    p.warmth = clamp01(c.warmth >= 0.0 ? c.warmth : p.warmth);
    p.bulbs = smooth01((p.warmth - 0.48) / 0.32);
    if (p.style == StyleDark || p.style == StyleMelodic || p.style == StyleFestival)
        p.bulbs *= 0.3;
}

/** Every bar with its start and how full it is compared with its section. */
static void measureBars(SongProfile &p, const TrackAnalysis &a)
{
    if (a.grid.valid == false || a.energy.isEmpty())
        return;
    const double end = a.durationSec > 0.0 ? a.durationSec : a.energy.hop * a.energy.values.size();
    const int last = int(std::floor(a.grid.beatAt(end)));
    for (int b = 0; b <= last && b < 20000; b++)
        if (a.grid.inBarAt(b) == 1)
            p.barStart << a.grid.secAt(b);
    const int n = int(p.barStart.size());
    QVector<double> level(n);
    for (int i = 0; i < n; i++)
    {
        const double x = p.barStart.at(i), y = i + 1 < n ? p.barStart.at(i + 1) : end;
        double v = 0.4 * a.energy.mean(x, y), w = 0.4;
        if (a.low.isEmpty() == false) { v += 0.3 * a.low.mean(x, y); w += 0.3; }
        if (a.drums.isEmpty() == false) { v += 0.3 * a.drums.mean(x, y); w += 0.3; }
        level[i] = v / w;
    }
    p.barLevel.fill(1.0f, n);
    for (const SectionSpan &s : a.sections)
    {
        QVector<double> inside;
        for (int i = 0; i < n; i++)
            if (p.barStart.at(i) >= s.start - 0.05 && p.barStart.at(i) < s.end - 0.05)
                inside << level.at(i);
        if (inside.size() < 4)
            continue;
        std::sort(inside.begin(), inside.end());
        const double top = qMax(0.05, inside.at(int(0.8 * (inside.size() - 1))));
        for (int i = 0; i < n; i++)
            if (p.barStart.at(i) >= s.start - 0.05 && p.barStart.at(i) < s.end - 0.05)
                p.barLevel[i] = float(qMin(1.0, level.at(i) / top));
    }
}

/** How strong a section is, 0..1. */
static double strength(const TrackAnalysis &a, const SectionSpan &s)
{
    if (s.intensity >= 0.0)
        return s.intensity;
    double v = 0.0, w = 0.0;
    auto add = [&](const Curve &c, double weight)
    {
        if (c.isEmpty())
            return;
        v += weight * c.mean(s.start, s.end);
        w += weight;
    };
    add(a.energy, 0.35); add(a.low, 0.15); add(a.high, 0.20);
    add(a.drums, 0.10); add(a.other, 0.15); add(a.vocals, 0.05);
    return w > 0.0 ? v / w : 0.5;
}

/** The final drop gets everything, the ones before hold something back. A
 *  short drop that falls back and comes again was a fake. */
static void planPeaks(SongProfile &p, const TrackAnalysis &a, int type)
{
    QVector<SectionSpan> peaks;
    for (const SectionSpan &s : a.sections)
    {
        if (s.type != type)
            continue;
        if (peaks.isEmpty() == false && s.start - peaks.last().end < 0.5 && peaks.last().role < 0 && s.role < 0
                && s.intensity < 0.0)
            peaks.last().end = s.end;
        else
            peaks << s;
    }
    if (peaks.isEmpty())
        return;
    const int n = int(peaks.size());
    QVector<double> force(n);
    double best = 0.0, longest = 0.0;
    for (int i = 0; i < n; i++)
    {
        force[i] = strength(a, peaks.at(i));
        best = qMax(best, force.at(i));
        longest = qMax(longest, peaks.at(i).end - peaks.at(i).start);
    }
    auto relative = [&](int i) { return clamp01(1.0 - (best - force.at(i)) / 0.12); };

    // the last one, unless it is only an echo of a stronger one shortly before
    int final = n - 1;
    for (int i = 0; i < n; i++)
        if (peaks.at(i).role == DropFinal)
            final = i;
    if (peaks.at(final).role != DropFinal && n >= 2)
    {
        for (int i = n - 2; i >= qMax(0, n - 3); i--)
        {
            const bool shorter = peaks.at(final).end - peaks.at(final).start < 0.6 * (peaks.at(i).end - peaks.at(i).start);
            if (relative(i) - relative(final) > (shorter ? 0.25 : 0.5))
                final = i;
        }
    }
    const double beatSec = a.grid.bpm > 20.0 ? 60.0 / a.grid.bpm : 0.5;
    for (int i = 0; i < n; i++)
    {
        SongProfile::Power power;
        power.start = peaks.at(i).start;
        power.end = peaks.at(i).end;
        power.role = peaks.at(i).role;
        if (power.role < 0)
        {
            power.role = i == final ? DropFinal : DropMain;
            const double bars = (power.end - power.start) / (4.0 * beatSec);
            if (type == SecDrop && i < final && bars <= 9.0 && power.end - power.start < 0.7 * longest
                    && peaks.at(i + 1).start - power.end < 20.0 * 4.0 * beatSec)
                power.role = DropFake;
        }
        if (power.role == DropFinal)
            power.power = 1.0;
        else if (power.role == DropFake)
            power.power = 0.62;
        else if (type == SecDrop)
            power.power = i > final ? 0.88 : 0.78 + 0.06 * relative(i) + (final > 1 ? 0.04 * i / (final - 1) : 0.0);
        else
            power.power = i > final ? 0.85 : 0.77 + 0.05 * relative(i) + (final > 1 ? 0.03 * i / (final - 1) : 0.0);
        // a small chorus stays small, whatever it is called
        if (peaks.at(i).intensity >= 0.0 && power.role != DropFinal && best > 0.05)
            power.power *= lerp(0.5, 1.0, smooth01((force.at(i) / best - 0.25) / 0.50));
        p.powers << power;
    }
}

/** Notes of a stem that stand on the grid of sixteenths, one vector per bar. */
struct BarNotes
{
    QVector<double> at;         //!< strength on every sixteenth
    int count;
};

static QVector<BarNotes> notesOf(const Curve &c, const TrackAnalysis &a, const QVector<double> &bars, int steps)
{
    QVector<BarNotes> out(bars.size());
    const int n = int(c.values.size());
    if (n < 100)
        return out;
    QVector<float> sorted = c.values;
    std::sort(sorted.begin(), sorted.end());
    const double range = qMax(0.15, double(sorted.at(int(0.95 * (n - 1))) - sorted.at(int(0.10 * (n - 1)))));
    QVector<double> rise(n, 0.0);
    for (int i = 3; i < n; i++)
        rise[i] = qMax(0.0, double(c.values.at(i)) - qMin(c.values.at(i - 1), qMin(c.values.at(i - 2), c.values.at(i - 3)))) / range;
    for (int b = 0; b < bars.size(); b++)
    {
        BarNotes &bar = out[b];
        bar.at.fill(0.0, steps);
        bar.count = 0;
        const double x = bars.at(b), y = b + 1 < bars.size() ? bars.at(b + 1) : x + 240.0 / qMax(40.0, a.grid.bpm);
        for (int i = qMax(1, int(x / c.hop)); i < n - 1 && i * c.hop < y - 0.5 * c.hop; i++)
        {
            if (rise.at(i) < 0.16 || rise.at(i) < rise.at(i - 1) || rise.at(i) < rise.at(i + 1))
                continue;
            // the curve shows a note about half a sample late
            const int step = int(std::lround((i * c.hop - 0.5 * c.hop - x) / (y - x) * steps));
            if (step < 0 || step >= steps)
                continue;
            if (bar.at.at(step) <= 0.0)
                bar.count++;
            bar.at[step] = qMax(bar.at.at(step), qMin(1.0, rise.at(i)));
        }
    }
    return out;
}

static double alike(const QVector<double> &x, const QVector<double> &y)
{
    double xy = 0.0, xx = 0.0, yy = 0.0;
    const int n = int(x.size());
    // a note may move by one step in the curves
    auto soft = [n](const QVector<double> &v, int i)
    {
        return v.at(i) + 0.4 * (v.at((i + 1) % n) + v.at((i + n - 1) % n));
    };
    for (int i = 0; i < n; i++)
    {
        const double p = soft(x, i), q = soft(y, i);
        xy += p * q;
        xx += p * p;
        yy += q * q;
    }
    return xx > 1e-6 && yy > 1e-6 ? xy / std::sqrt(xx * yy) : 0.0;
}

/** Melodies and vocal lines whose rhythm repeats from bar to bar. */
static void findHooks(SongProfile &p, const TrackAnalysis &a)
{
    if (a.hooks.isEmpty() == false)
    {
        for (const HookInfo &info : a.hooks)
        {
            HookSpan span;
            span.start = a.grid.valid ? a.grid.beatAt(info.start) : info.start * 2.0;
            span.end = a.grid.valid ? a.grid.beatAt(info.end) : info.end * 2.0;
            span.vocals = info.vocals;
            span.analysed = true;
            span.prominence = info.prominence;
            double low = 1e9, high = -1e9;
            for (const HookInfo::Note &note : info.notes)
            {
                if (note.pitch <= 0.0)
                    continue;
                low = qMin(low, note.pitch);
                high = qMax(high, note.pitch);
            }
            int k = 0;
            for (const HookInfo::Note &note : info.notes)
            {
                HookSpan::Note out;
                out.beat = a.grid.valid ? a.grid.beatAt(note.sec) : note.sec * 2.0;
                out.length = qMax(0.1, (a.grid.valid ? a.grid.beatAt(note.sec + note.length) : (note.sec + note.length) * 2.0) - out.beat);
                out.strength = note.strength;
                out.place = note.pitch > 0.0 && high - low > 0.5 ? (note.pitch - low) / (high - low) : frac(0.382 * k);
                k++;
                span.notes << out;
            }
            if (span.notes.isEmpty() == false && span.end > span.start)
                p.hooks << span;
        }
    }
    else if (p.barStart.size() >= 8)
    {
        const int bpb = qMax(2, a.grid.beatsPerBar), steps = 4 * bpb;
        for (int layer = 0; layer < 2; layer++)
        {
            const Curve &curve = layer == 0 ? a.other : a.vocals;
            if (curve.isEmpty() || curve.hop > 0.11)
                continue;
            const QVector<BarNotes> bars = notesOf(curve, a, p.barStart, steps);
            const int n = int(bars.size());
            QVector<double> score(n, 0.0);
            double loud = 0.0;
            for (float v : curve.values)
                loud = qMax(loud, double(v));
            for (int b = 0; b < n; b++)
            {
                if (bars.at(b).count < 3 || bars.at(b).count > steps - 3)
                    continue;
                double same = 0.0;
                for (int d : { -4, -2, -1, 1, 2, 4 })
                    if (b + d >= 0 && b + d < n)
                        same = qMax(same, alike(bars.at(b).at, bars.at(b + d).at));
                const double x = p.barStart.at(b), y = b + 1 < n ? p.barStart.at(b + 1) : x + 2.0;
                const double level = clamp01(curve.mean(x, y) / qMax(0.1, 0.75 * loud));
                score[b] = clamp01((same - 0.55) / 0.35) * smooth01(1.4 * level);
            }
            // four bars at a time, counted from the start of the section
            for (const SectionSpan &s : a.sections)
            {
                if (s.type == SecSilence)
                    continue;
                int first = 0;
                while (first < n && p.barStart.at(first) < s.start - 0.05)
                    first++;
                for (int b = first; b + 4 <= n && p.barStart.at(b + 3) < s.end - 0.05; b += 4)
                {
                    const double mean = (score.at(b) + score.at(b + 1) + score.at(b + 2) + score.at(b + 3)) / 4.0;
                    if (mean < 0.45)
                        continue;
                    HookSpan span;
                    span.start = std::round(a.grid.beatAt(p.barStart.at(b)));
                    span.end = span.start + 4 * bpb;
                    span.vocals = layer == 1;
                    span.prominence = mean;
                    for (int k = 0; k < 4; k++)
                    {
                        int count = 0;
                        for (int i = 0; i < steps; i++)
                        {
                            if (bars.at(b + k).at.at(i) <= 0.0)
                                continue;
                            HookSpan::Note note;
                            note.beat = span.start + k * bpb + 0.25 * i;
                            note.strength = 0.5 + 0.5 * bars.at(b + k).at.at(i);
                            // the same step of the motif always lights the same lamp
                            note.place = frac(0.382 * count++);
                            if (span.notes.isEmpty() == false)
                                span.notes.last().length = qBound(0.2, note.beat - span.notes.last().beat, 1.5);
                            span.notes << note;
                        }
                    }
                    p.hooks << span;
                }
            }
        }
    }
    // one at a time: the more prominent one
    std::sort(p.hooks.begin(), p.hooks.end(), [](const HookSpan &x, const HookSpan &y)
    {
        return x.start < y.start;
    });
    QVector<HookSpan> single;
    for (const HookSpan &h : p.hooks)
    {
        if (single.isEmpty() || h.start >= single.last().end - 0.01)
            single << h;
        else if (h.prominence > single.last().prominence)
            single.last() = h;
    }
    p.hooks = single;
}

SongProfile profileSong(const TrackAnalysis &a, int genre)
{
    SongProfile p;
    p.valid = true;
    const Character &c = a.character;
    double sum = 0.0;
    if (genre >= 0 && genre < GenreCount)
        p.families[genre] = 1.0;
    else
    {
        for (int g = 0; g < GenreCount; g++)
            p.families[g] = c.families[g];
        for (double v : p.families)
            sum += v;
        if (sum <= 0.0)
        {
            // older analyses: the family that was chosen and the five best styles
            for (int i = 0; i < c.genres.size() && i < c.genreShares.size(); i++)
            {
                const int g = genreFromText(c.genres.at(i));
                if (g >= 0)
                    p.families[g] += c.genreShares.at(i);
            }
            if (c.genre >= 0)
                p.families[c.genre] = qMax(p.families[c.genre], qMax(0.05, c.genreConfidence));
        }
    }
    sum = 0.0;
    for (double v : p.families)
        sum += v;
    if (sum <= 0.0)
        p.families[GenreUniversal] = sum = 1.0;
    for (double &v : p.families)
        v /= sum;

    p.valence = c.valencePct >= 0.0 ? c.valencePct : clamp01(spread(c.valence, 0.62) + (a.mode == 0 ? -0.10 : (a.mode == 1 ? 0.10 : 0.0)));
    p.arousal = c.arousalPct >= 0.0 ? c.arousalPct
                                    : clamp01(spread(c.arousal, 0.58) + 0.3 * (qMax(0.0, c.aggressiveness) - 0.2));
    chooseStyle(p, a, genre >= 0);
    measureBars(p, a);
    for (const SectionSpan &s : a.sections)
    {
        if (s.intensity < 0.0)
            continue;
        SongProfile::Power part;
        part.start = s.start;
        part.end = s.end;
        part.power = s.intensity;
        p.strengths << part;
    }
    planPeaks(p, a, SecDrop);
    planPeaks(p, a, SecChorus);
    findHooks(p, a);
    return p;
}

SongProfile profileGenre(int genre, double bpm)
{
    TrackAnalysis none;
    SongProfile p = profileSong(none, genre >= 0 ? genre : int(GenreUniversal));
    if (genre <= GenreUniversal && bpm >= 118.0 && bpm <= 150.0)
        p.style = p.second = StyleClub;
    return p;
}

} // namespace MusicMode
