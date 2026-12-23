/*
  Q Light Controller Plus
  mmsources.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmsources.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace MusicMode
{

/*****************************************************************************
 * JSON helpers
 *****************************************************************************/

static double num(const QJsonObject &o, const char *key, double def)
{
    const QJsonValue v = o.value(QLatin1String(key));
    if (v.isDouble())
        return v.toDouble();
    if (v.isString())
    {
        bool ok = false;
        const double d = v.toString().toDouble(&ok);
        if (ok)
            return d;
    }
    if (v.isBool())
        return v.toBool() ? 1.0 : 0.0;
    return def;
}

static double num2(const QJsonObject &o, const char *a, const char *b, double def)
{
    if (o.contains(QLatin1String(a)))
        return num(o, a, def);
    return num(o, b, def);
}

static bool flag(const QJsonObject &o, const char *key, bool def)
{
    const QJsonValue v = o.value(QLatin1String(key));
    if (v.isBool())
        return v.toBool();
    if (v.isDouble())
        return v.toDouble() != 0.0;
    if (v.isString())
    {
        const QString s = v.toString().toLower();
        if (s == "true" || s == "1" || s == "yes" || s == "on")
            return true;
        if (s == "false" || s == "0" || s == "no" || s == "off")
            return false;
    }
    return def;
}

static QString str(const QJsonObject &o, const char *key)
{
    const QJsonValue v = o.value(QLatin1String(key));
    if (v.isString())
        return v.toString();
    if (v.isDouble())
        return QString::number(v.toDouble(), 'g', 12);
    return QString();
}

static Curve parseCurve(const QJsonObject &o, const char *key, double hop)
{
    Curve c;
    const QJsonArray arr = o.value(QLatin1String(key)).toArray();
    if (arr.isEmpty() || hop <= 0.0)
        return c;
    c.hop = hop;
    c.values.reserve(arr.size());
    for (const QJsonValue &v : arr)
        c.values.append(float(v.toDouble()));
    return c;
}

static QVector<double> parseTimes(const QJsonArray &arr)
{
    QVector<double> out;
    out.reserve(arr.size());
    for (const QJsonValue &v : arr)
    {
        if (v.isDouble())
            out.append(v.toDouble());
        else if (v.isObject())
            out.append(num2(v.toObject(), "sec", "time", 0.0));
    }
    std::sort(out.begin(), out.end());
    return out;
}

/** Normalise a curve to 0..1 if it looks like dB or exceeds 1. */
static void normaliseCurve(Curve &c)
{
    if (c.isEmpty())
        return;
    const double mn = c.minValue();
    const double mx = c.maxValue();
    if (mn >= 0.0 && mx <= 1.0001)
        return;
    if (mx <= 0.0)
    {
        // dB values (e.g. -60..0)
        const double lo = qMax(mn, mx - 40.0);
        for (int i = 0; i < c.values.size(); i++)
            c.values[i] = float(clamp01((c.values[i] - lo) / qMax(1.0, mx - lo)));
        return;
    }
    const double span = qMax(1e-9, mx - qMin(0.0, mn));
    for (int i = 0; i < c.values.size(); i++)
        c.values[i] = float(clamp01((c.values[i] - qMin(0.0, mn)) / span));
}

/*****************************************************************************
 * Curve
 *****************************************************************************/

double Curve::at(double sec) const
{
    if (isEmpty())
        return 0.0;
    const double idx = sec / hop;
    if (idx <= 0.0)
        return values.first();
    const int i = int(std::floor(idx));
    if (i >= values.size() - 1)
        return values.last();
    const double t = idx - i;
    return lerp(values.at(i), values.at(i + 1), t);
}

double Curve::mean(double a, double b) const
{
    if (isEmpty())
        return 0.0;
    if (b < a)
        std::swap(a, b);
    const int i0 = qBound(0, int(std::floor(a / hop)), values.size() - 1);
    const int i1 = qBound(0, int(std::ceil(b / hop)), values.size() - 1);
    double sum = 0.0;
    for (int i = i0; i <= i1; i++)
        sum += values.at(i);
    return sum / double(i1 - i0 + 1);
}

double Curve::maxValue() const
{
    double m = -1e30;
    for (float v : values)
        m = qMax(m, double(v));
    return values.isEmpty() ? 0.0 : m;
}

double Curve::minValue() const
{
    double m = 1e30;
    for (float v : values)
        m = qMin(m, double(v));
    return values.isEmpty() ? 0.0 : m;
}

/*****************************************************************************
 * BeatGrid
 *****************************************************************************/

double BeatGrid::beatAt(double sec) const
{
    if (valid == false)
        return -1e9;
    if (beatTimes.size() >= 2)
    {
        if (sec <= beatTimes.first())
        {
            const double period = beatTimes.at(1) - beatTimes.at(0);
            return (sec - beatTimes.first()) / qMax(0.05, period);
        }
        if (sec >= beatTimes.last())
        {
            const int n = beatTimes.size();
            const double period = beatTimes.at(n - 1) - beatTimes.at(n - 2);
            return (n - 1) + (sec - beatTimes.last()) / qMax(0.05, period);
        }
        const QVector<double>::const_iterator it =
                std::upper_bound(beatTimes.constBegin(), beatTimes.constEnd(), sec);
        const int i = int(it - beatTimes.constBegin()) - 1;
        const double a = beatTimes.at(i);
        const double b = beatTimes.at(i + 1);
        return i + (sec - a) / qMax(1e-6, b - a);
    }

    if (bpm <= 0.0)
        return -1e9;
    double beat = 0.0;
    double t = firstBeatSec;
    double curBpm = bpm;
    double curBeat = 0.0;
    for (int i = 0; i < tempoChanges.size(); i++)
    {
        const double changeBeat = tempoChanges.at(i).first;
        if (changeBeat <= curBeat)
        {
            curBpm = tempoChanges.at(i).second;
            continue;
        }
        const double changeSec = t + (changeBeat - curBeat) * 60.0 / curBpm;
        if (sec < changeSec)
            break;
        t = changeSec;
        curBeat = changeBeat;
        curBpm = tempoChanges.at(i).second > 20.0 ? tempoChanges.at(i).second : curBpm;
    }
    beat = curBeat + (sec - t) * curBpm / 60.0;
    return beat;
}

double BeatGrid::secAt(double beat) const
{
    if (valid == false)
        return 0.0;
    if (beatTimes.size() >= 2)
    {
        const int n = beatTimes.size();
        if (beat <= 0.0)
            return beatTimes.first() + beat * (beatTimes.at(1) - beatTimes.at(0));
        if (beat >= n - 1)
            return beatTimes.last() + (beat - (n - 1)) * (beatTimes.at(n - 1) - beatTimes.at(n - 2));
        const int i = int(std::floor(beat));
        return lerp(beatTimes.at(i), beatTimes.at(i + 1), beat - i);
    }
    if (bpm <= 0.0)
        return 0.0;
    double t = firstBeatSec;
    double curBpm = bpm;
    double curBeat = 0.0;
    for (int i = 0; i < tempoChanges.size(); i++)
    {
        const double changeBeat = tempoChanges.at(i).first;
        if (changeBeat <= curBeat)
        {
            curBpm = tempoChanges.at(i).second;
            continue;
        }
        if (beat < changeBeat)
            break;
        t += (changeBeat - curBeat) * 60.0 / curBpm;
        curBeat = changeBeat;
        curBpm = tempoChanges.at(i).second > 20.0 ? tempoChanges.at(i).second : curBpm;
    }
    return t + (beat - curBeat) * 60.0 / curBpm;
}

double BeatGrid::bpmAt(double sec) const
{
    if (valid == false)
        return 0.0;
    if (beatTimes.size() >= 2)
    {
        const double b = beatAt(sec);
        const int i = qBound(0, int(std::floor(b)), beatTimes.size() - 2);
        const double period = beatTimes.at(i + 1) - beatTimes.at(i);
        return period > 0.0 ? 60.0 / period : bpm;
    }
    double cur = bpm;
    const double beat = beatAt(sec);
    for (int i = 0; i < tempoChanges.size(); i++)
    {
        if (tempoChanges.at(i).first <= beat && tempoChanges.at(i).second > 20.0)
            cur = tempoChanges.at(i).second;
    }
    return cur;
}

int BeatGrid::inBarAt(int beatIndex) const
{
    if (beatIndex >= 0 && beatIndex < beatInBar.size() && beatInBar.at(beatIndex) > 0)
        return beatInBar.at(beatIndex);
    const int bpb = qMax(1, beatsPerBar);
    int rel = (beatIndex - firstDownbeatIndex) % bpb;
    if (rel < 0)
        rel += bpb;
    return rel + 1;
}

/*****************************************************************************
 * Annotations
 *****************************************************************************/

void Annotations::parseTokens(const QString &text)
{
    if (text.trimmed().isEmpty())
        return;
    const QStringList tokens = text.split(QRegularExpression(QStringLiteral("[\\s,;|]+")),
                                          Qt::SkipEmptyParts);
    for (const QString &raw : tokens)
    {
        const QString tok = raw.trimmed().toUpper();
        if (tok == "NOSTROBE" || tok == "NO_STROBE") { noStrobe = true; hasAny = true; }
        else if (tok == "NOBLINDER" || tok == "NO_BLINDER") { noBlinder = true; hasAny = true; }
        else if (tok == "NOFOG" || tok == "NO_FOG") { noFog = true; hasAny = true; }
        else if (tok.startsWith("PALETTE:"))
        {
            palette = tok.mid(8).trimmed();
            hasAny = true;
        }
        else if (tok.startsWith("GENRE:"))
        {
            const int g = genreFromText(tok.mid(6));
            if (g >= 0)
            {
                genre = g;
                hasAny = true;
            }
        }
        else if (tok.startsWith("ENERGY:"))
        {
            bool ok = false;
            const int b = tok.mid(7).toInt(&ok);
            if (ok)
            {
                energyBias = qBound(-2, b, 2);
                hasAny = true;
            }
        }
        else if (tok.startsWith("MOMENT:"))
        {
            const int m = momentFromName(tok.mid(7));
            if (m >= 0)
            {
                moment = m;
                hasAny = true;
            }
        }
    }
}

/*****************************************************************************
 * TrackAnalysis
 *****************************************************************************/

bool TrackAnalysis::hasPatterns() const
{
    for (int l = 0; l < PatLayerCount; l++)
        if (patterns[l].isEmpty() == false)
            return true;
    return false;
}

const PatternSpan *TrackAnalysis::patternAt(int layer, double sec, int *index) const
{
    if (layer < 0 || layer >= PatLayerCount)
        return NULL;
    const QList<PatternSpan> &spans = patterns[layer];
    for (int i = 0; i < spans.size(); i++)
    {
        if (sec >= spans.at(i).start && sec < spans.at(i).end)
        {
            if (index != NULL)
                *index = i;
            return &spans.at(i);
        }
    }
    return NULL;
}

const SectionSpan *TrackAnalysis::sectionAt(double sec, int *index) const
{
    for (int i = 0; i < sections.size(); i++)
    {
        const SectionSpan &s = sections.at(i);
        if (sec >= s.start && sec < s.end)
        {
            if (index != NULL)
                *index = i;
            return &s;
        }
    }
    if (index != NULL)
        *index = -1;
    return NULL;
}

/** Map a rekordbox phrase (mood + label/kind) to a section (Appendix A). */
static int rekordboxSection(int mood, const QString &label, int kind)
{
    QString l = label.trimmed().toLower();
    while (l.isEmpty() == false && (l.at(l.size() - 1).isDigit() || l.endsWith(' ')))
        l.chop(1);
    if (l.isEmpty() && kind > 0)
    {
        if (mood == 1)
        {
            switch (kind)
            {
            case 1: l = "intro"; break;
            case 2: l = "up"; break;
            case 3: l = "down"; break;
            case 5: l = "chorus"; break;
            case 6: l = "outro"; break;
            default: break;
            }
        }
        else
        {
            if (kind == 1) l = "intro";
            else if (kind >= 2 && kind <= 7) l = "verse";
            else if (kind == 8) l = "bridge";
            else if (kind == 9) l = "chorus";
            else if (kind == 10) l = "outro";
        }
    }
    if (mood == 1)
    {
        if (l == "intro") return SecIntro;
        if (l == "up") return SecBuild;
        if (l == "down") return SecBreakdown;
        if (l == "chorus") return SecDrop;
        if (l == "outro") return SecOutro;
    }
    else if (mood == 2 || mood == 3)
    {
        if (l == "intro") return SecIntro;
        if (l == "verse") return SecVerse;
        if (l == "bridge") return SecBridge;
        if (l == "chorus") return SecChorus;
        if (l == "outro") return SecOutro;
    }
    return sectionFromLabel(l);
}

void TrackAnalysis::finalizeSections()
{
    std::sort(sections.begin(), sections.end(), [](const SectionSpan &a, const SectionSpan &b)
    {
        return a.start < b.start;
    });

    // Map raw labels (rekordbox moods etc.) for spans without an explicit type.
    for (int i = 0; i < sections.size(); i++)
    {
        SectionSpan &s = sections[i];
        if (s.type == SecUnknown)
        {
            const int mood = s.rbMood > 0 ? s.rbMood : rbMood;
            if (mood > 0)
                s.type = rekordboxSection(mood, s.label, s.rbKind);
            else
                s.type = sectionFromLabel(s.label);
        }
    }

    // Appendix A context rules.
    const double beatSec = grid.bpm > 20.0 ? 60.0 / grid.bpm : 0.5;
    for (int i = 0; i < sections.size(); i++)
    {
        SectionSpan &s = sections[i];
        const SectionSpan *next = (i + 1 < sections.size()) ? &sections.at(i + 1) : NULL;
        const double bars = (s.end - s.start) / (beatSec * 4.0);
        // High mood "Up" phrases that are long and followed by another Up:
        // sustained main body -> GROOVE.
        if (s.type == SecBuild && next != NULL && next->type == SecBuild
                && sectionFromLabel(s.label) == SecBuild && bars > 16.5
                && (s.rbMood == 1 || rbMood == 1))
            s.type = SecGroove;
        // Bridge <= 8 bars followed by a chorus -> PRE_CHORUS.
        if (s.type == SecBridge && next != NULL && next->type == SecChorus && bars <= 8.5)
            s.type = SecPreChorus;
        // DROP vs CHORUS (Section 6.2): a chorus after a build in electronic
        // material is a drop.
        if (s.type == SecChorus && i > 0 && sections.at(i - 1).type == SecBuild
                && character.genre >= 0
                && (character.genre == GenreEdm || character.genre == GenreTechno
                    || character.genre == GenreTrance || character.genre == GenreBass
                    || character.genre == GenreDnb || character.genre == GenreHard
                    || character.genre == GenreHouse))
            s.type = SecDrop;
    }

    // Merge consecutive spans of the same type (keep the last fill).
    QList<SectionSpan> merged;
    for (const SectionSpan &s : sections)
    {
        // a second drop right after the first one stays a drop of its own
        // and so does a part that is clearly bigger or smaller than its neighbour
        const bool own = merged.isEmpty() == false
                && ((s.role >= 0 && merged.last().role >= 0 && s.role != merged.last().role)
                    || (s.intensity >= 0.0 && merged.last().intensity >= 0.0 && qAbs(s.intensity - merged.last().intensity) > 0.15));
        if (merged.isEmpty() == false && merged.last().type == s.type && own == false
                && qAbs(merged.last().end - s.start) < 0.75)
        {
            SectionSpan &m = merged.last();
            m.end = qMax(m.end, s.end);
            m.intensity = qMax(m.intensity, s.intensity);
            m.role = qMax(m.role, s.role);
            if (s.hasFill)
            {
                m.hasFill = true;
                m.fillStart = s.fillStart;
            }
            continue;
        }
        merged.append(s);
    }
    // Close gaps.
    for (int i = 0; i + 1 < merged.size(); i++)
    {
        if (merged[i].end <= merged[i].start || merged[i].end > merged[i + 1].start)
            merged[i].end = merged[i + 1].start;
    }

    QMap<int, int> counts;
    for (int i = 0; i < merged.size(); i++)
    {
        counts[merged[i].type]++;
        merged[i].occurrence = counts.value(merged[i].type);
    }
    sections = merged;
}

/*****************************************************************************
 * DeckState
 *****************************************************************************/

double DeckState::positionAt(qint64 nowMs) const
{
    if (playing == false || scratching)
        return positionSec;
    const double dt = qBound(qint64(0), nowMs - localMs, qint64(2500)) / 1000.0;
    return positionSec + dt * (rate > 0.0 ? rate : 1.0);
}

double DeckState::beatIndexAt(qint64 nowMs) const
{
    if (hasBeatIndex == false)
        return -1e9;
    if (playing == false || bpm <= 0.0)
        return beatIndex;
    const double dt = qBound(qint64(0), nowMs - localMs, qint64(2500)) / 1000.0;
    return beatIndex + dt * bpm / 60.0;
}

bool DeckState::hasFx(int type) const
{
    for (const DeckFx &f : fx)
    {
        if (f.type == type && f.active)
            return true;
    }
    return false;
}

/*****************************************************************************
 * Parsing
 *****************************************************************************/

QString SourceRegistry::toCamelot(const QString &keyIn, int *mode)
{
    if (mode != NULL)
        *mode = -1;
    QString key = keyIn.trimmed();
    if (key.isEmpty())
        return QString();

    static const QRegularExpression camelot(QStringLiteral("^(1[0-2]|[1-9])\\s*([AaBb])$"));
    QRegularExpressionMatch m = camelot.match(key);
    if (m.hasMatch())
    {
        const bool minor = m.captured(2).toUpper() == "A";
        if (mode != NULL)
            *mode = minor ? 0 : 1;
        return m.captured(1) + (minor ? "A" : "B");
    }
    // Open Key notation 1m..12m / 1d..12d
    static const QRegularExpression openKey(QStringLiteral("^(1[0-2]|[1-9])\\s*([MmDd])$"));
    m = openKey.match(key);
    if (m.hasMatch())
    {
        const int n = m.captured(1).toInt();
        const bool minor = m.captured(2).toLower() == "m";
        const int cam = ((n + 6) % 12) + 1;
        if (mode != NULL)
            *mode = minor ? 0 : 1;
        return QString::number(cam) + (minor ? "A" : "B");
    }

    static const QRegularExpression musical(
                QStringLiteral("^([A-Ga-g])\\s*(#|b|♯|♭|is|es)?\\s*(m|min|minor|moll|maj|major|dur)?$"));
    m = musical.match(key.replace(" ", ""));
    if (m.hasMatch() == false)
        return QString();
    static const int base[7] = { 9, 11, 0, 2, 4, 5, 7 }; // A B C D E F G
    int pc = base[m.captured(1).toUpper().at(0).unicode() - 'A'];
    const QString acc = m.captured(2);
    if (acc == "#" || acc == "♯" || acc == "is")
        pc = (pc + 1) % 12;
    else if (acc == "b" || acc == "♭" || acc == "es")
        pc = (pc + 11) % 12;
    const QString q = m.captured(3).toLower();
    const bool minor = q == "m" || q == "min" || q == "minor" || q == "moll"
            || (q.isEmpty() && m.captured(1).at(0).isLower());
    const int ref = minor ? (pc + 3) % 12 : pc;
    const int fifths = (ref * 7) % 12;
    const int n = ((7 + fifths) % 12) + 1;
    if (mode != NULL)
        *mode = minor ? 0 : 1;
    return QString::number(n) + (minor ? "A" : "B");
}

TrackInfo SourceRegistry::parseTrackInfo(const QJsonObject &o)
{
    TrackInfo t;
    t.id = str(o, "id");
    if (t.id.isEmpty())
        t.id = str(o, "trackId");
    t.title = str(o, "title");
    t.artist = str(o, "artist");
    t.album = str(o, "album");
    t.genre = str(o, "genre");
    for (const QJsonValue &v : o.value("tags").toArray())
        t.tags << v.toString();
    t.comment = str(o, "comment");
    t.key = str(o, "key");
    t.path = str(o, "path");
    t.durationSec = num2(o, "durationSec", "duration", 0.0);
    t.bpm = num(o, "bpm", 0.0);
    t.rating = int(num(o, "rating", 0));
    t.year = int(num(o, "year", 0));
    t.lightingBank = int(num(o, "lightingBank", -1));
    t.hasAnalysis = flag(o, "hasAnalysis", false);
    if (t.id.isEmpty())
    {
        const QString basis = t.path.isEmpty() ? (t.artist + "|" + t.title) : t.path;
        if (basis.trimmed().isEmpty() == false && basis != "|")
            t.id = QStringLiteral("auto:") + QString::number(hashString(basis), 16);
    }
    return t;
}

DeckState SourceRegistry::parseDeckState(const QJsonObject &o)
{
    DeckState d;
    d.deck = int(num(o, "deck", 1));
    d.trackId = str(o, "trackId");
    d.playing = flag(o, "playing", false);
    d.positionSec = num2(o, "positionSec", "position", 0.0);
    d.rate = num(o, "rate", 1.0);
    d.bpm = num(o, "bpm", 0.0);
    d.originalBpm = num(o, "originalBpm", d.bpm);
    if (d.rate <= 0.0 && d.originalBpm > 0.0 && d.bpm > 0.0)
        d.rate = d.bpm / d.originalBpm;
    if (d.rate <= 0.0)
        d.rate = 1.0;
    const QJsonValue beat = o.value("beat");
    if (beat.isObject())
    {
        const QJsonObject b = beat.toObject();
        if (b.contains("index"))
        {
            d.hasBeatIndex = true;
            d.beatIndex = num(b, "index", 0.0);
        }
        d.inBar = int(num(b, "inBar", 0));
        d.gridValid = flag(b, "gridValid", true);
    }
    else if (beat.isDouble())
    {
        d.hasBeatIndex = true;
        d.beatIndex = beat.toDouble();
    }
    d.onAir = flag(o, "onAir", true);
    d.isMaster = flag(o, "isMaster", false);
    d.volume = clamp01(num(o, "volume", 1.0));
    d.channelFader = clamp01(num(o, "channelFader", 1.0));
    d.crossfaderGain = clamp01(num(o, "crossfaderGain", 1.0));
    d.trim = qMax(0.0, num(o, "trim", 1.0));
    const QJsonObject eq = o.value("eq").toObject();
    d.eqLow = qMax(0.0, num(eq, "low", 1.0));
    d.eqMid = qMax(0.0, num(eq, "mid", 1.0));
    d.eqHigh = qMax(0.0, num(eq, "high", 1.0));
    d.filter = qBound(-1.0, num(o, "filter", 0.0), 1.0);
    for (const QJsonValue &v : o.value("fx").toArray())
    {
        const QJsonObject f = v.toObject();
        DeckFx fx;
        fx.type = djFxFromName(str(f, "type"));
        fx.active = flag(f, "active", true);
        fx.amount = clamp01(num(f, "amount", 1.0));
        fx.beats = num(f, "beats", 0.0);
        d.fx.append(fx);
    }
    const QJsonObject loop = o.value("loop").toObject();
    d.loopActive = flag(loop, "active", false);
    d.loopLengthBeats = num(loop, "lengthBeats", 0.0);
    d.cueing = flag(o, "cueing", false);
    d.scratching = flag(o, "scratching", false);
    return d;
}

LiveFeatures SourceRegistry::parseLiveFeatures(const QJsonObject &o)
{
    LiveFeatures f;
    f.valid = true;
    f.rms = num(o, "rms", -1.0);
    f.rmsDb = num(o, "rmsDb", -90.0);
    if (f.rms < 0.0)
        f.rms = f.rmsDb > -89.0 ? std::pow(10.0, f.rmsDb / 20.0) : 0.0;
    const QJsonObject bands = o.value("bands").toObject();
    f.sub = num(bands, "sub", -1.0);
    f.low = num(bands, "low", 0.0);
    f.mid = num(bands, "mid", 0.0);
    f.high = num(bands, "high", 0.0);
    if (f.sub < 0.0)
        f.sub = f.low;
    f.brightness = num(o, "brightness", -1.0);
    const QJsonObject on = o.value("onsets").toObject();
    f.kick = num(on, "kick", 0.0);
    f.snare = num(on, "snare", 0.0);
    f.hat = num(on, "hat", 0.0);
    f.flux = num(o, "flux", 0.0);
    f.bpm = num(o, "bpm", 0.0);
    f.bpmConfidence = num(o, "bpmConfidence", f.bpm > 0.0 ? 0.6 : 0.0);
    f.beatPhase = num(o, "beatPhase", -1.0);
    f.downbeat = flag(o, "downbeat", false);
    return f;
}

TrackAnalysis SourceRegistry::parseAnalysis(const QJsonObject &o)
{
    TrackAnalysis a;
    a.trackId = str(o, "trackId");
    a.tier = qBound(int(T1), int(num(o, "tier", T2)), int(T4));
    a.durationSec = num(o, "durationSec", 0.0);

    const QJsonObject rb = o.value("rekordbox").toObject();
    const QString rbMoodText = str(rb, "mood").toLower();
    if (rbMoodText == "high" || rbMoodText == "1") a.rbMood = 1;
    else if (rbMoodText == "mid" || rbMoodText == "2") a.rbMood = 2;
    else if (rbMoodText == "low" || rbMoodText == "3") a.rbMood = 3;
    a.rbBank = int(num(rb, "bank", -1));
    a.rbEndBeat = num(rb, "endBeat", -1);

    const QJsonObject g = o.value("beatGrid").toObject();
    if (g.isEmpty() == false)
    {
        a.grid.bpm = num(g, "bpm", 0.0);
        a.grid.firstBeatSec = num2(g, "firstBeatSec", "offsetSec", 0.0);
        a.grid.beatsPerBar = qBound(2, int(num(g, "beatsPerBar", 4)), 7);
        a.grid.firstDownbeatIndex = int(num(g, "firstDownbeatIndex", 0));
        for (const QJsonValue &v : g.value("tempoChanges").toArray())
        {
            const QJsonObject c = v.toObject();
            a.grid.tempoChanges.append(qMakePair(num(c, "beatIndex", 0.0), num(c, "bpm", 0.0)));
        }
        const QJsonArray beats = g.value("beats").toArray();
        for (const QJsonValue &v : beats)
        {
            if (v.isDouble())
            {
                a.grid.beatTimes.append(v.toDouble());
                a.grid.beatInBar.append(0);
            }
            else
            {
                const QJsonObject b = v.toObject();
                a.grid.beatTimes.append(num2(b, "sec", "time", 0.0));
                a.grid.beatInBar.append(int(num(b, "inBar", 0)));
            }
        }
        if (a.grid.beatTimes.size() >= 2 && a.grid.bpm <= 0.0)
        {
            const double span = a.grid.beatTimes.last() - a.grid.beatTimes.first();
            if (span > 0)
                a.grid.bpm = 60.0 * (a.grid.beatTimes.size() - 1) / span;
        }
        if (a.grid.beatTimes.isEmpty() == false && g.contains("firstBeatSec") == false)
            a.grid.firstBeatSec = a.grid.beatTimes.first();
        a.grid.valid = a.grid.bpm > 20.0 || a.grid.beatTimes.size() >= 2;
    }

    for (const QJsonValue &v : o.value("phrases").toArray())
    {
        const QJsonObject p = v.toObject();
        SectionSpan s;
        s.start = num2(p, "startSec", "start", 0.0);
        s.end = num2(p, "endSec", "end", 0.0);
        s.label = str(p, "label");
        s.rbKind = int(num(p, "kind", -1));
        const QString m = str(p, "mood").toLower();
        if (m == "high" || m == "1") s.rbMood = 1;
        else if (m == "mid" || m == "2") s.rbMood = 2;
        else if (m == "low" || m == "3") s.rbMood = 3;
        if (p.contains("section"))
            s.type = sectionFromLabel(str(p, "section"));
        else
            s.type = SecUnknown;
        s.confidence = num(p, "confidence", 0.85);
        const QJsonObject fill = p.value("fill").toObject();
        if (fill.isEmpty() == false)
        {
            s.hasFill = true;
            s.fillStart = num2(fill, "startSec", "sec", s.end);
        }
        if (s.end <= s.start && p.contains("lengthBeats") && a.grid.valid)
        {
            const double b0 = a.grid.beatAt(s.start);
            s.end = a.grid.secAt(b0 + num(p, "lengthBeats", 0.0));
        }
        a.sections.append(s);
    }
    for (const QJsonValue &v : o.value("sections").toArray())
    {
        const QJsonObject p = v.toObject();
        SectionSpan s;
        s.start = num2(p, "startSec", "start", 0.0);
        s.end = num2(p, "endSec", "end", 0.0);
        s.label = str(p, "type");
        if (s.label.isEmpty())
            s.label = str(p, "label");
        s.type = sectionFromLabel(s.label);
        s.confidence = num(p, "confidence", 0.85);
        s.intensity = p.contains("intensity") ? clamp01(num(p, "intensity", 0.5)) : -1.0;
        s.role = dropRoleFromName(str(p, "role"));
        // explicit sections replace the phrases inside them: a phrase knows neither
        // size nor role and would cut the section in two
        for (int i = a.sections.size() - 1; i >= 0; i--)
        {
            const SectionSpan &old = a.sections.at(i);
            const bool inside = s.end > s.start && old.start > s.start - 0.25 && old.start < s.end - 0.25;
            if (inside == false && qAbs(old.start - s.start) >= 0.25)
                continue;
            if (old.hasFill && s.hasFill == false && qAbs(old.end - s.end) < 0.5)
            {
                s.hasFill = true;
                s.fillStart = old.fillStart;
            }
            a.sections.removeAt(i);
        }
        a.sections.append(s);
    }

    const QJsonObject pats = o.value("patterns").toObject();
    const char *layers[PatLayerCount] = { "overall", "drums", "bass", "vocals", "other" };
    for (int l = 0; l < PatLayerCount && pats.isEmpty() == false; l++)
    {
        for (const QJsonValue &v : pats.value(QLatin1String(layers[l])).toArray())
        {
            const QJsonObject p = v.toObject();
            PatternSpan span;
            span.start = num2(p, "startSec", "start", 0.0);
            span.end = num2(p, "endSec", "end", 0.0);
            span.id = str(p, "id");
            span.variant = qMax(0, int(num(p, "variant", 0)));
            span.similarity = clamp01(num(p, "similarity", 1.0));
            span.confidence = clamp01(num(p, "confidence", 0.8));
            // a wrong repetition looks worse than none
            if (span.id.isEmpty() == false && span.end > span.start && span.confidence >= 0.4)
                a.patterns[l].append(span);
        }
        std::sort(a.patterns[l].begin(), a.patterns[l].end(), [](const PatternSpan &x, const PatternSpan &y)
        {
            return x.start < y.start;
        });
    }

    for (const QJsonValue &v : o.value("hooks").toArray())
    {
        const QJsonObject h = v.toObject();
        HookInfo hook;
        hook.start = num2(h, "startSec", "start", 0.0);
        hook.end = num2(h, "endSec", "end", 0.0);
        hook.vocals = str(h, "layer").toLower() == "vocals";
        hook.prominence = clamp01(num(h, "prominence", 0.7));
        for (const QJsonValue &nv : h.value("notes").toArray())
        {
            const QJsonObject n = nv.toObject();
            HookInfo::Note note;
            note.sec = num2(n, "sec", "time", 0.0);
            note.length = qBound(0.02, num(n, "lengthSec", 0.2), 20.0);
            note.pitch = num(n, "pitch", -1.0);
            note.strength = clamp01(num(n, "strength", 1.0));
            hook.notes.append(note);
        }
        std::sort(hook.notes.begin(), hook.notes.end(), [](const HookInfo::Note &x, const HookInfo::Note &y)
        {
            return x.sec < y.sec;
        });
        if (num(h, "confidence", 0.8) >= 0.4 && hook.end > hook.start && hook.notes.isEmpty() == false)
            a.hooks.append(hook);
    }

    for (const QJsonValue &v : o.value("cues").toArray())
    {
        const QJsonObject c = v.toObject();
        Cue cue;
        cue.sec = num2(c, "sec", "time", 0.0);
        cue.name = str(c, "name");
        cue.type = str(c, "type");
        a.cues.append(cue);
    }

    int mode = -1;
    a.key = toCamelot(str(o, "key"), &mode);
    const QString modeText = str(o, "mode").toLower();
    if (modeText == "minor" || modeText == "moll") a.mode = 0;
    else if (modeText == "major" || modeText == "dur") a.mode = 1;
    else a.mode = mode;
    for (const QJsonValue &v : o.value("keyChanges").toArray())
    {
        const QJsonObject k = v.toObject();
        a.keyChanges.append(qMakePair(num2(k, "sec", "time", 0.0), toCamelot(str(k, "key"))));
        TimedEvent ev;
        ev.type = EvKeyChange;
        ev.sec = num2(k, "sec", "time", 0.0);
        a.events.append(ev);
    }

    const QJsonObject e = o.value("energy").toObject();
    if (e.isEmpty() == false)
    {
        const double hop = num(e, "hopSec", 0.5);
        a.energy = parseCurve(e, "values", hop);
        a.low = parseCurve(e, "low", hop);
        a.mid = parseCurve(e, "mid", hop);
        a.high = parseCurve(e, "high", hop);
        normaliseCurve(a.energy);
        normaliseCurve(a.low);
        normaliseCurve(a.mid);
        normaliseCurve(a.high);
    }
    for (const QJsonValue &v : o.value("beatEnergy").toArray())
    {
        QVector<float> b(3, 0.0f);
        const QJsonArray arr = v.toArray();
        for (int i = 0; i < 3 && i < arr.size(); i++)
            b[i] = float(arr.at(i).toDouble());
        a.beatEnergy.append(b);
    }

    const QJsonObject st = o.value("stems").toObject();
    if (st.isEmpty() == false)
    {
        const double hop = num(st, "hopSec", 0.1);
        a.drums = parseCurve(st, "drums", hop);
        a.bass = parseCurve(st, "bass", hop);
        a.vocals = parseCurve(st, "vocals", hop);
        a.other = parseCurve(st, "other", hop);
    }
    const QJsonObject on = o.value("onsets").toObject();
    a.kicks = parseTimes(on.value("kick").toArray());
    a.snares = parseTimes(on.value("snare").toArray());
    a.hats = parseTimes(on.value("hat").toArray());
    a.percs = parseTimes(on.value("perc").toArray());

    for (const QJsonValue &v : o.value("events").toArray())
    {
        const QJsonObject ev = v.toObject();
        const int type = eventFromName(str(ev, "type"));
        if (type < 0)
            continue;
        TimedEvent t;
        t.type = type;
        t.sec = num2(ev, "sec", "time", 0.0);
        t.endSec = num2(ev, "endSec", "end", -1.0);
        t.confidence = clamp01(num(ev, "confidence", 0.8));
        t.strength = clamp01(num(ev, "strength", 1.0));
        a.events.append(t);
    }
    std::sort(a.events.begin(), a.events.end(), [](const TimedEvent &x, const TimedEvent &y)
    {
        return x.sec < y.sec;
    });

    const QJsonObject ch = o.value("character").toObject();
    if (ch.isEmpty() == false)
    {
        a.character.arousal = num(ch, "arousal", -1.0);
        a.character.valence = num(ch, "valence", -1.0);
        a.character.aggressiveness = num(ch, "aggressiveness", -1.0);
        a.character.danceability = num(ch, "danceability", -1.0);
        a.character.valencePct = num(ch, "valencePct", -1.0);
        a.character.arousalPct = num(ch, "arousalPct", -1.0);
        a.character.warmth = num(ch, "warmth", -1.0);
        const QJsonObject families = ch.value("families").toObject();
        for (QJsonObject::const_iterator it = families.constBegin(); it != families.constEnd(); ++it)
        {
            const int g = genreFromText(it.key());
            if (g >= 0)
                a.character.families[g] += clamp01(it.value().toDouble());
        }
        if (ch.contains("halfTime") && ch.value("halfTime").isNull() == false)
            a.character.halfTime = flag(ch, "halfTime", false) ? 1 : 0;
        bool metal = false;
        const QString fam = str(ch, "genreFamily");
        if (fam.isEmpty() == false)
        {
            a.character.genre = genreFromText(fam, &metal);
            a.character.genreConfidence = num(ch, "genreConfidence", 0.85);
            a.character.metal = metal;
        }
        for (const QJsonValue &v : ch.value("genres").toArray())
        {
            const QString name = v.isObject() ? str(v.toObject(), "name") : v.toString();
            const double conf = v.isObject() ? num(v.toObject(), "confidence", 0.6) : 0.6;
            a.character.genres << name;
            a.character.genreShares << conf;
            if (a.character.genre < 0)
            {
                const int gg = genreFromText(name, &metal);
                if (gg >= 0)
                {
                    a.character.genre = gg;
                    a.character.genreConfidence = conf;
                    a.character.metal = metal;
                }
            }
        }
        for (const QJsonValue &v : ch.value("moods").toArray())
            a.character.moods << v.toString();
    }
    const QJsonObject curves = o.value("curves").toObject();
    if (curves.isEmpty() == false)
    {
        const double hop = num(curves, "hopSec", 1.0);
        a.arousalCurve = parseCurve(curves, "arousal", hop);
        a.valenceCurve = parseCurve(curves, "valence", hop);
    }

    // T4 tokens inside the analysis
    for (const QJsonValue &v : o.value("annotations").toArray())
        a.annotations.parseTokens(v.toString());

    a.finalizeSections();
    return a;
}

/*****************************************************************************
 * SourceRegistry
 *****************************************************************************/

SourceRegistry::SourceRegistry()
{
}

static int defaultPriority(const QString &kind)
{
    if (kind == "dj") return 100;
    if (kind == "player") return 80;
    if (kind == "analyzer") return 60;
    if (kind == "metadata") return 40;
    if (kind == "audio") return 20;
    if (kind == "control") return 10;
    return 50;
}

SourceInfo &SourceRegistry::ensureSource(const QString &id, qint64 nowMs)
{
    QMap<QString, SourceInfo>::iterator it = m_sources.find(id);
    if (it == m_sources.end())
    {
        SourceInfo info;
        info.id = id;
        info.name = id;
        info.connectedMs = nowMs;
        info.lastSeenMs = nowMs;
        it = m_sources.insert(id, info);
    }
    return it.value();
}

void SourceRegistry::registerSource(const QString &id, const QString &name,
                                    const QString &kind, int priority, qint64 nowMs)
{
    SourceInfo &s = ensureSource(id, nowMs);
    s.name = name;
    s.kind = kind;
    s.priority = priority;
    s.lastSeenMs = nowMs;
}

qint64 SourceRegistry::toLocal(SourceInfo &src, const QJsonObject &msg, qint64 nowMs)
{
    if (msg.contains("atMs") == false)
        return nowMs;
    const qint64 at = qint64(num(msg, "atMs", 0.0));
    const qint64 sample = nowMs - at;
    if (src.hasOffset == false)
    {
        src.offsetMs = sample;
        src.hasOffset = true;
    }
    else if (sample < src.offsetMs)
    {
        src.offsetMs = sample;
    }
    else
    {
        // drift slowly towards later samples (clock drift, changed latency)
        src.offsetMs += (sample - src.offsetMs) / 256;
    }
    const qint64 local = at + src.offsetMs;
    return qMin(local, nowMs);
}

bool SourceRegistry::ingest(const QJsonObject &msg, const QString &connectionSourceId,
                            qint64 nowMs, QString *error, QString *helloSourceId)
{
    const QString type = str(msg, "type");
    if (type.isEmpty())
    {
        if (error) *error = QStringLiteral("missing type");
        return false;
    }

    QString sourceId = connectionSourceId;
    const QJsonObject srcObj = msg.value("source").toObject();
    if (srcObj.isEmpty() == false && str(srcObj, "id").isEmpty() == false)
        sourceId = str(srcObj, "id");
    if (sourceId.isEmpty() && msg.value("source").isString())
        sourceId = msg.value("source").toString();

    if (type == "hello")
    {
        if (sourceId.isEmpty())
        {
            if (error) *error = QStringLiteral("hello requires source.id");
            return false;
        }
        SourceInfo &s = ensureSource(sourceId, nowMs);
        s.name = str(srcObj, "name");
        if (s.name.isEmpty())
            s.name = sourceId;
        s.kind = str(srcObj, "kind").toLower();
        s.version = str(srcObj, "version");
        s.capabilities.clear();
        for (const QJsonValue &v : msg.value("capabilities").toArray())
            s.capabilities << v.toString();
        s.priority = int(num(msg, "priority", defaultPriority(s.kind)));
        s.lastSeenMs = nowMs;
        s.hasOffset = false;
        toLocal(s, msg, nowMs);
        if (helloSourceId)
            *helloSourceId = sourceId;
        return true;
    }

    if (type == "pong")
    {
        // round trip sample for the clock offset estimate
        QMap<QString, SourceInfo>::iterator it = m_sources.find(sourceId);
        if (it != m_sources.end())
        {
            it.value().lastSeenMs = nowMs;
            toLocal(it.value(), msg, nowMs);
        }
        return true;
    }

    if (type == "subscribe" || type == "unsubscribe" || type == "ping")
        return true; // handled by the transport

    if (sourceId.isEmpty())
    {
        if (error) *error = QStringLiteral("unknown source: send hello first or set source.id");
        return false;
    }

    SourceInfo &s = ensureSource(sourceId, nowMs);
    if (s.kind.isEmpty() && srcObj.isEmpty() == false)
    {
        s.kind = str(srcObj, "kind").toLower();
        s.name = str(srcObj, "name").isEmpty() ? sourceId : str(srcObj, "name");
        s.priority = defaultPriority(s.kind);
    }
    s.lastSeenMs = nowMs;

    if (type == "goodbye")
    {
        removeSource(sourceId);
        return true;
    }

    if (type == "deck.state")
    {
        DeckState d = parseDeckState(msg);
        d.localMs = toLocal(s, msg, nowMs);
        d.receivedMs = nowMs;
        if (d.trackId.isEmpty())
        {
            const DeckState prev = s.decks.value(d.deck);
            d.trackId = prev.trackId;
            if (d.trackId.isEmpty())
                d.trackId = s.loaded.value(d.deck).id;
        }
        s.decks.insert(d.deck, d);
        return true;
    }

    if (type == "mixer.state")
    {
        MixerState m;
        m.valid = true;
        m.crossfader = num(msg, "crossfader", 0.0);
        m.masterLevel = num(msg, "masterLevel", 1.0);
        m.masterDeck = int(num(msg, "masterDeck", 0));
        const QJsonObject tr = msg.value("transition").toObject();
        const QString st = str(tr, "state").toUpper();
        m.transitionState = st == "BLENDING" ? TransBlending
                : (st == "CUTTING" ? TransCutting : TransNone);
        m.transitionProgress = num(tr, "progress", -1.0);
        m.fromDeck = int(num(tr, "fromDeck", 0));
        m.toDeck = int(num(tr, "toDeck", 0));
        m.transitionType = str(tr, "type").toUpper();
        m.localMs = toLocal(s, msg, nowMs);
        s.mixer = m;
        return true;
    }

    if (type == "track.loaded")
    {
        const int deck = int(num(msg, "deck", 1));
        TrackInfo info = parseTrackInfo(msg.value("track").toObject());
        if (info.id.isEmpty())
        {
            if (error) *error = QStringLiteral("track.loaded requires track.id (or path/title)");
            return false;
        }
        setTrackLoaded(sourceId, deck, info, nowMs);
        return true;
    }

    if (type == "track.analysis")
    {
        TrackAnalysis a = parseAnalysis(msg);
        if (a.trackId.isEmpty())
        {
            if (error) *error = QStringLiteral("track.analysis requires trackId");
            return false;
        }
        setTrackAnalysis(sourceId, a);
        return true;
    }

    if (type == "track.annotations")
    {
        const QString trackId = str(msg, "trackId");
        if (trackId.isEmpty())
        {
            if (error) *error = QStringLiteral("track.annotations requires trackId");
            return false;
        }
        parseAnnotationsInto(m_annotations[trackId], msg);
        rebuildMerged(trackId);
        return true;
    }

    if (type == "live.features")
    {
        LiveFeatures f = parseLiveFeatures(msg);
        f.localMs = toLocal(s, msg, nowMs);
        const QString scope = str(msg, "scope").toLower();
        if (scope.startsWith("deck"))
        {
            const int deck = scope.mid(scope.indexOf(':') + 1).toInt();
            s.deckFeatures.insert(qMax(1, deck), f);
        }
        else
            s.masterFeatures = f;
        return true;
    }

    if (type == "event")
    {
        LiveEvent e;
        e.type = eventFromName(str(msg, "event"));
        if (e.type < 0)
        {
            if (error) *error = QStringLiteral("unknown event type");
            return false;
        }
        e.deck = int(num(msg, "deck", 0));
        e.localMs = toLocal(s, msg, nowMs);
        e.confidence = clamp01(num(msg, "confidence", 1.0));
        const QJsonObject data = msg.value("data").toObject();
        e.fx = djFxFromName(str(data, "type"));
        e.amount = num(data, "amount", 1.0);
        m_events.append(e);
        if (m_events.size() > 512)
            m_events.removeFirst();
        return true;
    }

    if (type == "control")
    {
        ControlCommand c;
        c.action = str(msg, "action").toLower();
        c.value = msg.value("value");
        c.localMs = nowMs;
        if (c.action.isEmpty())
        {
            if (error) *error = QStringLiteral("control requires action");
            return false;
        }
        m_controls.append(c);
        return true;
    }

    if (error) *error = QStringLiteral("unknown message type: ") + type;
    return false;
}

int SourceRegistry::ingestDocument(const QByteArray &json, const QString &connectionSourceId,
                                   qint64 nowMs, QStringList *errors)
{
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError)
    {
        if (errors) errors->append(QStringLiteral("invalid JSON: ") + pe.errorString());
        return 0;
    }
    int accepted = 0;
    QList<QJsonObject> msgs;
    if (doc.isArray())
    {
        for (const QJsonValue &v : doc.array())
            msgs << v.toObject();
    }
    else
        msgs << doc.object();
    for (const QJsonObject &m : msgs)
    {
        QString err;
        if (ingest(m, connectionSourceId, nowMs, &err))
            accepted++;
        else if (errors)
            errors->append(err);
    }
    return accepted;
}

void SourceRegistry::setDeckState(const QString &sourceId, const DeckState &state, qint64 nowMs)
{
    SourceInfo &s = ensureSource(sourceId, nowMs);
    s.lastSeenMs = nowMs;
    DeckState d = state;
    if (d.localMs == 0)
        d.localMs = nowMs;
    d.receivedMs = nowMs;
    s.decks.insert(d.deck, d);
}

void SourceRegistry::setTrackLoaded(const QString &sourceId, int deck,
                                    const TrackInfo &info, qint64 nowMs)
{
    SourceInfo &s = ensureSource(sourceId, nowMs);
    s.lastSeenMs = nowMs;
    s.loaded.insert(deck, info);
    QMap<int, DeckState>::iterator it = s.decks.find(deck);
    if (it != s.decks.end())
        it.value().trackId = info.id;

    TrackInfo merged = m_trackInfos.value(info.id);
    if (merged.id.isEmpty() || info.title.isEmpty() == false)
        merged = info;
    m_trackInfos.insert(info.id, merged);

    Annotations &ann = m_annotations[info.id];
    ann.parseTokens(info.comment);
    for (const QString &t : info.tags)
        ann.parseTokens(t);

    rebuildMerged(info.id);

    if (m_contributions.contains(info.id) == false
            && s.capabilities.contains(QStringLiteral("analysis.onDemand"))
            && m_requested.contains(info.id) == false)
    {
        m_requested.insert(info.id);
        m_analysisRequests.append(qMakePair(info.id, qMakePair(sourceId, deck)));
    }
}

void SourceRegistry::parseAnnotationsInto(Annotations &ann, const QJsonObject &msg)
{
    for (const QJsonValue &v : msg.value("annotations").toArray())
        ann.parseTokens(v.toString());
    for (const QJsonValue &v : msg.value("sections").toArray())
    {
        const QJsonObject so = v.toObject();
        const int t = sectionFromLabel(str(so, "type"));
        if (t != SecUnknown)
        {
            ann.sectionStarts.append(qMakePair(num2(so, "sec", "time", 0.0), t));
            ann.hasAny = true;
        }
    }
    for (const QJsonValue &v : msg.value("hits").toArray())
    {
        const QJsonObject ho = v.toObject();
        const QString t = str(ho, "type").toUpper();
        ann.hits.append(qMakePair(num2(ho, "sec", "time", 0.0),
                                  t == "CUT" ? int(EvCut) : int(EvImpact)));
        ann.hasAny = true;
    }
}

void SourceRegistry::setAnnotations(const QString &trackId, const Annotations &ann)
{
    if (trackId.isEmpty())
        return;
    m_annotations[trackId] = ann;
    rebuildMerged(trackId);
}

void SourceRegistry::setTrackAnalysis(const QString &sourceId, const TrackAnalysis &analysis,
                                      int priority)
{
    QList<AnalysisContribution> &list = m_contributions[analysis.trackId];
    if (priority < 0)
    {
        priority = 50;
        if (m_sources.contains(sourceId))
            priority = m_sources.value(sourceId).priority;
    }
    for (int i = list.size() - 1; i >= 0; i--)
    {
        if (list.at(i).sourceId == sourceId && list.at(i).analysis.tier == analysis.tier)
            list.removeAt(i);
    }
    AnalysisContribution c;
    c.sourceId = sourceId;
    c.priority = priority;
    c.analysis = analysis;
    list.append(c);
    rebuildMerged(analysis.trackId);
}

void SourceRegistry::rebuildMerged(const QString &trackId)
{
    QList<AnalysisContribution> list = m_contributions.value(trackId);
    std::sort(list.begin(), list.end(), [](const AnalysisContribution &a, const AnalysisContribution &b)
    {
        if (a.analysis.tier != b.analysis.tier)
            return a.analysis.tier > b.analysis.tier;
        return a.priority > b.priority;
    });

    TrackAnalysis m;
    m.trackId = trackId;
    m.tier = T1;
    for (const AnalysisContribution &c : list)
    {
        const TrackAnalysis &a = c.analysis;
        m.tier = qMax(m.tier, a.tier);
        if (m.grid.valid == false && a.grid.valid) m.grid = a.grid;
        if (m.sections.isEmpty() && a.sections.isEmpty() == false) m.sections = a.sections;
        if (m.cues.isEmpty()) m.cues = a.cues;
        if (m.hasPatterns() == false)
            for (int l = 0; l < PatLayerCount; l++)
                m.patterns[l] = a.patterns[l];
        if (m.key.isEmpty()) m.key = a.key;
        if (m.mode < 0) m.mode = a.mode;
        if (m.keyChanges.isEmpty()) m.keyChanges = a.keyChanges;
        if (m.energy.isEmpty()) m.energy = a.energy;
        if (m.low.isEmpty()) m.low = a.low;
        if (m.mid.isEmpty()) m.mid = a.mid;
        if (m.high.isEmpty()) m.high = a.high;
        if (m.beatEnergy.isEmpty()) m.beatEnergy = a.beatEnergy;
        if (m.drums.isEmpty()) m.drums = a.drums;
        if (m.bass.isEmpty()) m.bass = a.bass;
        if (m.vocals.isEmpty()) m.vocals = a.vocals;
        if (m.other.isEmpty()) m.other = a.other;
        if (m.kicks.isEmpty()) m.kicks = a.kicks;
        if (m.snares.isEmpty()) m.snares = a.snares;
        if (m.hats.isEmpty()) m.hats = a.hats;
        if (m.percs.isEmpty()) m.percs = a.percs;
        if (m.arousalCurve.isEmpty()) m.arousalCurve = a.arousalCurve;
        if (m.valenceCurve.isEmpty()) m.valenceCurve = a.valenceCurve;
        if (m.rbMood < 0) m.rbMood = a.rbMood;
        if (m.rbBank < 0) m.rbBank = a.rbBank;
        if (m.rbEndBeat < 0) m.rbEndBeat = a.rbEndBeat;
        if (m.durationSec <= 0) m.durationSec = a.durationSec;
        Character &ch = m.character;
        if (ch.arousal < 0) ch.arousal = a.character.arousal;
        if (ch.valence < 0) ch.valence = a.character.valence;
        if (ch.aggressiveness < 0) ch.aggressiveness = a.character.aggressiveness;
        if (ch.danceability < 0) ch.danceability = a.character.danceability;
        if (ch.halfTime < 0) ch.halfTime = a.character.halfTime;
        if (ch.genre < 0 && a.character.genre >= 0)
        {
            ch.genre = a.character.genre;
            ch.genreConfidence = a.character.genreConfidence;
            ch.metal = a.character.metal;
        }
        if (ch.genres.isEmpty())
        {
            ch.genres = a.character.genres;
            ch.genreShares = a.character.genreShares;
            std::copy(a.character.families, a.character.families + GenreCount, ch.families);
        }
        if (ch.valencePct < 0) ch.valencePct = a.character.valencePct;
        if (ch.arousalPct < 0) ch.arousalPct = a.character.arousalPct;
        if (ch.warmth < 0) ch.warmth = a.character.warmth;
        if (m.hooks.isEmpty()) m.hooks = a.hooks;
        if (ch.moods.isEmpty()) ch.moods = a.character.moods;
        // events: union, de-duplicated per type within 50 ms
        for (const TimedEvent &e : a.events)
        {
            bool dup = false;
            for (const TimedEvent &x : m.events)
            {
                if (x.type == e.type && qAbs(x.sec - e.sec) < 0.05)
                {
                    dup = true;
                    break;
                }
            }
            if (dup == false)
                m.events.append(e);
        }
        if (a.annotations.hasAny)
        {
            m.annotations = a.annotations;
        }
    }

    // Track info genre / key fall-backs (T2 library metadata)
    const TrackInfo info = m_trackInfos.value(trackId);
    if (m.key.isEmpty() && info.key.isEmpty() == false)
        m.key = toCamelot(info.key, m.mode < 0 ? &m.mode : NULL);
    if (m.character.genre < 0)
    {
        bool metal = false;
        int g = genreFromText(info.genre, &metal);
        if (g < 0)
        {
            for (const QString &t : info.tags)
            {
                g = genreFromText(t, &metal);
                if (g >= 0)
                    break;
            }
        }
        if (g >= 0)
        {
            m.character.genre = g;
            m.character.genreConfidence = 0.7;
            m.character.metal = metal;
        }
    }
    if (m.rbBank < 0 && info.lightingBank >= 0)
        m.rbBank = info.lightingBank;
    if (m.durationSec <= 0)
        m.durationSec = info.durationSec;
    if (m.grid.valid == false && info.bpm > 20.0 && list.isEmpty() == false)
    {
        m.grid.bpm = info.bpm;
        m.grid.valid = false; // no phase information
    }

    // Annotations (T4): explicit message > analysis tokens > comments/tags
    Annotations ann = m_annotations.value(trackId);
    if (ann.hasAny == false)
        ann = m.annotations;
    else if (m.annotations.hasAny)
    {
        ann.noStrobe |= m.annotations.noStrobe;
        ann.noBlinder |= m.annotations.noBlinder;
        ann.noFog |= m.annotations.noFog;
        if (ann.palette.isEmpty()) ann.palette = m.annotations.palette;
        if (ann.genre < 0) ann.genre = m.annotations.genre;
        if (ann.energyBias == 0) ann.energyBias = m.annotations.energyBias;
        if (ann.moment == MomentNone) ann.moment = m.annotations.moment;
    }
    // Cue names as annotations
    for (const Cue &c : m.cues)
    {
        const QString n = c.name.trimmed().toUpper();
        if (n == "HIT")
            ann.hits.append(qMakePair(c.sec, int(EvImpact)));
        else if (n == "CUT")
            ann.hits.append(qMakePair(c.sec, int(EvCut)));
        else if (n == "DROP" || n == "BUILD" || n == "BREAK" || n == "CHORUS"
                 || n == "VERSE" || n == "OUTRO" || n == "BREAKDOWN" || n == "INTRO"
                 || n == "BRIDGE")
        {
            ann.sectionStarts.append(qMakePair(c.sec, sectionFromLabel(n)));
        }
        else
            continue;
        ann.hasAny = true;
    }
    m.annotations = ann;
    if (ann.genre >= 0)
    {
        m.character.genre = ann.genre;
        m.character.genreConfidence = 1.0;
    }

    // Overlay annotated section starts (they continue until the next
    // analysis boundary or the next annotated start).
    if (ann.sectionStarts.isEmpty() == false)
    {
        QList<QPair<double, int> > starts = ann.sectionStarts;
        std::sort(starts.begin(), starts.end());
        QList<double> bounds;
        for (const SectionSpan &s : m.sections)
            bounds << s.start;
        for (const QPair<double, int> &a : starts)
            bounds << a.first;
        double end = m.durationSec > 0 ? m.durationSec : 0.0;
        for (const SectionSpan &s : m.sections)
            end = qMax(end, s.end);
        end = qMax(end, starts.last().first + 30.0);
        std::sort(bounds.begin(), bounds.end());
        bounds.erase(std::unique(bounds.begin(), bounds.end(), [](double a, double b)
        {
            return qAbs(a - b) < 0.05;
        }), bounds.end());

        QList<SectionSpan> out;
        int currentAnnot = -1;
        for (int i = 0; i < bounds.size(); i++)
        {
            const double b0 = bounds.at(i);
            const double b1 = (i + 1 < bounds.size()) ? bounds.at(i + 1) : end;
            if (b1 <= b0)
                continue;
            bool annotated = false;
            for (const QPair<double, int> &a : starts)
            {
                if (qAbs(a.first - b0) < 0.05)
                {
                    currentAnnot = a.second;
                    annotated = true;
                }
            }
            bool analysisBoundary = false;
            for (const SectionSpan &s : m.sections)
            {
                if (qAbs(s.start - b0) < 0.05)
                    analysisBoundary = true;
            }
            if (annotated == false && analysisBoundary)
                currentAnnot = -1;
            SectionSpan span;
            span.start = b0;
            span.end = b1;
            const SectionSpan *base = m.sectionAt((b0 + b1) * 0.5);
            if (base != NULL)
                span = *base, span.start = b0, span.end = b1;
            if (currentAnnot >= 0)
            {
                span.type = currentAnnot;
                span.confidence = 1.0;
                span.label = sectionName(currentAnnot);
            }
            out.append(span);
        }
        m.sections = out;
        m.tier = T4;
    }
    for (const QPair<double, int> &h : ann.hits)
    {
        TimedEvent e;
        e.type = h.second;
        e.sec = h.first;
        e.confidence = 1.0;
        e.endSec = h.second == EvCut ? h.first + 0.25 : -1.0;
        m.events.append(e);
    }
    if (ann.hasAny)
        m.tier = qMax(m.tier, int(T4));

    std::sort(m.events.begin(), m.events.end(), [](const TimedEvent &x, const TimedEvent &y)
    {
        return x.sec < y.sec;
    });
    m.finalizeSections();
    m_merged.insert(trackId, m);
}

void SourceRegistry::setLiveFeatures(const QString &sourceId, const LiveFeatures &features, int deck)
{
    if (m_sources.contains(sourceId) == false)
        return;
    SourceInfo &s = m_sources[sourceId];
    if (deck > 0)
        s.deckFeatures.insert(deck, features);
    else
        s.masterFeatures = features;
}

void SourceRegistry::pushEvent(const LiveEvent &event)
{
    m_events.append(event);
    if (m_events.size() > 512)
        m_events.removeFirst();
}

void SourceRegistry::removeSource(const QString &id)
{
    m_sources.remove(id);
}

void SourceRegistry::expire(qint64 nowMs, qint64 timeoutMs)
{
    QStringList dead;
    for (QMap<QString, SourceInfo>::const_iterator it = m_sources.constBegin();
         it != m_sources.constEnd(); ++it)
    {
        if (nowMs - it.value().lastSeenMs > timeoutMs)
            dead << it.key();
    }
    for (const QString &id : dead)
        m_sources.remove(id);
}

QList<SourceInfo> SourceRegistry::sources() const
{
    return m_sources.values();
}

const SourceInfo *SourceRegistry::source(const QString &id) const
{
    QMap<QString, SourceInfo>::const_iterator it = m_sources.constFind(id);
    return it == m_sources.constEnd() ? NULL : &it.value();
}

QList<DeckRef> SourceRegistry::decks() const
{
    QList<DeckRef> out;
    for (QMap<QString, SourceInfo>::const_iterator it = m_sources.constBegin();
         it != m_sources.constEnd(); ++it)
    {
        for (QMap<int, DeckState>::const_iterator d = it.value().decks.constBegin();
             d != it.value().decks.constEnd(); ++d)
            out << DeckRef(it.key(), d.key());
    }
    return out;
}

const DeckState *SourceRegistry::deckState(const DeckRef &ref) const
{
    const SourceInfo *s = source(ref.sourceId);
    if (s == NULL)
        return NULL;
    QMap<int, DeckState>::const_iterator it = s->decks.constFind(ref.deck);
    return it == s->decks.constEnd() ? NULL : &it.value();
}

TrackInfo SourceRegistry::trackInfo(const DeckRef &ref) const
{
    const SourceInfo *s = source(ref.sourceId);
    if (s == NULL)
        return TrackInfo();
    TrackInfo info = s->loaded.value(ref.deck);
    const DeckState *d = deckState(ref);
    if (info.id.isEmpty() && d != NULL && d->trackId.isEmpty() == false)
        info = m_trackInfos.value(d->trackId);
    if (info.id.isEmpty() && d != NULL)
        info.id = d->trackId;
    return info;
}

LiveFeatures SourceRegistry::masterFeatures(qint64 nowMs) const
{
    LiveFeatures best;
    int bestPriority = -1;
    for (const SourceInfo &s : m_sources)
    {
        if (s.masterFeatures.valid == false || nowMs - s.masterFeatures.localMs > 500)
            continue;
        if (s.priority > bestPriority)
        {
            best = s.masterFeatures;
            bestPriority = s.priority;
        }
    }
    return best;
}

LiveFeatures SourceRegistry::deckFeatures(const DeckRef &ref, qint64 nowMs) const
{
    const SourceInfo *s = source(ref.sourceId);
    if (s == NULL)
        return LiveFeatures();
    LiveFeatures f = s->deckFeatures.value(ref.deck);
    if (f.valid && nowMs - f.localMs > 500)
        f.valid = false;
    return f;
}

MixerState SourceRegistry::mixerState(qint64 nowMs) const
{
    MixerState best;
    int bestPriority = -1;
    for (const SourceInfo &s : m_sources)
    {
        if (s.mixer.valid == false || nowMs - s.mixer.localMs > 3000)
            continue;
        if (s.priority > bestPriority)
        {
            best = s.mixer;
            bestPriority = s.priority;
        }
    }
    return best;
}

TrackAnalysis SourceRegistry::analysis(const QString &trackId) const
{
    QHash<QString, TrackAnalysis>::const_iterator it = m_merged.constFind(trackId);
    if (it != m_merged.constEnd())
        return it.value();
    TrackAnalysis a;
    a.trackId = trackId;
    return a;
}

bool SourceRegistry::hasAnalysis(const QString &trackId) const
{
    return m_contributions.contains(trackId);
}

TrackInfo SourceRegistry::trackInfoById(const QString &trackId) const
{
    return m_trackInfos.value(trackId);
}

QList<LiveEvent> SourceRegistry::takeEvents()
{
    QList<LiveEvent> e = m_events;
    m_events.clear();
    return e;
}

QList<ControlCommand> SourceRegistry::takeControls()
{
    QList<ControlCommand> c = m_controls;
    m_controls.clear();
    return c;
}

QList<QPair<QString, QPair<QString, int> > > SourceRegistry::takeAnalysisRequests()
{
    QList<QPair<QString, QPair<QString, int> > > r = m_analysisRequests;
    m_analysisRequests.clear();
    return r;
}

QJsonObject SourceRegistry::toJson(qint64 nowMs) const
{
    QJsonArray arr;
    for (const SourceInfo &s : m_sources)
    {
        QJsonObject o;
        o.insert("id", s.id);
        o.insert("name", s.name);
        o.insert("kind", s.kind);
        o.insert("version", s.version);
        o.insert("priority", s.priority);
        o.insert("lastSeenMsAgo", double(nowMs - s.lastSeenMs));
        o.insert("clockOffsetMs", double(s.offsetMs));
        QJsonArray caps;
        for (const QString &c : s.capabilities)
            caps.append(c);
        o.insert("capabilities", caps);
        QJsonArray decksArr;
        for (QMap<int, DeckState>::const_iterator d = s.decks.constBegin(); d != s.decks.constEnd(); ++d)
        {
            const DeckState &ds = d.value();
            QJsonObject dj;
            dj.insert("deck", ds.deck);
            dj.insert("trackId", ds.trackId);
            dj.insert("playing", ds.playing);
            dj.insert("positionSec", ds.positionAt(nowMs));
            dj.insert("bpm", ds.bpm);
            dj.insert("channelFader", ds.channelFader);
            dj.insert("crossfaderGain", ds.crossfaderGain);
            const TrackInfo ti = s.loaded.value(ds.deck);
            dj.insert("title", ti.title);
            dj.insert("artist", ti.artist);
            const QHash<QString, TrackAnalysis>::const_iterator a = m_merged.constFind(ds.trackId);
            dj.insert("tier", a != m_merged.constEnd() ? a.value().tier
                                                       : (ds.hasBeatIndex || ds.bpm > 0 ? 1 : 0));
            decksArr.append(dj);
        }
        o.insert("decks", decksArr);
        o.insert("liveFeatures", s.masterFeatures.valid && nowMs - s.masterFeatures.localMs < 500);
        arr.append(o);
    }
    QJsonObject root;
    root.insert("sources", arr);
    root.insert("tracks", m_merged.size());
    return root;
}

} // namespace MusicMode
