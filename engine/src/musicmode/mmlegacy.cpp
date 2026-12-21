/*
  Q Light Controller Plus
  mmlegacy.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "mmlegacy.h"

#include <algorithm>
#include <cmath>

namespace MusicMode
{

static double dbToUnit(double db)
{
    // -45 dB .. -6 dB -> 0..1
    return clamp01((db + 45.0) / 39.0);
}

TrackAnalysis analysisFromSong(const QString &trackId, const LiveMusic::Song &song)
{
    TrackAnalysis a;
    a.trackId = trackId;
    a.tier = T2;
    a.durationSec = song.duration;

    if (song.bpm > 20.0)
    {
        a.grid.bpm = song.bpm;
        a.grid.firstBeatSec = song.beatOffset;
        a.grid.beatsPerBar = 4;
        a.grid.valid = true;
        // tempo segments -> tempo changes at beat indices
        QList<LiveMusic::BpmSegment> segs = song.bpmSegments;
        std::sort(segs.begin(), segs.end(), [](const LiveMusic::BpmSegment &x,
                                               const LiveMusic::BpmSegment &y)
        {
            return x.start < y.start;
        });
        for (const LiveMusic::BpmSegment &s : segs)
        {
            if (s.bpm <= 20.0 || s.confidence < 0.5)
                continue;
            if (qAbs(s.bpm - song.bpm) / song.bpm < 0.015)
                continue; // same tempo, keep the global grid stable
            const double beat = std::floor(a.grid.beatAt(s.start) + 0.5);
            if (beat > 0.0)
                a.grid.tempoChanges.append(qMakePair(beat, s.bpm));
        }
    }

    for (const LiveMusic::Part &p : song.parts)
    {
        SectionSpan s;
        s.start = p.start;
        s.end = p.end;
        s.label = p.type.isEmpty() ? p.label : p.type;
        s.type = sectionFromLabel(s.label);
        if (s.type == SecUnknown)
            s.type = sectionFromLabel(p.label);
        s.confidence = 0.75;
        a.sections.append(s);
    }

    // Timeline -> energy curves (resampled on a regular hop)
    if (song.timeline.size() >= 2)
    {
        double hop = (song.timeline.last().time - song.timeline.first().time)
                / double(song.timeline.size() - 1);
        hop = qBound(0.05, hop, 2.0);
        const int n = int(std::ceil(qMax(song.duration, song.timeline.last().time) / hop)) + 1;
        a.energy.hop = a.low.hop = a.mid.hop = a.high.hop = hop;
        a.energy.values.resize(n);
        a.low.values.resize(n);
        a.mid.values.resize(n);
        a.high.values.resize(n);
        int j = 0;
        for (int i = 0; i < n; i++)
        {
            const double t = i * hop;
            while (j + 1 < song.timeline.size() && song.timeline.at(j + 1).time <= t)
                j++;
            const LiveMusic::TimelinePoint &p0 = song.timeline.at(j);
            const LiveMusic::TimelinePoint &p1 = song.timeline.at(qMin(j + 1, song.timeline.size() - 1));
            const double span = p1.time - p0.time;
            const double f = span > 1e-6 ? clamp01((t - p0.time) / span) : 0.0;
            a.energy.values[i] = float(dbToUnit(lerp(p0.rmsDb, p1.rmsDb, f)));
            a.low.values[i] = float(lerp(p0.low, p1.low, f));
            a.mid.values[i] = float(lerp(p0.mid, p1.mid, f));
            a.high.values[i] = float(lerp(p0.high, p1.high, f));
        }
        // normalise bands to 0..1 per track
        Curve *bands[3] = { &a.low, &a.mid, &a.high };
        for (Curve *c : bands)
        {
            const double mx = c->maxValue();
            if (mx > 1e-9)
            {
                for (int i = 0; i < c->values.size(); i++)
                    c->values[i] = float(clamp01(c->values[i] / mx));
            }
        }
        // stretch energy to the track's own range (quiet and loud masters alike)
        const double mn = a.energy.minValue();
        const double mx = a.energy.maxValue();
        if (mx - mn > 0.05)
        {
            for (int i = 0; i < a.energy.values.size(); i++)
                a.energy.values[i] = float(clamp01((a.energy.values[i] - mn) / (mx - mn)) * 0.9 + 0.05);
        }
    }

    bool detailed = false;
    for (const LiveMusic::Drop &d : song.drops)
    {
        const QString t = (d.type + " " + d.label).toLower();
        TimedEvent e;
        e.sec = d.time;
        e.confidence = clamp01(d.confidence);
        if (t.contains("build") || t.contains("rise"))
            e.type = EvRiser;
        else
            e.type = EvDropHit;
        a.events.append(e);
        detailed = true;
    }
    for (const LiveMusic::Riser &r : song.risers)
    {
        if (r.confidence < 0.3)
            continue;
        TimedEvent e;
        e.type = EvRiser;
        e.sec = r.start;
        e.endSec = r.peak > r.start ? r.peak : r.end;
        e.confidence = clamp01(r.confidence);
        a.events.append(e);
        detailed = true;
    }
    if (song.hasBeatAnalysis)
    {
        for (const LiveMusic::BeatEvent &b : song.beats)
        {
            if (b.confidence < 0.3)
                continue;
            if (b.strength >= 0.45)
                a.kicks.append(b.time);
            if (b.isolated && b.strength >= 0.75)
            {
                TimedEvent e;
                e.type = EvImpact;
                e.sec = b.time;
                e.confidence = clamp01(b.confidence);
                e.strength = clamp01(b.strength);
                a.events.append(e);
            }
        }
        std::sort(a.kicks.begin(), a.kicks.end());
        detailed = detailed || a.kicks.isEmpty() == false;
    }
    if (detailed && song.lowConfidence == false)
        a.tier = T3;

    bool metal = false;
    a.character.genre = genreFromText(song.genre, &metal);
    if (a.character.genre >= 0)
    {
        a.character.genreConfidence = 0.7;
        a.character.metal = metal;
        a.character.genres << song.genre;
    }
    if (song.energy > 0.0)
        a.character.arousal = clamp01(0.6 * song.energy + 0.4 * clamp01(song.speed));
    if (song.beatStrength > 0.0)
        a.character.danceability = clamp01(0.5 * song.beatStrength + 0.5 * song.beatRegularity);

    std::sort(a.events.begin(), a.events.end(), [](const TimedEvent &x, const TimedEvent &y)
    {
        return x.sec < y.sec;
    });
    a.finalizeSections();
    return a;
}

TrackInfo trackInfoFromLegacy(const QString &trackId, const LiveMusic::Playback &playback,
                              const LiveMusic::Song &song)
{
    TrackInfo t;
    t.id = trackId;
    t.title = playback.title.isEmpty() ? song.title : playback.title;
    t.artist = playback.artist.isEmpty() ? song.artist : playback.artist;
    t.album = playback.album.isEmpty() ? song.album : playback.album;
    t.genre = playback.genre.isEmpty() ? song.genre : playback.genre;
    t.path = playback.songPath;
    t.durationSec = playback.duration > 0 ? playback.duration : song.duration;
    t.bpm = song.bpm;
    t.hasAnalysis = song.hasAnalysis();
    return t;
}

DeckState deckStateFromPlayback(const QString &trackId, const LiveMusic::Playback &playback,
                                double bpm)
{
    DeckState d;
    d.deck = 1;
    d.trackId = trackId;
    d.playing = playback.playing && playback.active;
    d.positionSec = playback.position;
    d.rate = 1.0;
    d.bpm = bpm;
    d.originalBpm = bpm;
    d.onAir = true;
    d.isMaster = true;
    d.volume = 1.0; // the player volume is the listener's, not the mix
    return d;
}

} // namespace MusicMode
