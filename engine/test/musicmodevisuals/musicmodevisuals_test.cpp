/*
  Q Light Controller Plus - Unit test
  musicmodevisuals_test.cpp

  Licensed under the Apache License, Version 2.0
*/

#include <QtTest>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <functional>
#include <random>

#include "qlcfixturedefcache.h"
#include "qlcfixturemode.h"
#include "qlcfixturedef.h"
#include "qlcfile.h"
#include "fixture.h"
#include "doc.h"

#include "musicmodeengine.h"
#include "mmpackage.h"
#include "mmstream.h"
#include "mmvisual.h"
#include "mmvisualcatalog.h"
#include "mmvisualdirector.h"
#include "mmvisualsafety.h"
#include "mmzip.h"

#include "musicmodevisuals_test.h"
#include "../common/resource_paths.h"

using namespace MusicMode;

namespace
{
/*****************************************************************************
 * A made-up song: 128 BPM, two builds with drops, a breakdown between them
 *****************************************************************************/
const double kBpm = 128.0, kBeat = 60.0 / kBpm, kBar = 4.0 * kBeat;
const double kBuild1 = 16 * kBar, kDrop1 = 24 * kBar, kBreak = 40 * kBar, kBuild2 = 56 * kBar, kDrop2 = 64 * kBar,
             kOutro = 96 * kBar, kEnd = 104 * kBar;
const qint64 kStart = 1000;     // time of the first message in ms

QJsonObject section(double from, double to, const char *type, int occurrence)
{
    return QJsonObject{ { "startSec", from }, { "endSec", to }, { "type", type }, { "occurrence", occurrence },
                        { "confidence", 0.95 } };
}

QJsonObject songAnalysis()
{
    QJsonArray energy, kicks, snares;
    for (double t = 0.0; t < kEnd; t += 0.5)
    {
        const bool drop = (t >= kDrop1 && t < kBreak) || (t >= kDrop2 && t < kOutro);
        const bool build = (t >= kBuild1 && t < kDrop1) || (t >= kBuild2 && t < kDrop2);
        const double into = t < kBreak ? (t - kBuild1) / (kDrop1 - kBuild1) : (t - kBuild2) / (kDrop2 - kBuild2);
        energy << (drop ? 0.97 : (build ? 0.4 + 0.4 * into : (t >= kBreak && t < kBuild2 ? 0.2 : 0.4)));
    }
    for (int beat = 0; beat * kBeat < kEnd; beat++)
    {
        const double t = beat * kBeat;
        if (t < kBuild1 - 0.01 || (t >= kDrop1 - 0.01 && t < kBreak - 0.01) || t >= kDrop2 - 0.01)
        {
            kicks << t;
            if (beat % 2 == 1)
                snares << t;
        }
    }
    QJsonObject o{ { "type", "track.analysis" }, { "trackId", "sha1:made-up" }, { "tier", 3 }, { "key", "8A" } };
    o.insert("beatGrid", QJsonObject{ { "bpm", kBpm }, { "firstBeatSec", 0.0 }, { "beatsPerBar", 4 },
                                      { "firstDownbeatIndex", 0 } });
    o.insert("sections", QJsonArray{ section(0, kBuild1, "INTRO", 1), section(kBuild1, kDrop1, "BUILD", 1),
                                     section(kDrop1, kBreak, "DROP", 1), section(kBreak, kBuild2, "BREAKDOWN", 1),
                                     section(kBuild2, kDrop2, "BUILD", 2), section(kDrop2, kOutro, "DROP", 2),
                                     section(kOutro, kEnd, "OUTRO", 1) });
    o.insert("energy", QJsonObject{ { "hopSec", 0.5 }, { "values", energy } });
    o.insert("onsets", QJsonObject{ { "kick", kicks }, { "snare", snares } });
    o.insert("events", QJsonArray{
                 QJsonObject{ { "type", "DROP_HIT" }, { "sec", kDrop1 }, { "confidence", 0.95 } },
                 QJsonObject{ { "type", "DROP_HIT" }, { "sec", kDrop2 }, { "confidence", 0.95 } } });
    o.insert("character", QJsonObject{ { "arousal", 0.85 }, { "valence", 0.6 }, { "genreFamily", "EDM" } });
    return o;
}

QJsonObject deckState(const QString &id, double pos, double bpm, bool playing = true)
{
    QJsonObject o{ { "type", "deck.state" }, { "deck", 1 }, { "trackId", id }, { "playing", playing }, { "positionSec", pos },
                   { "rate", 1.0 }, { "bpm", bpm }, { "isMaster", true }, { "channelFader", 1.0 }, { "onAir", true } };
    return o;
}

/** The messages a player sends while a song runs from \a from to \a to. */
MessageStream songStream(const QJsonObject &track, const QJsonObject &analysis, double bpm, double from, double to)
{
    MessageStream stream;
    const QString id = track.value("id").toString();
    stream.append(QJsonObject{ { "type", "hello" }, { "protocol", 1 },
                               { "source", QJsonObject{ { "id", "dj" }, { "name", "test" }, { "kind", "dj" } } } }, "dj", kStart);
    stream.append(QJsonObject{ { "type", "track.loaded" }, { "deck", 1 }, { "track", track } }, "dj", kStart);
    if (analysis.isEmpty() == false)
        stream.append(analysis, "dj", kStart);
    for (int i = 0; from + i * 0.05 <= to; i++)
        stream.append(deckState(id, from + i * 0.05, bpm), "dj", kStart + i * 50);
    return stream;
}

QJsonObject madeUpTrack()
{
    return QJsonObject{ { "id", "sha1:made-up" }, { "title", "Made up" }, { "artist", "Nobody" }, { "bpm", kBpm },
                        { "durationSec", kEnd } };
}

struct Frame
{
    double pos;             //!< in the song, seconds
    const VisualSnapshot &v;
    const VisualPlan &p;
    const DmxFrame &dmx;
};
typedef std::function<void(const Frame &)> FrameCheck;

/** Plays a stream like the widget does: about 30 frames per second, never quite even. */
void play(Doc *doc, MusicModeEngine &engine, VisualDirector *director, MessageStream stream, double from, bool live,
          const FrameCheck &check)
{
    SourceRegistry registry;
    stream.rewind();
    const VisualPlan none;
    int i = 0;
    for (qint64 now = stream.startMs(); now <= stream.endMs(); now += 32 + (i++ % 3))
    {
        QCOMPARE(stream.feed(registry, now), 0);
        const DmxFrame dmx = engine.render(doc, registry, now, registry.takeEvents(), registry.takeControls(), LiveFeatures());
        const VisualSnapshot v = engine.snapshot(live);
        const VisualPlan &p = director != NULL ? director->update(v, engine.flashLedger()) : none;
        check(Frame{ from + (now - kStart) / 1000.0, v, p, dmx });
        if (QTest::currentTestFailed())
            return;
    }
}

/** Largest number of flashes in any second. */
int busiest(const QList<Flash> &flashes)
{
    int most = 0;
    for (const Flash &a : flashes)
    {
        int n = 0;
        for (const Flash &b : flashes)
            n += b.ms >= a.ms && b.ms - a.ms <= 1000 ? 1 : 0;
        most = qMax(most, n);
    }
    return most;
}
}

/*****************************************************************************
 * Set up
 *****************************************************************************/

void MusicModeVisuals_Test::initTestCase()
{
    m_doc = new Doc(this);
    QDir dir(INTERNAL_FIXTUREDIR);
    dir.setFilter(QDir::Files);
    dir.setNameFilters(QStringList() << QString("*%1").arg(KExtFixture));
    QVERIFY(m_doc->fixtureDefCache()->loadMap(dir));
}

void MusicModeVisuals_Test::cleanupTestCase()
{
    delete m_doc;
}

void MusicModeVisuals_Test::init()
{
    m_doc->clearContents();
}

Fixture *MusicModeVisuals_Test::addFixture(const QString &manufacturer, const QString &model, const QString &modeName,
                                           quint32 address)
{
    QLCFixtureDef *def = m_doc->fixtureDefCache()->fixtureDef(manufacturer, model);
    QLCFixtureMode *mode = def != NULL ? def->mode(modeName) : NULL;
    if (mode == NULL)
        return NULL;
    Fixture *fixture = new Fixture(m_doc);
    fixture->setFixtureDefinition(def, mode);
    fixture->setAddress(address);
    fixture->setUniverse(0);
    if (m_doc->addFixture(fixture))
        return fixture;
    delete fixture;
    return NULL;
}

/** Four PARs, two moving heads and a strobe above a stage of 8 x 3 m. */
void MusicModeVisuals_Test::setupRig(MusicModeEngine &engine)
{
    struct Lamp { const char *maker, *model, *mode; double x, y, z; };
    const Lamp lamps[] = {
        { "Showtec", "Compact Par 18 MKII", "6 Channel", 1, 1, 2 }, { "Showtec", "Compact Par 18 MKII", "6 Channel", 7, 1, 2 },
        { "Showtec", "Compact Par 18 MKII", "6 Channel", 1, 2.5, 2 }, { "Showtec", "Compact Par 18 MKII", "6 Channel", 7, 2.5, 2 },
        { "Lixada", "Mini Gobo Moving Head", "11 Channel", 3, 2.5, 2.6 }, { "Lixada", "Mini Gobo Moving Head", "11 Channel", 5, 2.5, 2.6 },
        { "Varytec", "Colors NerveStrobe HP", "68 Channel", 4, 2, 2.4 } };
    QList<RigFixtureConfig> configs;
    QList<LayoutInput> layout;
    quint32 address = 0;
    for (const Lamp &l : lamps)
    {
        Fixture *f = addFixture(l.maker, l.model, l.mode, address);
        QVERIFY2(f != NULL, l.model);
        address += f->channels();
        RigFixtureConfig c;
        c.config.fixtureId = f->id();
        c.config.allChannels = true;
        configs << c;
        LayoutInput li;
        li.fixtureId = f->id();
        li.hasPosition = li.hasHeight = true;
        li.x = l.x;
        li.y = l.y;
        li.z = l.z;
        layout << li;
    }
    RoomInput room;
    room.valid = true;
    room.stageWidth = room.maxX = 8.0;
    room.stageDepth = 3.0;
    room.maxY = 12.0;
    engine.setFixtures(configs);
    engine.setLayout(layout, room);
    DirectorSettings ds;
    ds.venue = VenueClub;
    ds.fogHeatupSec = 0;
    engine.setSettings(ds);
}

/*****************************************************************************
 * One list of flashes for lights and screens (15.3, 25.6)
 *****************************************************************************/

void MusicModeVisuals_Test::ledgerCountsLights()
{
    FlashLedger l;
    QVERIFY(l.addLights(1000, false, 3.0));
    QVERIFY(l.addLights(1200, false, 3.0));
    QVERIFY(l.addLights(1400, false, 3.0));
    QVERIFY(l.addLights(1600, false, 3.0) == false);
    QCOMPARE(l.lastSecond(1600), 3);
    QVERIFY(l.addLights(2001, false, 3.0));
    QCOMPARE(l.lastSecond(2001), 3);
    // saturated red never flashes more than 3 times per second
    l.clear();
    for (int i = 0; i < 3; i++)
        QVERIFY(l.addLights(1000 + 100 * i, true, 10.0));
    QVERIFY(l.addLights(1300, true, 10.0) == false);
    QVERIFY(l.addLights(1300, false, 10.0));
}

void MusicModeVisuals_Test::screensNeverFlashAlone()
{
    FlashLedger l;
    QVERIFY(l.addScreens(1000, 1000, false, 3.0, false) == false);
    QCOMPARE(l.lastSecond(1000), 0);
    QVERIFY(l.addLights(2000, false, 3.0));
    QVERIFY(l.addScreens(2010, 2010, false, 3.0, false));
    QVERIFY(l.addScreens(2200, 2200, false, 3.0, false) == false);
    // both together are one flash
    QCOMPARE(l.lastSecond(2200), 1);
    QCOMPARE(l.recent().first().sources, int(FlashLights | FlashScreens));
    QCOMPARE(l.refusedScreens(), 2);
}

void MusicModeVisuals_Test::announcedFlashIsShared()
{
    FlashLedger l;
    // the picture has to leave early, the lights follow with their planned hit
    QVERIFY(l.addScreens(1100, 1000, false, 3.0, true));
    QCOMPARE(l.lastSecond(1000), 1);
    QVERIFY(l.addLights(1120, false, 3.0));
    QCOMPARE(l.lastSecond(1120), 1);
    QCOMPARE(l.recent().first().sources, int(FlashLights | FlashScreens));
    // no place left: nothing may be announced
    QVERIFY(l.addLights(1300, false, 3.0));
    QVERIFY(l.addLights(1500, false, 3.0));
    QVERIFY(l.addScreens(1700, 1600, false, 3.0, true) == false);
    // too far ahead is a guess
    l.clear();
    QVERIFY(l.addScreens(3000, 1000, false, 3.0, true) == false);
}

void MusicModeVisuals_Test::screensTakeABreak()
{
    FlashLedger l;
    qint64 last = 0, paused = 0;
    for (qint64 t = 0; t < 20000; t += 400)
    {
        QVERIFY(l.addLights(t, false, 3.0));
        if (l.addScreens(t, t, false, 3.0, false))
        {
            paused = qMax(paused, t - last);
            last = t;
        }
        // never more than five seconds without a break
        if (t > 4900 && t < 9000)
            QVERIFY2(last <= 5000, qPrintable(QString::number(last)));
    }
    QVERIFY2(paused >= 4800, qPrintable(QString::number(paused)));
    QVERIFY(last > 9000);
}

void MusicModeVisuals_Test::ledgerNeverExceedsTheLimit_data()
{
    QTest::addColumn<double>("cap");
    QTest::newRow("no flashes") << 0.0;
    QTest::newRow("one") << 1.0;
    QTest::newRow("three") << 3.0;
    QTest::newRow("expert") << 10.0;
}

void MusicModeVisuals_Test::ledgerNeverExceedsTheLimit()
{
    QFETCH(double, cap);
    std::mt19937 random(7);
    FlashLedger l;
    QHash<qint64, Flash> all;
    int shared = 0;
    for (qint64 now = 0; now < 120000; now += 33)
    {
        if (random() % 4 == 0)
            l.addLights(now, random() % 3 == 0, cap);
        if (random() % 4 == 0)
            l.addScreens(now + qint64(random() % 200), now, random() % 3 == 0, cap, random() % 2 == 0);
        for (const Flash &f : l.recent())
            all.insert(f.ms, f);
    }
    QList<Flash> flashes = all.values();
    std::sort(flashes.begin(), flashes.end(), [](const Flash &a, const Flash &b) { return a.ms < b.ms; });
    for (const Flash &f : flashes)
        shared += f.sources == (FlashLights | FlashScreens) ? 1 : 0;
    QVERIFY2(busiest(flashes) <= int(cap), qPrintable(QString::number(busiest(flashes))));
    QCOMPARE(flashes.isEmpty(), cap < 1.0);
    QCOMPARE(shared > 0, cap >= 1.0);
}

/*****************************************************************************
 * Clock and settings
 *****************************************************************************/

void MusicModeVisuals_Test::clockNeverRunsBack()
{
    VisualClock clock;
    std::mt19937 random(3);
    double last = -1.0, worst = 0.0;
    double nextSync = 0.0;
    for (double ms = 0.0; ms < 20000.0; ms += 1000.0 / 60.0)
    {
        const double real = ms / 1000.0 * 128.0 / 60.0;
        if (ms >= nextSync)
        {
            // the player reports with a little noise, like over a network
            clock.sync(real + (int(random() % 100) - 50) / 2000.0, 128.0, true, false, qint64(ms));
            nextSync = ms + 33.0;
        }
        const double beat = clock.beatAt(ms);
        QVERIFY(beat >= last);
        last = beat;
        worst = qMax(worst, qAbs(beat - real));
    }
    QVERIFY2(worst < 0.06, qPrintable(QString::number(worst)));
}

void MusicModeVisuals_Test::clockJumps()
{
    VisualClock clock;
    QVERIFY(clock.sync(100.0, 120.0, true, false, 1000));
    QVERIFY(clock.sync(100.07, 120.0, true, false, 1033) == false);
    // a hot cue back to the start is a cut, not a slow way back
    QVERIFY(clock.sync(8.0, 120.0, true, false, 1066));
    QCOMPARE(clock.beatAt(1066), 8.0);
    QVERIFY(qAbs(clock.beatAt(1566) - 9.0) < 1e-6);
    clock.sync(9.0, 120.0, false, false, 1566);
    QVERIFY(qAbs(clock.beatAt(5000) - 9.0) < 1e-6);
}

void MusicModeVisuals_Test::settingsByName()
{
    VisualSettings s;
    QVERIFY(s.set("scene_prepare_ahead", 4));
    QCOMPARE(s.scenePrepareBars, 4.0);
    QVERIFY(s.set("pattern_area_moving_max", 0.9));
    QCOMPARE(s.patternAreaMoving, 0.25);    // a safety limit can only get stricter
    QVERIFY(s.set("apl_caps", QJsonArray{ 0.01, 0.02, 0.03, 0.04, 0.05, 0.06 }));
    QCOMPARE(s.aplCaps[5], 0.06);
    QVERIFY(s.set("stopped_look", "idle card"));
    QVERIFY(s.stoppedIdleCard);
    QVERIFY(s.set("no_such_thing", 1) == false);
    QVERIFY(s.set("apl_caps", 1) == false);
    for (int i = 0; i < SceneFamilyCount; i++)
        QCOMPARE(sceneFamilyFromName(sceneFamilyName(i)), i);
}

void MusicModeVisuals_Test::streamRoundTrip()
{
    QTemporaryDir dir;
    const QString path = dir.filePath("song.jsonl");
    const MessageStream stream = songStream(madeUpTrack(), songAnalysis(), kBpm, 0.0, 2.0);
    QVERIFY(stream.save(path));
    MessageStream loaded;
    QString error;
    QVERIFY2(loaded.load(path, &error), qPrintable(error));
    QCOMPARE(loaded.count(), stream.count());
    QCOMPARE(loaded.endMs(), stream.endMs());
    SourceRegistry registry;
    QCOMPARE(loaded.feed(registry, loaded.endMs()), 0);
    QVERIFY(loaded.atEnd());
    QVERIFY(registry.hasAnalysis("sha1:made-up"));
    QCOMPARE(registry.sources().first().kind, QString("dj"));

    QFile file(path);
    QVERIFY(file.open(QIODevice::Append));
    file.write("{\"type\":\"deck.state\",\"atMs\":1}\n");
    file.close();
    QVERIFY(loaded.load(path, &error) == false);
    QVERIFY(error.contains("back in time"));
}

/*****************************************************************************
 * Safety (20)
 *****************************************************************************/

static LightGrid grid(double level, double area = 1.0, double red = 0.0)
{
    LightGrid g;
    for (int i = 0; i < 576; i++)
    {
        const bool lit = i < 576 * area;
        g.luma << float(lit ? level : 0.0);
        g.red << float(lit ? red : 0.0);
    }
    return g;
}

/** Fast rises of at least 10 % on a quarter of the picture, counted the way a flash test does. */
static int countFlashes(const QList<LightGrid> &shown, double frameMs)
{
    int flashes = 0, last = -1000;
    const int window = int(300.0 / frameMs);
    for (int f = 1; f < shown.size(); f++)
    {
        int cells = 0;
        for (int i = 0; i < shown.at(f).luma.size(); i++)
        {
            float low = 1.0f;
            for (int p = qMax(0, f - window); p < f; p++)
                low = qMin(low, shown.at(p).luma.at(i));
            cells += shown.at(f).luma.at(i) - low >= 0.1f ? 1 : 0;
        }
        if (cells >= shown.at(f).luma.size() / 4 && f - last > window)
        {
            flashes++;
            last = f;
        }
    }
    return flashes;
}

void MusicModeVisuals_Test::limiterKeepsTheAverage()
{
    VisualLimiter limiter;
    const VisualSettings settings;
    double ms = 0.0;
    LimiterResult r;
    // a white picture in a calm part
    for (int i = 0; i < 300; i++, ms += 16.7)
    {
        r = limiter.update(grid(1.0), ms, 0.08, 0.12, false, false, settings);
        QVERIFY(r.apl <= 0.08 + 1e-4);
    }
    QVERIFY(r.apl > 0.07);
    // the limit drops while the picture is bright: at once, not later
    limiter.reset();
    for (int i = 0; i < 300; i++, ms += 16.7)
        r = limiter.update(grid(0.5), ms, 0.5, 0.7, false, false, settings);
    QVERIFY(r.apl > 0.45);
    r = limiter.update(grid(0.5), ms + 16.7, 0.03, 0.05, false, false, settings);
    QVERIFY2(r.apl <= 0.03 + 1e-4, qPrintable(QString::number(r.apl)));
    // a picture nobody could measure is not shown
    QCOMPARE(limiter.update(LightGrid(), ms, 0.5, 0.7, false, false, settings).gain, 0.0);
}

void MusicModeVisuals_Test::limiterStopsFlashes_data()
{
    QTest::addColumn<double>("area");
    QTest::addColumn<double>("red");
    QTest::addColumn<double>("hz");
    QTest::addColumn<bool>("allowed");      // small areas may sparkle
    QTest::newRow("whole picture") << 1.0 << 0.0 << 4.0 << false;
    QTest::newRow("a third, fast") << 0.34 << 0.0 << 10.0 << false;
    QTest::newRow("single jumps") << 1.0 << 0.0 << 0.4 << false;
    QTest::newRow("small sparkles") << 0.2 << 0.0 << 8.0 << true;
    QTest::newRow("red") << 0.5 << 0.4 << 4.0 << false;
}

void MusicModeVisuals_Test::limiterStopsFlashes()
{
    QFETCH(double, area);
    QFETCH(double, red);
    QFETCH(double, hz);
    QFETCH(bool, allowed);
    const VisualSettings settings;
    for (double frameMs : { 1000.0 / 60.0, 1000.0 / 144.0 })
    {
        VisualLimiter limiter;
        QList<LightGrid> shown;
        double most = 0.0, mostRed = 0.0;
        for (double ms = 0.0; ms < 6000.0; ms += frameMs)
        {
            const bool on = std::fmod(ms / 1000.0 * hz, 1.0) < 0.5;
            const LightGrid g = grid(on ? 0.5 : 0.0, area, on ? red : 0.0);
            const LimiterResult r = limiter.update(g, ms, 0.6, 0.7, false, false, settings);
            shown << limiter.shown();
            most = qMax(most, double(limiter.shown().luma.first()));
            mostRed = qMax(mostRed, double(limiter.shown().red.first()));
            for (float k : r.local)
                QVERIFY(k >= 0.0f && k <= 1.0f);
        }
        const int flashes = countFlashes(shown, frameMs);
        if (allowed)
            QVERIFY(most > 0.49);
        else
            QVERIFY2(flashes == 0, qPrintable(QString("%1 flashes").arg(flashes)));
        QVERIFY(most > 0.05);       // still a picture, not a black hole
        if (red > 0.0)
            QVERIFY(mostRed < 0.3);
    }
}

void MusicModeVisuals_Test::limiterLetsGrantedHitsThrough()
{
    VisualLimiter limiter;
    const VisualSettings settings;
    double ms = 0.0;
    for (int i = 0; i < 60; i++, ms += 16.7)
        limiter.update(grid(0.0), ms, 0.35, 0.55, false, false, settings);
    LimiterResult r = limiter.update(grid(0.5), ms, 0.35, 0.55, true, true, settings);
    QVERIFY2(r.apl > 0.49, qPrintable(QString::number(r.apl)));
    // dark again, and a second jump without a place in the list
    for (int i = 0; i < 6; i++)
        limiter.update(grid(0.0), ms += 16.7, 0.35, 0.55, false, true, settings);
    r = limiter.update(grid(0.5), ms += 16.7, 0.35, 0.55, false, true, settings);
    QVERIFY(r.slowed);
    QVERIFY2(r.apl < 0.11, qPrintable(QString::number(r.apl)));
}

void MusicModeVisuals_Test::patternsGetWeaker()
{
    const VisualSettings s;
    QVERIFY(guardPattern(PatternInfo(0.2, 1.0, true), s).active() == false);
    QVERIFY(guardPattern(PatternInfo(0.4, 1.0, false), s).active() == false);
    // a little too much: less contrast is enough
    PatternGuard g = guardPattern(PatternInfo(0.4, 1.0, true), s);
    QVERIFY(g.contrast < 0.7 && g.contrast >= 0.5);
    QCOMPARE(g.irregular, 0.0);
    QCOMPARE(g.area, 1.0);
    // a full screen of moving stripes needs all three
    g = guardPattern(PatternInfo(1.0, 1.0, true), s);
    QCOMPARE(g.contrast, 0.5);
    QCOMPARE(g.irregular, 1.0);
    QVERIFY(g.area < 1.0);
    for (double area = 0.0; area <= 1.0; area += 0.05)
    {
        for (double contrast = 0.0; contrast <= 1.0; contrast += 0.1)
        {
            for (bool moving : { false, true })
            {
                g = guardPattern(PatternInfo(area, contrast, moving), s);
                const double load = area * g.area * contrast * g.contrast * (1.0 - 0.4 * g.irregular);
                QVERIFY(load <= (moving ? 0.25 : 0.40) + 1e-6);
            }
        }
    }
}

void MusicModeVisuals_Test::cameraIsComfortable_data()
{
    QTest::addColumn<bool>("strict");
    QTest::newRow("home and event") << true;
    QTest::newRow("club and stage") << false;
}

void MusicModeVisuals_Test::cameraIsComfortable()
{
    QFETCH(bool, strict);
    const VisualSettings s;
    ComfortCamera camera;
    const double dt = 1.0 / 60.0, beatSec = 60.0 / 128.0, barSec = 4.0 * beatSec;
    double lastRoll = 0.0, lastSpeed = 0.0, turnSince = 0.0, tiltSince = 0.0, shakeStart = -100.0, longestTurn = 0.0, longestTilt = 0.0;
    int direction = 0, shakes = 0;
    bool shaking = false;
    CameraWish wish;
    for (int i = 0; i < 60 * 120; i++)
    {
        const double t = i * dt;
        // the worst director: spins, tilts and shakes all the time
        wish.yawRate = 300.0;
        wish.roll = 80.0;
        wish.speed = int(t) % 4 < 2 ? 4.0 : 0.0;
        wish.shake = 1.0;
        camera.step(dt, wish, t / beatSec, beatSec, 4, strict, s);
        QVERIFY(qAbs(camera.yawRate()) <= (strict ? 20.0 : 40.0) + 1e-6);
        QVERIFY(qAbs(camera.roll() - lastRoll) <= (strict ? 5.0 : 10.0) * dt + 1e-6);
        QVERIFY(qAbs(camera.roll()) <= 15.0 + 1e-6);
        QVERIFY(qAbs(camera.shake()) <= (strict ? 0.01 : 0.02) + 1e-9);
        // a new speed takes a beat, or half of one
        QVERIFY(qAbs(camera.speed() - lastSpeed) <= 1.6 * 4.0 * dt / (beatSec * (strict ? 1.0 : 0.5)));
        const int now = camera.yawRate() > 0.5 ? 1 : (camera.yawRate() < -0.5 ? -1 : 0);
        if (now != direction)
        {
            direction = now;
            turnSince = t;
        }
        longestTurn = qMax(longestTurn, direction != 0 ? (t - turnSince) / barSec : 0.0);
        if (qAbs(camera.roll()) < 0.02)
            tiltSince = t;
        longestTilt = qMax(longestTilt, (t - tiltSince) / barSec);
        const bool shake = camera.shake() != 0.0;
        if (shake && t - shakeStart > 1.0)
        {
            QVERIFY(shakes == 0 || t - shakeStart > 4.0 * barSec - 0.1);
            shakeStart = t;
            shakes++;
        }
        if (shake)
            QVERIFY(t - shakeStart <= 0.5 * beatSec + dt);
        shaking = shaking || shake;
        lastRoll = camera.roll();
        lastSpeed = camera.speed();
    }
    QVERIFY2(longestTurn <= (strict ? 4.0 : 8.0) + 0.05, qPrintable(QString::number(longestTurn)));
    QVERIFY(longestTurn > 2.0);
    QVERIFY2(longestTilt <= 2.1, qPrintable(QString::number(longestTilt)));
    QVERIFY(shaking && camera.travel() > 10.0);
}

void MusicModeVisuals_Test::qualitySteps()
{
    const VisualSettings s;
    QualityControl q;
    double bars = 0.0;
    auto run = [&](double seconds, double ms, bool phrases = true)
    {
        for (int i = 0; i < seconds * 60; i++)
        {
            const double before = bars;
            bars += 1.0 / 60.0 / 1.875;
            q.update(ms, 16.7, bars, phrases && int(bars / 8) != int(before / 8), s);
        }
        return q.level();
    };
    QCOMPARE(run(30, 6.0), int(QualityControl::High));
    // little headroom: wait for the phrase
    QCOMPARE(run(3, 14.5, false), int(QualityControl::High));
    QCOMPARE(run(16, 14.5), int(QualityControl::Medium));
    // pictures would get lost: now
    q.reset();
    QCOMPARE(run(1, 20.0, false), int(QualityControl::Low));
    // up again only after eight good bars, one level at a time
    QCOMPARE(run(10, 5.0), int(QualityControl::Low));
    QVERIFY(run(30, 5.0) > int(QualityControl::Low));
    QCOMPARE(run(60, 5.0), int(QualityControl::High));
}

/*****************************************************************************
 * The Visual Director
 *****************************************************************************/

/** The screens may not change a single value of the lights. */
void MusicModeVisuals_Test::lightsStayTheSame()
{
    const MessageStream stream = songStream(madeUpTrack(), songAnalysis(), kBpm, 0.0, kEnd - 1.0);
    QList<DmxFrame> alone;
    {
        MusicModeEngine engine;
        setupRig(engine);
        play(m_doc, engine, NULL, stream, 0.0, true, [&](const Frame &f) { alone << f.dmx; });
    }
    m_doc->clearContents();
    MusicModeEngine engine;
    setupRig(engine);
    VisualDirector director;
    VisualSettings settings;
    settings.screenLatencyMs = 60;
    director.setSettings(settings);
    int i = 0, shared = 0;
    play(m_doc, engine, &director, stream, 0.0, true, [&](const Frame &f)
    {
        QVERIFY(i < alone.size());
        QVERIFY2(f.dmx == alone.at(i++), qPrintable(QString("%1 s").arg(f.pos)));
        for (const Flash &flash : f.v.flashes)
            shared += flash.sources == (FlashLights | FlashScreens) ? 1 : 0;
    });
    QVERIFY(shared > 0);
}

/** V1: dark together with the lights, then the hit on the downbeat. */
void MusicModeVisuals_Test::dropWithAnalysis()
{
    MusicModeEngine engine;
    setupRig(engine);
    VisualDirector director;
    VisualSettings settings;
    settings.screenLatencyMs = 50;
    director.setSettings(settings);
    QList<VisualAccent> hits;
    QList<qint64> sent;
    int dark = 0, prepared = 0;
    QMap<qint64, Flash> flashes;    // the last state counts: the lights join later
    play(m_doc, engine, &director, songStream(madeUpTrack(), songAnalysis(), kBpm, 0.0, kEnd - 1.0), 0.0, true,
         [&](const Frame &f)
    {
        // black exactly as long as the lights have their dark moment
        const bool suck = f.v.plan.look == LookPredropSuck || f.v.plan.look == LookCutBlack;
        QCOMPARE(f.p.output == OutBlack, suck);
        dark += suck ? 1 : 0;
        if (f.pos > kDrop1 - 3.5 && f.pos < kDrop1 - 0.1)
        {
            // the world of the drop is ready before it is needed
            QVERIFY2(f.p.hasNext, qPrintable(QString::number(f.pos)));
            prepared++;
        }
        for (const VisualAccent &a : f.p.accents)
        {
            if (a.name == "DROP_HIT")
            {
                hits << a;
                sent << f.v.nowMs();
            }
            else
                QVERIFY2(a.flash == false || a.hook == HookHit || a.name == "FLASH", qPrintable(a.name));
        }
        for (const Flash &flash : f.v.flashes)
            flashes.insert(flash.ms, flash);
    });
    QCOMPARE(hits.size(), 2);
    QVERIFY(dark > 5);
    QVERIFY(prepared > 50);
    const double drops[2] = { kDrop1, kDrop2 };
    for (int i = 0; i < 2; i++)
    {
        // on the downbeat, and early enough for the slowest screen
        QVERIFY2(qAbs((hits.at(i).ms - kStart) / 1000.0 - drops[i]) < 0.017, qPrintable(QString::number(hits.at(i).ms)));
        QVERIFY(hits.at(i).ms - sent.at(i) >= settings.screenLatencyMs);
        QVERIFY(hits.at(i).opens && hits.at(i).flash);
    }
    QVERIFY(busiest(flashes.values()) <= 3);
}

/** V2: without an analysis nothing goes dark ahead of time. */
void MusicModeVisuals_Test::dropWithoutAnalysis()
{
    MusicModeEngine engine;
    setupRig(engine);
    VisualDirector director;
    int frames = 0;
    play(m_doc, engine, &director, songStream(madeUpTrack(), QJsonObject(), kBpm, 0.0, 60.0), 0.0, true, [&](const Frame &f)
    {
        if (f.v.plan.look != LookCutBlack && f.v.plan.look != LookStopped)
            QVERIFY2(f.p.output != OutBlack, qPrintable(QString("%1 %2").arg(f.pos).arg(f.v.plan.lookLabel)));
        QVERIFY(f.p.hasNext == false);
        if (f.p.sceneChanged && frames > 10)
            QVERIFY2(f.v.state.isBeat || f.p.transition != TransitionCut, qPrintable(QString::number(f.pos)));
        frames++;
    });
    QVERIFY(frames > 1000);
}

/** Switches of the operator, the live switch and the transport (V18, V19, 22). */
void MusicModeVisuals_Test::outputFollowsTheShow()
{
    MusicModeEngine engine;
    setupRig(engine);
    VisualDirector director;
    SourceRegistry registry;
    qint64 now = 0;
    double pos = kDrop1 + 4 * kBar;
    registry.ingest(songAnalysis(), "dj", now);
    auto run = [&](double seconds, bool playing = true, bool live = true) -> VisualPlan
    {
        for (double t = 0; t < seconds; t += 0.033)
        {
            now += 33;
            pos += playing ? 0.033 : 0.0;
            registry.ingest(deckState("sha1:made-up", pos, kBpm, playing), "dj", now);
            engine.render(m_doc, registry, now, registry.takeEvents(), registry.takeControls(), LiveFeatures());
            director.update(engine.snapshot(live), engine.flashLedger());
        }
        return director.plan();
    };
    QCOMPARE(run(2.0).output, int(OutShow));
    const SceneCard world = director.plan().scene;

    engine.control("blackout", true);
    VisualPlan p = run(0.03);
    QCOMPARE(p.output, int(OutBlack));
    QCOMPARE(p.fadeSec, 0.0);
    engine.control("house_lights", true);
    p = run(0.1);
    QCOMPARE(p.output, int(OutIdle));       // the way out of the room comes first
    QVERIFY(p.aplCap <= 0.03);
    engine.control("house_lights", false);
    engine.control("blackout", false);
    p = run(0.1);
    QCOMPARE(p.output, int(OutShow));
    QVERIFY(p.scene.sameWorld(world));

    // blackout for the lights only
    VisualSettings settings;
    settings.followLightBlackout = false;
    director.setSettings(settings);
    run(2.0, false);
    engine.control("blackout", true);
    QCOMPARE(run(1.0).output, int(OutShow));
    engine.control("blackout", false);

    p = run(0.1, true, false);
    QCOMPARE(p.output, int(OutBlack));
    QVERIFY(p.fadeSec > 0.0 && p.fadeSec <= 1.0);
    QCOMPARE(run(0.1).output, int(OutShow));

    // paused: calm, but not frozen and not gone
    p = run(1.0, false);
    QCOMPARE(engine.plan().look, int(LookPaused));
    QCOMPARE(p.output, int(OutShow));
    QCOMPARE(p.timeScale, 0.0);
    QVERIFY(p.aplCap <= 0.08 + 1e-9);
    QVERIFY(run(1.0).timeScale > 0.9);

    engine.control("punt", true);
    QCOMPARE(run(0.1).output, int(OutPunt));
    engine.control("punt", false);

    // no widget with a planned show
    VisualSnapshot nothing;
    nothing.show = false;
    nothing.output = true;
    nothing.state.nowMs = now + 33;
    QCOMPARE(director.update(nothing, engine.flashLedger()).output, int(OutIdle));
}

void MusicModeVisuals_Test::counterpoint()
{
    MusicModeEngine engine;
    setupRig(engine);
    VisualDirector director;
    QHash<QString, int> seen;
    int step = 0;
    play(m_doc, engine, &director, songStream(madeUpTrack(), songAnalysis(), kBpm, kDrop2, kDrop2 + 30.0), kDrop2, true,
         [&](const Frame &f)
    {
        const double t = f.pos - kDrop2;
        const char *held[] = { "strobe", "blinder", "dj_spot" };
        if (step < 3 && t > 6.0 + 7.0 * step)
            engine.control(held[step++], true);
        else if (step > 0 && t > 6.5 + 7.0 * (step - 1) && t < 6.6 + 7.0 * (step - 1))
            engine.control(held[step - 1], false);
        const bool rest = f.v.strobeHeld || f.v.blinderHeld || f.v.djSpot || f.v.plan.look == LookStrobeStorm;
        QCOMPARE(f.p.coupling == CoupleCounterpoint, rest);
        if (rest)
            QVERIFY(f.p.aplCap <= 0.08 + 1e-9);
        seen[couplingModeName(f.p.coupling)]++;
    });
    QVERIFY(seen.value("COUNTERPOINT") > 20);
    QVERIFY(seen.value("COMPLEMENT") > 100);
}

void MusicModeVisuals_Test::brightnessLimits()
{
    const double caps[6] = { 0.03, 0.08, 0.15, 0.25, 0.35, 0.50 }, peaks[6] = { 0.05, 0.12, 0.25, 0.40, 0.55, 0.70 };
    for (int venue : { VenueHome, VenueClub })
    {
        m_doc->clearContents();
        MusicModeEngine engine;
        setupRig(engine);
        DirectorSettings ds = engine.settings();
        ds.venue = venue;
        engine.setSettings(ds);
        engine.control("safe_mode", venue == VenueHome);
        VisualDirector director;
        const double factor = venue == VenueHome ? 0.7 * 0.7 : 1.0;
        double best = 0.0;
        play(m_doc, engine, &director, songStream(madeUpTrack(), songAnalysis(), kBpm, kBuild1, kBreak + 20.0), kBuild1, true,
             [&](const Frame &f)
        {
            const int band = f.v.plan.energyBand;
            QVERIFY(f.p.aplCap <= caps[band] * factor + 1e-9);
            QVERIFY(f.p.aplPeak <= peaks[band] * factor + 1e-9);
            QCOMPARE(f.p.strictComfort, venue == VenueHome);
            if (venue == VenueHome)
                for (const VisualAccent &a : f.p.accents)
                    QVERIFY(a.flash == false);      // safe mode: no flashes at all
            best = qMax(best, f.p.aplCap);
        });
        QVERIFY2(best > 0.2 * factor, qPrintable(QString::number(best)));
    }
}

void MusicModeVisuals_Test::settingsWaitForThePhrase()
{
    MusicModeEngine engine;
    setupRig(engine);
    VisualDirector director;
    bool changed = false;
    double since = -1.0;
    play(m_doc, engine, &director, songStream(madeUpTrack(), songAnalysis(), kBpm, kDrop1 + 1.0, kDrop1 + 20.0), kDrop1 + 1.0, true,
         [&](const Frame &f)
    {
        if (changed == false && f.pos > kDrop1 + 3.0)
        {
            VisualSettings s;
            s.master = 0.5;
            director.setSettings(s);
            changed = true;
        }
        if (since < 0.0 && f.p.level < 0.6)
        {
            since = f.pos;
            QVERIFY(f.v.state.isPhraseStart);
        }
    });
    QVERIFY2(since > kDrop1 + 3.0, qPrintable(QString::number(since)));
}

/** The same music brings the same world back, other peaks get another one. */
void MusicModeVisuals_Test::partsKeepTheirWorld()
{
    QJsonObject analysis = songAnalysis();
    auto span = [](double from, double to, const char *id)
    {
        return QJsonObject{ { "startSec", from }, { "endSec", to }, { "id", id }, { "variant", 0 }, { "similarity", 1.0 },
                            { "confidence", 0.9 } };
    };
    analysis.insert("patterns", QJsonObject{ { "overall", QJsonArray{
        span(kDrop1, kBreak, "A"), span(kDrop2, kDrop2 + 16 * kBar, "A") } } });
    MusicModeEngine engine;
    setupRig(engine);
    VisualDirector director;
    QMap<QString, SceneCard> worlds;
    int cuts = 0;
    play(m_doc, engine, &director, songStream(madeUpTrack(), analysis, kBpm, 0.0, kOutro - 1.0), 0.0, true, [&](const Frame &f)
    {
        const auto middle = [&f](double from, double to) { return f.pos > from + 2.0 && f.pos < to - 4.0; };
        // a build gathers in the world that is there; its second half has one of its own
        const bool rising = f.p.part == CPartBuildB;
        const char *part = middle(kDrop1, kBreak) ? "drop1" : (middle(kDrop2, kDrop2 + 16 * kBar) ? "drop2"
                         : (middle(kBreak, kBuild2) ? "break" : (rising && middle(kBuild1, kDrop1) ? "build1"
                         : (rising && middle(kBuild2, kDrop2) ? "build2" : ""))));
        cuts += f.p.sceneChanged ? 1 : 0;
        if (*part == 0 || f.v.plan.look == LookTechnoTunnel || f.v.plan.look == LookStrobeStorm)
            return;
        if (worlds.contains(part))
            QCOMPARE(worlds.value(part).family, f.p.scene.family);      // stays for the whole part
        else
            worlds.insert(part, f.p.scene);
    });
    QCOMPARE(worlds.size(), 5);
    QVERIFY(worlds.value("drop1").sameWorld(worlds.value("drop2")));
    QVERIFY(worlds.value("build1").sameWorld(worlds.value("build2")));
    QVERIFY(worlds.value("break").family != worlds.value("drop1").family);
    QVERIFY2(cuts >= 5 && cuts <= 24, qPrintable(QString::number(cuts)));
}

/** Every option of the catalog is there, with the numbers of its section 20. */
void MusicModeVisuals_Test::catalogIsComplete()
{
    const VisualCatalog &cat = VisualCatalog::instance();
    QVERIFY2(cat.unknown().isEmpty(), qPrintable(cat.unknown().join(", ")));
    const int expected[OptionCategoryCount][4] = { { 50, 26, 20, 4 }, { 15, 11, 4, 0 }, { 25, 15, 7, 3 }, { 40, 26, 13, 1 }, { 25, 15, 8, 2 },
                                                   { 10, 8, 2, 0 }, { 12, 9, 3, 0 }, { 17, 13, 4, 0 }, { 10, 7, 3, 0 }, { 33, 18, 14, 1 },
                                                   { 41, 35, 6, 0 } };
    int all = 0;
    for (int c = 0; c < OptionCategoryCount; c++)
    {
        int n[4] = { int(cat.options(c).size()), 0, 0, 0 };
        for (const VisualOption &o : cat.options(c))
        {
            n[o.priority]++;
            QVERIFY2(o.from <= o.to, qPrintable(o.id));
        }
        for (int i = 0; i < 4; i++)
            QVERIFY2(n[i] == expected[c][i], qPrintable(QString("category %1, column %2: %3 instead of %4").arg(c).arg(i).arg(n[i]).arg(expected[c][i])));
        all += n[0];
    }
    QCOMPARE(all, 278);
}

void MusicModeVisuals_Test::choicesFollowTheCatalog()
{
    const VisualCatalog &cat = VisualCatalog::instance();
    int fitting = 0;
    QSet<int> seen;
    for (int genre = 0; genre < GenreCount; genre++)
    {
        for (int part = 0; part < CatalogPartCount; part++)
        {
            for (int band = 0; band < 6; band++)
            {
                for (quint32 seed = 0; seed < 12; seed++)
                {
                    ChoiceContext c;
                    c.genre = genre;
                    c.part = part;
                    c.band = band;
                    c.seed = hashMix(seed, quint32(genre * 97 + part * 13 + band));
                    c.known = seed % 2 ? ~InfoMask(0) : infoBit(InfoNRG) | infoBit(InfoCLK) | infoBit(InfoPHR);
                    const int family = cat.choose(CatScene, c);
                    if (family < 0)
                        continue;
                    fitting++;
                    seen << family;
                    const VisualOption &o = cat.option(CatScene, family);
                    QVERIFY((o.needs & c.known) == o.needs);
                    QVERIFY(band >= o.from && band <= o.to && (o.parts & (1u << part)));
                    QVERIFY2(cat.avoided(genre, CatScene, family) == false, qPrintable(genreName(genre) + " " + o.id));
                    QCOMPARE(cat.choose(CatScene, c), family);      // the same song looks the same
                }
            }
        }
    }
    QVERIFY(fitting > 3000);
    // nothing in the catalog is out of reach
    for (int f = 0; f < SceneFamilyCount; f++)
        if (f != SceneSpectrum)         // only as an extra of the director
            QVERIFY2(seen.contains(f), qPrintable(sceneFamilyName(f)));

    ChoiceContext c;
    c.genre = GenreHouse;
    c.part = CPartGroove;
    c.band = 3;
    c.known = infoBit(InfoNRG);
    QVERIFY(cat.fits(CatScene, SceneWaveform, c) == false);         // needs the waveform
    c.known |= infoBit(InfoWAV);
    QVERIFY(cat.fits(CatScene, SceneWaveform, c));
    c.allowed = ~sceneBit(SceneWaveform);
    QVERIFY(cat.fits(CatScene, SceneWaveform, c) == false);         // the user took it out
    c.part = CPartDrop;
    c.band = 5;
    QVERIFY(cat.fits(CatTransition, TransitionShatter, c));
    c.safe = true;
    QVERIFY(cat.fits(CatEffect, FxInvert, c) == false);             // no flashes in safe mode
    c.genre = GenreBallad;
    c.safe = false;
    QVERIFY(cat.fits(CatTransition, TransitionShatter, c) == false);        // "DISSOLVE, INK_REVEAL only"
}

void MusicModeVisuals_Test::songsKeepTheRules_data()
{
    QTest::addColumn<QString>("genre");
    for (int g = 0; g < GenreCount; g++)
        QTest::newRow(qPrintable(genreName(g))) << genreName(g);
}

/** The whole song in every genre: each picture keeps the rules of the catalog. */
void MusicModeVisuals_Test::songsKeepTheRules()
{
    QFETCH(QString, genre);
    MusicModeEngine engine;
    setupRig(engine);
    engine.control("genre_override", genre);
    const int family = genreFromText(genre);
    VisualDirector director;
    const VisualCatalog &cat = VisualCatalog::instance();
    QSet<int> scenes, cameras, effects, transitions;
    int outside = 0, frames = 0;
    QJsonObject track = madeUpTrack();
    track.insert("id", "sha1:made-up");
    play(m_doc, engine, &director, songStream(track, songAnalysis(), kBpm, 0.0, kEnd - 1.0), 0.0, true, [&](const Frame &f)
    {
        if (f.p.output != OutShow)
            return;
        frames++;
        const VisualOption &scene = cat.option(CatScene, f.p.scene.family);
        scenes << f.p.scene.family;
        cameras << f.p.scene.camera;
        // a look may bring worlds of its own
        const bool own = f.p.look >= 0 && cat.recipe(f.p.look).scenes.contains(f.p.scene.family);
        QVERIFY2(own || cat.avoided(qMax(0, family), CatScene, scene.index) == false, qPrintable(genre + " " + scene.id));
        outside += f.p.energyBand < scene.from || f.p.energyBand > scene.to ? 1 : 0;
        int states = 0, bindings = 0;
        for (int e = 1; e < VisualEffectCount; e++)
        {
            if (f.p.effects.at(e) > 0.01 && e != FxStutter && e != FxTimeStretch)
            {
                states++;
                effects << e;
            }
        }
        QVERIFY2(states <= 2, qPrintable(QString::number(states)));
        for (int b = 0; b < MotionBindingCount; b++)
            bindings += f.p.scene.bindings & (1u << b) ? 1 : 0;
        QVERIFY(bindings <= 4);
        if (VisualCatalog::hasDepth(f.p.scene.family) == false)
            QVERIFY2(QList<int>({ CamStatic, CamDrift, CamZoom2D, CamBreathe, CamBeatStep, CamHandheld, CamFollow }).contains(f.p.scene.camera),
                     qPrintable(scene.id + " " + cameraModeName(f.p.scene.camera)));
        if (f.p.sceneChanged)
        {
            transitions << f.p.transition;
            if (family == GenreBallad || family == GenreAmbient)
                QVERIFY2(f.p.transition != TransitionShatter && f.p.transition != TransitionFlashCut && f.p.transition != TransitionGlitchCut,
                         qPrintable(visualTransitionName(f.p.transition)));
        }
    });
    QVERIFY(frames > 1000);
    // the energy may leave the range of a world until the next phrase begins
    QVERIFY2(outside < 0.2 * frames, qPrintable(QString("%1 of %2").arg(outside).arg(frames)));
    QVERIFY(scenes.size() >= 3 && cameras.size() >= 2);
    auto names = [](const QSet<int> &set, QString (*name)(int))
    {
        QStringList list;
        for (int i : set)
            list << name(i);
        list.sort();
        return list.join(' ');
    };
    qInfo().noquote() << genre << "|" << names(scenes, sceneFamilyName) << "|" << names(cameras, cameraModeName) << "|"
                      << names(effects, visualEffectName) << "|" << names(transitions, visualTransitionName) << "| outside" << outside << "of" << frames;
}

void MusicModeVisuals_Test::looksForTheMusic_data()
{
    QTest::addColumn<QString>("genre");
    QTest::addColumn<QJsonObject>("track");
    QTest::addColumn<QString>("look");
    QTest::newRow("bass drop") << "BASS" << QJsonObject() << "BASS_WOBBLE";
    QTest::newRow("hard drop") << "HARD" << QJsonObject() << "HARD_KICK_WALL";
    QTest::newRow("latin") << "LATIN_AFRO" << QJsonObject() << "LATIN_SWAY";
    QTest::newRow("ballad") << "BALLAD" << QJsonObject() << "SLOW_DANCE";
    QTest::newRow("warm up") << "HOUSE" << QJsonObject{ { "tags", QJsonArray{ "warm up" } } } << "WARMUP";
    QTest::newRow("peak time") << "EDM" << QJsonObject{ { "comment", "peak time weapon" } } << "PEAK_TIME";
    QTest::newRow("no look") << "EDM" << QJsonObject() << "";
}

void MusicModeVisuals_Test::looksForTheMusic()
{
    QFETCH(QString, genre);
    QFETCH(QJsonObject, track);
    QFETCH(QString, look);
    MusicModeEngine engine;
    setupRig(engine);
    engine.control("genre_override", genre);
    VisualDirector director;
    QJsonObject t = madeUpTrack();
    for (QJsonObject::const_iterator it = track.constBegin(); it != track.constEnd(); ++it)
        t.insert(it.key(), it.value());
    QMap<QString, int> looks;
    play(m_doc, engine, &director, songStream(t, songAnalysis(), kBpm, 0.0, kBreak), 0.0, true, [&](const Frame &f)
    {
        if (f.p.output == OutShow)
            looks[visualLookName(f.p.look)]++;
    });
    if (look.isEmpty())
        QVERIFY(looks.contains("WARMUP") == false && looks.contains("PEAK_TIME") == false && looks.contains("BASS_WOBBLE") == false);
    else
        QVERIFY2(looks.value(look) > 60, qPrintable(QStringList(looks.keys()).join(' ')));
}

/** The effects of the mixer have answers (catalog 15), and push the ones of the world aside. */
void MusicModeVisuals_Test::answersToTheMixer()
{
    const struct { const char *type; int effect; } cases[] = { { "echo", FxFeedback }, { "flanger", FxWaveWarp }, { "crush", FxPixelate },
                                                               { "noise", FxGrain }, { "lpf", FxDefocus }, { "hpf", FxThin }, { "pitch", FxColorCycle } };
    for (const auto &test : cases)
    {
        m_doc->clearContents();
        MusicModeEngine engine;
        setupRig(engine);
        VisualDirector director;
        MessageStream stream = songStream(madeUpTrack(), songAnalysis(), kBpm, kDrop1 + 2.0, kDrop1 + 3.0);
        for (int i = 0; i <= 40; i++)
        {
            QJsonObject deck = deckState("sha1:made-up", kDrop1 + 3.0 + i * 0.05, kBpm);
            if (i < 20)
                deck.insert("fx", QJsonArray{ QJsonObject{ { "type", test.type }, { "active", true }, { "amount", 0.9 }, { "beats", 1.0 } } });
            stream.append(deck, "dj", kStart + 1000 + i * 50);
        }
        double during = 0.0, after = 1.0;
        play(m_doc, engine, &director, stream, kDrop1 + 2.0, true, [&](const Frame &f)
        {
            const double t = f.pos - kDrop1 - 2.0;
            if (t > 1.5 && t < 1.9)
                during = qMax(during, f.p.effects.at(test.effect));
            if (t > 2.8)
                after = qMin(after, f.p.effects.at(test.effect));
        });
        QVERIFY2(during > 0.4, test.type);
        QVERIFY2(after < 0.95 * during, test.type);
    }
}

/** A filter that stays closed takes the show under water, an open one brings it back (15). */
void MusicModeVisuals_Test::longFilterGoesUnderWater()
{
    MusicModeEngine engine;
    setupRig(engine);
    VisualDirector director;
    const double from = kDrop2 + 2.0;
    MessageStream stream = songStream(madeUpTrack(), songAnalysis(), kBpm, from, from + 1.0);
    for (int i = 0; i <= 260; i++)
    {
        const double at = 1.0 + i * 0.05;
        QJsonObject deck = deckState("sha1:made-up", from + at, kBpm);
        if (at < 8.5)
            deck.insert("fx", QJsonArray{ QJsonObject{ { "type", "lpf" }, { "active", true }, { "amount", 0.9 } } });
        stream.append(deck, "dj", kStart + qint64(at * 1000.0));
    }
    bool shortOnes = false, dived = false, back = false;
    play(m_doc, engine, &director, stream, from, true, [&](const Frame &f)
    {
        const double t = f.pos - from;
        const bool under = f.p.scene.family == SceneUnderwater;
        shortOnes = shortOnes || (under && t < 4.0);
        dived = dived || (under && t > 7.0 && t < 8.4);
        back = back || (under == false && t > 12.0);
    });
    QVERIFY(shortOnes == false);
    QVERIFY(dived);
    QVERIFY(back);
}

void MusicModeVisuals_Test::rareMomentsStayRare_data()
{
    QTest::addColumn<QString>("genre");
    QTest::addColumn<QString>("venue");
    for (const char *genre : { "HARD", "EDM", "TRANCE", "DNB", "HIPHOP", "POP" })
        for (const char *venue : { "CLUB", "HOME" })
            QTest::newRow(qPrintable(QString("%1 %2").arg(genre, venue))) << genre << venue;
}

/** The budgets of the rare options (7, 8), and what a calm camera never does (20.4). */
void MusicModeVisuals_Test::rareMomentsStayRare()
{
    QFETCH(QString, genre);
    QFETCH(QString, venue);
    for (int song = 0; song < 4; song++)
    {
        m_doc->clearContents();
        MusicModeEngine engine;
        setupRig(engine);
        engine.control("genre_override", genre);
        engine.control("venue_profile", venue);
        VisualDirector director;
        QJsonObject track = madeUpTrack(), analysis = songAnalysis();
        const QString id = QString("sha1:made-up-%1").arg(song);
        track.insert("id", id);
        analysis.insert("trackId", id);
        int invert = 0, solarize = 0, zooms = 0, gaps = 0;
        bool zooming = false;
        play(m_doc, engine, &director, songStream(track, analysis, kBpm, 0.0, kEnd - 1.0), 0.0, true, [&](const Frame &f)
        {
            const bool strict = venue == "HOME";
            for (const VisualAccent &a : f.p.accents)
            {
                invert += a.effect == FxInvert ? 1 : 0;
                solarize += a.effect == FxSolarize ? 1 : 0;
                if (a.effect == FxInvert || a.effect == FxSolarize)
                    QVERIFY(a.flash);
                if (a.hook == HookGap)
                {
                    gaps++;
                    QVERIFY(a.beats <= 0.25 && f.v.state.barsToBoundary * f.v.state.beatsPerBar <= 0.31);
                }
            }
            const bool now = f.p.scene.camera == CamDollyZoom;
            zooms += now && zooming == false ? 1 : 0;
            zooming = now;
            if (now)
                QVERIFY(f.p.buildProgress >= 0.0);
            if (strict)
            {
                QVERIFY(f.p.cameraMove != CamWhipPan && f.p.scene.camera != CamRoll);
                QVERIFY(f.p.sceneChanged == false || (f.p.transition != TransitionSpin && f.p.transition != TransitionWhip));
            }
            // white only at midnight or in the last song
            QVERIFY(f.p.sceneChanged == false || f.p.transition != TransitionFadeWhite);
            QVERIFY(f.p.scene.family != SceneLogo && f.p.scene.treatment != TreatArtwork);
        });
        if (QTest::currentTestFailed())
            return;
        QVERIFY2(invert <= 1 && solarize <= 1 && zooms <= 1, qPrintable(QString("%1 %2 %3").arg(invert).arg(solarize).arg(zooms)));
        QVERIFY(gaps <= 4);
    }
}

/** A logo only shows when there is one, and only where a song begins or ends. The cover only colours what goes with it. */
void MusicModeVisuals_Test::logoAndCoverNeedAPlace()
{
    VisualDirector none;
    none.applyControl("scene_lock", "LOGO_SCENE");
    QCOMPARE(none.sceneLock(), -1);
    int logos = 0, covers = 0;
    for (int song = 0; song < 10; song++)
    {
        m_doc->clearContents();
        MusicModeEngine engine;
        setupRig(engine);
        VisualDirector director;
        VisualSettings settings;
        settings.logo = settings.cover = true;
        settings.coverHue = 36.0 * song;
        settings.coverSat = 0.8;
        director.setSettings(settings);
        QJsonObject track = madeUpTrack(), analysis = songAnalysis();
        const QString id = QString("sha1:logo-%1").arg(song);
        track.insert("id", id);
        analysis.insert("trackId", id);
        bool logo = false, cover = false;
        play(m_doc, engine, &director, songStream(track, analysis, kBpm, 0.0, kDrop1 + 4.0), 0.0, true, [&](const Frame &f)
        {
            if (f.p.scene.family == SceneLogo)
            {
                logo = true;
                QVERIFY2(f.p.part == CPartIntro || f.p.part == CPartOutro || f.p.part == CPartSilence || f.p.part == CPartBuildA, qPrintable(QString::number(f.p.part)));
            }
            cover = cover || f.p.scene.treatment == TreatArtwork;
        });
        if (QTest::currentTestFailed())
            return;
        logos += logo ? 1 : 0;
        covers += cover ? 1 : 0;
    }
    QVERIFY2(logos >= 1 && logos <= 8, qPrintable(QString::number(logos)));
    QVERIFY2(covers >= 1 && covers <= 8, qPrintable(QString::number(covers)));
}

/** Controls for the screens alone (19.1). */
void MusicModeVisuals_Test::operatorControls()
{
    MusicModeEngine engine;
    setupRig(engine);
    VisualDirector director;
    int step = 0;
    bool black = false, locked = false, held = false;
    const double from = kDrop2 + 4.0;
    play(m_doc, engine, &director, songStream(madeUpTrack(), songAnalysis(), kBpm, from, from + 24.0), from, true, [&](const Frame &f)
    {
        const double t = f.pos - from;
        auto at = [&](int n, double when, const char *action, const QJsonValue &value)
        {
            if (step == n && t > when)
            {
                QVERIFY(director.applyControl(action, value));
                step++;
            }
        };
        // checked before the next change: the picture has had its frame
        if (step == 1)
        {
            QCOMPARE(f.p.output, int(OutBlack));
            QCOMPARE(f.v.plan.blackout, false);         // the lamps go on
            black = true;
        }
        if (step == 2 && f.v.plan.look != LookCutBlack)
            QCOMPARE(f.p.output, int(OutShow));
        if (step == 3 && t > 6.2)
        {
            QCOMPARE(f.p.scene.family, int(SceneFractal));
            if (f.p.hasNext)
                QCOMPARE(f.p.next.family, int(SceneFractal));
            locked = true;
        }
        if (step == 5)
            QCOMPARE(f.p.scene.family, int(SceneFractal));      // an unknown world changes nothing
        if (step == 6 && t > 12.1)
        {
            QCOMPARE(f.p.scene.camera, int(CamStatic));
            held = true;
        }
        if (step == 7 && t > 14.2)
        {
            QVERIFY(f.p.scene.family != int(SceneFractal));
            QVERIFY(f.p.scene.camera != int(CamStatic));
        }
        if (step == 8)
            QVERIFY(qAbs(f.p.level - 0.25) < 1e-6);
        if (step == 9)
        {
            QVERIFY(f.p.safeMode && f.v.plan.safeMode == false);
            QVERIFY(qAbs(f.p.aplPeak - f.p.aplCap) < 1e-9);
        }
        at(0, 2.0, "screens_blackout", true);
        at(1, 4.0, "screens_blackout", false);
        at(2, 6.0, "scene_lock", "FRACTAL");
        at(3, 8.0, "next_variation", "big");
        at(4, 10.0, "scene_lock", "NO_SUCH_WORLD");
        at(5, 12.0, "camera_hold", true);
        at(6, 14.0, "auto", true);
        at(7, 16.0, "visual_master", 0.25);
        at(8, 18.0, "visual_safe_mode", true);
    });
    QCOMPARE(step, 9);
    QVERIFY(black && locked && held);
    QVERIFY(director.applyControl("grand_master", 1.0) == false);
    director.dropAdjustments();
    QCOMPARE(director.master(), 1.0);
}

void MusicModeVisuals_Test::variationsFollowTheSlider()
{
    int variations[2] = { 0, 0 };
    for (int wild : { 0, 1 })
    {
        m_doc->clearContents();
        MusicModeEngine engine;
        setupRig(engine);
        engine.control("pattern_variance", double(wild));
        VisualDirector director;
        play(m_doc, engine, &director, songStream(madeUpTrack(), songAnalysis(), kBpm, kDrop2 + 1.0, kOutro - 1.0), kDrop2 + 1.0, true,
             [&](const Frame &f)
        {
            if (f.p.sceneChanged && f.p.transition == TransitionMorph)
            {
                variations[wild]++;
                QVERIFY(f.v.state.isDownbeat);
            }
        });
    }
    QVERIFY2(variations[1] >= 3 && variations[1] > variations[0], qPrintable(QString("%1 %2").arg(variations[0]).arg(variations[1])));
}

/** V17: the same recording gives the same decisions, also after saving it. */
void MusicModeVisuals_Test::sameStreamSamePlan()
{
    QTemporaryDir dir;
    MessageStream stream = songStream(madeUpTrack(), songAnalysis(), kBpm, 0.0, kBreak + 5.0);
    QByteArray runs[2];
    for (QByteArray &run : runs)
    {
        MusicModeEngine engine;
        setupRig(engine);
        VisualDirector director;
        play(m_doc, engine, &director, stream, 0.0, true,
             [&](const Frame &f) { run += QJsonDocument(f.p.toJson()).toJson(QJsonDocument::Compact) + '\n'; });
        QVERIFY(stream.save(dir.filePath("s.jsonl")));
        MessageStream loaded;
        QVERIFY(loaded.load(dir.filePath("s.jsonl")));
        stream = loaded;
        m_doc->clearContents();
    }
    QVERIFY(runs[0].size() > 100000);
    QCOMPARE(runs[0], runs[1]);
}

/*****************************************************************************
 * Real songs (24.2). Their recordings stay on the PC of the user: the stream
 * is built from the packages in MUSICMODE_REFERENCE, without it they are skipped.
 *****************************************************************************/

void MusicModeVisuals_Test::referenceSongs_data()
{
    QTest::addColumn<QString>("file");
    QTest::addColumn<QString>("genre");
    QTest::addColumn<bool>("peaks");        // has to have builds and drops
    // stand-ins until "Love Story" and the Hardtekk remix of "L'Amour Toujours" are analysed
    QTest::newRow("Love Story (stand-in)") << "Whitney Houston - I Wanna Dance with Somebody" << "" << false;
    QTest::newRow("L'Amour Toujours Hardtekk (stand-in)") << "Gigi D'Agostino - L'amour Toujours" << "HARD" << true;
    QTest::newRow("Singularity") << "Stephan Bodzin - Singularity" << "" << true;
    QTest::newRow("Losing It") << "FISHER - Losing It" << "" << true;
    QTest::newRow("Bohemian Rhapsody") << "Queen - Bohemian Rhapsody" << "" << false;
}

void MusicModeVisuals_Test::referenceSongs()
{
    QFETCH(QString, file);
    QFETCH(QString, genre);
    QFETCH(bool, peaks);
    const QString root = qEnvironmentVariable("MUSICMODE_REFERENCE");
    if (root.isEmpty())
        QSKIP("set MUSICMODE_REFERENCE to a folder with Stem Mixer packages");
    QString path;
    QDirIterator it(root, { file + "*.smpkg" }, QDir::Files, QDirIterator::Subdirectories);
    if (it.hasNext())
        path = it.next();
    if (path.isEmpty())
        QSKIP(qPrintable("no package of " + file));

    const SongPackage pkg = SongPackage::load(path);
    QVERIFY2(pkg.valid, qPrintable(pkg.error));
    ZipArchive zip;
    QVERIFY(zip.open(path));
    const QJsonObject show = QJsonDocument::fromJson(zip.read("lightshow.json")).object();
    QJsonObject analysis = show.value("analysis").toObject(), track = show.value("track").toObject();
    QVERIFY(analysis.isEmpty() == false);
    analysis.insert("type", "track.analysis");
    analysis.insert("trackId", track.value("id"));
    const MessageStream stream = songStream(track, analysis, pkg.analysis.grid.bpm, 0.0, pkg.durationSec - 0.5);

    MusicModeEngine engine;
    setupRig(engine);
    if (genre.isEmpty() == false)
        engine.control("genre_override", genre);
    VisualDirector director;
    VisualSettings settings;
    settings.screenLatencyMs = 40;
    director.setSettings(settings);
    int hits = 0, flashesOnScreen = 0, changes = 0;
    double lastChange = -100.0, closest = 100.0;
    QMap<QString, int> families;
    QMap<qint64, Flash> flashes;    // the last state counts: the lights join later
    QFile report(qEnvironmentVariable("MUSICMODE_VISUAL_REPORT"));
    if (report.fileName().isEmpty() == false)
    {
        report.setFileName(report.fileName() + "/" + QString(QTest::currentDataTag()).remove('\'') + ".jsonl");
        QVERIFY(report.open(QIODevice::WriteOnly));
    }
    play(m_doc, engine, &director, stream, 0.0, true, [&](const Frame &f)
    {
        const double caps[6] = { 0.03, 0.08, 0.15, 0.25, 0.35, 0.50 };
        QVERIFY(f.p.aplCap <= caps[qBound(0, f.v.plan.energyBand, 5)] + 1e-9);
        QCOMPARE(f.p.output == OutBlack, f.v.plan.look == LookPredropSuck || f.v.plan.look == LookCutBlack
                 || f.v.plan.look == LookStopped);
        QCOMPARE(f.p.palette.id, f.v.plan.palette.id);
        for (const VisualAccent &a : f.p.accents)
        {
            hits += a.name == "DROP_HIT" ? 1 : 0;
            flashesOnScreen += a.flash ? 1 : 0;
        }
        for (const Flash &flash : f.v.flashes)
            flashes.insert(flash.ms, flash);
        if (f.p.sceneChanged)
        {
            changes++;
            closest = qMin(closest, f.pos - lastChange);
            lastChange = f.pos;
            // no jumps between the beats
            if (f.p.transition == TransitionCut && f.pos > 1.0)
                QVERIFY2(f.v.state.isBeat || f.v.state.sectionChanged || f.p.jumped, qPrintable(QString::number(f.pos)));
        }
        families[sceneFamilyName(f.p.scene.family)]++;
        if (report.isOpen() && (f.p.sceneChanged || f.p.accents.isEmpty() == false))
            report.write(QJsonDocument(f.p.toJson()).toJson(QJsonDocument::Compact) + '\n');
    });
    QVERIFY2(busiest(flashes.values()) <= 3, qPrintable(QString::number(busiest(flashes.values()))));
    int alone = 0;
    for (const Flash &flash : flashes)
        alone += flash.sources & FlashLights ? 0 : 1;
    QCOMPARE(alone, 0);
    QCOMPARE(hits > 0, peaks);
    QVERIFY(changes >= 4);
    QVERIFY(families.size() >= 2);
    // the world belongs to the part of the song: it never flips to and fro
    QVERIFY2(closest > 3.0, qPrintable(QString::number(closest)));
    qInfo().noquote() << QTest::currentDataTag() << "hits" << hits << "screen flashes" << flashesOnScreen << "of" << flashes.size()
                      << "scene changes" << changes << families;
}

QTEST_GUILESS_MAIN(MusicModeVisuals_Test)
