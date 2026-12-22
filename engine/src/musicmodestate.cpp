/*
  Q Light Controller Plus
  musicmodestate.cpp

  Licensed under the Apache License, Version 2.0
*/

#include <QJsonDocument>
#include <QMap>
#include <QtMath>

#include <algorithm>

#include "musicmodestate.h"
#include "livemusicengine.h"

namespace MusicMode
{

static double clamp01(double v)
{
    return qBound(0.0, v, 1.0);
}

/*****************************************************************************
 * BeatGrid
 *****************************************************************************/

double BeatGrid::beatAt(double time) const
{
    if (beats.size() >= 4)
    {
        // Explicit beat list: piecewise linear, extrapolated at both ends.
        const int n = beats.size();
        auto it = std::upper_bound(beats.constBegin(), beats.constEnd(), time);
        int i = int(it - beats.constBegin()) - 1;
        i = qBound(0, i, n - 2);
        const double a = beats.at(i);
        const double b = beats.at(i + 1);
        const double span = qMax(1e-4, b - a);
        return double(i - firstDownbeatIndex) + (time - a) / span;
    }
    if (segments.isEmpty() == false)
    {
        const Segment *seg = &segments.first();
        for (const Segment &s : segments)
            if (time >= s.start)
                seg = &s;
        return seg->anchorBeat + (time - seg->start) * seg->bpm / 60.0;
    }
    if (bpm <= 20.0)
        return 0.0;
    return (time - anchor) * bpm / 60.0;
}

double BeatGrid::timeAt(double beat) const
{
    if (beats.size() >= 4)
    {
        const int n = beats.size();
        const double idx = beat + firstDownbeatIndex;
        int i = qBound(0, int(std::floor(idx)), n - 2);
        const double a = beats.at(i);
        const double b = beats.at(i + 1);
        return a + (idx - i) * (b - a);
    }
    if (segments.isEmpty() == false)
    {
        const Segment *seg = &segments.first();
        for (const Segment &s : segments)
            if (beat >= s.anchorBeat)
                seg = &s;
        return seg->start + (beat - seg->anchorBeat) * 60.0 / qMax(20.0, seg->bpm);
    }
    if (bpm <= 20.0)
        return 0.0;
    return anchor + beat * 60.0 / bpm;
}

double BeatGrid::bpmAt(double time) const
{
    if (beats.size() >= 4)
    {
        const int n = beats.size();
        auto it = std::upper_bound(beats.constBegin(), beats.constEnd(), time);
        int i = qBound(0, int(it - beats.constBegin()) - 1, n - 2);
        // average over a few beats to smooth jitter
        const int i0 = qMax(0, i - 2);
        const int i1 = qMin(n - 1, i + 3);
        const double span = beats.at(i1) - beats.at(i0);
        if (span > 0.05)
            return 60.0 * double(i1 - i0) / span;
        return bpm > 20.0 ? bpm : 120.0;
    }
    if (segments.isEmpty() == false)
    {
        const Segment *seg = &segments.first();
        for (const Segment &s : segments)
            if (time >= s.start)
                seg = &s;
        return seg->bpm;
    }
    return bpm;
}

/*****************************************************************************
 * Curve
 *****************************************************************************/

double Curve::at(double time) const
{
    if (values.isEmpty())
        return -1.0;
    const double idx = qMax(0.0, time / qMax(1e-3, hop));
    const int i0 = qMin(values.size() - 1, int(std::floor(idx)));
    const int i1 = qMin(values.size() - 1, i0 + 1);
    const double t = idx - std::floor(idx);
    return double(values.at(i0)) * (1.0 - t) + double(values.at(i1)) * t;
}

/*****************************************************************************
 * TrackAnalysis
 *****************************************************************************/

int TrackAnalysis::effectiveTier() const
{
    if (tier > 0)
        return qBound(1, tier, 4);
    const bool annotated = annotations.noStrobe || annotations.noBlinder
            || annotations.noFog || annotations.energyBias != 0
            || annotations.palette.isEmpty() == false || annotations.hasGenre
            || annotations.moment != Moment::None;
    bool deepEvents = stemDrums.isEmpty() == false || stemVocals.isEmpty() == false;
    for (const TimedEvent &e : events)
    {
        if (e.type == EventType::Kick || e.type == EventType::Snare
                || e.type == EventType::VocalIn)
        {
            deepEvents = true;
            break;
        }
    }
    if (hasStructure())
    {
        if (annotated || character.tags.isEmpty() == false)
            return 4;
        if (deepEvents)
            return 3;
        return 2;
    }
    if (hasGrid())
        return 1;
    return 0;
}

const SectionSpan *TrackAnalysis::sectionAt(double time, int *index) const
{
    for (int i = 0; i < sections.size(); i++)
    {
        const SectionSpan &s = sections.at(i);
        if (time >= s.start && time < s.end)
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

void TrackAnalysis::finalise()
{
    std::sort(sections.begin(), sections.end(),
              [](const SectionSpan &a, const SectionSpan &b) { return a.start < b.start; });
    std::sort(events.begin(), events.end(),
              [](const TimedEvent &a, const TimedEvent &b) { return a.time < b.time; });
    std::sort(cues.begin(), cues.end(),
              [](const Cue &a, const Cue &b) { return a.time < b.time; });

    // Close gaps: a section ends where the next one starts.
    for (int i = 0; i < sections.size(); i++)
    {
        SectionSpan &s = sections[i];
        if (i + 1 < sections.size() && (s.end <= s.start || s.end > sections.at(i + 1).start))
            s.end = sections.at(i + 1).start;
        if (s.end <= s.start)
            s.end = track.duration > s.start ? track.duration : s.start + 30.0;
    }

    // User cue annotations (18.4) override the analysis from the cue on.
    for (const Cue &cue : cues)
    {
        const QString name = cue.name.trimmed().toUpper();
        SectionType type = SectionType::Unknown;
        if (name == "DROP") type = SectionType::Drop;
        else if (name == "BUILD") type = SectionType::Build;
        else if (name == "BREAK" || name == "BREAKDOWN") type = SectionType::Breakdown;
        else if (name == "CHORUS") type = SectionType::Chorus;
        else if (name == "VERSE") type = SectionType::Verse;
        else if (name == "OUTRO") type = SectionType::Outro;
        else if (name == "INTRO") type = SectionType::Intro;
        else if (name == "BRIDGE") type = SectionType::Bridge;

        if (type != SectionType::Unknown)
        {
            int idx = -1;
            sectionAt(cue.time, &idx);
            if (idx >= 0)
            {
                SectionSpan tail = sections.at(idx);
                if (cue.time - tail.start > 0.25)
                {
                    sections[idx].end = cue.time;
                    tail.start = cue.time;
                    tail.type = type;
                    tail.confidence = 1.0;
                    tail.label = cue.name;
                    tail.occurrence = 0;
                    sections.insert(idx + 1, tail);
                }
                else
                {
                    sections[idx].type = type;
                    sections[idx].confidence = 1.0;
                    sections[idx].occurrence = 0;
                }
            }
            else
            {
                SectionSpan s;
                s.start = cue.time;
                s.end = track.duration > cue.time ? track.duration : cue.time + 30.0;
                s.type = type;
                s.confidence = 1.0;
                s.label = cue.name;
                sections.append(s);
                std::sort(sections.begin(), sections.end(),
                          [](const SectionSpan &a, const SectionSpan &b) { return a.start < b.start; });
            }
            continue;
        }
        if (name == "HIT" || name == "IMPACT")
        {
            TimedEvent e;
            e.time = cue.time;
            e.type = EventType::Impact;
            e.confidence = 1.0;
            events.append(e);
        }
        else if (name == "CUT")
        {
            TimedEvent e;
            e.time = cue.time;
            e.type = EventType::Cut;
            e.confidence = 1.0;
            events.append(e);
        }
        else if (name == "NOSTROBE") annotations.noStrobe = true;
        else if (name == "NOBLINDER") annotations.noBlinder = true;
        else if (name == "NOFOG") annotations.noFog = true;
        else if (name.startsWith("PALETTE:")) annotations.palette = name.mid(8);
        else if (name.startsWith("GENRE:"))
        {
            annotations.genre = genreFromString(name.mid(6));
            annotations.hasGenre = true;
        }
        else if (name.startsWith("ENERGY:")) annotations.energyBias = qBound(-2, name.mid(7).toInt(), 2);
        else if (name.startsWith("MOMENT:")) annotations.moment = momentFromString(name.mid(7));
    }
    std::sort(events.begin(), events.end(),
              [](const TimedEvent &a, const TimedEvent &b) { return a.time < b.time; });

    // Occurrence counters and last occurrence (DROP and CHORUS are both
    // "peak" sections but counted separately).
    QMap<int, int> counts;
    QMap<int, int> totals;
    for (const SectionSpan &s : sections)
        totals[int(s.type)]++;
    for (int i = 0; i < sections.size(); i++)
    {
        SectionSpan &s = sections[i];
        // Consecutive spans of the same type belong to the same occurrence.
        const bool continuation = (i > 0 && sections.at(i - 1).type == s.type);
        if (continuation == false)
            counts[int(s.type)]++;
        if (s.occurrence <= 0)
            s.occurrence = qMax(1, counts.value(int(s.type)));
    }
    QMap<int, int> lastOccurrence;
    for (const SectionSpan &s : sections)
        lastOccurrence[int(s.type)] = qMax(lastOccurrence.value(int(s.type)), s.occurrence);
    for (SectionSpan &s : sections)
    {
        if (s.isLast < 0)
            s.isLast = (s.occurrence == lastOccurrence.value(int(s.type))) ? 1 : 0;
    }

    if (grid.beatsPerBar <= 0)
        grid.beatsPerBar = 4;
    if (phraseBars != 4 && phraseBars != 8 && phraseBars != 16)
        phraseBars = 8;
}

/*****************************************************************************
 * MusicState
 *****************************************************************************/

bool MusicState::hasEvent(EventType type) const
{
    return event(type) != NULL;
}

const TimedEvent *MusicState::event(EventType type) const
{
    for (const TimedEvent &e : events)
        if (e.type == type)
            return &e;
    return NULL;
}

/*****************************************************************************
 * JSON
 *****************************************************************************/

namespace Json
{

static double num(const QJsonObject &o, const char *key, double fallback)
{
    const QJsonValue v = o.value(QLatin1String(key));
    if (v.isDouble())
        return v.toDouble();
    if (v.isString())
    {
        bool ok = false;
        const double d = v.toString().toDouble(&ok);
        return ok ? d : fallback;
    }
    if (v.isBool())
        return v.toBool() ? 1.0 : 0.0;
    return fallback;
}

static double numAny(const QJsonObject &o, std::initializer_list<const char *> keys,
                     double fallback)
{
    for (const char *k : keys)
        if (o.contains(QLatin1String(k)))
            return num(o, k, fallback);
    return fallback;
}

static QString str(const QJsonObject &o, const char *key)
{
    const QJsonValue v = o.value(QLatin1String(key));
    if (v.isString())
        return v.toString();
    if (v.isDouble())
        return QString::number(v.toDouble());
    return QString();
}

static Curve curveFrom(const QJsonValue &value, double defaultHop)
{
    Curve c;
    c.hop = defaultHop;
    QJsonArray arr;
    if (value.isObject())
    {
        const QJsonObject o = value.toObject();
        c.hop = num(o, "hop", defaultHop);
        arr = o.value("values").toArray();
    }
    else
        arr = value.toArray();
    c.values.reserve(arr.size());
    for (const QJsonValue &v : arr)
        c.values.append(float(clamp01(v.toDouble())));
    if (c.hop <= 0.0)
        c.hop = 0.5;
    return c;
}

TrackInfo trackInfo(const QJsonObject &obj)
{
    TrackInfo t;
    t.id = str(obj, "id");
    if (t.id.isEmpty())
        t.id = str(obj, "songId");
    t.title = str(obj, "title");
    t.artist = str(obj, "artist");
    t.album = str(obj, "album");
    t.genre = str(obj, "genre");
    t.duration = numAny(obj, { "duration", "durationSeconds" }, 0.0);
    return t;
}

QJsonObject toJson(const TrackInfo &info)
{
    QJsonObject o;
    o.insert("id", info.id);
    o.insert("title", info.title);
    o.insert("artist", info.artist);
    if (info.album.isEmpty() == false)
        o.insert("album", info.album);
    if (info.genre.isEmpty() == false)
        o.insert("genre", info.genre);
    if (info.duration > 0)
        o.insert("duration", info.duration);
    return o;
}

static int modeFromValue(const QJsonValue &v)
{
    if (v.isDouble())
        return v.toDouble() > 0 ? 1 : (v.toDouble() < 0 ? -1 : 0);
    const QString s = v.toString().toLower();
    if (s.startsWith("maj")) return 1;
    if (s.startsWith("min")) return -1;
    return 0;
}

static int moodClassFromValue(const QJsonValue &v)
{
    if (v.isDouble())
        return qBound(0, int(v.toDouble()), 3);
    const QString s = v.toString().toLower();
    if (s == "high") return 1;
    if (s == "mid" || s == "medium") return 2;
    if (s == "low") return 3;
    return 0;
}

QList<SectionSpan> sectionsFromPhrases(const QJsonObject &phrases, double duration,
                                       double bpm, Character *character)
{
    QList<SectionSpan> out;
    const int mood = moodClassFromValue(phrases.value("mood"));
    if (character != NULL && mood > 0)
        character->moodClass = mood;
    const QJsonArray items = phrases.value("items").toArray();
    const double barSec = 4.0 * 60.0 / qMax(20.0, bpm > 20.0 ? bpm : 120.0);

    for (int i = 0; i < items.size(); i++)
    {
        const QJsonObject p = items.at(i).toObject();
        SectionSpan s;
        s.start = num(p, "start", 0.0);
        s.end = num(p, "end", i + 1 < items.size()
                    ? num(items.at(i + 1).toObject(), "start", duration) : duration);
        s.label = str(p, "kind");
        if (s.label.isEmpty())
            s.label = str(p, "label");
        s.confidence = num(p, "confidence", 0.9);
        if (p.value("fill").toBool())
            s.fillBeat = num(p, "fillStart", -1.0);
        s.energy = num(p, "energy", -1.0);

        const QString kind = s.label.toLower();
        const QString nextKind = (i + 1 < items.size())
                ? (str(items.at(i + 1).toObject(), "kind") + str(items.at(i + 1).toObject(), "label")).toLower()
                : QString();
        const double bars = num(p, "bars", (s.end - s.start) / barSec);

        if (kind.startsWith("intro")) s.type = SectionType::Intro;
        else if (kind.startsWith("outro")) s.type = SectionType::Outro;
        else if (mood == 1)
        {
            if (kind.startsWith("up"))
            {
                s.type = SectionType::Build;
                if (s.energy >= 0.7 && bars > 16 && nextKind.startsWith("up"))
                    s.type = SectionType::Groove;
            }
            else if (kind.startsWith("down")) s.type = SectionType::Breakdown;
            else if (kind.startsWith("chorus")) s.type = SectionType::Drop;
            else s.type = sectionTypeFromString(kind);
        }
        else
        {
            if (kind.startsWith("verse")) s.type = SectionType::Verse;
            else if (kind.startsWith("chorus")) s.type = SectionType::Chorus;
            else if (kind.startsWith("bridge"))
                s.type = (bars <= 8.5 && nextKind.startsWith("chorus"))
                        ? SectionType::PreChorus : SectionType::Bridge;
            else s.type = sectionTypeFromString(kind);
        }
        out.append(s);
    }
    return out;
}

TrackAnalysis trackAnalysis(const QJsonObject &rootIn, QString *error)
{
    QJsonObject obj = rootIn;
    if (obj.value("analysis").isObject())
        obj = obj.value("analysis").toObject();

    TrackAnalysis a;
    a.source = str(rootIn, "source");
    if (obj.value("track").isObject())
        a.track = trackInfo(obj.value("track").toObject());
    else if (rootIn.value("track").isObject())
        a.track = trackInfo(rootIn.value("track").toObject());
    if (a.track.duration <= 0.0)
        a.track.duration = numAny(obj, { "duration", "durationSeconds" }, 0.0);
    a.tier = int(num(obj, "tier", 0));
    a.phraseBars = int(num(obj, "phraseBars", 8));

    // Beat grid
    const QJsonObject grid = obj.value("beatGrid").toObject();
    a.grid.bpm = num(grid, "bpm", num(obj, "bpm", 0.0));
    a.grid.anchor = numAny(grid, { "anchor", "firstDownbeat", "offset" },
                           num(obj, "beatOffsetSeconds", 0.0));
    a.grid.beatsPerBar = int(num(grid, "beatsPerBar", num(obj, "beatsPerBar", 4)));
    a.grid.firstDownbeatIndex = int(num(grid, "firstDownbeatIndex", 0));
    const QJsonArray beats = grid.value("beats").toArray();
    a.grid.beats.reserve(beats.size());
    for (const QJsonValue &b : beats)
        a.grid.beats.append(b.isObject() ? num(b.toObject(), "time", 0.0) : b.toDouble());
    const QJsonArray tempo = grid.value("tempoChanges").toArray();
    if (tempo.isEmpty() == false && a.grid.bpm > 20.0)
    {
        BeatGrid::Segment first;
        first.start = a.grid.anchor;
        first.bpm = a.grid.bpm;
        first.anchorBeat = 0.0;
        a.grid.segments.append(first);
        for (const QJsonValue &tv : tempo)
        {
            const QJsonObject t = tv.toObject();
            BeatGrid::Segment seg;
            seg.start = num(t, "time", 0.0);
            seg.bpm = num(t, "bpm", a.grid.bpm);
            const BeatGrid::Segment &prev = a.grid.segments.last();
            seg.anchorBeat = prev.anchorBeat + (seg.start - prev.start) * prev.bpm / 60.0;
            if (seg.start > prev.start && seg.bpm > 20.0)
                a.grid.segments.append(seg);
        }
    }

    // Character
    const QJsonObject ch = obj.value("character").toObject();
    a.character.arousal = num(ch, "arousal", -1.0);
    a.character.valence = num(ch, "valence", -1.0);
    a.character.aggressiveness = num(ch, "aggressiveness", -1.0);
    a.character.danceability = num(ch, "danceability", -1.0);
    a.character.mode = modeFromValue(ch.value("mode"));
    a.character.key = str(ch, "key");
    if (a.character.key.isEmpty())
        a.character.key = str(obj, "key");
    if (a.character.mode == 0 && a.character.key.isEmpty() == false)
        a.character.mode = a.character.key.endsWith('B', Qt::CaseInsensitive) ? 1 : -1;
    a.character.halfTime = ch.value("halfTime").toBool();
    a.character.lightingBank = int(num(ch, "lightingBank", 0));
    a.character.moodClass = moodClassFromValue(ch.value("mood"));
    for (const QJsonValue &t : ch.value("tags").toArray())
        a.character.tags << t.toString();
    const QString genre = str(ch, "genre");
    if (genre.isEmpty() == false)
    {
        a.character.genre = genreFromString(genre);
        a.character.genreConfidence = num(ch, "genreConfidence",
                                          a.character.genre == GenreFamily::Universal ? 0.0 : 0.7);
    }

    // Sections
    for (const QJsonValue &sv : obj.value("sections").toArray())
    {
        const QJsonObject so = sv.toObject();
        SectionSpan s;
        s.start = numAny(so, { "start", "startSeconds" }, 0.0);
        s.end = numAny(so, { "end", "endSeconds" }, 0.0);
        s.label = str(so, "label");
        const QString type = str(so, "type");
        s.type = sectionTypeFromString(type.isEmpty() ? s.label : type);
        s.energy = num(so, "energy", -1.0);
        s.confidence = num(so, "confidence", 0.8);
        s.occurrence = int(num(so, "occurrence", 0));
        if (so.contains("isLast"))
            s.isLast = so.value("isLast").toBool() ? 1 : 0;
        s.fillBeat = num(so, "fillStart", -1.0);
        a.sections.append(s);
    }
    if (a.sections.isEmpty() && obj.value("phrases").isObject())
        a.sections = sectionsFromPhrases(obj.value("phrases").toObject(),
                                         a.track.duration, a.grid.bpm, &a.character);

    // Events
    for (const QJsonValue &ev : obj.value("events").toArray())
    {
        TimedEvent e = event(ev.toObject());
        if (e.type != EventType::Unknown)
            a.events.append(e);
    }
    for (const SectionSpan &s : a.sections)
    {
        if (s.fillBeat >= 0.0 && s.fillBeat < s.end)
        {
            TimedEvent e;
            e.time = s.fillBeat;
            e.type = EventType::Fill;
            e.duration = s.end - s.fillBeat;
            e.confidence = s.confidence;
            a.events.append(e);
        }
    }

    for (const QJsonValue &cv : obj.value("cues").toArray())
    {
        const QJsonObject co = cv.toObject();
        Cue c;
        c.time = numAny(co, { "time", "start" }, 0.0);
        c.name = str(co, "name");
        if (c.name.isEmpty() == false)
            a.cues.append(c);
    }

    // Curves
    a.energy = curveFrom(obj.value("energy"), 0.5);
    const QJsonObject bands = obj.value("bands").toObject();
    const double bandHop = num(bands, "hop", a.energy.hop);
    a.low = curveFrom(bands.value("low"), bandHop);
    a.mid = curveFrom(bands.value("mid"), bandHop);
    a.high = curveFrom(bands.value("high"), bandHop);
    a.brightness = curveFrom(obj.value("brightness"), bandHop);
    const QJsonObject stems = obj.value("stems").toObject();
    const double stemHop = num(stems, "hop", 0.25);
    a.stemDrums = curveFrom(stems.value("drums"), stemHop);
    a.stemBass = curveFrom(stems.value("bass"), stemHop);
    a.stemVocals = curveFrom(stems.value("vocals"), stemHop);
    a.stemOther = curveFrom(stems.value("other"), stemHop);

    // Annotations
    const QJsonObject an = obj.value("annotations").toObject();
    a.annotations.noStrobe = an.value("noStrobe").toBool();
    a.annotations.noBlinder = an.value("noBlinder").toBool();
    a.annotations.noFog = an.value("noFog").toBool();
    a.annotations.energyBias = qBound(-2, int(num(an, "energyBias", 0)), 2);
    a.annotations.palette = str(an, "palette");
    a.annotations.moment = momentFromString(str(an, "moment"));
    if (an.contains("genre"))
    {
        a.annotations.genre = genreFromString(str(an, "genre"));
        a.annotations.hasGenre = true;
    }

    if (a.track.duration <= 0.0 && a.sections.isEmpty() == false)
        a.track.duration = a.sections.last().end;

    if (a.track.isEmpty() && error != NULL)
        *error = QStringLiteral("track.analysis without track id/title");

    a.finalise();
    return a;
}

MixerChannel mixerChannel(const QJsonObject &o)
{
    MixerChannel m;
    m.fader = num(o, "fader", -1.0);
    m.crossfaderGain = numAny(o, { "crossfaderGain", "crossfader" }, -1.0);
    const QJsonObject eq = o.value("eq").toObject();
    m.eqLow = numAny(eq, { "low" }, num(o, "eqLow", -1.0));
    m.eqMid = numAny(eq, { "mid" }, num(o, "eqMid", -1.0));
    m.eqHigh = numAny(eq, { "high" }, num(o, "eqHigh", -1.0));
    m.filter = qBound(-1.0, num(o, "filter", 0.0), 1.0);
    const QJsonObject fx = o.value("fx").toObject();
    m.fx = djFxFromString(str(fx, "type"));
    m.fxAmount = clamp01(num(fx, "amount", m.fx == DjFxType::None ? 0.0 : 1.0));
    return m;
}

DeckInput deckState(const QJsonObject &o, double receivedMs)
{
    DeckInput d;
    d.deck = str(o, "deck");
    if (d.deck.isEmpty())
        d.deck = QStringLiteral("A");
    d.source = str(o, "source");
    d.playing = o.value("playing").toBool();
    d.position = numAny(o, { "position", "positionSeconds" }, 0.0);
    d.tempoRatio = num(o, "tempoRatio", 1.0);
    if (d.tempoRatio <= 0.05)
        d.tempoRatio = 1.0;
    d.bpm = num(o, "bpm", 0.0);
    d.beat = num(o, "beat", -1.0);
    d.beatPhase = num(o, "beatPhase", -1.0);
    if (o.contains("onAir"))
        d.onAir = o.value("onAir").toBool() ? 1 : 0;
    d.isMaster = o.value("master").toBool();
    const QJsonObject loop = o.value("loop").toObject();
    d.loopActive = loop.value("active").toBool();
    d.loopBeats = num(loop, "beats", 0.0);
    if (o.value("track").isObject())
        d.track = trackInfo(o.value("track").toObject());
    d.sourceTimeMs = num(o, "timestampMs", -1.0);
    d.receivedMs = receivedMs;
    if (o.value("mixer").isObject())
    {
        d.mixer = mixerChannel(o.value("mixer").toObject());
        d.hasMixer = true;
    }
    return d;
}

LiveFeatures liveFeatures(const QJsonObject &o, double receivedMs)
{
    LiveFeatures f;
    f.deck = str(o, "deck");
    f.timeMs = receivedMs;
    f.energy = num(o, "energy", -1.0);
    f.rmsDb = num(o, "rmsDb", -100.0);
    const QJsonObject bands = o.value("bands").toObject();
    f.sub = num(bands, "sub", -1.0);
    f.low = num(bands, "low", -1.0);
    f.mid = num(bands, "mid", -1.0);
    f.high = num(bands, "high", -1.0);
    f.brightness = num(o, "brightness", -1.0);
    f.flux = num(o, "flux", -1.0);
    f.vocal = num(o, "vocal", -1.0);
    f.silence = o.value("silence").toBool();
    const double sentMs = num(o, "timestampMs", -1.0);
    for (const QJsonValue &ov : o.value("onsets").toArray())
    {
        const QJsonObject oo = ov.toObject();
        Onset onset;
        onset.type = eventTypeFromString(str(oo, "type"));
        if (onset.type == EventType::Unknown)
            onset.type = EventType::Perc;
        onset.strength = clamp01(num(oo, "strength", 1.0));
        const double at = num(oo, "timestampMs", -1.0);
        // Onsets carry the source clock; convert by the message delta.
        onset.timeMs = (at >= 0.0 && sentMs >= 0.0) ? receivedMs - (sentMs - at) : receivedMs;
        f.onsets.append(onset);
    }
    return f;
}

TimedEvent event(const QJsonObject &o)
{
    TimedEvent e;
    QString name = str(o, "event");
    if (name.isEmpty())
        name = str(o, "type");
    e.type = eventTypeFromString(name);
    e.time = numAny(o, { "time", "trackTime" }, -1.0);
    e.confidence = clamp01(num(o, "confidence", 1.0));
    e.duration = num(o, "duration", 0.0);
    e.strength = clamp01(num(o, "strength", 1.0));
    e.progress = num(o, "progress", -1.0);
    e.fx = djFxFromString(str(o, "fx"));
    e.amount = clamp01(num(o, "amount", 0.0));
    e.deck = str(o, "deck");
    return e;
}

ControlCommand control(const QJsonObject &o)
{
    ControlCommand c;
    c.control = str(o, "control").trimmed().toUpper();
    c.value = num(o, "value", 1.0);
    c.state = o.contains("state") ? o.value("state").toBool() : true;
    c.text = str(o, "text");
    if (c.text.isEmpty())
        c.text = str(o, "id");
    return c;
}

QJsonObject toJson(const MusicState &s)
{
    QJsonObject o;
    o.insert("signal", s.signal);
    o.insert("tier", s.tier);

    QJsonObject clock;
    clock.insert("valid", s.clock.valid);
    clock.insert("bpm", s.clock.bpm);
    clock.insert("feelBpm", s.clock.feelBpm);
    clock.insert("beatPhase", s.clock.beatPhase);
    clock.insert("beatInBar", s.clock.beatInBar);
    clock.insert("barInPhrase", s.clock.barInPhrase);
    clock.insert("phraseLen", s.clock.phraseLen);
    clock.insert("confidence", s.clock.confidence);
    o.insert("clock", clock);

    QJsonObject sec;
    sec.insert("type", sectionTypeName(s.section.type));
    sec.insert("occurrence", s.section.occurrence);
    sec.insert("isLast", s.section.isLast);
    sec.insert("progress", s.section.progress);
    sec.insert("barsToBoundary", s.section.barsToBoundary);
    sec.insert("next", sectionTypeName(s.section.nextType));
    sec.insert("confidence", s.section.confidence);
    sec.insert("inferred", s.section.inferred);
    o.insert("section", sec);

    QJsonObject en;
    en.insert("energy", s.energy.energy);
    en.insert("energyFast", s.energy.energyFast);
    en.insert("trend", s.energy.trend);
    en.insert("band", s.energy.band);
    en.insert("lowPresence", s.energy.lowPresence);
    en.insert("brightness", s.energy.brightness);
    en.insert("density", s.energy.density);
    en.insert("liveOverride", s.energy.liveOverride);
    o.insert("energy", en);

    QJsonObject character;
    character.insert("arousal", s.character.arousal);
    character.insert("valence", s.character.valence);
    character.insert("mode", s.character.mode);
    character.insert("key", s.character.key);
    character.insert("genre", genreName(s.character.genre));
    character.insert("genreConfidence", s.character.genreConfidence);
    o.insert("character", character);

    QJsonObject mix;
    mix.insert("lightingMaster", s.mix.lightingMaster);
    mix.insert("rhythmMaster", s.mix.rhythmMaster);
    mix.insert("transition", s.mix.transition == TransitionState::Blending
               ? "BLENDING" : (s.mix.transition == TransitionState::Cutting ? "CUTTING" : "NONE"));
    mix.insert("progress", s.mix.progress);
    QJsonArray decks;
    for (const DeckSummary &d : s.mix.decks)
    {
        QJsonObject dj;
        dj.insert("deck", d.deck);
        dj.insert("source", d.source);
        dj.insert("playing", d.playing);
        dj.insert("weight", d.weight);
        dj.insert("tier", d.tier);
        dj.insert("energy", d.energy);
        dj.insert("section", sectionTypeName(d.section));
        dj.insert("position", d.position);
        dj.insert("bpm", d.bpm);
        dj.insert("track", toJson(d.track));
        decks.append(dj);
    }
    mix.insert("decks", decks);
    o.insert("mix", mix);

    o.insert("track", toJson(s.track));
    o.insert("trackPosition", s.trackPosition);
    o.insert("djFx", djFxName(s.djFx));
    return o;
}

} // namespace Json

/*****************************************************************************
 * Legacy adapter
 *****************************************************************************/

static double legacyDbToEnergy(double db)
{
    return clamp01((db + 45.0) / 42.0);
}

TrackAnalysis analysisFromLegacySong(const LiveMusic::Song &song)
{
    TrackAnalysis a;
    a.source = QStringLiteral("songrequest-legacy");
    a.track.id = song.id;
    a.track.title = song.title;
    a.track.artist = song.artist;
    a.track.album = song.album;
    a.track.genre = song.genre;
    a.track.duration = song.duration;

    if (song.bpm > 20.0)
    {
        a.grid.bpm = song.bpm;
        a.grid.anchor = song.beatOffset;
        a.grid.beatsPerBar = 4;
        // Detected beats give an exact, variable-tempo grid when they are
        // dense and regular enough; otherwise keep the constant grid.
        if (song.hasBeatAnalysis && song.beats.size() >= 16 && song.beatRegularity >= 0.6)
        {
            for (const LiveMusic::BeatEvent &b : song.beats)
                if (b.isolated == false)
                    a.grid.beats.append(b.time);
            std::sort(a.grid.beats.begin(), a.grid.beats.end());
            if (a.grid.beats.size() < 16)
                a.grid.beats.clear();
        }
        if (a.grid.beats.isEmpty() && song.bpmSegments.size() > 1)
        {
            double anchorBeat = 0.0;
            double prevStart = song.beatOffset;
            double prevBpm = song.bpm;
            bool first = true;
            for (const LiveMusic::BpmSegment &seg : song.bpmSegments)
            {
                if (seg.confidence < 0.4 || seg.bpm <= 20.0)
                    continue;
                BeatGrid::Segment s;
                if (first)
                {
                    s.start = song.beatOffset;
                    s.anchorBeat = 0.0;
                    first = false;
                }
                else
                {
                    s.start = seg.start;
                    anchorBeat += (seg.start - prevStart) * prevBpm / 60.0;
                    s.anchorBeat = anchorBeat;
                }
                s.bpm = seg.bpm;
                prevStart = s.start;
                prevBpm = s.bpm;
                a.grid.segments.append(s);
            }
        }
    }

    for (const LiveMusic::Part &p : song.parts)
    {
        SectionSpan s;
        s.start = p.start;
        s.end = p.end;
        s.label = p.label.isEmpty() ? p.type : p.label;
        s.type = sectionTypeFromString(p.type);
        if (s.type == SectionType::Unknown)
            s.type = sectionTypeFromString(p.label);
        s.energy = p.energy > 0.0 ? clamp01(p.energy) : legacyDbToEnergy(p.energyDb);
        s.confidence = song.lowConfidence ? 0.6 : 0.8;
        // Calm parts without a constant beat read as breakdowns/intros.
        if (s.type == SectionType::Unknown)
            s.type = (p.hasConstantBeat && s.energy > 0.55) ? SectionType::Groove
                                                            : SectionType::Verse;
        a.sections.append(s);
    }

    for (const LiveMusic::Drop &d : song.drops)
    {
        const QString text = (d.type + " " + d.label).toLower();
        TimedEvent e;
        e.time = d.time;
        e.confidence = clamp01(d.confidence);
        if (text.contains("build") || text.contains("rise") || text.contains("tension"))
            e.type = EventType::Riser;
        else
            e.type = EventType::DropHit;
        a.events.append(e);
    }
    for (const LiveMusic::Riser &r : song.risers)
    {
        TimedEvent e;
        e.time = r.start;
        e.duration = qMax(0.0, r.end - r.start);
        e.type = EventType::Riser;
        e.confidence = clamp01(r.confidence);
        a.events.append(e);
    }

    // Promote analysed drop points to DROP sections when the part list does
    // not carry them, so the playbook gets its peak section.
    for (const TimedEvent &e : a.events)
    {
        if (e.type != EventType::DropHit || e.confidence < 0.5)
            continue;
        int idx = -1;
        const SectionSpan *s = a.sectionAt(e.time + 0.1, &idx);
        if (s == NULL || s->type == SectionType::Drop || s->type == SectionType::Chorus)
            continue;
        if (qAbs(s->start - e.time) < 2.0)
            a.sections[idx].type = SectionType::Drop;
    }

    if (song.timeline.isEmpty() == false)
    {
        const double hop = song.timeline.size() > 1
                ? qMax(0.05, (song.timeline.last().time - song.timeline.first().time)
                       / double(song.timeline.size() - 1))
                : 0.5;
        a.energy.hop = a.low.hop = a.mid.hop = a.high.hop = a.brightness.hop = hop;
        for (const LiveMusic::TimelinePoint &p : song.timeline)
        {
            const double band = clamp01(p.low * 0.6 + p.mid * 0.3 + p.high * 0.1);
            a.energy.values.append(float(clamp01(legacyDbToEnergy(p.rmsDb) * 0.72 + band * 0.28)));
            a.low.values.append(float(clamp01(p.low)));
            a.mid.values.append(float(clamp01(p.mid)));
            a.high.values.append(float(clamp01(p.high)));
            const double sum = p.low + p.mid + p.high;
            a.brightness.values.append(float(sum > 1e-6 ? clamp01(p.high / sum * 2.0) : 0.5));
        }
    }

    double confidence = 0.0;
    a.character.genre = genreFromText(song.genre + " " + song.title, &confidence);
    a.character.genreConfidence = confidence * 0.8;
    if (song.speed > 0.0)
        a.character.arousal = clamp01(0.5 * song.energy + 0.5 * song.speed);
    a.tier = a.sections.isEmpty() ? (a.grid.isValid() ? 1 : 0) : 2;
    a.finalise();
    return a;
}

DeckInput deckFromLegacyPlayback(const LiveMusic::Playback &playback,
                                 double receivedMs, const QString &deck)
{
    DeckInput d;
    d.deck = deck;
    d.source = QStringLiteral("songrequest-legacy");
    d.playing = playback.playing;
    d.position = playback.position;
    d.receivedMs = receivedMs;
    d.track.id = playback.id;
    d.track.title = playback.title;
    d.track.artist = playback.artist;
    d.track.album = playback.album;
    d.track.genre = playback.genre;
    d.track.duration = playback.duration;
    d.onAir = 1;
    d.isMaster = true;
    if (playback.canControlVolume)
    {
        d.mixer.fader = qBound(0.0, playback.volume, 1.0);
        d.hasMixer = true;
    }
    return d;
}

} // namespace MusicMode
