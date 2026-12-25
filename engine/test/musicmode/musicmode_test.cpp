/*
  Q Light Controller Plus - Unit test
  musicmode_test.cpp

  Licensed under the Apache License, Version 2.0
*/

#include <QtTest>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>

#include "qlcfixturedefcache.h"
#include "qlcfixturemode.h"
#include "qlcfixturedef.h"
#include "qlcfile.h"
#include "fixture.h"
#include "doc.h"

#define private public
#include "musicmodeengine.h"
#undef private
#include "mmlegacy.h"
#include "mmpackage.h"
#include "mmzip.h"
#include <QTemporaryDir>
#include <QTextStream>

#include "musicmode_test.h"
#include "../common/resource_paths.h"

using namespace MusicMode;

namespace
{
const double kBpm = 128.0;
const double kBeatSec = 60.0 / kBpm;        // 0.46875 s
const double kBarSec = 4.0 * kBeatSec;      // 1.875 s
const double kIntroEnd = 16.0 * kBarSec;    // 30 s
const double kBuildEnd = 24.0 * kBarSec;    // 45 s
const double kDropEnd = 56.0 * kBarSec;     // 105 s

QJsonObject deckState(const QString &trackId, double pos, bool playing)
{
    QJsonObject o;
    o.insert("type", "deck.state");
    o.insert("deck", 1);
    o.insert("trackId", trackId);
    o.insert("playing", playing);
    o.insert("positionSec", pos);
    o.insert("rate", 1.0);
    o.insert("bpm", kBpm);
    o.insert("originalBpm", kBpm);
    QJsonObject beat;
    beat.insert("index", pos / kBeatSec);
    beat.insert("gridValid", true);
    o.insert("beat", beat);
    o.insert("onAir", true);
    o.insert("isMaster", true);
    o.insert("volume", 1.0);
    o.insert("channelFader", 1.0);
    o.insert("crossfaderGain", 1.0);
    return o;
}

QJsonObject hello(const QString &id)
{
    QJsonObject src;
    src.insert("id", id);
    src.insert("name", "unit-test-dj");
    src.insert("kind", "dj");
    QJsonObject o;
    o.insert("type", "hello");
    o.insert("protocol", 1);
    o.insert("source", src);
    o.insert("capabilities", QJsonArray{ "deck.state", "track.analysis" });
    return o;
}

/** Drive the engine like the widget: feed deck.state, render a frame. */
DmxFrame step(MusicModeEngine &engine, SourceRegistry &reg, Doc *doc, qint64 nowMs,
              const QString &trackId, double pos, bool playing = true)
{
    if (trackId.isEmpty() == false)
        reg.ingest(deckState(trackId, pos, playing), QStringLiteral("dj"), nowMs);
    const QList<LiveEvent> events = reg.takeEvents();
    const QList<ControlCommand> controls = reg.takeControls();
    return engine.render(doc, reg, nowMs, events, controls, LiveFeatures());
}
}

void MusicMode_Test::initTestCase()
{
    m_doc = new Doc(this);
    QDir dir(INTERNAL_FIXTUREDIR);
    dir.setFilter(QDir::Files);
    dir.setNameFilters(QStringList() << QString("*%1").arg(KExtFixture));
    QVERIFY(m_doc->fixtureDefCache()->loadMap(dir) == true);
    const QString own = qEnvironmentVariable("MUSICMODE_FIXTURES");
    if (own.isEmpty() == false)
        QVERIFY(m_doc->fixtureDefCache()->load(QDir(own)));
}

void MusicMode_Test::cleanupTestCase()
{
    delete m_doc;
}

void MusicMode_Test::init()
{
    m_doc->clearContents();
}

Fixture *MusicMode_Test::addFixture(const QString &manufacturer, const QString &model,
                                    const QString &modeName, quint32 address)
{
    QLCFixtureDef *def = m_doc->fixtureDefCache()->fixtureDef(manufacturer, model);
    if (def == NULL)
        return NULL;
    QLCFixtureMode *mode = def->mode(modeName);
    if (mode == NULL)
        return NULL;
    Fixture *fixture = new Fixture(m_doc);
    fixture->setFixtureDefinition(def, mode);
    fixture->setAddress(address);
    fixture->setUniverse(0);
    if (m_doc->addFixture(fixture) == false)
    {
        delete fixture;
        return NULL;
    }
    return fixture;
}

void MusicMode_Test::setupRig(MusicModeEngine &engine)
{
    Fixture *head = addFixture("Lixada", "Mini Gobo Moving Head", "11 Channel", 0);
    Fixture *parL = addFixture("Showtec", "Compact Par 18 MKII", "6 Channel", 20);
    Fixture *parR = addFixture("Showtec", "Compact Par 18 MKII", "6 Channel", 30);
    Fixture *nerve = addFixture("Varytec", "Colors NerveStrobe HP", "68 Channel", 100);
    Fixture *hazer = addFixture("Antari", "F-5D Fazer", "1 Channel", 200);
    QVERIFY(head != NULL && parL != NULL && parR != NULL && nerve != NULL && hazer != NULL);

    QList<RigFixtureConfig> configs;
    for (Fixture *f : m_doc->fixtures())
    {
        RigFixtureConfig c;
        c.config.fixtureId = f->id();
        c.config.allChannels = true;
        configs << c;
    }
    // world metres: x across, y towards the audience, z height
    auto place = [](quint32 id, double x, double y, double z)
    {
        LayoutInput li;
        li.fixtureId = id;
        li.hasPosition = true;
        li.hasHeight = true;
        li.x = x;
        li.y = y;
        li.z = z;
        return li;
    };
    QList<LayoutInput> layout;
    layout << place(head->id(), 6.0, 2.5, 2.6)
           << place(parL->id(), 2.0, 1.0, 1.0)
           << place(parR->id(), 6.0, 1.0, 1.0)
           << place(nerve->id(), 4.0, 2.0, 2.4)
           << place(hazer->id(), 7.5, 0.5, 0.3);
    RoomInput room;
    room.valid = true;
    room.stageWidth = 8.0;
    room.stageDepth = 3.0;
    room.minX = 0.0;
    room.maxX = 8.0;
    room.minY = 0.0;
    room.maxY = 12.0;
    room.minZ = 0.0;
    room.maxZ = 4.0;
    engine.setFixtures(configs);
    engine.setLayout(layout, room);

    DirectorSettings ds;
    ds.venue = VenueClub;
    ds.atmosphereAvailable = true;
    ds.fogHeatupSec = 0;
    engine.setSettings(ds);
}

QJsonObject MusicMode_Test::analysisMessage() const
{
    QJsonObject grid;
    grid.insert("bpm", kBpm);
    grid.insert("firstBeatSec", 0.0);
    grid.insert("beatsPerBar", 4);
    grid.insert("firstDownbeatIndex", 0);

    auto section = [](double a, double b, const char *type, int occ)
    {
        QJsonObject s;
        s.insert("startSec", a);
        s.insert("endSec", b);
        s.insert("type", type);
        s.insert("occurrence", occ);
        s.insert("confidence", 0.95);
        return s;
    };
    QJsonArray sections;
    sections << section(0.0, kIntroEnd, "INTRO", 1)
             << section(kIntroEnd, kBuildEnd, "BUILD", 1)
             << section(kBuildEnd, kDropEnd, "DROP", 1)
             << section(kDropEnd, kDropEnd + 30.0, "OUTRO", 1);

    QJsonArray energy;
    for (double t = 0.0; t < kDropEnd + 30.0; t += 0.5)
    {
        double e = 0.35;
        if (t >= kIntroEnd && t < kBuildEnd)
            e = 0.45 + 0.35 * (t - kIntroEnd) / (kBuildEnd - kIntroEnd);
        else if (t >= kBuildEnd && t < kDropEnd)
            e = 0.97;
        else if (t >= kDropEnd)
            e = 0.3;
        energy << e;
    }
    QJsonObject en;
    en.insert("hopSec", 0.5);
    en.insert("values", energy);

    QJsonArray kicks;
    for (double t = 0.0; t < kDropEnd; t += kBeatSec)
    {
        if (t < kIntroEnd - 1e-6 || t >= kBuildEnd - 1e-6)
            kicks << t;
    }
    QJsonObject onsets;
    onsets.insert("kick", kicks);

    QJsonObject drop;
    drop.insert("type", "DROP_HIT");
    drop.insert("sec", kBuildEnd);
    drop.insert("confidence", 0.95);

    QJsonObject character;
    character.insert("arousal", 0.85);
    character.insert("valence", 0.6);
    character.insert("genreFamily", "HOUSE");

    QJsonObject o;
    o.insert("type", "track.analysis");
    o.insert("trackId", "sha1:test");
    o.insert("tier", 3);
    o.insert("beatGrid", grid);
    o.insert("sections", sections);
    o.insert("energy", en);
    o.insert("onsets", onsets);
    o.insert("events", QJsonArray{ drop });
    o.insert("character", character);
    o.insert("key", "8A");
    return o;
}

/*****************************************************************************
 * Tests
 *****************************************************************************/

void MusicMode_Test::registryIngest()
{
    SourceRegistry reg;
    QString error, helloId;
    QVERIFY(reg.ingest(hello("dj"), QString(), 1000, &error, &helloId));
    QCOMPARE(helloId, QString("dj"));
    QVERIFY(reg.hasSources());

    QJsonObject track;
    track.insert("id", "sha1:test");
    track.insert("title", "Unit Anthem");
    track.insert("artist", "QLC+");
    track.insert("bpm", kBpm);
    QJsonObject loaded;
    loaded.insert("type", "track.loaded");
    loaded.insert("deck", 1);
    loaded.insert("track", track);
    QVERIFY2(reg.ingest(loaded, "dj", 1010, &error), qPrintable(error));
    QVERIFY2(reg.ingest(analysisMessage(), "dj", 1020, &error), qPrintable(error));
    QVERIFY2(reg.ingest(deckState("sha1:test", 10.0, true), "dj", 1030, &error), qPrintable(error));

    QCOMPARE(reg.decks().size(), 1);
    const DeckState *d = reg.deckState(reg.decks().first());
    QVERIFY(d != NULL);
    QVERIFY(d->playing);
    QCOMPARE(d->trackId, QString("sha1:test"));
    QCOMPARE(reg.trackInfo(reg.decks().first()).title, QString("Unit Anthem"));

    QVERIFY(reg.hasAnalysis("sha1:test"));
    const TrackAnalysis a = reg.analysis("sha1:test");
    QVERIFY(a.grid.valid);
    QCOMPARE(a.grid.bpm, kBpm);
    QVERIFY(a.tier >= T2);
    QVERIFY(a.hasStructure());
    QCOMPARE(a.sections.size(), 4);
    QCOMPARE(a.sections.at(2).type, int(SecDrop));

    // live event + control via the same ingest path
    QJsonObject ev;
    ev.insert("type", "event");
    ev.insert("deck", 1);
    ev.insert("event", "IMPACT");
    QVERIFY(reg.ingest(ev, "dj", 1040, &error));
    const QList<LiveEvent> events = reg.takeEvents();
    QCOMPARE(events.size(), 1);
    QCOMPARE(events.first().type, int(EvImpact));

    QJsonObject ctl;
    ctl.insert("type", "control");
    ctl.insert("action", "blackout");
    ctl.insert("value", true);
    QVERIFY(reg.ingest(ctl, "dj", 1050, &error));
    const QList<ControlCommand> controls = reg.takeControls();
    QCOMPARE(controls.size(), 1);
    QCOMPARE(controls.first().action, QString("blackout"));

    // HTTP style document with several messages
    QJsonArray batch;
    batch << deckState("sha1:test", 11.0, true) << deckState("sha1:test", 11.5, true);
    QCOMPARE(reg.ingestDocument(QJsonDocument(batch).toJson(), "dj", 1100), 2);

    // goodbye removes the source, expire drops silent ones
    reg.expire(10000, 3000);
    QVERIFY(reg.hasSources() == false);
    QVERIFY(reg.hasAnalysis("sha1:test")); // analysis survives the source
}

void MusicMode_Test::registryRejectsInvalid()
{
    SourceRegistry reg;
    QString error;
    QJsonObject noType;
    noType.insert("deck", 1);
    QVERIFY(reg.ingest(noType, QString(), 0, &error) == false);
    QVERIFY(error.isEmpty() == false);

    QJsonObject noSource;
    noSource.insert("type", "deck.state");
    QVERIFY(reg.ingest(noSource, QString(), 0, &error) == false);

    QStringList errors;
    QCOMPARE(reg.ingestDocument("{ not json", "x", 0, &errors), 0);
    QVERIFY(errors.isEmpty() == false);

    QCOMPARE(SourceRegistry::toCamelot("Am"), QString("8A"));
    QCOMPARE(SourceRegistry::toCamelot("C"), QString("8B"));
    QCOMPARE(SourceRegistry::toCamelot("11B"), QString("11B"));
}

void MusicMode_Test::legacyAdapter()
{
    LiveMusic::Song song;
    song.id = "legacy";
    song.title = "Legacy Song";
    song.duration = 120.0;
    song.bpm = 124.0;
    song.lowConfidence = false;
    LiveMusic::Part chorus;
    chorus.start = 30.0;
    chorus.end = 60.0;
    chorus.type = "chorus";
    chorus.label = "Chorus";
    song.parts << chorus;
    LiveMusic::Drop drop;
    drop.time = 30.0;
    drop.confidence = 0.9;
    song.drops << drop;

    const TrackAnalysis a = analysisFromSong("legacy", song);
    QVERIFY(a.grid.valid);
    QCOMPARE(a.grid.bpm, 124.0);
    QVERIFY(a.tier >= T2);
    QVERIFY(a.sections.isEmpty() == false);

    LiveMusic::Playback pb;
    pb.active = true;
    pb.playing = true;
    pb.position = 12.0;
    pb.id = "legacy";
    const DeckState d = deckStateFromPlayback("legacy", pb, 124.0);
    QVERIFY(d.playing);
    QCOMPARE(d.positionSec, 12.0);
    QCOMPARE(d.bpm, 124.0);
}

void MusicMode_Test::rigRoles()
{
    MusicModeEngine engine;
    setupRig(engine);
    SourceRegistry reg;
    step(engine, reg, m_doc, 0, QString(), 0.0);

    const Rig &rig = engine.rig();
    QCOMPARE(rig.count(), 5);
    QVERIFY(rig.layoutLevel() >= LayoutL2);
    QVERIFY(rig.hasRole(RoleAir));
    QVERIFY(rig.hasRole(RoleStrobe));
    QVERIFY(rig.hasRole(RoleAtmos));
    for (const RigFixture &rf : rig.fixtures())
    {
        if (rf.fixture->channels() == 11)
        {
            QVERIFY(rf.isMover);
            QCOMPARE(rf.role, int(RoleAir));
        }
        if (rf.modelName.contains("Fazer"))
        {
            QCOMPARE(rf.fixtureClass, int(ClassHazer));
            QCOMPARE(rf.role, int(RoleAtmos));
        }
        if (rf.modelName.contains("NerveStrobe"))
            QVERIFY(rf.hasRole(RoleStrobe));
    }
    QVERIFY(engine.rigSummary().isEmpty() == false);

    // a fixed role from the preset wins over auto detection
    QList<RigFixtureConfig> configs;
    for (Fixture *f : m_doc->fixtures())
    {
        RigFixtureConfig c;
        c.config.fixtureId = f->id();
        c.config.allChannels = true;
        if (f->channels() == 6)
            c.role = RoleWarm;
        configs << c;
    }
    engine.setFixtures(configs);
    step(engine, reg, m_doc, 40, QString(), 0.0);
    int warm = 0;
    for (const RigFixture &rf : engine.rig().fixtures())
        if (rf.role == RoleWarm)
            warm++;
    QCOMPARE(warm, 2);
}

/** Brightest output of all lights (fog and haze are no lights). */
static double brightest(const MusicModeEngine &engine)
{
    double level = 0;
    for (const FixtureOutput &fo : engine.renderer().outputs())
    {
        for (const RigFixture &rf : engine.rig().fixtures())
        {
            if (rf.id == fo.fixtureId && rf.role != RoleAtmos)
                level = qMax(level, qMax(fo.intensity, fo.whiteBar));
        }
    }
    return level;
}

void MusicMode_Test::silenceIsDark()
{
    MusicModeEngine engine;
    setupRig(engine);
    SourceRegistry reg;
    DmxFrame frame;
    for (qint64 t = 0; t <= 3000; t += 33)
        frame = step(engine, reg, m_doc, t, QString(), 0.0);

    QVERIFY(engine.state().sourcesLost || engine.state().silence);
    QCOMPARE(engine.plan().look, int(LookStopped));
    QVERIFY(frame.isEmpty() == false); // the channels stay under control
    QCOMPARE(brightest(engine), 0.0);
}

void MusicMode_Test::stopFadesToBlack()
{
    MusicModeEngine engine;
    setupRig(engine);
    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY2(reg.ingest(analysisMessage(), "dj", 0, &error), qPrintable(error));

    qint64 now = 10;
    double pos = kBuildEnd + 4.0;
    for (; pos < kBuildEnd + 10.0; pos += 0.033, now += 33)
        step(engine, reg, m_doc, now, "sha1:test", pos);
    QCOMPARE(engine.state().transport, int(TransportPlaying));
    QVERIFY(brightest(engine) > 0.5);

    // stop: the player takes its source away
    reg.removeSource("dj");
    const qint64 stopMs = now;
    double level = 1.0, halfway = 0;
    qint64 blackMs = -1;
    for (; now < stopMs + 6000; now += 33)
    {
        step(engine, reg, m_doc, now, QString(), 0.0);
        const double b = brightest(engine);
        QVERIFY2(b <= level + 0.02, "the fade must not flash up again");
        level = b;
        if (now - stopMs < 750)
            halfway = b;
        if (b <= 0.0 && blackMs < 0)
            blackMs = now - stopMs;
    }
    QCOMPARE(engine.state().transport, int(TransportStopped));
    QVERIFY(halfway > 0.1);
    QVERIFY2(blackMs > 1000 && blackMs < 2000, qPrintable(QString("black after %1 ms").arg(blackMs)));
    QCOMPARE(brightest(engine), 0.0);
}

void MusicMode_Test::pauseKeepsCalmLook()
{
    MusicModeEngine engine;
    setupRig(engine);
    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY2(reg.ingest(analysisMessage(), "dj", 0, &error), qPrintable(error));

    qint64 now = 10;
    double pos = kBuildEnd + 4.0;
    for (; pos < kBuildEnd + 10.0; pos += 0.033, now += 33)
        step(engine, reg, m_doc, now, "sha1:test", pos);

    const qint64 pauseMs = now;
    DmxFrame held;
    double level = -1;
    for (; now < pauseMs + 10000; now += 33)
    {
        const DmxFrame frame = step(engine, reg, m_doc, now, "sha1:test", pos, false);
        QVERIFY(engine.plan().accents.isEmpty());
        if (now - pauseMs < 2500)
            continue;
        if (level < 0)
        {
            level = brightest(engine);
            held = frame;
        }
        QCOMPARE(brightest(engine), level);
        QVERIFY2(frame == held, "a paused show stands still");
    }
    QCOMPARE(engine.plan().look, int(LookPaused));
    QCOMPARE(engine.state().section, int(SecDrop));
    QVERIFY(level > 0.1 && level < 0.5);

    // and on it goes
    double again = 0.0;
    for (; pos < kBuildEnd + 13.0; pos += 0.033, now += 33)
    {
        step(engine, reg, m_doc, now, "sha1:test", pos);
        again = pos > kBuildEnd + 12.0 ? qMax(again, brightest(engine)) : 0.0;
    }
    QCOMPARE(engine.plan().look, int(LookDrop));
    QVERIFY(again > 0.5);
}

void MusicMode_Test::wholeRigFollowsSections()
{
    MusicModeEngine engine;
    setupRig(engine);
    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY2(reg.ingest(analysisMessage(), "dj", 0, &error), qPrintable(error));

    struct Sum { double light = 0; double energy = 0; int frames = 0; QHash<quint32, double> peak; };
    QHash<int, Sum> sums;
    qint64 now = 10;
    for (double pos = 0.0; pos < kDropEnd; pos += 0.033, now += 33)
    {
        step(engine, reg, m_doc, now, "sha1:test", pos);
        Sum &sum = sums[engine.state().section];
        sum.frames++;
        sum.energy += engine.state().energy;
        for (const FixtureOutput &fo : engine.renderer().outputs())
        {
            sum.light += fo.intensity;
            sum.peak[fo.fixtureId] = qMax(sum.peak.value(fo.fixtureId), qMax(fo.intensity, fo.whiteBar));
        }
    }
    for (int section : { int(SecIntro), int(SecBuild), int(SecDrop) })
    {
        const Sum &sum = sums[section];
        QVERIFY(sum.frames > 0);
        for (const RigFixture &rf : engine.rig().fixtures())
        {
            if (rf.role != RoleAtmos)
                QVERIFY2(sum.peak.value(rf.id) > 0.15, qPrintable(QString("%1 dark in %2")
                                                    .arg(rf.modelName, sectionName(section))));
        }
    }
    auto light = [&sums](int section) { return sums[section].light / sums[section].frames; };
    auto energy = [&sums](int section) { return sums[section].energy / sums[section].frames; };
    QVERIFY(light(SecIntro) < light(SecBuild));
    QVERIFY(light(SecBuild) < light(SecDrop));
    QVERIFY(energy(SecIntro) < 0.5);
    QVERIFY(energy(SecDrop) > 0.85);
}

void MusicMode_Test::strobeSwitch()
{
    for (bool allowed : { true, false })
    {
        MusicModeEngine engine;
        m_doc->clearContents();
        setupRig(engine);
        DirectorSettings ds = engine.settings();
        ds.allowStrobe = allowed;
        engine.setSettings(ds);
        SourceRegistry reg;
        QString error;
        QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
        QVERIFY2(reg.ingest(analysisMessage(), "dj", 0, &error), qPrintable(error));

        bool strobe = false, on = false;
        QList<qint64> flashes;
        int perSecond = 0;
        qint64 now = 10;
        for (double pos = kIntroEnd; pos < kDropEnd; pos += 0.033, now += 33)
        {
            step(engine, reg, m_doc, now, "sha1:test", pos);
            const ShowPlan &p = engine.plan();
            strobe = strobe || p.roles[RoleStrobe].intensity > 0;
            for (int r = 0; r < RoleCount; r++)
                strobe = strobe || p.roles[r].strobeHz > 0;
            for (const Accent &a : p.accents)
                strobe = strobe || a.kind == AccStrobe;
            for (const FixtureOutput &fo : engine.renderer().outputs())
            {
                const RigFixture *rf = NULL;
                for (const RigFixture &r : engine.rig().fixtures())
                    if (r.id == fo.fixtureId)
                        rf = &r;
                if (rf == NULL || rf->role != RoleStrobe)
                    continue;
                if (on == false && fo.whiteBar >= 0.5)
                    flashes << now;
                on = fo.whiteBar >= 0.2;
            }
            while (flashes.isEmpty() == false && now - flashes.first() >= 1000)
                flashes.removeFirst();
            perSecond = qMax(perSecond, int(flashes.size()));
        }
        QCOMPARE(strobe, allowed);
        QVERIFY2(perSecond <= 3, qPrintable(QString("%1 flashes per second").arg(perSecond)));
    }
}

void MusicMode_Test::sameWashesAreSplit()
{
    QList<RigFixtureConfig> configs;
    for (int i = 0; i < 8; i++)
    {
        Fixture *f = addFixture("Showtec", "Compact Par 18 MKII", "6 Channel", quint32(i * 10));
        QVERIFY(f != NULL);
        RigFixtureConfig c;
        c.config.fixtureId = f->id();
        c.config.allChannels = true;
        configs << c;
    }
    MusicModeEngine engine;
    engine.setFixtures(configs);
    SourceRegistry reg;
    step(engine, reg, m_doc, 0, QString(), 0.0);
    QCOMPARE(engine.rig().fixturesWithRole(RoleWash).size(), 4);
    QCOMPARE(engine.rig().fixturesWithRole(RoleBack).size(), 4);

    // roles chosen by the user are left alone
    for (RigFixtureConfig &c : configs)
        c.role = RoleWash;
    engine.setFixtures(configs);
    step(engine, reg, m_doc, 40, QString(), 0.0);
    QCOMPARE(engine.rig().fixturesWithRole(RoleWash).size(), 8);
}

void MusicMode_Test::everyRigPlaysTheSong_data()
{
    QTest::addColumn<QString>("manufacturer");
    QTest::addColumn<QString>("model");
    QTest::addColumn<QString>("mode");
    QTest::addColumn<int>("count");

    QTest::newRow("one par") << "Showtec" << "Compact Par 18 MKII" << "6 Channel" << 1;
    QTest::newRow("two pars") << "Showtec" << "Compact Par 18 MKII" << "6 Channel" << 2;
    QTest::newRow("eight pars") << "Showtec" << "Compact Par 18 MKII" << "6 Channel" << 8;
    QTest::newRow("one head") << "Lixada" << "Mini Gobo Moving Head" << "11 Channel" << 1;
    QTest::newRow("four heads") << "Lixada" << "Mini Gobo Moving Head" << "11 Channel" << 4;
    QTest::newRow("strobes") << "Varytec" << "Colors NerveStrobe HP" << "68 Channel" << 2;
}

void MusicMode_Test::everyRigPlaysTheSong()
{
    QFETCH(QString, manufacturer);
    QFETCH(QString, model);
    QFETCH(QString, mode);
    QFETCH(int, count);

    QList<RigFixtureConfig> configs;
    for (int i = 0; i < count; i++)
    {
        Fixture *f = addFixture(manufacturer, model, mode, quint32(i * 70));
        QVERIFY(f != NULL);
        RigFixtureConfig c;
        c.config.fixtureId = f->id();
        c.config.allChannels = true;
        configs << c;
    }
    MusicModeEngine engine;
    engine.setFixtures(configs);
    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY2(reg.ingest(analysisMessage(), "dj", 0, &error), qPrintable(error));

    QHash<int, double> light, frames;
    QHash<quint32, QPair<double, double> > range;
    int bar = -1, bars = 0, moving = 0;
    qint64 now = 10;
    for (double pos = 0.0; pos < kDropEnd; pos += 0.033, now += 33)
    {
        step(engine, reg, m_doc, now, "sha1:test", pos);
        const int section = engine.state().section;
        if (engine.state().barIndex != bar)
        {
            // in the drop every light plays with the beat, in every bar
            for (const QPair<double, double> &r : range)
            {
                bars++;
                if (r.second - r.first >= 0.2)
                    moving++;
            }
            range.clear();
            bar = engine.state().barIndex;
        }
        frames[section]++;
        for (const FixtureOutput &fo : engine.renderer().outputs())
        {
            const double level = qMax(fo.intensity, fo.whiteBar);
            light[section] += level / count;
            if (section != SecDrop)
                continue;
            QPair<double, double> &r = range[fo.fixtureId];
            if (r == QPair<double, double>())
                r = qMakePair(level, level);
            r = qMakePair(qMin(r.first, level), qMax(r.second, level));
        }
        QVERIFY(engine.renderer().flashesLastSecond(now) <= 3);
    }
    auto level = [&](int section) { return light[section] / qMax(1.0, frames[section]); };
    const QString levels = QString("intro %1 build %2 drop %3").arg(level(SecIntro)).arg(level(SecBuild)).arg(level(SecDrop));
    QVERIFY2(level(SecIntro) > 0.1 && level(SecIntro) < level(SecDrop) - 0.1, qPrintable(levels));
    // deep pulses: the lamps are dark for a part of every beat
    QVERIFY2(level(SecDrop) > 0.30, qPrintable(levels));
    QVERIFY(bars > 0);
    QVERIFY2(moving >= bars * 0.8, qPrintable(QString("%1 of %2 bars").arg(moving).arg(bars)));
}

void MusicMode_Test::focusTakesOneOrTwoHeads()
{
    auto picked = [this](int heads, int focusRole)
    {
        m_doc->clearContents();
        QList<RigFixtureConfig> configs;
        for (int i = 0; i < heads; i++)
        {
            Fixture *f = addFixture("Varytec", "Hero Spot 90", "16 Channel", quint32(i * 20));
            if (f == NULL)
                return -1;
            RigFixtureConfig c;
            c.config.fixtureId = f->id();
            c.config.allChannels = true;
            if (i < focusRole)
                c.role = RoleFocus;
            configs << c;
        }
        MusicModeEngine engine;
        engine.setFixtures(configs);
        SourceRegistry reg;
        step(engine, reg, m_doc, 0, QString(), 0.0);
        int n = 0;
        for (const RigFixture &rf : engine.rig().fixtures())
            n += rf.focusPick ? 1 : 0;
        return n;
    };
    if (m_doc->fixtureDefCache()->fixtureDef("Varytec", "Hero Spot 90") == NULL)
        QSKIP("no Hero Spot 90 definition");
    QCOMPARE(picked(1, 0), 0);  // the only head stays in the show
    QCOMPARE(picked(2, 0), 1);
    QCOMPARE(picked(4, 0), 2);
    QCOMPARE(picked(8, 0), 2);
    QCOMPARE(picked(4, 1), 1);  // the choice of the user counts
}

void MusicMode_Test::buildMovesSteadily()
{
    MusicModeEngine engine;
    setupRig(engine);
    SourceRegistry reg;
    step(engine, reg, m_doc, 0, QString(), 0.0);
    const RigFixture *head = NULL;
    for (const RigFixture &rf : engine.rig().fixtures())
        if (rf.isMover)
            head = &rf;
    QVERIFY(head != NULL);

    // 32 beats in the middle of a song, while the cycles change their length
    auto travel = [&](double cycleFrom, double cycleTo)
    {
        Renderer renderer;
        MusicalState s;
        ShowPlan plan;
        plan.look = LookBuild;
        plan.move.shape = ShapeCircle;
        plan.move.preset = PosCrowdCenter;
        plan.move.size = 0.3;
        plan.move.ramp = true;
        plan.headSpeed = 300.0;
        s.hasClock = true;
        s.playing = true;
        double path = 0, lastPan = -1, lastTilt = -1;
        for (int i = 0; i < 480; i++)
        {
            s.nowMs = 1000 + i * 33;
            s.beat = 500.0 + i / 15.0;
            plan.move.cycleBeats = cycleFrom + (cycleTo - cycleFrom) * i / 480.0;
            renderer.render(plan, s, engine.rig());
            for (const FixtureOutput &fo : renderer.outputs())
            {
                if (fo.fixtureId != head->id)
                    continue;
                if (lastPan >= 0)
                    path += qMax(qAbs(fo.pan - lastPan) / 255.0 * head->panMax,
                                 qAbs(fo.tilt - lastTilt) / 255.0 * head->tiltMax);
                lastPan = fo.pan;
                lastTilt = fo.tilt;
            }
        }
        return path;
    };
    const double slow = travel(8.0, 8.0), fast = travel(4.0, 4.0), faster = travel(8.0, 4.0);
    QVERIFY(slow > 0.0 && fast > slow);
    QVERIFY2(faster > slow && faster < fast, qPrintable(QString("%1 / %2 / %3 degrees").arg(slow).arg(faster).arg(fast)));

    // and no head is ever asked for more than it can do
    Renderer renderer;
    MusicalState s;
    ShowPlan plan;
    plan.look = LookDrop;
    double lastPan = -1, lastTilt = -1;
    for (int i = 0; i < 200; i++)
    {
        s.nowMs = 1000 + i * 33;
        plan.move.preset = (i / 40) % 2 ? PosCrowdLeft : PosCrowdRight;
        renderer.render(plan, s, engine.rig());
        for (const FixtureOutput &fo : renderer.outputs())
        {
            if (fo.fixtureId != head->id)
                continue;
            if (lastPan >= 0)
            {
                const double speed = qMax(qAbs(fo.pan - lastPan) / 255.0 * head->panMax,
                                          qAbs(fo.tilt - lastTilt) / 255.0 * head->tiltMax) / 0.033;
                QVERIFY2(speed <= head->moveSpeedDegPerSec * 1.01, qPrintable(QString("%1 deg/s").arg(speed)));
            }
            lastPan = fo.pan;
            lastTilt = fo.tilt;
        }
    }
}

void MusicMode_Test::headSpeedLimit_data()
{
    QTest::addColumn<int>("path");
    QTest::addColumn<int>("zone");
    QTest::addColumn<double>("limit");
    for (int path = PathNone; path < PathCount; path++)
        for (int zone : { int(ZoneStage), int(ZoneAudience) })
            for (double limit : { 20.0, 80.0 })
                QTest::newRow(qPrintable(QString("%1/%2/%3").arg(pathName(path)).arg(zone).arg(limit)))
                        << path << zone << limit;
}

void MusicMode_Test::headSpeedLimit()
{
    QFETCH(int, path);
    QFETCH(int, zone);
    QFETCH(double, limit);
    MusicModeEngine engine;
    setupRig(engine);
    SourceRegistry reg;
    step(engine, reg, m_doc, 0, QString(), 0.0);
    QVERIFY(engine.rig().moverCount() == 1 && engine.rig().stageWidth() > 0.0);
    const RigFixture *head = NULL;
    for (const RigFixture &rf : engine.rig().fixtures())
        if (rf.isMover)
            head = &rf;

    // a movement written for much faster heads
    Renderer renderer;
    MusicalState s;
    s.hasClock = true;
    s.playing = true;
    ShowPlan plan;
    plan.look = LookDrop;
    plan.headSpeed = limit;
    plan.move.path = path;
    plan.move.zone = zone;
    plan.move.shape = ShapeCircle;
    plan.move.size = 1.0;
    plan.move.cycleBeats = 1.0;
    plan.move.stepBeats = 1.0;
    double lastPan = -1, lastTilt = -1, minPan = 1e9, maxPan = -1e9, minTilt = 1e9, maxTilt = -1e9;
    int atLimit = 0, frames = 0;
    for (int i = 0; i < 4000; i++)
    {
        s.nowMs = 1000 + i * 25;
        s.beat = i * 0.025 / s.beatSec;
        renderer.render(plan, s, engine.rig());
        for (const FixtureOutput &fo : renderer.outputs())
        {
            if (fo.fixtureId != head->id)
                continue;
            if (lastPan >= 0)
            {
                const double speed = qMax(qAbs(fo.pan - lastPan) * head->panDegrees(),
                                          qAbs(fo.tilt - lastTilt) * head->tiltDegrees()) / 0.025;
                QVERIFY2(speed <= limit * 1.01, qPrintable(QString("%1 deg/s").arg(speed)));
                atLimit += speed > limit * 0.98 ? 1 : 0;
                frames++;
            }
            lastPan = fo.pan;
            lastTilt = fo.tilt;
            minPan = qMin(minPan, fo.pan); maxPan = qMax(maxPan, fo.pan);
            minTilt = qMin(minTilt, fo.tilt); maxTilt = qMax(maxTilt, fo.tilt);
        }
    }
    // it still moves, and does not run after its target all the time
    QVERIFY(frames > 0);
    QVERIFY(qMax((maxPan - minPan) * head->panDegrees(), (maxTilt - minTilt) * head->tiltDegrees()) > 8.0);
    QVERIFY2(atLimit < frames * 0.6, qPrintable(QString("%1 of %2 frames at the limit").arg(atLimit).arg(frames)));
}

void MusicMode_Test::headTest()
{
    MusicModeEngine engine;
    setupRig(engine);
    SourceRegistry reg;
    step(engine, reg, m_doc, 0, QString(), 0.0);
    const RigFixture *head = NULL;
    for (const RigFixture &rf : engine.rig().fixtures())
        if (rf.isMover)
            head = &rf;
    QVERIFY(head != NULL);
    // no music at all
    QVERIFY(engine.control("head_speed", 45.0));
    QVERIFY(engine.control("head_test", true));
    double lastPan = -1, minPan = 1e9, maxPan = -1e9, fastest = 0;
    int lit = 0, dark = 0;
    for (int i = 1; i < 600; i++)
    {
        step(engine, reg, m_doc, i * 25, QString(), 0.0);
        for (const FixtureOutput &fo : engine.renderer().outputs())
        {
            if (fo.fixtureId != head->id)
                continue;
            if (lastPan >= 0)
                fastest = qMax(fastest, qAbs(fo.pan - lastPan) * head->panDegrees() / 0.025);
            lastPan = fo.pan;
            if (i > 200)
            {
                minPan = qMin(minPan, fo.pan);
                maxPan = qMax(maxPan, fo.pan);
                (fo.intensity > 0.5 ? lit : dark)++;
            }
        }
    }
    QVERIFY2(fastest <= 45.5 && fastest > 43.0, qPrintable(QString::number(fastest)));
    QVERIFY2(qAbs((maxPan - minPan) * head->panDegrees() - 90.0) < 2.0,
             qPrintable(QString::number((maxPan - minPan) * head->panDegrees())));
    QVERIFY2(lit > dark * 4 && dark > 5, qPrintable(QString("%1 / %2").arg(lit).arg(dark)));
    QVERIFY(engine.control("head_test", false));
    for (int i = 600; i < 700; i++)
        step(engine, reg, m_doc, i * 25, QString(), 0.0);
    for (const FixtureOutput &fo : engine.renderer().outputs())
        QVERIFY(fo.fixtureId != head->id || fo.intensity < 0.05);
}

void MusicMode_Test::heroSpotSpeedChannel()
{
    // manual of the fixture: 0 = fast .. 255 = slow
    Fixture *spot = addFixture("Varytec", "Hero Spot 90", "16 Channel", 300);
    QVERIFY(spot != NULL);
    int speedChannel = -1;
    for (quint32 ch = 0; ch < spot->channels(); ch++)
        if (spot->channel(ch)->name() == "Moving Speed")
            speedChannel = int(ch);
    QCOMPARE(speedChannel, 4);
    QCOMPARE(spot->channel(4)->preset(), QLCChannel::SpeedPanTiltFastSlow);
    MusicModeEngine engine;
    RigFixtureConfig c;
    c.config.fixtureId = spot->id();
    c.config.allChannels = true;
    engine.setFixtures(QList<RigFixtureConfig>() << c);
    SourceRegistry reg;
    const DmxFrame frame = engine.render(m_doc, reg, 1000, QList<LiveEvent>(), QList<ControlCommand>(), LiveFeatures());
    QCOMPARE(int(frame.value(qMakePair(spot->id(), quint32(4)), 99)), 0);
}

void MusicMode_Test::animationsUseEveryLamp()
{
    for (int type = AnimEvenOdd; type < AnimCount; type++)
    {
        for (int count : { 1, 2, 3, 4, 7, 8, 15 })
        {
            for (bool mirror : { false, true })
            {
                AnimCard card;
                card.type = type;
                card.mirror = mirror;
                card.seed = 7;
                QVector<double> high(count, 0.0), low(count, 1.0);
                for (double steps = 0.0; steps < 64.0; steps += 0.1)
                {
                    for (int i = 0; i < count; i++)
                    {
                        const double v = animLevel(card, i, count, steps, steps > 32.0);
                        QVERIFY(v >= 0.0 && v <= 1.0);
                        high[i] = qMax(high[i], v);
                        low[i] = qMin(low[i], v);
                    }
                }
                for (int i = 0; i < count; i++)
                {
                    const QString what = QString("%1: lamp %2 of %3").arg(animName(type)).arg(i).arg(count);
                    QVERIFY2(high.at(i) > 0.9, qPrintable(what));
                    // a single lamp has nobody to play with
                    QVERIFY2(count == 1 ? low.at(i) > 0.99 : low.at(i) < 0.3, qPrintable(what));
                }
            }
        }
    }
}

void MusicMode_Test::animationsFollowTheSong()
{
    // eight lamps: drops use several fast animations, silence uses none
    MusicModeEngine engine;
    QList<RigFixtureConfig> configs;
    for (int i = 0; i < 8; i++)
    {
        RigFixtureConfig c;
        c.config.fixtureId = addFixture("Showtec", "Compact Par 18 MKII", "6 Channel", quint32(i * 10))->id();
        c.config.allChannels = true;
        configs << c;
    }
    engine.setFixtures(configs);
    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY2(reg.ingest(analysisMessage(), "dj", 0, &error), qPrintable(error));
    QMap<int, QSet<int> > used;
    QMap<int, double> shortest;
    int different = 0, frames = 0;
    for (double pos = 0.5; pos < kDropEnd; pos += 0.033)
    {
        step(engine, reg, m_doc, qint64(pos * 1000.0), "sha1:test", pos);
        const int section = engine.state().section;
        const AnimCard &card = engine.plan().lampAnim;
        used[section].insert(card.type);
        if (card.type != AnimNone)
            shortest[section] = qMin(shortest.value(section, 99.0), card.stepBeats);
        if (section == SecDrop && card.type != AnimNone)
        {
            double low = 1.0, high = 0.0;
            for (const FixtureOutput &fo : engine.renderer().outputs())
            {
                const double level = fo.intensity * fo.color.lightnessF();
                low = qMin(low, level);
                high = qMax(high, level);
            }
            frames++;
            different += high - low > 0.1 ? 1 : 0;
        }
    }
    QCOMPARE(engine.rig().lampCount(), 8);
    QVERIFY(used.value(SecDrop).size() >= 3);
    QVERIFY(shortest.value(SecDrop, 99.0) <= 1.0);
    QVERIFY(used.value(SecBuild).size() >= 2);
    QVERIFY(shortest.value(SecBuild, 99.0) <= 1.0);
    QVERIFY2(frames > 0 && different > frames * 0.7, qPrintable(QString("%1 of %2").arg(different).arg(frames)));
}

namespace
{
/** What the light of eight lamps did during a part of the test song. */
struct LampStats
{
    double mean = 0.0;          //!< average level
    double dark = 0.0;          //!< share of lamps that are off
    double swing = 0.0;         //!< average way between brightest and darkest within a beat
    double allDark = 0.0;       //!< longest time without any light, seconds
    int maxFlashes = 0;
    QSet<int> animations;
    int cards = 0;              //!< how often the animation changed
    double step = 0.0;          //!< average beats per step of the animations
    QSet<QString> colours;      //!< different sets of colours
    QString where;              //!< the flashes
};
}

static QList<RigFixtureConfig> eightLamps(MusicMode_Test *test, Fixture *(MusicMode_Test::*add)(const QString &,
                                          const QString &, const QString &, quint32))
{
    QList<RigFixtureConfig> configs;
    for (int i = 0; i < 8; i++)
    {
        RigFixtureConfig c;
        c.config.fixtureId = (test->*add)("Showtec", "Compact Par 18 MKII", "6 Channel", quint32(i * 10))->id();
        c.config.allChannels = true;
        configs << c;
    }
    return configs;
}

static LampStats playLamps(MusicModeEngine &engine, SourceRegistry &reg, Doc *doc, double from, double to)
{
    LampStats st;
    int frames = 0, beats = 0, last = -1, lastType = -1, stepped = 0;
    double dark = 0.0, low[8], high[8];
    std::fill(low, low + 8, 1.0);
    std::fill(high, high + 8, 0.0);
    QList<double> rises;
    bool up = false;
    double dim = -1.0;
    for (double pos = from - 1.0; pos < to; pos += 0.025)
    {
        step(engine, reg, doc, qint64(pos * 1000.0), "sha1:test", pos);
        if (pos < from)
            continue;
        const QList<FixtureOutput> out = engine.renderer().outputs();
        const int beat = int(pos / kBeatSec);
        if (beat != last)
        {
            for (int i = 0; i < 8 && last >= 0; i++)
                st.swing += high[i] - low[i];
            beats += last >= 0 ? 1 : 0;
            std::fill(low, low + 8, 1.0);
            std::fill(high, high + 8, 0.0);
            last = beat;
        }
        double sum = 0.0;
        for (int i = 0; i < 8 && i < out.size(); i++)
        {
            const double level = out.at(i).intensity * out.at(i).color.lightnessF() * 2.0;
            sum += level / 8.0;
            low[i] = qMin(low[i], level);
            high[i] = qMax(high[i], level);
            st.dark += level < 0.02 ? 1.0 / 8.0 : 0.0;
        }
        st.mean += sum;
        dark = sum < 0.01 ? dark + 0.025 : 0.0;
        st.allDark = qMax(st.allDark, dark);
        // whole-stage flashes: from dim to bright
        if (sum < 0.35)
            dim = pos;
        if (up == false && sum > 0.7 && pos - dim > 0.3)
            up = true;          // a slow rise is no flash
        else if (up == false && sum > 0.7)
        {
            up = true;
            rises << pos;
            st.where += QString(" %1:%2").arg(pos).arg(animName(engine.plan().lampAnim.type));
            while (rises.isEmpty() == false && rises.first() <= pos - 1.0)
                rises.removeFirst();
            st.maxFlashes = qMax(st.maxFlashes, int(rises.size()));
        }
        else if (up && sum < 0.35)
            up = false;
        const int type = engine.plan().lampAnim.type;
        st.animations.insert(type);
        const Palette &pal = engine.plan().palette;
        st.colours.insert(QString("%1 %2 %3").arg(qRound(pal.p1.hue / 10.0)).arg(qRound(pal.p2.hue / 10.0)).arg(qRound(pal.p3.hue / 10.0)));
        st.cards += type != lastType ? 1 : 0;
        if (type != AnimNone)
        {
            st.step += engine.plan().lampAnim.stepBeats;
            stepped++;
        }
        lastType = type;
        frames++;
    }
    st.step /= qMax(1, stepped);
    st.mean /= qMax(1, frames);
    st.dark /= qMax(1, frames);
    st.swing /= 8.0 * qMax(1, beats);
    return st;
}

void MusicMode_Test::liveControls_data()
{
    QTest::addColumn<int>("control");
    QTest::addColumn<double>("low");
    QTest::addColumn<double>("high");
    for (int c = 0; c < CtlCount; c++)
        QTest::newRow(qPrintable(liveControlName(c))) << c << 0.0 << (c == CtlFlashLimit ? 3.0 : 1.0);
}

void MusicMode_Test::liveControls()
{
    QFETCH(int, control);
    QFETCH(double, low);
    QFETCH(double, high);
    const QList<RigFixtureConfig> configs = eightLamps(this, &MusicMode_Test::addFixture);
    LampStats st[2];
    for (int i = 0; i < 2; i++)
    {
        MusicModeEngine engine;
        engine.setFixtures(configs);
        SourceRegistry reg;
        QString error;
        QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
        QVERIFY2(reg.ingest(analysisMessage(), "dj", 0, &error), qPrintable(error));
        // on its own the value follows the song
        step(engine, reg, m_doc, 1000, "sha1:test", 1.0);
        const double calm = engine.director().control(CtlEnergy);
        step(engine, reg, m_doc, 1500, "sha1:test", kBuildEnd + 5.0);
        QVERIFY(engine.director().control(CtlEnergy) > calm + 0.2);
        QVERIFY(engine.director().controlManual(control) == false);

        // set by hand it stays, also through another section
        QVERIFY(engine.control(liveControlName(control), i == 0 ? low : high));
        QVERIFY(engine.director().controlManual(control));
        st[i] = playLamps(engine, reg, m_doc, kBuildEnd + 4.0 * kBarSec, kBuildEnd + 28.0 * kBarSec);
        QVERIFY(engine.director().controlManual(control));
        const QJsonObject state = engine.showStateJson().value("controls").toObject()
                .value(liveControlName(control)).toObject();
        QCOMPARE(state.value("manual").toBool(), true);
        QCOMPARE(state.value("value").toDouble(), engine.director().control(control));

        // whatever is set: something stays lit, and never more than 3 flashes per second
        QVERIFY2(st[i].allDark < 0.7, qPrintable(QString::number(st[i].allDark)));
        QVERIFY2(st[i].maxFlashes <= 3, qPrintable(QString::number(st[i].maxFlashes)));

        QVERIFY(engine.control("controls_auto", true));
        QVERIFY(engine.director().controlManual(control) == false);
    }
    const QString text = QString("mean %1 %2, dark %3 %4, swing %5 %6, animations %7 %8, changes %9 %10")
            .arg(st[0].mean).arg(st[1].mean).arg(st[0].dark).arg(st[1].dark).arg(st[0].swing).arg(st[1].swing)
            .arg(st[0].animations.size()).arg(st[1].animations.size()).arg(st[0].cards).arg(st[1].cards);
    switch (control)
    {
        case CtlPatternVariance: QVERIFY2(st[1].cards > st[0].cards + 1, qPrintable(text)); break;
        case CtlEnergy: QVERIFY2(st[1].mean > 1.5 * st[0].mean, qPrintable(text)); break;
        case CtlPulse: QVERIFY2(st[0].mean > 1.2 * st[1].mean, qPrintable(text)); break;
        case CtlDarkness: QVERIFY2(st[1].dark > st[0].dark + 0.2, qPrintable(text)); break;
        case CtlSpeed: QVERIFY2(st[1].step < 0.7 * st[0].step, qPrintable(QString("%1 %2").arg(st[0].step).arg(st[1].step))); break;
        case CtlColourVariance:
            QVERIFY2(st[1].colours.size() > st[0].colours.size(), qPrintable(QString("%1 %2").arg(st[0].colours.size()).arg(st[1].colours.size())));
            break;
        case CtlFlashLimit: QVERIFY2(st[0].maxFlashes == 0, qPrintable(text + st[0].where)); break;
        default: break;     // LED bars: no row in this rig, see showReport()
    }
}

void MusicMode_Test::patternsRepeatTheLight_data()
{
    QTest::addColumn<bool>("patterns");
    QTest::newRow("same pattern") << true;
    QTest::newRow("no patterns") << false;
}

void MusicMode_Test::patternsRepeatTheLight()
{
    // the drop consists of A B A' B, 8 bars each: A' is A in other colours
    QFETCH(bool, patterns);
    QJsonObject analysis = analysisMessage();
    if (patterns)
    {
        QJsonArray overall;
        const char *ids[4] = { "A", "B", "A", "B" };
        for (int i = 0; i < 4; i++)
        {
            overall << QJsonObject{ { "startSec", kBuildEnd + i * 8.0 * kBarSec },
                                    { "endSec", kBuildEnd + (i + 1) * 8.0 * kBarSec },
                                    { "id", ids[i] }, { "variant", i == 2 ? 1 : 0 },
                                    { "similarity", i < 2 ? 1.0 : 0.95 }, { "confidence", 0.9 } };
        }
        analysis.insert("patterns", QJsonObject{ { "overall", overall } });
    }
    MusicModeEngine engine;
    engine.setFixtures(eightLamps(this, &MusicMode_Test::addFixture));
    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY2(reg.ingest(analysis, "dj", 0, &error), qPrintable(error));

    QMap<int, QPair<int, double> > cards[4];
    for (double pos = kBuildEnd - 2.0; pos < kDropEnd - 0.05; pos += 0.025)
    {
        step(engine, reg, m_doc, qint64(pos * 1000.0), "sha1:test", pos);
        if (pos < kBuildEnd)
            continue;
        const int part = int((pos - kBuildEnd) / (8.0 * kBarSec));
        const double beat = (pos - kBuildEnd) / kBeatSec - part * 32.0;
        // sampled in the middle of every beat
        const AnimCard &card = engine.plan().lampAnim;
        if (std::fabs(beat - std::floor(beat) - 0.5) < 0.05)
            cards[part].insert(int(beat), qMakePair(int(card.type), card.stepBeats));
        if (patterns)
            QCOMPARE(engine.state().patterns[PatOverall].id, QString(part % 2 == 0 ? "A" : "B"));
    }
    auto equal = [&cards](int a, int b)
    {
        int same = 0, all = 0;
        // the first two bars of a drop have their own look
        for (int beat = 8; beat < 32; beat++, all++)
            same += cards[a].value(beat) == cards[b].value(beat) ? 1 : 0;
        return double(same) / all;
    };
    const QString text = QString("A-A' %1, B-B %2, A-B %3").arg(equal(0, 2)).arg(equal(1, 3)).arg(equal(0, 1));
    if (patterns)
    {
        QVERIFY2(equal(0, 2) > 0.9, qPrintable(text));
        QVERIFY2(equal(1, 3) > 0.9, qPrintable(text));
        QVERIFY2(equal(0, 1) < 0.9, qPrintable(text));
    }
    else
        QVERIFY2(equal(0, 2) < 0.9 || equal(1, 3) < 0.9, qPrintable(text));
}

void MusicMode_Test::patternParsing()
{
    auto span = [](double a, double b, const QJsonValue &id, double confidence)
    {
        return QJsonObject{ { "startSec", a }, { "endSec", b }, { "id", id }, { "confidence", confidence } };
    };
    QJsonObject analysis = analysisMessage();
    QJsonObject p;
    p.insert("overall", QJsonArray{ span(10, 20, "B", 0.9), span(0, 10, "A", 0.9), span(30, 25, "X", 0.9),
                                    span(20, 30, "C", 0.1), span(40, 50, "", 0.9), 7, "nonsense" });
    p.insert("drums", QJsonArray{ span(0, 20, "d1", 0.8) });
    p.insert("banjo", QJsonArray{ span(0, 20, "z", 0.8) });
    p.insert("bass", "nothing");
    analysis.insert("patterns", p);
    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY2(reg.ingest(analysis, "dj", 0, &error), qPrintable(error));
    MusicModeEngine engine;
    setupRig(engine);
    auto at = [&](double pos, int layer)
    {
        step(engine, reg, m_doc, qint64(pos * 1000.0), "sha1:test", pos);
        return engine.state().patterns[layer].id;
    };
    QCOMPARE(at(5.0, PatOverall), QString("A"));
    QCOMPARE(at(5.1, PatDrums), QString("d1"));
    QCOMPARE(at(5.2, PatBass), QString());
    QCOMPARE(at(15.0, PatOverall), QString("B"));
    QCOMPARE(at(25.0, PatOverall), QString());     // too uncertain
    QCOMPARE(at(27.0, PatOverall), QString());     // ends before it starts
    QCOMPARE(at(45.0, PatOverall), QString());     // no name
}

void MusicMode_Test::fogSwitch()
{
    // "use the fog machine automatically" counts in every venue
    for (bool allowed : { true, false })
    {
        m_doc->clearContents();
        MusicModeEngine engine;
        setupRig(engine);
        DirectorSettings ds = engine.settings();
        ds.allowFog = allowed;
        engine.setSettings(ds);
        SourceRegistry reg;
        QString error;
        QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
        QVERIFY2(reg.ingest(analysisMessage(), "dj", 0, &error), qPrintable(error));
        double fog = 0.0;
        for (double pos = kIntroEnd; pos < kBuildEnd + 20.0; pos += 0.05)
        {
            step(engine, reg, m_doc, qint64(pos * 1000.0), "sha1:test", pos);
            fog = qMax(fog, engine.plan().fog);
        }
        if (allowed)
            QVERIFY(fog > 0.0);
        else
            QCOMPARE(fog, 0.0);
    }
}

void MusicMode_Test::lockedChannelsStayFree()
{
    // every channel of every fixture locked once: never written, with all operator actions
    MusicModeEngine engine;
    setupRig(engine);
    const QList<RigFixtureConfig> all = engine.m_configs;
    for (quint32 part = 0; part < 3; part++)
    {
        QList<RigFixtureConfig> configs = all;
        for (RigFixtureConfig &c : configs)
        {
            c.config.allChannels = false;
            c.config.allowedChannels.clear();
            for (quint32 ch = 0; ch < m_doc->fixture(c.config.fixtureId)->channels(); ch++)
                if (ch % 3 != part)
                    c.config.allowedChannels.insert(ch);
        }
        engine.setFixtures(configs);
        SourceRegistry reg;
        QString error;
        QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
        QVERIFY2(reg.ingest(analysisMessage(), "dj", 0, &error), qPrintable(error));
        const QStringList actions{ "strobe", "blinder", "fog", "blackout", "head_test", "house_lights" };
        int written = 0;
        for (double pos = kIntroEnd; pos < kBuildEnd + 20.0; pos += 0.05)
        {
            const int turn = int(pos * 2.0) % (2 * actions.size());
            for (int a = 0; a < actions.size(); a++)
                engine.control(actions.at(a), turn == 2 * a);
            const DmxFrame frame = step(engine, reg, m_doc, qint64(pos * 1000.0), "sha1:test", pos);
            written += frame.size();
            for (const QPair<quint32, quint32> &key : frame.keys())
                QVERIFY2(key.second % 3 != part, qPrintable(QString("%1/%2").arg(key.first).arg(key.second)));
        }
        QVERIFY(written > 0);
    }

    // the dimmer belongs to the user: the colours carry the rhythm
    m_doc->clearContents();
    MusicModeEngine pars;
    QList<RigFixtureConfig> configs = eightLamps(this, &MusicMode_Test::addFixture);
    pars.setFixtures(configs);
    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY2(reg.ingest(analysisMessage(), "dj", 0, &error), qPrintable(error));
    step(pars, reg, m_doc, 1000, "sha1:test", 1.0);
    const QList<quint32> dimmer = pars.rig().fixtures().first().dimmer;
    QVERIFY(dimmer.isEmpty() == false);
    for (RigFixtureConfig &c : configs)
    {
        c.config.allChannels = false;
        for (quint32 ch = 0; ch < m_doc->fixture(c.config.fixtureId)->channels(); ch++)
            if (dimmer.contains(ch) == false)
                c.config.allowedChannels.insert(ch);
    }
    pars.setFixtures(configs);
    int low = 255, high = 0;
    for (double pos = kBuildEnd + 8.0; pos < kBuildEnd + 16.0; pos += 0.025)
    {
        const DmxFrame frame = step(pars, reg, m_doc, qint64(pos * 1000.0), "sha1:test", pos);
        int brightest = 0;
        for (DmxFrame::const_iterator it = frame.constBegin(); it != frame.constEnd(); ++it)
        {
            QVERIFY(dimmer.contains(it.key().second) == false);
            const RigHead &head = pars.rig().fixtures().first().heads.first();
            if (it.key().first == configs.first().config.fixtureId
                    && (head.red + head.green + head.blue).contains(it.key().second))
                brightest = qMax(brightest, int(it.value()));
        }
        low = qMin(low, brightest);
        high = qMax(high, brightest);
    }
    QVERIFY2(high > 150 && low < high / 2, qPrintable(QString("%1..%2").arg(low).arg(high)));
}

void MusicMode_Test::stylesFollowTheSong_data()
{
    QTest::addColumn<QJsonObject>("character");
    QTest::addColumn<bool>("drops");
    QTest::addColumn<int>("style");
    auto song = [](const char *family, double share, double dance, double angry, const char *mood)
    {
        return QJsonObject{ { "genreFamily", family }, { "genreConfidence", share }, { "danceability", dance },
                            { "aggressiveness", angry }, { "arousal", 0.55 }, { "valence", 0.6 }, { "moods", QJsonArray{ mood } } };
    };
    QTest::newRow("house") << song("HOUSE", 0.4, 0.99, 0.2, "electronic") << true << int(StyleClub);
    QTest::newRow("techno") << song("TECHNO", 0.4, 0.99, 0.5, "electronic") << true << int(StyleDark);
    QTest::newRow("trance") << song("TRANCE", 0.4, 0.95, 0.3, "electronic") << true << int(StyleMelodic);
    QTest::newRow("angry trance") << song("TRANCE", 0.4, 0.99, 0.9, "electronic") << true << int(StyleDark);
    QTest::newRow("rock") << song("ROCK", 0.3, 0.1, 0.1, "acoustic") << false << int(StyleConcert);
    QTest::newRow("hip-hop") << song("HIPHOP", 0.3, 0.8, 0.2, "party") << false << int(StyleUrban);
    QTest::newRow("reggae pop") << song("LATIN_AFRO", 0.24, 0.72, 0.03, "happy") << false << int(StylePop);
    QTest::newRow("ballad") << song("BALLAD", 0.3, 0.2, 0.0, "sad") << false << int(StyleCalm);
    QJsonObject shares = song("HOUSE", 0.4, 0.6, 0.1, "happy");
    shares.insert("families", QJsonObject{ { "ROCK", 0.7 }, { "HOUSE", 0.1 } });
    QTest::newRow("shares of the analyzer win") << shares << false << int(StyleConcert);
}

void MusicMode_Test::stylesFollowTheSong()
{
    QFETCH(QJsonObject, character);
    QFETCH(bool, drops);
    QFETCH(int, style);
    QJsonObject o = analysisMessage();
    o.insert("character", character);
    if (drops == false)
    {
        QJsonArray sections = o.value("sections").toArray();
        QJsonObject chorus = sections.at(2).toObject();
        chorus.insert("type", "CHORUS");
        sections.replace(2, chorus);
        QJsonObject verse = sections.at(1).toObject();
        verse.insert("type", "VERSE");
        sections.replace(1, verse);
        o.insert("sections", sections);
        o.remove("events");
    }
    const SongProfile p = profileSong(SourceRegistry::parseAnalysis(o));
    QCOMPARE(lightStyleName(p.style), lightStyleName(style));
    QVERIFY(p.warmth >= 0.0 && p.warmth <= 1.0 && p.bulbs >= 0.0 && p.bulbs <= 1.0);

    // every style has enough effects for every part, and all its colours exist
    for (int part = 0; part < PartBuild; part++)
    {
        int lamps = 0, moves = 0;
        for (const AnimEffect &e : lampEffects())
            lamps += (e.parts & (1u << part)) != 0 && (e.styles & (1u << style)) != 0 ? 1 : 0;
        for (const MoveEffect &e : moveEffects())
            moves += (e.parts & (1u << part)) != 0 && (e.styles & (1u << style)) != 0 ? 1 : 0;
        QVERIFY2(lamps >= 3 && moves >= 3, qPrintable(QString("part %1: %2 animations, %3 movements").arg(part).arg(lamps).arg(moves)));
    }
    for (const QString &id : stylePalettes(style))
        QVERIFY2(paletteIndex(id) >= 0, qPrintable(id));
}

/** Two drops of 16 bars with a breakdown between them. */
static QJsonObject twoDrops(QJsonObject o, double firstBars, double level)
{
    const double first = 8.0 * kBarSec, back = first + firstBars * kBarSec, build = back + 8.0 * kBarSec, last = build + 8.0 * kBarSec,
            end = last + 16.0 * kBarSec;
    QJsonArray sections;
    auto add = [&](double a, double b, const char *type)
    {
        sections << QJsonObject{ { "startSec", a }, { "endSec", b }, { "type", type }, { "confidence", 0.95 } };
    };
    add(0.0, first, "INTRO"); add(first, back, "DROP"); add(back, build, "BREAKDOWN");
    add(build, last, "BUILD"); add(last, end, "DROP"); add(end, end + 10.0, "OUTRO");
    o.insert("sections", sections);
    o.insert("events", QJsonArray{ QJsonObject{ { "type", "DROP_HIT" }, { "sec", first }, { "confidence", 0.95 } },
                                   QJsonObject{ { "type", "DROP_HIT" }, { "sec", last }, { "confidence", 0.95 } } });
    QJsonArray energy, kicks;
    for (double t = 0.0; t < end + 10.0; t += 0.5)
        energy << (t >= last && t < end ? 0.95 : (t >= first && t < back ? level : 0.35));
    for (double t = 0.0; t < end; t += kBeatSec)
        kicks << t;
    o.insert("energy", QJsonObject{ { "hopSec", 0.5 }, { "values", energy } });
    o.insert("onsets", QJsonObject{ { "kick", kicks } });
    return o;
}

void MusicMode_Test::dropsKeepAReserve()
{
    // as loud as the last one, quieter, and one that breaks off
    SongProfile p = profileSong(SourceRegistry::parseAnalysis(twoDrops(analysisMessage(), 16.0, 0.95)));
    QCOMPARE(p.powers.size(), 2);
    QCOMPARE(p.powers.at(0).role, int(DropMain));
    QCOMPARE(p.powers.at(1).role, int(DropFinal));
    QVERIFY(p.powers.at(0).power > 0.70 && p.powers.at(0).power < 0.90);
    QCOMPARE(p.powers.at(1).power, 1.0);
    const SongProfile quiet = profileSong(SourceRegistry::parseAnalysis(twoDrops(analysisMessage(), 16.0, 0.75)));
    QVERIFY(quiet.powers.at(0).power < p.powers.at(0).power);
    const SongProfile fake = profileSong(SourceRegistry::parseAnalysis(twoDrops(analysisMessage(), 8.0, 0.95)));
    QCOMPARE(fake.powers.at(0).role, int(DropFake));
    QVERIFY(fake.powers.at(0).power < 0.7);

    // the analyzer knows better
    QJsonObject told = twoDrops(analysisMessage(), 16.0, 0.95);
    QJsonArray sections = told.value("sections").toArray();
    QJsonObject first = sections.at(1).toObject(), last = sections.at(4).toObject();
    first.insert("role", "FINAL");
    last.insert("role", "MAIN");
    sections.replace(1, first);
    sections.replace(4, last);
    told.insert("sections", sections);
    p = profileSong(SourceRegistry::parseAnalysis(told));
    QCOMPARE(p.powers.at(0).power, 1.0);
    QVERIFY(p.powers.at(1).power < 0.95);

    // and the lamps show it
    MusicModeEngine engine;
    engine.setFixtures(eightLamps(this, &MusicMode_Test::addFixture));
    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY2(reg.ingest(twoDrops(analysisMessage(), 16.0, 0.95), "dj", 0, &error), qPrintable(error));
    const LampStats one = playLamps(engine, reg, m_doc, 8.5 * kBarSec, 23.5 * kBarSec);
    QVERIFY(engine.plan().escalation == 1 && engine.plan().energyBand <= 4);
    const LampStats rest = playLamps(engine, reg, m_doc, 25.0 * kBarSec, 31.0 * kBarSec);
    const LampStats two = playLamps(engine, reg, m_doc, 40.5 * kBarSec, 55.5 * kBarSec);
    QVERIFY(engine.plan().escalation == 3 && engine.plan().energyBand == 5);
    const QString text = QString("first %1, between %2, final %3").arg(one.mean).arg(rest.mean).arg(two.mean);
    QVERIFY2(one.mean < 0.93 * two.mean && one.mean > 0.5 * two.mean && rest.mean < 0.6 * one.mean, qPrintable(text));
}

void MusicMode_Test::measuredSections()
{
    // a small chorus stays small whatever its role, the final one keeps everything
    QJsonObject o = analysisMessage();
    QJsonArray sections;
    auto add = [&](double from, double to, const char *type, double intensity, const char *role)
    {
        QJsonObject s{ { "startSec", from * kBarSec }, { "endSec", to * kBarSec }, { "type", type }, { "confidence", 0.95 },
                       { "intensity", intensity } };
        if (role != NULL)
            s.insert("role", role);
        sections << s;
    };
    add(0, 8, "VERSE", 0.4, NULL); add(8, 16, "CHORUS", 0.2, "FIRST"); add(16, 24, "CHORUS", 0.95, "MAIN");
    add(24, 32, "CHORUS", 1.0, "FINAL");
    o.insert("sections", sections);
    o.remove("events");
    o.insert("character", QJsonObject{ { "families", QJsonObject{ { "BALLAD", 1.0 } } }, { "genreFamily", "BALLAD" },
                                       { "arousalPct", 0.06 }, { "halfTime", QJsonValue::Null } });
    const TrackAnalysis a = SourceRegistry::parseAnalysis(o);
    QCOMPARE(a.character.halfTime, -1);     // null means that nobody knows
    const SongProfile p = profileSong(a);
    QCOMPARE(p.powers.size(), 3);
    QVERIFY(p.powers.at(0).power < 0.5 && p.powers.at(1).power > 0.75 && p.powers.at(1).power < 0.95);
    QCOMPARE(p.powers.at(2).power, 1.0);
    QCOMPARE(p.strengthAt(4.0 * kBarSec), 0.4);
    QCOMPARE(p.strengthAt(1e6), -1.0);

    // the phrases inside a section do not cut it in two
    QJsonArray phrases;
    for (int bar = 0; bar < 32; bar += 4)
        phrases << QJsonObject{ { "startSec", bar * kBarSec }, { "endSec", (bar + 4) * kBarSec }, { "lengthBeats", 16 },
                                { "section", bar < 8 ? "VERSE" : "CHORUS" } };
    QJsonObject cut = o;
    cut.insert("phrases", phrases);
    const TrackAnalysis whole = SourceRegistry::parseAnalysis(cut);
    QCOMPARE(whole.sections.size(), a.sections.size());
    QCOMPARE(profileSong(whole).powerAt(31.0 * kBarSec), 1.0);
    QCOMPARE(profileSong(whole).strengthAt(23.0 * kBarSec), 0.95);

    // a calm orchestra gets candles, a storm does not
    for (double arousal : { 0.1, 0.45 })
    {
        o.insert("character", QJsonObject{ { "families", QJsonObject{ { "ORCHESTRAL", 1.0 } } }, { "arousalPct", arousal },
                                           { "danceability", 0.03 }, { "arousal", 0.4 } });
        QCOMPARE(lightStyleName(profileSong(SourceRegistry::parseAnalysis(o)).style),
                 lightStyleName(arousal < 0.2 ? StyleCalm : StyleConcert));
    }
    // votes for several kinds of club music count together
    o = twoDrops(analysisMessage(), 16.0, 0.95);
    o.insert("character", QJsonObject{ { "families", QJsonObject{ { "POP", 0.53 }, { "EDM", 0.29 }, { "HOUSE", 0.13 } } },
                                       { "danceability", 0.98 }, { "aggressiveness", 0.19 } });
    QVERIFY(isClubStyle(profileSong(SourceRegistry::parseAnalysis(o)).style));
}

void MusicMode_Test::beamsStayOutOfTheFirstRows()
{
    MusicModeEngine engine;
    setupRig(engine);
    const Renderer renderer;
    const double low = engine.rig().eyeLow(), high = engine.rig().eyeHigh();
    for (double y : { -3.4, -2.0, -0.6, 1.5 })
    {
        for (double z : { 2.1, 2.7, 4.0 })
        {
            RigFixture head;
            head.emitter.pos = Vec3(1.0, y, z);
            const Vec3 dj(0.0, 0.0, 1.7), t = renderer.clearOfCrowd(head, dj, engine.rig());
            if (y > 0.0)
            {
                QCOMPARE(t.z, dj.z);        // from the front the DJ may be lit
                continue;
            }
            for (double row = 0.8; row <= 4.0; row += 0.4)
            {
                const double at = z + (t.z - z) * (row - y) / (t.y - y);
                QVERIFY2(at < low || at > high, qPrintable(QString("from %1/%2 row %3: %4 m").arg(y).arg(z).arg(row).arg(at)));
            }
        }
    }
}

void MusicMode_Test::hooksPlayOnTheLamps()
{
    const double start = kBuildEnd + 8.0 * kBarSec;
    QJsonArray notes;
    for (int bar = 0; bar < 20; bar++)
        for (int i = 0; i < 4; i++)
            notes << QJsonObject{ { "sec", start + bar * kBarSec + i * kBeatSec }, { "lengthSec", 0.2 }, { "pitch", 60 + 4 * i } };
    QJsonObject o = analysisMessage();
    o.insert("hooks", QJsonArray{ QJsonObject{ { "layer", "other" }, { "startSec", start }, { "endSec", start + 20.0 * kBarSec },
                                               { "prominence", 0.9 }, { "notes", notes } } });
    const SongProfile p = profileSong(SourceRegistry::parseAnalysis(o));
    QCOMPARE(p.hooks.size(), 1);
    QCOMPARE(p.hooks.first().notes.size(), 80);
    QCOMPARE(p.hooks.first().notes.at(0).place, 0.0);
    QCOMPARE(p.hooks.first().notes.at(3).place, 1.0);

    MusicModeEngine engine;
    engine.setFixtures(eightLamps(this, &MusicMode_Test::addFixture));
    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY2(reg.ingest(o, "dj", 0, &error), qPrintable(error));
    // the same note lights the same lamps in every bar, another note other ones
    QHash<int, QHash<int, int> > lit;
    int played = 0;
    for (double pos = start - 1.0; pos < start + 20.0 * kBarSec; pos += 0.025)
    {
        step(engine, reg, m_doc, qint64(pos * 1000.0), "sha1:test", pos);
        const MusicalState &s = engine.state();
        if (engine.plan().hook.depth <= 0.0 || s.hook < 0 || s.hookSince > 0.1)
            continue;
        QVERIFY(engine.plan().lampAnim.type == AnimNone);
        played++;
        const QList<FixtureOutput> out = engine.renderer().outputs();
        int best = 0;
        for (int i = 1; i < out.size(); i++)
            if (out.at(i).intensity > out.at(best).intensity + 0.01)
                best = i;
        const RigFixture &rf = engine.rig().fixtures().at(best);
        lit[int(std::lround(3.0 * s.hookPlace))][qMin(rf.lampIndex, 7 - rf.lampIndex)]++;
    }
    QVERIFY(played > 20);
    QCOMPARE(lit.size(), 4);
    QSet<int> places;
    for (const QHash<int, int> &lamps : lit)
    {
        // (at the first note the look before still fades out)
        int best = lamps.constBegin().key(), sum = 0;
        for (auto it = lamps.constBegin(); it != lamps.constEnd(); ++it)
        {
            sum += it.value();
            if (it.value() > lamps.value(best))
                best = it.key();
        }
        QVERIFY2(lamps.value(best) >= 0.8 * sum, qPrintable(QString("%1 of %2").arg(lamps.value(best)).arg(sum)));
        places << best;
    }
    QCOMPARE(places.size(), 4);

    // older analyses: a riff that repeats in the curve of the melody stem is found, noise is not
    for (bool riff : { true, false })
    {
        QJsonObject old = analysisMessage();
        QJsonArray other, vocals;
        for (int i = 0; i < int((kDropEnd + 30.0) / 0.05); i++)
        {
            const double t = i * 0.05, inBar = std::fmod(t, kBarSec) / (kBarSec / 16.0);
            double v = 0.15;
            for (double hit : { 0.0, 3.0, 6.0, 10.0, 12.0 })
                if (inBar >= hit && inBar < hit + 1.5)
                    v = 0.9;
            other << (riff ? v : 0.5 + 0.02 * hashUnit(quint32(i)));
            vocals << 0.0;
        }
        old.insert("stems", QJsonObject{ { "hopSec", 0.05 }, { "other", other }, { "vocals", vocals }, { "drums", other }, { "bass", other } });
        const SongProfile found = profileSong(SourceRegistry::parseAnalysis(old));
        QVERIFY2(riff ? found.hooks.size() >= 8 : found.hooks.isEmpty(), qPrintable(QString::number(found.hooks.size())));
        if (riff)
            QVERIFY(found.hooks.first().notes.size() >= 16 && found.hooks.first().vocals == false);
    }
}

void MusicMode_Test::bulbsAreSlow()
{
    for (const char *family : { "BALLAD", "ROCK", "TECHNO" })
    {
        m_doc->clearContents();
        QList<RigFixtureConfig> configs = eightLamps(this, &MusicMode_Test::addFixture);
        Fixture *pack = new Fixture(m_doc);
        pack->setChannels(6);
        pack->setAddress(400);
        QVERIFY(m_doc->addFixture(pack));
        RigFixtureConfig bulbs;
        bulbs.config.fixtureId = pack->id();
        // one channel is used for something else
        bulbs.config.allChannels = false;
        bulbs.config.allowedChannels = QSet<quint32>{ 0, 1, 2, 3, 4 };
        configs << bulbs;
        MusicModeEngine engine;
        engine.setFixtures(configs);
        QJsonObject o = analysisMessage();
        QJsonObject character = o.value("character").toObject();
        character.insert("genreFamily", family);
        character.insert("genreConfidence", 0.9);
        o.insert("character", character);
        QJsonArray sections;
        const char *types[] = { "INTRO", "VERSE", "CHORUS", "BREAKDOWN", "VERSE", "CHORUS", "OUTRO" };
        for (int i = 0; i < 7; i++)
            sections << QJsonObject{ { "startSec", i * 8.0 * kBarSec }, { "endSec", (i + 1) * 8.0 * kBarSec }, { "type", types[i] } };
        o.insert("sections", sections);
        o.remove("events");
        SourceRegistry reg;
        QString error;
        QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
        QVERIFY2(reg.ingest(o, "dj", 0, &error), qPrintable(error));
        // a lamp without a definition consists of dimmers too, but is no pack of bulbs
        for (const char *name : { "LED Typhoon PAR", "MH 05 Spot", "Dimmer Box 2 (6)" })
        {
            pack->setName(name);
            Rig rig;
            rig.build(m_doc, QList<RigFixtureConfig>() << bulbs, QList<LayoutInput>(), RoomInput());
            QCOMPARE(rig.bulbCount(), QString(name).startsWith("Dimmer") ? 5 : 0);
        }
        QHash<quint32, int> last;
        int most = 0, on = 0, frames = 0;
        QSet<quint32> used;
        for (double pos = 0.0; pos < 56.0 * kBarSec; pos += 0.05)
        {
            const DmxFrame frame = step(engine, reg, m_doc, qint64(pos * 1000.0), "sha1:test", pos);
            QCOMPARE(engine.rig().bulbCount(), 5);
            int bright = 0;
            for (quint32 ch = 0; ch < 6; ch++)
            {
                const QPair<quint32, quint32> key(pack->id(), ch);
                if (ch == 5)
                {
                    QVERIFY(frame.contains(key) == false);
                    continue;
                }
                const int v = frame.value(key);
                if (last.contains(ch))
                    QVERIFY2(qAbs(v - last.value(ch)) <= 10, qPrintable(QString("%1 -> %2 at %3 s").arg(last.value(ch)).arg(v).arg(pos)));
                last.insert(ch, v);
                bright = qMax(bright, v);
                if (v > 40)
                    used.insert(ch);
            }
            most = qMax(most, bright);
            on += bright > 12 ? 1 : 0;
            frames++;
        }
        const QString text = QString("%1: up to %2, %3 % of the time").arg(family).arg(most).arg(100 * on / frames);
        if (QString(family) == "TECHNO")
            QVERIFY2(on < frames / 10, qPrintable(text));
        else
            QVERIFY2(most > 60 && on > frames / 8 && used.size() == 5, qPrintable(text));
        // the operator turns everything off
        QVERIFY(engine.control("blackout", true));
        for (int i = 0; i < 60; i++)
            step(engine, reg, m_doc, qint64(56.0 * kBarSec * 1000.0) + i * 50, "sha1:test", 40.0 + i * 0.05);
        for (const FixtureOutput &fo : engine.renderer().outputs())
            QVERIFY(fo.fixtureId != pack->id() || fo.intensity < 0.05);
    }
}

void MusicMode_Test::beamsThroughTheCrowd()
{
    // moving beams only, at 70 % at most, and never in safe mode
    MusicModeEngine engine;
    setupRig(engine);
    SourceRegistry reg;
    step(engine, reg, m_doc, 0, QString(), 0.0);
    const RigFixture *head = NULL;
    for (const RigFixture &rf : engine.rig().fixtures())
        if (rf.isMover)
            head = &rf;
    QVERIFY(head != NULL);
    for (int path : { int(PathSway), int(PathNone) })
    {
        Renderer renderer;
        MusicalState s;
        s.hasClock = s.playing = true;
        ShowPlan plan;
        plan.look = LookDrop;
        plan.headSpeed = 200.0;
        plan.audienceSweepMax = 1.0;
        plan.roles[head->role].intensity = 1.0;
        plan.move.path = PathSway;
        plan.move.zone = ZoneCrowd;
        plan.move.size = path == PathNone ? 0.0 : 1.0;      // size 0: the beam stands still
        plan.move.cycleBeats = 4.0;
        double most = 0.0;
        for (int i = 0; i < 800; i++)
        {
            s.nowMs = 1000 + i * 25;
            s.beat = i * 0.025 / s.beatSec;
            renderer.render(plan, s, engine.rig());
            for (const FixtureOutput &fo : renderer.outputs())
                if (fo.fixtureId == head->id && i > 100)
                    most = qMax(most, fo.intensity);
        }
        if (path == PathNone)
            QVERIFY2(most < 0.05, qPrintable(QString::number(most)));
        else
            QVERIFY2(most > 0.2 && most <= 0.71, qPrintable(QString::number(most)));
    }
}

/** Four LED bars like on a real stage: 1.078 m wide, hung 1.09 m apart. */
static QList<LayoutInput> barLayout(const QList<quint32> &ids)
{
    QList<LayoutInput> layout;
    for (int i = 0; i < ids.size(); i++)
    {
        LayoutInput li;
        li.fixtureId = ids.at(i);
        li.hasPosition = li.hasHeight = true;
        li.x = 0.47 + 1.09 * i;
        li.y = 4.2;
        li.z = 2.45;
        li.pitch = -90.0;
        layout << li;
    }
    return layout;
}

void MusicMode_Test::ledBarsFormOneRow()
{
    QList<RigFixtureConfig> configs;
    QList<quint32> ids;
    for (int i = 0; i < 4; i++)
    {
        Fixture *bar = addFixture("Stairville", "Show Bar Tri 18x3W RGB", "54-channel", quint32(i * 54));
        QVERIFY(bar != NULL);
        RigFixtureConfig c;
        c.config.fixtureId = bar->id();
        c.config.allChannels = true;
        configs << c;
        ids << bar->id();
    }
    RoomInput room;
    room.valid = true;
    room.stageWidth = room.stageDepth = 4.0;

    // LEDs of the first row must run from left to right without a jump
    auto runsAcross = [](const Rig &rig, int cells)
    {
        QMap<double, double> places;
        for (int i : rig.pixelFields().first().bars)
            for (const RigHead &h : rig.fixtures().at(i).heads)
                places.insert(h.emitter.fx, h.emitter.pos.x);
        if (places.size() != cells)
            return false;
        double before = -1e9;
        for (double x : places)
        {
            if (x <= before || (before > -1e8 && x - before > 0.12))
                return false;
            before = x;
        }
        return true;
    };
    Rig rig;
    QList<LayoutInput> layout = barLayout(ids);
    rig.build(m_doc, configs, layout, room);
    QCOMPARE(rig.pixelFields().size(), 1);
    QCOMPARE(rig.pixelFields().first().cells, 72);
    QCOMPARE(rig.pixelFields().first().lines, 1);
    QVERIFY(runsAcross(rig, 72));
    QCOMPARE(rig.lampCount(), 0);   // the row is no part of the lamp animations
    QVERIFY(rig.summary().join("\n").contains("4 bars = 72 LEDs"));

    // a bar that hangs the other way round is still played from left to right
    layout[2].yaw = 180.0;
    rig.build(m_doc, configs, layout, room);
    QCOMPARE(rig.pixelFields().size(), 1);
    QVERIFY(runsAcross(rig, 72));

    // a real gap splits the row, small inaccuracies do not
    layout = barLayout(ids);
    layout[1].x += 0.15;
    layout[2].z += 0.05;
    rig.build(m_doc, configs, layout, room);
    QCOMPARE(rig.pixelFields().size(), 1);
    layout[3].x += 1.0;
    rig.build(m_doc, configs, layout, room);
    QCOMPARE(rig.pixelFields().size(), 2);
    QCOMPARE(rig.lampCount(), 1);

    // two bars above two bars: a matrix
    layout = barLayout(ids);
    for (int i = 2; i < 4; i++)
    {
        layout[i].x -= 2.18;
        layout[i].z -= 0.3;
    }
    rig.build(m_doc, configs, layout, room);
    QCOMPARE(rig.pixelFields().size(), 1);
    QCOMPARE(rig.pixelFields().first().cells, 36);
    QCOMPARE(rig.pixelFields().first().lines, 2);
    QCOMPARE(rig.fixtures().at(0).heads.first().emitter.line, 1);

    // nobody knows where they hang: every bar for itself
    rig.build(m_doc, configs, QList<LayoutInput>(), RoomInput());
    QCOMPARE(rig.pixelFields().size(), 4);
    QCOMPARE(rig.lampCount(), 4);
}

void MusicMode_Test::pixelShowsUseEveryLed()
{
    for (int type = ShowNone + 1; type < ShowCount; type++)
    {
        QVERIFY(pixelShowName(type).isEmpty() == false);
        for (int cells : { 8, 18, 72 })
        {
            for (int mode = 0; mode < 4; mode++)
            {
                PixelCard card;
                card.type = type;
                card.beats = type == ShowTheatre ? 0.25 : 2.0;
                card.density = 0.3 + 0.2 * mode;
                card.mirror = (mode & 1) != 0;
                card.reverse = (mode & 2) != 0;
                card.seed = 11;
                QVector<double> high(cells, 0.0), low(cells, 1.0);
                for (double beat = 0.0; beat < 96.0; beat += 0.07)
                {
                    PixelMusic music;
                    music.beat = beat;
                    music.energy = music.level = 0.8;
                    music.bass = music.melody = 0.5 + 0.5 * std::sin(beat);
                    music.kick = beat - std::floor(beat);
                    music.snare = music.hat = std::fmod(beat + 1.0, 2.0);
                    for (int k = 0; k < 4 && beat >= k; k++)
                        music.kicks << std::floor(beat) - k;
                    music.snares << beat - music.snare;
                    card.progress = beat / 96.0;
                    for (int i = 0; i < cells; i++)
                    {
                        const PixelLight light = pixelShow(card, PixelPlace((i + 0.5) / cells, cells), music);
                        QVERIFY(light.level >= 0.0 && light.level <= 1.0);
                        QVERIFY(light.white >= 0.0 && light.white <= 1.0);
                        QVERIFY2(light.colour >= -0.001 && light.colour <= 2.401, qPrintable(pixelShowName(type)));
                        high[i] = qMax(high[i], light.level);
                        low[i] = qMin(low[i], light.level);
                    }
                }
                for (int i = 0; i < cells; i++)
                {
                    const QString what = QString("%1: LED %2 of %3, mode %4, %5..%6").arg(pixelShowName(type)).arg(i)
                            .arg(cells).arg(mode).arg(low.at(i)).arg(high.at(i));
                    QVERIFY2(high.at(i) > 0.5, qPrintable(what));
                    QVERIFY2(high.at(i) - low.at(i) > 0.25, qPrintable(what));
                }
            }
        }
    }
}

void MusicMode_Test::ledRowPlaysTheSong()
{
    MusicModeEngine engine;
    QList<RigFixtureConfig> configs;
    QList<quint32> ids;
    for (int i = 0; i < 4; i++)
    {
        RigFixtureConfig c;
        c.config.fixtureId = addFixture("Stairville", "Show Bar Tri 18x3W RGB", "54-channel", quint32(i * 54))->id();
        c.config.allChannels = true;
        configs << c;
        ids << c.config.fixtureId;
    }
    RoomInput room;
    room.valid = true;
    room.stageWidth = room.stageDepth = 4.0;
    engine.setFixtures(configs);
    engine.setLayout(barLayout(ids), room);
    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY2(reg.ingest(analysisMessage(), "dj", 0, &error), qPrintable(error));

    QMap<int, QSet<int> > shows;
    QMap<int, double> light, frames;
    int before = ShowNone, repeated = 0, flashes = 0;
    int across = 0, dropFrames = 0;
    for (double pos = 0.5; pos < kDropEnd; pos += 0.033)
    {
        const DmxFrame frame = step(engine, reg, m_doc, qint64(pos * 1000.0), "sha1:test", pos);
        const int section = engine.state().section;
        const PixelCard &card = engine.plan().pixelShow;
        flashes = qMax(flashes, engine.renderer().flashesLastSecond(qint64(pos * 1000.0)));
        if (card.type == ShowNone)
            continue;
        shows[section].insert(card.type);
        if (card.type != before)
            repeated = 0;
        repeated++;
        before = card.type;
        if (section != SecBuild)
            QVERIFY2(repeated * 0.033 < 8.5 * kBarSec, qPrintable(pixelShowName(card.type)));
        // does every bar show something else, or the same as its neighbour?
        QVector<QVector<int> > bars;
        double sum = 0;
        for (quint32 id : ids)
        {
            QVector<int> values;
            for (quint32 ch = 0; ch < 54; ch++)
            {
                values << frame.value(qMakePair(id, ch));
                sum += values.last();
            }
            bars << values;
        }
        light[section] += sum;
        frames[section] += 1.0;
        if (section == SecDrop)
        {
            dropFrames++;
            across += bars.at(0) != bars.at(1) ? 1 : 0;
        }
    }
    QVERIFY2(shows.value(SecDrop).size() >= 6, qPrintable(QString::number(shows.value(SecDrop).size())));
    QVERIFY(shows.value(SecBuild).size() >= 2);
    QVERIFY(shows.value(SecIntro).size() >= 1);
    QVERIFY(dropFrames > 0);
    QVERIFY2(across > 0.8 * dropFrames, qPrintable(QString("%1 of %2").arg(across).arg(dropFrames)));
    QVERIFY(light.value(SecIntro) / frames.value(SecIntro) < 0.8 * light.value(SecDrop) / frames.value(SecDrop));
    QVERIFY(flashes <= 3);
}

void MusicMode_Test::sectionColours()
{
    auto distance = [](const LightColor &a, const LightColor &b)
    {
        return a.isWhite() || b.isWhite() ? 0.0 : qAbs(hueDelta(a.hue, b.hue));
    };
    auto related = [&](const Palette &a, const Palette &b)
    {
        double best = 360.0;
        for (const LightColor &x : { a.p1, a.p2, a.p3 })
            for (const LightColor &y : { b.p1, b.p2, b.p3 })
                best = qMin(best, distance(x, y));
        return best;
    };
    QList<Palette> songs = paletteLibrary();
    // the key only chooses among the colours of the style
    QSet<QString> byKey;
    for (const char *key : { "1A", "3B", "5A", "7B", "9A", "11B" })
    {
        const QString id = paletteLibrary().at(choosePalette(0.5, 0.5, 0.7, StyleConcert, StyleConcert, 0.0, QStringList(), 5, -1, keyHue(key))).id;
        QVERIFY2(stylePalettes(StyleConcert).contains(id), qPrintable(id));
        byKey << id;
    }
    QVERIFY(byKey.size() >= 3);
    QCOMPARE(keyHue(QString()), -1.0);
    for (const Palette &song : songs)
    {
        for (int style = 0; style < StyleCount; style++)
        {
            const QVector<Palette> all = sectionPalettes(song, 0.5, 0.7, 0.5, style, 5);
            const QVector<Palette> again = sectionPalettes(song, 0.5, 0.7, 0.5, style, 5);
            QCOMPARE(int(all.size()), int(SecCount));
            QSet<QString> looks;
            for (int section = 0; section < SecCount; section++)
            {
                const Palette &p = all.at(section);
                const QString what = QString("%1 %2 -> %3").arg(song.id, sectionName(section), p.id);
                QVERIFY2(p.isValid(), qPrintable(what));
                QCOMPARE(p.p1.hue, again.at(section).p1.hue);
                QVERIFY2(related(p, song) <= 40.0, qPrintable(what));
                looks << p.p1.toRgb().name() + p.p2.toRgb().name() + p.p3.toRgb().name();
            }
            // the song keeps its own colours where it is itself
            QCOMPARE(all.at(SecVerse).p1.hue, song.p1.hue);
            QCOMPARE(all.at(SecGroove).p2.hue, song.p2.hue);
            QVERIFY2(looks.size() >= (song.rainbow ? 3 : 5), qPrintable(song.id));
        }
    }

    // the show uses them, a locked palette stays the same
    for (bool locked : { false, true })
    {
        MusicModeEngine engine;
        setupRig(engine);
        DirectorSettings ds = engine.settings();
        if (locked)
            ds.paletteLock = "SUNSET";
        engine.setSettings(ds);
        SourceRegistry reg;
        QString error;
        QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
        QVERIFY2(reg.ingest(analysisMessage(), "dj", 0, &error), qPrintable(error));
        QMap<int, QString> colours;
        for (double pos = 0.5; pos < kDropEnd; pos += 0.05)
        {
            step(engine, reg, m_doc, qint64(pos * 1000.0), "sha1:test", pos);
            const Palette &p = engine.plan().palette;
            const QString now = p.p1.toRgb().name() + p.p2.toRgb().name() + p.p3.toRgb().name();
            const int section = engine.state().section;
            if (colours.contains(section))
                QCOMPARE(now, colours.value(section));
            colours.insert(section, now);
        }
        QVERIFY(colours.contains(SecIntro) && colours.contains(SecBuild) && colours.contains(SecDrop));
        QCOMPARE(colours.value(SecIntro) == colours.value(SecDrop), locked);
        QCOMPARE(colours.value(SecBuild) == colours.value(SecDrop), locked);
        m_doc->clearContents();
    }
}

void MusicMode_Test::audienceBehindTheOrigin()
{
    // the stage lies between its front edge and the back wall, wherever the
    // audience stands
    for (double sign : { 1.0, -1.0 })
    {
        RoomInput room;
        room.valid = true;
        room.stageWidth = 4.0;
        room.stageDepth = 3.0;
        room.audienceSign = sign;
        RigFixtureConfig c;
        c.config.fixtureId = addFixture("Showtec", "Compact Par 18 MKII", "6 Channel", 0)->id();
        c.config.allChannels = true;
        Rig rig;
        rig.build(m_doc, QList<RigFixtureConfig>() << c, QList<LayoutInput>(), room);
        const double front = sign > 0 ? 3.0 : 0.0;
        QCOMPARE(rig.toConcept(Vec3(2.0, front, 0.0)).y, 0.0);
        QCOMPARE(rig.toConcept(Vec3(2.0, 1.5, 0.0)).y, -1.5);
        QCOMPARE(rig.toConcept(Vec3(2.0, front + sign, 0.0)).y, 1.0);
        m_doc->clearContents();
    }
}

void MusicMode_Test::riserStrobe_data()
{
    QTest::addColumn<QString>("kicks");
    QTest::addColumn<bool>("strobe");
    QTest::addColumn<bool>("limit");
    QTest::addColumn<int>("venue");
    QTest::newRow("double, limit") << "double" << true << true << int(VenueClub);
    QTest::newRow("double, no limit") << "double" << true << false << int(VenueClub);
    QTest::newRow("roll, no limit") << "roll" << true << false << int(VenueClub);
    QTest::newRow("roll, limit") << "roll" << true << true << int(VenueClub);
    QTest::newRow("no kicks, limit") << "none" << true << true << int(VenueClub);
    QTest::newRow("no kicks, no limit") << "none" << true << false << int(VenueClub);
    QTest::newRow("claps, limit") << "claps" << true << true << int(VenueClub);
    QTest::newRow("claps, no limit") << "claps" << true << false << int(VenueClub);
    QTest::newRow("drums stop early") << "early" << true << false << int(VenueClub);
    QTest::newRow("single hit after the riser") << "single" << true << false << int(VenueClub);
    QTest::newRow("snare roll") << "snare" << true << false << int(VenueClub);
    QTest::newRow("break before the drop") << "break" << true << false << int(VenueClub);
    QTest::newRow("no limit, but not in a club") << "double" << true << false << int(VenueEvent);
    QTest::newRow("strobe switched off") << "double" << false << false << int(VenueClub);
}

void MusicMode_Test::riserStrobe()
{
    QFETCH(QString, kicks);
    QFETCH(bool, strobe);
    QFETCH(bool, limit);
    QFETCH(int, venue);
    MusicModeEngine engine;
    setupRig(engine);
    DirectorSettings ds = engine.settings();
    ds.venue = venue;
    ds.allowStrobe = strobe;
    ds.riserFlashLimit = limit;
    ds.maxStrobeSec = 3.5;
    engine.setSettings(ds);

    // kicks of the riser: quarters, eighths in the last eight beats, with
    // "roll" sixteenths in the last four. "claps" are no riser: every other beat
    QJsonArray array;
    QVector<double> times;
    const double stop = kBuildEnd - (kicks == "break" ? 2.4 * kBeatSec : kicks == "single" ? 3.4 * kBeatSec
                                                      : kicks == "early" ? 7.6 * kBeatSec : 0.01);
    for (double left = std::round((kBuildEnd - kIntroEnd) / kBeatSec); kicks != "none" && kBuildEnd - left * kBeatSec < stop;)
    {
        times << kBuildEnd - left * kBeatSec;
        left -= kicks == "claps" ? 2.0 : (left > 8.01 ? 1.0 : ((kicks == "roll" || kicks == "snare") && left < 4.01 ? 0.25 : 0.5));
    }
    if (kicks == "single")
        times << kBuildEnd - 0.5 * kBeatSec;
    for (double t : times)
        array << t;
    QJsonObject message = analysisMessage();
    message.insert("onsets", QJsonObject{ { kicks == "snare" ? "snare" : "kick", array } });

    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY2(reg.ingest(message, "dj", 0, &error), qPrintable(error));
    QVector<double> hits;
    double middle = 0, before = 0, dropPeak = 0;
    int nMiddle = 0, nBefore = 0, animated = 0;
    const double frame = 0.02;
    for (double pos = kIntroEnd - 2.0; pos < kBuildEnd + 0.4; pos += frame)
    {
        step(engine, reg, m_doc, qint64(pos * 1000.0), "sha1:test", pos);
        for (const Accent &a : engine.plan().accents)
            if (a.name == "RISER_KICK")
                hits << pos;
        if (pos > kBuildEnd)
            dropPeak = qMax(dropPeak, brightest(engine));
        if (engine.state().section != SecBuild || engine.plan().look != LookBuild)
            continue;
        QVERIFY(engine.plan().roles[RoleStrobe].strobeHz <= 0.0);   // no strobe apart from the kicks
        const double level = engine.plan().roles[RoleWash].intensity;
        const double left = kBuildEnd - pos;
        animated += engine.plan().lampAnim.type != AnimNone ? 1 : 0;
        if (left > 5.0 && left < 8.0) { middle += level; nMiddle++; }
        if (left > 1.0 && left < 2.0) { before += level; nBefore++; }
    }
    QVERIFY(nMiddle > 0 && nBefore > 0 && animated > 0);
    QVERIFY2(dropPeak > 0.85, qPrintable(QString::number(dropPeak)));    // the drop gets its flash
    // no riser, no strobe
    if (strobe == false || kicks == "none" || kicks == "claps" || kicks == "early")
    {
        QVERIFY2(hits.isEmpty(), qPrintable(QString::number(hits.size())));
        return;
    }
    // a light dip, not a black hole
    const double dip = (before / nBefore) / (middle / nMiddle);
    QVERIFY2(dip > 0.6 && dip < 0.9, qPrintable(QString::number(dip)));

    // how many flashes within any second
    auto most = [&hits](double from, double to)
    {
        int max = 0;
        for (int i = 0; i < hits.size(); i++)
        {
            int n = 0;
            for (int k = i; k < hits.size() && hits.at(k) - hits.at(i) < 1.0; k++)
                n++;
            if (hits.at(i) >= from && hits.at(i) < to)
                max = qMax(max, n);
        }
        return max;
    };
    const bool free = limit == false && venue == VenueClub;
    const QString text = QString("%1 flashes, at most %2 per second").arg(hits.size()).arg(most(0, 1e9));
    QVERIFY2(hits.size() >= 6, qPrintable(text));
    QVERIFY2(most(0, 1e9) <= (free ? 10 : 3), qPrintable(text));
    // every flash has its kick, whatever the limit is
    for (double hit : hits)
    {
        double nearest = 9;
        for (double t : times)
            nearest = qMin(nearest, qAbs(hit - t));
        QVERIFY2(nearest <= frame, qPrintable(QString("%1 s before the drop: %2 s off").arg(kBuildEnd - hit).arg(nearest)));
    }
    // the last beat stays dark, and the strobe gets faster
    const double early = (hits.at(hits.size() / 3) - hits.first()) / (hits.size() / 3);
    const double late = (hits.last() - hits.at(hits.size() * 2 / 3)) / (hits.size() - 1 - hits.size() * 2 / 3);
    QVERIFY(hits.last() < kBuildEnd - kBeatSec);
    if (free == false)
        return;     // three per second: a steady flash on the beat
    QVERIFY2(late < early - 0.01, qPrintable(QString("%1 s, then %2 s").arg(early).arg(late)));
    QVERIFY2(most(0, 1e9) >= (kicks == "roll" || kicks == "snare" ? 7 : 4), qPrintable(text));
    // in the last bars every kick has its flash
    int expected = 0, found = 0;
    for (double t : times)
        expected += t > kBuildEnd - 3.0 && t < kBuildEnd - 1.15 * kBeatSec ? 1 : 0;
    for (double hit : hits)
        found += hit > kBuildEnd - 3.0 - 0.005 ? 1 : 0;
    QVERIFY2(qAbs(found - expected) <= 1, qPrintable(QString("%1 flashes for %2 kicks").arg(found).arg(expected)));
}

void MusicMode_Test::plannedDropHit()
{
    MusicModeEngine engine;
    setupRig(engine);
    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY2(reg.ingest(analysisMessage(), "dj", 0, &error), qPrintable(error));

    bool sawBuild = false, sawHit = false, sawDrive = false, sawBlinderOrStrobe = false;
    int hitFrames = 0;
    qint64 now = 10;
    const double start = kIntroEnd - 4.0;
    for (double pos = start; pos < kBuildEnd + 8.0; pos += 0.033)
    {
        step(engine, reg, m_doc, now, "sha1:test", pos);
        now += 33;
        const ShowPlan &p = engine.plan();
        const MusicalState &s = engine.state();
        if (pos > kIntroEnd + 1.0 && pos < kBuildEnd - 0.5)
        {
            QCOMPARE(s.section, int(SecBuild));
            if (p.look == LookBuild)
                sawBuild = true;
        }
        for (const Accent &a : p.accents)
        {
            if (a.name.startsWith("DROP_HIT"))
            {
                sawHit = true;
                hitFrames++;
                // the hit lands on the drop downbeat, never late
                QVERIFY2(qAbs(pos - kBuildEnd) < 0.25 * kBeatSec + 0.05,
                         qPrintable(QString("hit at %1").arg(pos)));
            }
            if (a.kind == AccBlinder || a.kind == AccStrobe)
                sawBlinderOrStrobe = true;
        }
        if (pos > kBuildEnd + 2.0)
        {
            QCOMPARE(s.section, int(SecDrop));
            QVERIFY(s.tier >= T2);
            if (p.look == LookDrop && p.lookLabel == "DROP_DRIVE")
                sawDrive = true;
            QVERIFY(p.energyBand >= 4);
        }
    }
    QVERIFY(sawBuild);
    QVERIFY(sawHit);
    QCOMPARE(hitFrames, 1); // exactly one hit per drop
    QVERIFY(sawDrive);
    Q_UNUSED(sawBlinderOrStrobe)
    QVERIFY(engine.renderer().flashesLastSecond(now) <= 3);
}

void MusicMode_Test::strobeRespectsFlashCap()
{
    MusicModeEngine engine;
    setupRig(engine);
    SourceRegistry reg;
    for (qint64 t = 0; t < 500; t += 33)
        step(engine, reg, m_doc, t, QString(), 0.0);

    QVERIFY(engine.control("strobe", true));
    QList<qint64> flashes;
    double prev = 0.0, trough = 0.0;
    bool armed = true;
    quint32 nerveId = 0;
    for (const RigFixture &rf : engine.rig().fixtures())
        if (rf.role == RoleStrobe)
            nerveId = rf.id;
    QVERIFY(nerveId != 0);
    int maxPerSecond = 0;
    for (qint64 t = 500; t < 5000; t += 20)
    {
        step(engine, reg, m_doc, t, QString(), 0.0);
        double level = 0;
        for (const FixtureOutput &fo : engine.renderer().outputs())
            if (fo.fixtureId == nerveId)
                level = fo.whiteBar; // the white bar is the large-area flash emitter
        if (armed && level >= trough + 0.5)
        {
            flashes << t;
            armed = false;
        }
        else if (armed == false && level <= 0.1)
        {
            armed = true;
            trough = level;
        }
        if (armed)
            trough = qMin(trough, level);
        prev = level;
        int n = 0;
        for (qint64 f : flashes)
            if (t - f < 1000)
                n++;
        maxPerSecond = qMax(maxPerSecond, n);
    }
    Q_UNUSED(prev)
    QVERIFY2(flashes.size() >= 2, "the held strobe must flash");
    QVERIFY2(maxPerSecond <= 3, qPrintable(QString("%1 flashes per second").arg(maxPerSecond)));

    // max 4 s, then a forced pause
    QVERIFY(engine.director().strobeHeld() == false);
}

void MusicMode_Test::blackoutKeepsAmbientFloor()
{
    MusicModeEngine engine;
    setupRig(engine);
    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY2(reg.ingest(analysisMessage(), "dj", 0, &error), qPrintable(error));
    const double start = kBuildEnd + 4.0;
    for (qint64 t = 0; t < 1000; t += 33)
        step(engine, reg, m_doc, t, "sha1:test", start + t / 1000.0);
    QVERIFY(engine.control("blackout", true));
    for (qint64 t = 1000; t < 1500; t += 33)
        step(engine, reg, m_doc, t, "sha1:test", start + t / 1000.0);
    QVERIFY(engine.director().blackout());

    for (const FixtureOutput &fo : engine.renderer().outputs())
    {
        const RigFixture *rf = NULL;
        for (const RigFixture &r : engine.rig().fixtures())
            if (r.id == fo.fixtureId)
                rf = &r;
        QVERIFY(rf != NULL);
        if (rf->role == RoleAtmos)
            continue;
        if (fo.intensity > 0.0)
        {
            const bool floorRole = rf->role == RoleAmbient
                    || (engine.rig().hasRole(RoleAmbient) == false && rf->role == RoleWash);
            QVERIFY2(floorRole, qPrintable(QString("fixture %1 lit in blackout").arg(rf->name)));
            QVERIFY(fo.intensity <= 0.2);
        }
        QCOMPARE(fo.whiteBar, 0.0);
    }

    // full blackout: everything dark
    DirectorSettings ds = engine.settings();
    ds.fullBlackout = true;
    engine.setSettings(ds);
    QVERIFY(engine.control("blackout", true));
    for (qint64 t = 1500; t < 1700; t += 33)
        step(engine, reg, m_doc, t, "sha1:test", start + t / 1000.0);
    for (const FixtureOutput &fo : engine.renderer().outputs())
    {
        bool atmos = false;
        for (const RigFixture &r : engine.rig().fixtures())
            if (r.id == fo.fixtureId && r.role == RoleAtmos)
                atmos = true;
        if (atmos == false)
            QCOMPARE(fo.intensity, 0.0);
    }

    QVERIFY(engine.control("blackout", false));
    QVERIFY(engine.director().blackout() == false);
    QVERIFY(engine.control("unknown_action", true) == false);
}

void MusicMode_Test::showStateJson()
{
    MusicModeEngine engine;
    setupRig(engine);
    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY(reg.ingest(analysisMessage(), "dj", 0, &error));
    qint64 now = 0;
    for (double pos = kBuildEnd + 2.0; pos < kBuildEnd + 4.0; pos += 0.033, now += 33)
        step(engine, reg, m_doc, now, "sha1:test", pos);

    const QJsonObject st = engine.showStateJson();
    QCOMPARE(st.value("section").toString(), QString("DROP"));
    QVERIFY(st.value("energyBand").toInt() >= 4);
    QVERIFY(st.value("look").toString().startsWith("DROP"));
    QVERIFY(st.value("palette").toObject().value("colors").toArray().size() == 4);
    QVERIFY(qAbs(st.value("bpm").toDouble() - kBpm) < 0.5);
    QCOMPARE(st.value("fixtures").toInt(), 5);
}

void MusicMode_Test::genreFallbackIgnoresBreakdowns()
{
    // a dance track without genre info, with a long quiet breakdown
    QJsonObject msg = analysisMessage();
    msg.remove("character");
    QJsonArray energy;
    for (double t = 0.0; t < kDropEnd + 30.0; t += 0.5)
        energy << ((t >= kIntroEnd && t < kBuildEnd) ? 0.15 : 0.85);
    QJsonObject en;
    en.insert("hopSec", 0.5);
    en.insert("values", energy);
    msg.insert("energy", en);

    MusicModeEngine engine;
    setupRig(engine);
    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY2(reg.ingest(msg, "dj", 0, &error), qPrintable(error));

    qint64 now = 0;
    for (double pos = 0.0; pos < kBuildEnd; pos += 0.1, now += 100)
    {
        step(engine, reg, m_doc, now, "sha1:test", pos);
        QVERIFY2(engine.state().genre != GenreBallad && engine.state().genre != GenreAmbient,
                 qPrintable(QString("genre %1 at %2 s")
                            .arg(genreName(engine.state().genre)).arg(pos)));
    }
}

void MusicMode_Test::duplicateTrackUsesHigherPriority()
{
    // SongRequest pushes (player, 80) while the legacy pull fallback (70) still
    // reports the same song with a stale position: the push source must win
    MusicModeEngine engine;
    setupRig(engine);
    SourceRegistry reg;
    QString error;
    QJsonObject h = hello("push");
    QJsonObject src = h.value("source").toObject();
    src.insert("kind", "player");
    h.insert("source", src);
    QVERIFY(reg.ingest(h, QString(), 0, &error));
    QVERIFY(reg.ingest(analysisMessage(), "push", 0, &error));
    reg.registerSource(legacySongRequestSourceId(), "SongRequest", "player", 70, 0);

    qint64 now = 0;
    for (int i = 0; i < 30; i++, now += 33)
    {
        const double pos = 50.0 + now / 1000.0;
        reg.ingest(deckState("sha1:test", pos, true), "push", now);
        DeckState legacy;
        legacy.deck = 1;
        legacy.playing = true;
        legacy.positionSec = 10.0 + now / 1000.0;
        legacy.bpm = kBpm;
        legacy.trackId = "sha1:test";
        reg.setDeckState(legacySongRequestSourceId(), legacy, now);
        engine.render(m_doc, reg, now, reg.takeEvents(), reg.takeControls(), LiveFeatures());
    }
    QCOMPARE(engine.state().lightingMaster.sourceId, QString("push"));
    QVERIFY2(qAbs(engine.state().positionSec - (50.0 + (now - 33) / 1000.0)) < 0.2,
             qPrintable(QString::number(engine.state().positionSec)));
}


/** Write a ZIP with STORED entries (enough for package tests). */
static bool writeStoredZip(const QString &path, const QList<QPair<QString, QByteArray> > &files)
{
    QFile f(path);
    if (f.open(QIODevice::WriteOnly) == false)
        return false;
    auto le16 = [](QByteArray &b, quint16 v) { b.append(char(v & 0xff)); b.append(char(v >> 8)); };
    auto le32 = [](QByteArray &b, quint32 v)
    { for (int i = 0; i < 4; i++) b.append(char((v >> (8 * i)) & 0xff)); };
    QByteArray out, cd;
    for (const QPair<QString, QByteArray> &e : files)
    {
        const QByteArray name = e.first.toUtf8();
        const quint32 crc = MusicMode::crc32(e.second);
        const quint32 offset = quint32(out.size());
        le32(out, 0x04034b50u); le16(out, 20); le16(out, 0x0800); le16(out, 0);
        le16(out, 0); le16(out, 0); le32(out, crc);
        le32(out, quint32(e.second.size())); le32(out, quint32(e.second.size()));
        le16(out, quint16(name.size())); le16(out, 0);
        out.append(name);
        out.append(e.second);
        le32(cd, 0x02014b50u); le16(cd, 20); le16(cd, 20); le16(cd, 0x0800); le16(cd, 0);
        le16(cd, 0); le16(cd, 0); le32(cd, crc);
        le32(cd, quint32(e.second.size())); le32(cd, quint32(e.second.size()));
        le16(cd, quint16(name.size())); le16(cd, 0); le16(cd, 0); le16(cd, 0); le16(cd, 0);
        le32(cd, 0); le32(cd, offset);
        cd.append(name);
    }
    const quint32 cdOffset = quint32(out.size());
    out.append(cd);
    le32(out, 0x06054b50u); le16(out, 0); le16(out, 0);
    le16(out, quint16(files.size())); le16(out, quint16(files.size()));
    le32(out, quint32(cd.size())); le32(out, cdOffset); le16(out, 0);
    return f.write(out) == out.size();
}

static QByteArray lightshowManifest(bool withLightshow)
{
    QJsonObject m;
    m.insert("format", "stem-mixer-package");
    m.insert("format_version", 1);
    m.insert("title", "Test Artist - Test Anthem");
    m.insert("duration", 120.0);
    QJsonObject a;
    a.insert("bpm", 127.0);
    a.insert("beat_offset", 0.43);
    a.insert("time_signature", QJsonArray{ 4, 4 });
    a.insert("key", QJsonObject{ { "tonic", 3 }, { "mode", "minor" }, { "name", "Eb minor" } });
    a.insert("edited", false);
    m.insert("analysis", a);
    m.insert("groups", QJsonArray{ QJsonObject{ { "id", "drums" }, { "role", "drums" },
                                                { "stems", QJsonArray{ QJsonObject{ { "id", "drums/kick" },
                                                  { "file", "stems/drums__kick.flac" } } } } } });
    m.insert("checksums", QJsonObject{ { "stems/drums__kick.flac", "00ff" } });
    if (withLightshow)
    {
        m.insert("lightshow", QJsonObject{ { "file", "lightshow.json" }, { "format_version", 1 }, { "tier", 3 },
                                           { "mix", QJsonObject{ { "file", "mix/mix.flac" }, { "codec", "flac" },
                                                                 { "sample_rate", 44100 } } } });
    }
    return QJsonDocument(m).toJson();
}

static QByteArray lightshowJson()
{
    QJsonObject track;
    track.insert("id", "sha256:feedbeef");
    track.insert("ids", QJsonArray{ "isrc:DEUM71234567", "chromaprint:abc" });
    track.insert("title", "Test Anthem");
    track.insert("artist", "Test Artist");
    track.insert("durationSec", 120.0);
    track.insert("bpm", 128.0);
    track.insert("key", "8A");
    QJsonObject an;
    an.insert("tier", 3);
    an.insert("beatGrid", QJsonObject{ { "bpm", 128.0 }, { "firstBeatSec", 0.0 }, { "beatsPerBar", 4 } });
    an.insert("sections", QJsonArray{
                  QJsonObject{ { "startSec", 0.0 }, { "endSec", 30.0 }, { "type", "INTRO" } },
                  QJsonObject{ { "startSec", 30.0 }, { "endSec", 45.0 }, { "type", "BUILD" } },
                  QJsonObject{ { "startSec", 45.0 }, { "endSec", 105.0 }, { "type", "DROP" } },
                  QJsonObject{ { "startSec", 105.0 }, { "endSec", 120.0 }, { "type", "OUTRO" } } });
    an.insert("events", QJsonArray{ QJsonObject{ { "type", "DROP_HIT" }, { "sec", 45.0 }, { "confidence", 0.97 } } });
    QJsonArray energy;
    for (int i = 0; i < 240; i++)
        energy << (i >= 90 && i < 210 ? 0.95 : 0.35);
    an.insert("energy", QJsonObject{ { "hopSec", 0.5 }, { "values", energy } });
    an.insert("onsets", QJsonObject{ { "kick", QJsonArray{ 45.0, 45.46875, 45.9375 } } });
    an.insert("character", QJsonObject{ { "genreFamily", "HOUSE" }, { "arousal", 0.8 }, { "valence", 0.6 } });
    QJsonObject doc;
    doc.insert("format", "stem-mixer-lightshow");
    doc.insert("format_version", 1);
    doc.insert("track", track);
    doc.insert("analysis", an);
    doc.insert("annotations", QJsonObject{ { "annotations", QJsonArray{ "NOSTROBE", "PALETTE:UV_NIGHT" } } });
    return QJsonDocument(doc).toJson();
}

void MusicMode_Test::inflateVectors()
{
    // raw DEFLATE streams made with zlib (wbits -15)
    const QByteArray expected("{\"format\":\"stem-mixer-lightshow\"}");
    static const char fixedData[] =
        "\xab\x56\x4a\xcb\x2f\xca\x4d\x2c\x51\xb2\x52\x2a\x2e\x49\xcd\xd5\xcd\xcd\xac\x48\x2d\xd2\xcd\xc9\x4c\xcf\x28\x29\xce\xc8\x2f\x57\xaa\x05\x00";
    static const char storedData[] =
        "\x01\x21\x00\xde\xff\x7b\x22\x66\x6f\x72\x6d\x61\x74\x22\x3a\x22\x73\x74\x65\x6d\x2d\x6d\x69\x78\x65\x72\x2d\x6c\x69\x67\x68\x74\x73\x68\x6f\x77\x22\x7d";
    static const char dynamicData[] =
        "\xed\x96\x4f\x6b\x02\x31\x14\xc4\xbf\x8a\xe4\x2c\x92\xe4\xbd\x97\xbc\xf4\xec\x5d\x69\x8f\xc5\x83\x48\x68\x0b\x45\x45\x57\x41\x16\xbf\x7b\xb3\x23\x5e\xe5\x5d\x0b\xb9\xec\xec\x9f\x99\xdf\x32\x73\xca\xe8\xea\xbe\x9e\xbe\x6e\xee\x6d\x36\xba\xef\xc3\xf1\xa3\xee\xda\xad\x5f\xc8\x7c\xe6\xae\xdb\xdf\x4b\x3d\xb7\xc7\x4f\xbf\xf0\xf3\xf6\xd2\xc7\x0c\x11\x86\x68\x98\x24\x78\x85\x90\x40\x52\x84\x68\x99\x24\x86\x04\x61\x82\x20\x1d\x0b\x84\x22\x20\x24\x80\x50\x06\x84\x3d\x20\x4c\x80\xb0\x00\xc2\x0a\x88\x04\x04\x84\x11\x90\x84\x80\x14\x04\x52\x44\x20\x31\x02\x29\x23\x90\x3d\xfe\x9a\x1f\x57\xc1\x5f\xb3\x02\xa2\x01\x10\x25\x40\x34\x01\xa2\x05\x90\x12\x00\x29\x0c\x48\x79\xc4\x7b\xfd\x5e\xbf\xd7\xef\xf5\x7b\xfd\x5e\xbf\xd7\xef\xf5\x7b\xfd\x7f\x56\x7f\x73\x6f\x07\xda\x73\xdd\x0d\x3f\x87\x3d\x8e\xb4\xa3\x1b\x6e\xc7\xda\xee\xdc\xf2\x7d\xb5\x76\xd3\xd7\x61\x7b\x1a\x9e\xe7\x5f\xdf\xfc\x2f\x2d\x64\xf0\x24\x83\xa7\x18\x3c\x21\x5a\x4c\x62\x31\xa9\xc1\x14\x83\xc5\xc4\x16\x53\x36\x2d\x69\x31\x59\xf6\x26\xcb\xe0\x64\x59\x9c\x2d\x8b\xb3\x65\x71\xb6\x2c\x2e\x96\xc5\xc5\xb2\xb8\x60\xf1\xcd\xfd\x0f";
    QByteArray out;
    QVERIFY(inflateRaw(QByteArray(fixedData, sizeof(fixedData) - 1), out));
    QCOMPARE(out, expected);
    QVERIFY(inflateRaw(QByteArray(storedData, sizeof(storedData) - 1), out));
    QCOMPARE(out, expected);
    QVERIFY(inflateRaw(QByteArray(dynamicData, sizeof(dynamicData) - 1), out, 3544));
    QCOMPARE(out.size(), 3544);
    QCOMPARE(crc32(out), 0x80e1733cu);
    QVERIFY(out.startsWith("{\"energy\": {\"hopSec\": 0.5"));
    // corrupt data must fail, not crash
    QVERIFY(inflateRaw(QByteArray(dynamicData, 40), out) == false);
    QVERIFY(inflateRaw(QByteArray("\xff\xff\xff", 3), out) == false);
    QCOMPARE(crc32(expected), 0xf7fa6898u);
}

void MusicMode_Test::packageZipAndFolder()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QByteArray mix("fLaC-not-really-audio-but-bytes-to-copy");
    QList<QPair<QString, QByteArray> > files;
    // content inside one top-level folder: readers must find the root
    files << qMakePair(QString("Song/manifest.json"), lightshowManifest(true))
          << qMakePair(QString("Song/lightshow.json"), lightshowJson())
          << qMakePair(QString("Song/mix/mix.flac"), mix)
          << qMakePair(QString("Song/stems/drums__kick.flac"), QByteArray("kick"));
    const QString zipPath = tmp.filePath("Test Anthem.smpkg");
    QVERIFY(writeStoredZip(zipPath, files));

    const SongPackage pkg = SongPackage::load(zipPath);
    QVERIFY2(pkg.valid, qPrintable(pkg.error));
    QCOMPARE(pkg.root, QString("Song/"));
    QVERIFY(pkg.hasLightshow);
    QCOMPARE(pkg.trackId(), QString("sha256:feedbeef"));
    QVERIFY(pkg.ids.contains("isrc:DEUM71234567"));
    QCOMPARE(pkg.title, QString("Test Anthem"));
    QCOMPARE(pkg.artist, QString("Test Artist"));
    QCOMPARE(pkg.analysis.tier, int(T3));
    QCOMPARE(pkg.analysis.trackId, pkg.trackId());
    QCOMPARE(pkg.analysis.sections.size(), 4);
    QCOMPARE(pkg.analysis.sections.at(2).type, int(SecDrop));
    QCOMPARE(pkg.analysis.events.size(), 1);
    QCOMPARE(pkg.analysis.kicks.size(), 3);
    QVERIFY(pkg.analysis.annotations.noStrobe);
    QCOMPARE(pkg.analysis.annotations.palette, QString("UV_NIGHT"));
    QCOMPARE(pkg.analysis.character.genre, int(GenreHouse));
    QVERIFY(pkg.hasMix());
    QCOMPARE(pkg.mixFile, QString("mix/mix.flac"));
    QVERIFY(pkg.qualityLabel().startsWith("Light show T3"));

    const QString cache = tmp.filePath("cache");
    QString error;
    const QString mixPath = pkg.mixPath(cache, &error);
    QVERIFY2(mixPath.isEmpty() == false, qPrintable(error));
    QFile mf(mixPath);
    QVERIFY(mf.open(QIODevice::ReadOnly));
    QCOMPARE(mf.readAll(), mix);
    QCOMPARE(pkg.mixPath(cache), mixPath);      // cached

    // folder form gives the same result
    QDir dir(tmp.filePath("folder"));
    QVERIFY(dir.mkpath("mix"));
    QVERIFY(dir.mkpath("stems"));
    for (const QPair<QString, QByteArray> &e : files)
    {
        QFile out(dir.filePath(e.first.mid(5)));
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write(e.second);
    }
    const SongPackage folder = SongPackage::load(dir.absolutePath());
    QVERIFY2(folder.valid, qPrintable(folder.error));
    QVERIFY(folder.isFolder);
    QCOMPARE(folder.trackId(), pkg.trackId());
    QCOMPARE(folder.mixPath(cache), dir.absoluteFilePath("mix/mix.flac"));

    // collect: folders recursively, packages and package folders
    const QStringList found = SongPackage::collect(QStringList() << tmp.path());
    QVERIFY(found.contains(QDir::cleanPath(zipPath)) || found.contains(QFileInfo(zipPath).absoluteFilePath()));
    QVERIFY(found.contains(dir.absolutePath()));

    // damaged and foreign files are rejected with a message
    QFile junk(tmp.filePath("junk.smpkg"));
    QVERIFY(junk.open(QIODevice::WriteOnly));
    junk.write("not a zip at all");
    junk.close();
    const SongPackage bad = SongPackage::load(junk.fileName());
    QVERIFY(bad.valid == false);
    QVERIFY(bad.error.isEmpty() == false);
}

void MusicMode_Test::packageBasicFallback()
{
    QTemporaryDir tmp;
    QList<QPair<QString, QByteArray> > files;
    files << qMakePair(QString("manifest.json"), lightshowManifest(false))
          << qMakePair(QString("stems/drums__kick.flac"), QByteArray("kick"));
    const QString zipPath = tmp.filePath("basic.smpkg");
    QVERIFY(writeStoredZip(zipPath, files));
    const SongPackage pkg = SongPackage::load(zipPath);
    QVERIFY2(pkg.valid, qPrintable(pkg.error));
    QVERIFY(pkg.hasLightshow == false);
    QCOMPARE(pkg.analysis.tier, int(T2));
    QVERIFY(pkg.analysis.grid.valid);
    QCOMPARE(pkg.analysis.grid.bpm, 127.0);
    QCOMPARE(pkg.analysis.grid.firstBeatSec, 0.43);
    QCOMPARE(pkg.analysis.key, QString("2A"));     // Eb minor
    QCOMPARE(pkg.artist, QString("Test Artist"));
    QCOMPARE(pkg.title, QString("Test Anthem"));
    QVERIFY(pkg.trackId().startsWith("smpkg:"));
    QVERIFY(pkg.hasMix() == false);
    QVERIFY(pkg.warnings.isEmpty() == false);
    QVERIFY(pkg.qualityLabel().contains("no mixdown"));
}

void MusicMode_Test::packageRealFile()
{
    // optional: a real Stem Mixer export (DEFLATED manifest, 12 FLAC stems)
    const QString path = qEnvironmentVariable("MUSICMODE_SMPKG");
    if (path.isEmpty() || QFileInfo::exists(path) == false)
        QSKIP("set MUSICMODE_SMPKG to a .smpkg file to run this test");
    const SongPackage pkg = SongPackage::load(path);
    QVERIFY2(pkg.valid, qPrintable(pkg.error));
    QVERIFY(pkg.durationSec > 10);
    QVERIFY(pkg.title.isEmpty() == false);
    QVERIFY(pkg.analysis.tier >= T2);
    qDebug() << pkg.artist << "-" << pkg.title << pkg.qualityLabel() << pkg.analysis.grid.bpm
             << pkg.analysis.key << pkg.warnings;
}

/** Measure a whole show: plays MUSICMODE_SMPKG on a complete stage and writes
 *  every frame to MUSICMODE_REPORT (CSV). MUSICMODE_CONTROLS may set live
 *  controls first ("pulse=0.8,darkness=1"). */
static QJsonObject readStage(const QString &path)
{
    QFile file(path);
    return path.isEmpty() == false && file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

void MusicMode_Test::showReport()
{
    const QString path = qEnvironmentVariable("MUSICMODE_SMPKG"), report = qEnvironmentVariable("MUSICMODE_REPORT");
    if (path.isEmpty() || report.isEmpty())
        QSKIP("set MUSICMODE_SMPKG and MUSICMODE_REPORT to measure a show");
    const SongPackage pkg = SongPackage::load(path);
    QVERIFY2(pkg.valid, qPrintable(pkg.error));

    // eight PARs on two sides, four heads, two strobes, a row of four LED bars
    QList<RigFixtureConfig> configs;
    QList<LayoutInput> layout;
    QList<quint32> lamps, bars;
    quint32 address = 0;
    auto add = [&](const char *maker, const char *model, const char *mode, double x, double y, double z)
    {
        Fixture *f = addFixture(maker, model, mode, address);
        if (f == NULL)
            return quint32(0);
        address += f->channels();
        RigFixtureConfig c;
        c.config.fixtureId = f->id();
        c.config.allChannels = true;
        configs << c;
        LayoutInput li;
        li.fixtureId = f->id();
        li.hasPosition = li.hasHeight = true;
        li.x = x;
        li.y = y;
        li.z = z;
        layout << li;
        return f->id();
    };
    // a real stage: fixtures, positions and settings from a file
    const QJsonObject stage = readStage(qEnvironmentVariable("MUSICMODE_STAGE"));
    const bool real = stage.isEmpty() == false;
    for (int i = 0; i < 8 && real == false; i++)
        lamps << add("Showtec", "Compact Par 18 MKII", "6 Channel", i < 4 ? 0.3 : 5.7, 0.6 + 0.9 * (i % 4), 2.2);
    for (int i = 0; i < 4 && real == false; i++)
        lamps << add("Lixada", "Mini Gobo Moving Head", "11 Channel", 0.8 + 1.45 * i, 3.6, 2.6);
    for (int i = 0; i < 2 && real == false; i++)
        lamps << add("Varytec", "Colors NerveStrobe HP", "68 Channel", 1.0 + 4.0 * i, 4.4, 1.2);
    for (int i = 0; i < 4 && real == false; i++)
    {
        bars << add("Stairville", "Show Bar Tri 18x3W RGB", "54-channel", 1.3 + 1.09 * i, 4.2, 2.45);
        layout.last().pitch = -90.0;
    }
    quint32 bulbs = Fixture::invalidId();
    if (real == false)
    {
        // six bulbs on a dimmer pack
        Fixture *pack = new Fixture(m_doc);
        pack->setChannels(6);
        pack->setAddress(address);
        m_doc->addFixture(pack);
        bulbs = pack->id();
        RigFixtureConfig bulbConfig;
        bulbConfig.config.fixtureId = bulbs;
        configs << bulbConfig;
    }
    for (const QJsonValue &value : stage.value("fixtures").toArray())
    {
        const QJsonObject o = value.toObject();
        QLCFixtureDef *def = m_doc->fixtureDefCache()->fixtureDef(o.value("manufacturer").toString(), o.value("model").toString());
        QVERIFY2(def != NULL && def->mode(o.value("mode").toString()) != NULL, qPrintable(o.value("model").toString()));
        Fixture *f = new Fixture(m_doc);
        f->setName(o.value("name").toString());
        f->setFixtureDefinition(def, def->mode(o.value("mode").toString()));
        f->setUniverse(quint32(o.value("universe").toInt()));
        f->setAddress(quint32(o.value("address").toInt()));
        QVERIFY(m_doc->addFixture(f, quint32(o.value("id").toInt())));
        RigFixtureConfig c;
        c.config.fixtureId = f->id();
        c.config.allChannels = o.contains("channels") == false;
        for (const QJsonValue &ch : o.value("channels").toArray())
            c.config.allowedChannels.insert(quint32(ch.toInt()));
        configs << c;
        LayoutInput li;
        li.fixtureId = f->id();
        li.hasPosition = li.hasHeight = true;
        li.x = o.value("x").toDouble();
        li.y = o.value("y").toDouble();
        li.z = o.value("z").toDouble();
        li.yaw = o.value("yaw").toDouble();
        li.pitch = o.value("pitch").toDouble();
        li.calibrated = o.contains("panK");
        li.panK = o.value("panK").toDouble();
        li.panT = o.value("panT").toDouble();
        li.tiltK = o.value("tiltK").toDouble();
        li.tiltT = o.value("tiltT").toDouble();
        layout << li;
        const QString kind = o.value("kind").toString();
        if (kind == "bar")
            bars << f->id();
        else if (kind == "bulbs")
            bulbs = f->id();
        else
            lamps << f->id();
    }
    RoomInput room;
    room.valid = true;
    room.stageWidth = 6.0;
    room.stageDepth = 4.5;
    room.maxX = 6.0;
    room.maxY = 14.0;
    room.maxZ = 4.0;
    MusicModeEngine engine;
    engine.setFixtures(configs);
    engine.setLayout(layout, room);
    DirectorSettings ds;
    ds.venue = VenueClub;
    ds.fogHeatupSec = 0;
    if (real)
    {
        const QJsonObject r = stage.value("room").toObject(), set = stage.value("settings").toObject();
        room.stageWidth = r.value("stageWidth").toDouble();
        room.stageDepth = r.value("stageDepth").toDouble();
        room.minX = r.value("minX").toDouble();
        room.maxX = r.value("maxX").toDouble();
        room.minY = r.value("minY").toDouble();
        room.maxY = r.value("maxY").toDouble();
        room.maxZ = r.value("maxZ").toDouble();
        room.minZ = r.value("minZ").toDouble();
        room.audienceSign = r.value("audienceSign").toDouble(1.0);
        if (r.contains("djX"))
        {
            room.djX = r.value("djX").toDouble();
            room.djY = r.value("djY").toDouble();
        }
        engine.setLayout(layout, room);
        ds.headSpeed = set.value("headSpeed").toDouble(ds.headSpeed);
        ds.excitement = set.value("excitement").toDouble(ds.excitement);
        ds.harmonic = set.value("harmonic").toBool();
        ds.riserFlashLimit = set.value("riserFlashLimit").toBool(true);
        ds.allowFog = set.value("fog").toBool(true);
    }
    engine.setSettings(ds);
    for (const QString &control : qEnvironmentVariable("MUSICMODE_CONTROLS").split(',', Qt::SkipEmptyParts))
        QVERIFY2(engine.control(control.section('=', 0, 0), control.section('=', 1).toDouble()), qPrintable(control));

    QFile file(report);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
    QTextStream out(&file);
    out << "sec,beat,section,band,energy,look,flashes,suppressed,lampAnim,pixelShow,palette,style,power,headAnim,path,zone,hook,bulb,bulbs,aim";
    for (int i = 0; i < lamps.size(); i++)
        out << ",f" << i << ",c" << i << ",w" << i;
    out << ",leds,dj,gobo,goboUse,panel,segments,focus,headLight,riser\n";

    SourceRegistry reg;
    reg.registerSource("qlc-playlist", "QLC+ Playlist", "player", 120, 0);
    reg.setTrackAnalysis("smpkg-library", pkg.analysis, 150);
    reg.setAnnotations(pkg.trackId(), pkg.analysis.annotations);
    reg.setTrackLoaded("qlc-playlist", 1, pkg.track, 0);
    int most = 0;
    for (double pos = 0.0; pos < pkg.durationSec; pos += 0.025)
    {
        const qint64 now = 1000 + qint64(pos * 1000.0);
        DeckState d;
        d.deck = 1;
        d.trackId = pkg.trackId();
        d.playing = true;
        d.positionSec = pos;
        d.bpm = pkg.analysis.grid.bpm;
        d.localMs = now;
        reg.setDeckState("qlc-playlist", d, now);
        const DmxFrame frame = engine.render(m_doc, reg, now, reg.takeEvents(), reg.takeControls(), LiveFeatures());
        const MusicalState &s = engine.state();
        const ShowPlan &p = engine.plan();
        most = qMax(most, engine.renderer().flashesLastSecond(now));
        out << pos << ',' << s.beat << ',' << sectionName(s.section) << ',' << p.energyBand << ',' << s.energy << ','
            << p.lookLabel << ',' << engine.renderer().flashesLastSecond(now) << ',' << engine.renderer().suppressedFlashes()
            << ',' << animName(p.lampAnim.type) << ',' << pixelShowName(p.pixelShow.type) << ',' << p.palette.id
            << ',' << lightStyleName(p.style) << ',' << s.power << ',' << animName(p.headAnim.type) << ',' << pathName(p.move.path)
            << ',' << zoneName(p.move.zone) << ',' << p.hook.depth << ',';
        for (quint32 ch = 0; ch < 6; ch++)
            out << QString::number(frame.value(qMakePair(bulbs, ch)), 16).rightJustified(2, '0');
        out << ',' << p.bulbs << ',';
        for (const FixtureOutput &fo : engine.renderer().outputs())
            if (fo.pan >= 0.0)
                out << fo.pan << ':' << fo.tilt << ' ';
        QHash<quint32, FixtureOutput> outputs;
        for (const FixtureOutput &fo : engine.renderer().outputs())
            outputs.insert(fo.fixtureId, fo);
        for (quint32 id : lamps)
            out << ',' << outputs.value(id).intensity << ',' << outputs.value(id).color.name() << ',' << outputs.value(id).whiteBar;
        out << ',';
        for (quint32 id : bars)
            for (quint32 ch = 0; ch < 54; ch++)
                out << QString::number(frame.value(qMakePair(id, ch)), 16).rightJustified(2, '0');
        out << ',' << djMomentName(p.djMoment) << ',' << p.move.gobo << ',' << p.move.goboUse << ',' << pixelShowName(p.panelShow.type) << ',';
        for (const RigFixture &rf : engine.rig().fixtures())
            if (rf.model == ModelNerveStrobe)
                for (quint32 ch = 8; ch < 68; ch++)
                    out << QString::number(frame.value(qMakePair(rf.id, ch)), 16).rightJustified(2, '0');
        out << ',';
        for (const RigFixture &rf : engine.rig().fixtures())
            if (rf.isMover && rf.focus.isEmpty() == false)
                out << int(frame.value(qMakePair(rf.id, rf.focus.first()))) << ' ';
        out << ',' << engine.renderer().headLight() << ',';
        for (const Accent &a : p.accents)
            out << (a.name == "RISER_KICK" ? "x" : "");
        out << "\n";
    }
    if (real)
        qInfo().noquote() << engine.rigSummary().join("\n") << engine.rigWarnings().join("\n");
    QVERIFY2(most <= (ds.riserFlashLimit ? 3 : 10), qPrintable(QString("%1 flashes per second").arg(most)));
}

/** Two strobes and four calibrated heads above a stage of 4 x 4 m, the crowd at -y. */
static RoomInput smallStage()
{
    RoomInput room;
    room.valid = true;
    room.stageWidth = room.stageDepth = 4.0;
    room.minX = -1.2;
    room.maxX = 5.3;
    room.minY = -5.0;
    room.maxY = 5.0;
    room.minZ = -0.5;
    room.maxZ = 4.0;
    room.audienceSign = -1.0;
    return room;
}

static QList<LayoutInput> headLayout(const QList<quint32> &ids, bool calibrated)
{
    // measured at the real stage
    static const double heads[4][7] = {
        { -0.750210, 1.044629, 2.190489, -0.037203567873, -6.15911046407, -0.0147491529201, 1.80922942486 },
        { 0.543723, 0.395811, 2.697280, -0.0369199496551, -1.49197260621, -0.0153237483103, -4.35239302008 },
        { 3.166745, 0.138667, 2.113582, -0.0368448641614, -1.65238843885, -0.0153218039806, -4.37817434559 },
        { 4.159523, 1.177935, 2.493350, -0.0368471813027, 0.0893519450089, -0.0150259252571, -4.36988415778 } };
    QList<LayoutInput> layout;
    for (int i = 0; i < ids.size(); i++)
    {
        LayoutInput li;
        li.fixtureId = ids.at(i);
        li.hasPosition = li.hasHeight = true;
        li.x = heads[i][0]; li.y = heads[i][1]; li.z = heads[i][2];
        li.pitch = -90.0;
        li.calibrated = calibrated;
        li.panK = heads[i][3]; li.panT = heads[i][4]; li.tiltK = heads[i][5]; li.tiltT = heads[i][6];
        layout << li;
    }
    return layout;
}

void MusicMode_Test::strobePanelsMirror()
{
    MusicModeEngine engine;
    QList<RigFixtureConfig> configs;
    QList<LayoutInput> layout;
    for (int i = 0; i < 2; i++)
    {
        RigFixtureConfig c;
        c.config.fixtureId = addFixture("Varytec", "Colors NerveStrobe HP", "68 Channel", quint32(i * 68))->id();
        c.config.allChannels = true;
        configs << c;
        LayoutInput li;
        li.fixtureId = c.config.fixtureId;
        li.hasPosition = li.hasHeight = true;
        li.x = i == 0 ? 0.2 : 3.8;
        li.y = 0.4;
        li.z = 2.6;
        li.yaw = i == 0 ? 45.0 : -45.0;
        layout << li;
    }
    engine.setFixtures(configs);
    engine.setLayout(layout, smallStage());
    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY2(reg.ingest(analysisMessage(), "dj", 0, &error), qPrintable(error));

    QSet<int> shows;
    int uneven = 0, lines = 0;
    for (double pos = 0.5; pos < kDropEnd; pos += 0.05)
    {
        const DmxFrame frame = step(engine, reg, m_doc, qint64(pos * 1000.0), "sha1:test", pos);
        if (pos < 1.0)
        {
            QCOMPARE(engine.rig().pixelFields().size(), 2);
            for (const PixelField &field : engine.rig().pixelFields())
            {
                QCOMPARE(field.cells, 6);
                QCOMPARE(field.lines, 2);
                QVERIFY(field.panel);
            }
        }
        shows.insert(engine.plan().panelShow.type);
        for (int line = 0; line < 2; line++)
        {
            for (int c = 0; c < 6; c++)
            {
                // segment dimmer of the left lamp and of its mirrored partner on the right
                const uchar a = frame.value(qMakePair(configs.at(0).config.fixtureId, quint32(8 + 5 * (6 * line + c))));
                const uchar b = frame.value(qMakePair(configs.at(1).config.fixtureId, quint32(8 + 5 * (6 * line + 5 - c))));
                uneven += qAbs(int(a) - int(b)) > 40 ? 1 : 0;
            }
        }
        const quint32 id = configs.first().config.fixtureId;
        lines += frame.value(qMakePair(id, quint32(8))) != frame.value(qMakePair(id, quint32(38))) ? 1 : 0;
    }
    QVERIFY2(uneven < 200, qPrintable(QString::number(uneven)));    // of 25000
    QVERIFY2(lines > 400, qPrintable(QString::number(lines)));      // top and bottom differ
    QVERIFY2(shows.size() >= 7, qPrintable(QString::number(shows.size())));
}

void MusicMode_Test::panelPicturesUseBothLines()
{
    for (int type = PanelFade; type <= PanelPinch; type++)
    {
        double high[2][6] = { }, low[2][6];
        for (auto &line : low)
            for (double &v : line)
                v = 1.0;
        PixelCard card;
        card.type = type;
        card.beats = 2.0;
        card.density = 0.7;
        card.seed = 5;
        for (double beat = 0.0; beat < 64.0; beat += 0.05)
        {
            PixelMusic music;
            music.beat = beat;
            music.energy = music.level = 0.8;
            music.bass = 0.5 + 0.5 * std::sin(beat);
            music.melody = 0.5 + 0.5 * std::cos(0.7 * beat);
            music.kick = beat - std::floor(beat);
            music.snare = std::fmod(beat + 1.0, 2.0);
            music.hat = std::fmod(beat + 0.5, 1.0);
            for (int line = 0; line < 2; line++)
            {
                for (int c = 0; c < 6; c++)
                {
                    PixelPlace place((c + 0.5) / 6.0, 6);
                    place.y = (line + 0.5) / 2.0;
                    place.line = line;
                    place.lines = 2;
                    const PixelLight light = pixelShow(card, place, music);
                    QVERIFY(light.level >= 0.0 && light.level <= 1.0);
                    high[line][c] = qMax(high[line][c], light.level);
                    low[line][c] = qMin(low[line][c], light.level);
                }
            }
        }
        for (int line = 0; line < 2; line++)
            for (int c = 0; c < 6; c++)
                QVERIFY2(high[line][c] > 0.6 && low[line][c] < 0.45,
                         qPrintable(QString("%1 %2/%3: %4..%5").arg(pixelShowName(type)).arg(line).arg(c).arg(low[line][c]).arg(high[line][c])));
    }
}

void MusicMode_Test::boothHasItsOwnPlace()
{
    Fixture *f = addFixture("Varytec", "Hero Spot 90", "16 Channel", 0);
    QVERIFY(f != NULL);
    RigFixtureConfig c;
    c.config.fixtureId = f->id();
    RoomInput room = smallStage();
    Rig rig;
    rig.build(m_doc, QList<RigFixtureConfig>() << c, headLayout(QList<quint32>() << f->id(), true), room);
    QCOMPARE(rig.boothPoint().x, 0.0);
    QCOMPARE(rig.boothPoint().y, 0.0);
    const Vec3 head = rig.fixtures().first().emitter.pos;

    // at the back left of the stage: the picture on the stage stays where it is
    room.djX = 1.0;
    room.djY = 3.0;
    rig.build(m_doc, QList<RigFixtureConfig>() << c, headLayout(QList<quint32>() << f->id(), true), room);
    QCOMPARE(rig.fixtures().first().emitter.pos.x, head.x);
    QCOMPARE(rig.fixtures().first().emitter.pos.y, head.y);
    QCOMPARE(rig.boothPoint().x, -1.0);
    QCOMPARE(rig.boothPoint().y, -3.0);
    QCOMPARE(rig.boothPoint().z, 0.0);
    QCOMPARE(rig.djPoint().y, -3.85);

    // in front of the stage it stands on the floor of the room
    room.djX = 2.0;
    room.djY = -1.5;
    rig.build(m_doc, QList<RigFixtureConfig>() << c, headLayout(QList<quint32>() << f->id(), true), room);
    QCOMPARE(rig.boothPoint().z, -0.5);
    QCOMPARE(rig.djPoint().z, 1.2);
}

void MusicMode_Test::headsSurroundTheDj_data()
{
    QTest::addColumn<double>("x");
    QTest::addColumn<double>("y");
    QTest::addColumn<bool>("calibrated");
    QTest::newRow("front edge") << 2.0 << 0.0 << true;
    QTest::newRow("centre of the stage") << 2.0 << 2.0 << true;
    QTest::newRow("back left") << 1.0 << 3.2 << true;
    QTest::newRow("on the floor") << 2.0 << -1.2 << true;
    QTest::newRow("without calibration") << 2.0 << 0.0 << false;
}

void MusicMode_Test::headsSurroundTheDj()
{
    QFETCH(double, x);
    QFETCH(double, y);
    QFETCH(bool, calibrated);
    MusicModeEngine engine;
    QList<RigFixtureConfig> configs;
    QList<quint32> ids;
    for (int i = 0; i < 4; i++)
    {
        RigFixtureConfig c;
        c.config.fixtureId = addFixture("Varytec", "Hero Spot 90", "16 Channel", quint32(i * 16))->id();
        c.config.allChannels = true;
        configs << c;
        ids << c.config.fixtureId;
    }
    RoomInput room = smallStage();
    room.djX = x;
    room.djY = y;
    engine.setFixtures(configs);
    engine.setLayout(headLayout(ids, calibrated), room);
    DirectorSettings ds = engine.settings();
    ds.headSpeed = 133;
    engine.setSettings(ds);
    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY2(reg.ingest(analysisMessage(), "dj", 0, &error), qPrintable(error));
    QVERIFY(engine.control("dj_moment", true));

    double light = 0.0;
    int frames = 0, close = 0, crown = 0;
    for (double pos = kBuildEnd + 2.0; pos < kBuildEnd + 34.0; pos += 0.025)
    {
        step(engine, reg, m_doc, qint64(pos * 1000.0), "sha1:test", pos);
        QCOMPARE(engine.plan().djMoment, int(DjButton));
        const Rig &rig = engine.rig();
        crown += engine.plan().move.zone == ZoneCrown ? 1 : 0;
        for (const RigFixture &rf : rig.fixtures())
        {
            for (const FixtureOutput &fo : engine.renderer().outputs())
            {
                if (fo.fixtureId != rf.id)
                    continue;
                const Vec3 dir = Renderer::beamDirection(rf, fo.pan, fo.tilt, rig);
                QVERIFY(qAbs(dir.length() - 1.0) < 1e-6);
                const double clear = Renderer::clearOfFace(rf, dir, rig);
                QVERIFY2(fo.intensity <= clear + 1e-6, qPrintable(QString("%1 s: %2 into the face").arg(pos).arg(fo.intensity)));
                light += fo.intensity;
                frames++;
                // how far away from the DJ does the beam pass?
                const Vec3 way = rig.djPoint() - rf.emitter.pos;
                const double along = way.x * dir.x + way.y * dir.y + way.z * dir.z;
                close += pos > kBuildEnd + 5.0 && (way - dir * along).length() < 3.0 ? 1 : 0;
            }
        }
    }
    QVERIFY2(light / frames > 0.35, qPrintable(QString::number(light / frames)));
    QVERIFY2(close > 0.75 * frames, qPrintable(QString("%1 of %2").arg(close).arg(frames)));
    QVERIFY(crown > 300);
    QVERIFY(engine.control("dj_moment", false));
    step(engine, reg, m_doc, qint64((kBuildEnd + 34.1) * 1000.0), "sha1:test", kBuildEnd + 34.1);
    QVERIFY(engine.plan().djMoment != DjButton);
}

void MusicMode_Test::djMomentsNeedTheRightSong()
{
    QMap<QString, QSet<int> > moments;
    for (const char *genre : { "techno", "ballad" })
    {
        MusicModeEngine engine;
        QList<RigFixtureConfig> configs;
        QList<quint32> ids;
        for (int i = 0; i < 4; i++)
        {
            RigFixtureConfig c;
            c.config.fixtureId = addFixture("Varytec", "Hero Spot 90", "16 Channel", quint32(i * 16))->id();
            c.config.allChannels = true;
            configs << c;
            ids << c.config.fixtureId;
        }
        engine.setFixtures(configs);
        engine.setLayout(headLayout(ids, true), smallStage());
        DirectorSettings ds = engine.settings();
        ds.genreOverride = genreFromText(genre);
        engine.setSettings(ds);
        SourceRegistry reg;
        QString error;
        QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
        QVERIFY2(reg.ingest(analysisMessage(), "dj", 0, &error), qPrintable(error));
        double start = -1.0;
        for (double pos = 0.5; pos < kDropEnd; pos += 0.05)
        {
            step(engine, reg, m_doc, qint64(pos * 1000.0), "sha1:test", pos);
            const int moment = engine.plan().djMoment;
            moments[genre].insert(moment);
            if (moment == DjGather && start < 0.0)
                start = pos;
        }
        // it is a moment, not half of the song
        if (start >= 0.0)
            QVERIFY2(start > kBuildEnd - 8.5 * kBarSec, qPrintable(QString::number(start)));
        m_doc->clearContents();
    }
    QVERIFY(moments["techno"].contains(DjGather));
    QVERIFY(moments["techno"].contains(DjCrown));
    QCOMPARE(moments["ballad"], QSet<int>() << int(DjNone));
}

void MusicMode_Test::focusCurves()
{
    FocusCurve curve;
    QCOMPARE(focusValue(curve, 1, 3.0), -1.0);
    addFocusPoint(curve, FocusPoint(1, 2.0, 200));
    QCOMPARE(focusValue(curve, 1, 7.0), 200.0);
    addFocusPoint(curve, FocusPoint(1, 4.0, 120));
    addFocusPoint(curve, FocusPoint(1, 8.0, 80));
    QCOMPARE(qRound(focusValue(curve, 1, 2.0)), 200);
    QCOMPARE(qRound(focusValue(curve, 1, 4.0)), 120);
    QCOMPARE(qRound(focusValue(curve, 1, 8.0)), 80);
    // a lens follows 1 / distance: half way between 2 m and 4 m is 2.67 m
    QCOMPARE(qRound(focusValue(curve, 1, 8.0 / 3.0)), 160);
    double before = 256.0;
    for (double d = 0.5; d < 30.0; d += 0.1)
    {
        const double v = focusValue(curve, 1, d);
        QVERIFY(v >= 0.0 && v <= 255.0 && v <= before + 1e-9);
        before = v;
    }
    // the other wheel borrows the values until it has its own ones
    QCOMPARE(qRound(focusValue(curve, 2, 4.0)), 120);
    addFocusPoint(curve, FocusPoint(2, 4.0, 60));
    QCOMPARE(qRound(focusValue(curve, 2, 4.0)), 60);
    QCOMPARE(qRound(focusValue(curve, 1, 4.0)), 120);
    // measured again: the new value counts
    addFocusPoint(curve, FocusPoint(1, 4.1, 110));
    QCOMPARE(curve.size(), 4);
}

void MusicMode_Test::gobosStaySharp()
{
    MusicModeEngine engine;
    QList<RigFixtureConfig> configs;
    QList<quint32> ids;
    FocusCurve curve;
    for (double d : { 2.0, 4.0, 8.0 })
    {
        addFocusPoint(curve, FocusPoint(1, d, int(20 + 400 / d)));
        addFocusPoint(curve, FocusPoint(2, d, int(40 + 400 / d)));
    }
    for (int i = 0; i < 4; i++)
    {
        RigFixtureConfig c;
        c.config.fixtureId = addFixture("Varytec", "Hero Spot 90", "16 Channel", quint32(i * 16))->id();
        c.config.allChannels = true;
        c.focus = curve;
        configs << c;
        ids << c.config.fixtureId;
    }
    engine.setFixtures(configs);
    engine.setLayout(headLayout(ids, true), smallStage());
    SourceRegistry reg;
    QString error;
    QVERIFY(reg.ingest(hello("dj"), QString(), 0, &error));
    QVERIFY2(reg.ingest(analysisMessage(), "dj", 0, &error), qPrintable(error));
    int lit = 0, blurred = 0, both = 0, used[3] = { 0, 0, 0 };
    QSet<int> values;
    for (double pos = 0.5; pos < kDropEnd; pos += 0.025)
    {
        const DmxFrame frame = step(engine, reg, m_doc, qint64(pos * 1000.0), "sha1:test", pos);
        const MoveCard &mv = engine.plan().move;
        used[mv.goboUse]++;
        for (const RigFixture &rf : engine.rig().fixtures())
        {
            const int g1 = frame.value(qMakePair(rf.id, 8u)), g2 = frame.value(qMakePair(rf.id, 9u));
            const int focus = frame.value(qMakePair(rf.id, 11u));
            both += g1 > 5 && g2 > 7 ? 1 : 0;
            if ((g1 <= 5 && g2 <= 7) || mv.goboUse != GoboSurface)
                continue;
            for (const FixtureOutput &fo : engine.renderer().outputs())
            {
                if (fo.fixtureId != rf.id || fo.intensity < 0.1)
                    continue;
                const double d = engine.rig().throwDistance(rf.emitter.pos, Renderer::beamDirection(rf, fo.pan, fo.tilt, engine.rig()));
                const double sharp = focusValue(curve, g2 > 7 ? 2 : 1, d);
                lit++;
                blurred += qAbs(sharp - focus) > 14.0 ? 1 : 0;
                values.insert(focus);
            }
        }
    }
    QCOMPARE(both, 0);          // only one wheel at a time can be sharp
    QVERIFY2(lit > 500, qPrintable(QString::number(lit)));
    QVERIFY2(blurred < 0.05 * lit, qPrintable(QString("%1 of %2").arg(blurred).arg(lit)));
    QVERIFY(values.size() > 8); // it really follows the head
    QVERIFY(used[GoboNoUse] > 0 && used[GoboSurface] > 0);
}

void MusicMode_Test::focusTestLightsOneHead()
{
    MusicModeEngine engine;
    QList<RigFixtureConfig> configs;
    QList<quint32> ids;
    for (int i = 0; i < 4; i++)
    {
        RigFixtureConfig c;
        c.config.fixtureId = addFixture("Varytec", "Hero Spot 90", "16 Channel", quint32(i * 16))->id();
        c.config.allChannels = true;
        configs << c;
        ids << c.config.fixtureId;
    }
    engine.setFixtures(configs);
    engine.setLayout(headLayout(ids, true), smallStage());
    SourceRegistry reg;
    double before = 0.0;
    for (int spot = 0; spot < 3; spot++)
    {
        // nothing plays: the test has to work anyway
        DmxFrame frame;
        for (int i = 0; i < 160; i++)
        {
            engine.control("focus_test", QJsonObject{ { "fixture", int(ids.at(1)) }, { "wheel", 1 + spot % 2 }, { "spot", spot }, { "value", 90 + spot } });
            frame = step(engine, reg, m_doc, 1000 + (spot * 160 + i) * 33, QString(), 0.0);
        }
        for (const FixtureOutput &fo : engine.renderer().outputs())
            QCOMPARE(fo.intensity > 0.5, fo.fixtureId == ids.at(1));
        QCOMPARE(int(frame.value(qMakePair(ids.at(1), 11u))), 90 + spot);
        QCOMPARE(frame.value(qMakePair(ids.at(1), 8u)) > 5, spot % 2 == 0);
        QCOMPARE(frame.value(qMakePair(ids.at(1), 9u)) > 7, spot % 2 == 1);
        QVERIFY(engine.renderer().focusTestDistance() > before + 0.4);
        before = engine.renderer().focusTestDistance();
    }
    engine.control("focus_test", false);
    step(engine, reg, m_doc, 30000, QString(), 0.0);
    QCOMPARE(engine.renderer().focusTestDistance(), -1.0);
}

void MusicMode_Test::headsTravelInTheDark()
{
    for (bool alone : { false, true })
    {
        m_doc->clearContents();
        MusicModeEngine engine;
        QList<RigFixtureConfig> configs;
        QList<quint32> ids;
        for (int i = 0; i < 4; i++)
        {
            RigFixtureConfig c;
            c.config.fixtureId = addFixture("Varytec", "Hero Spot 90", "16 Channel", quint32(200 + i * 16))->id();
            c.config.allChannels = true;
            configs << c;
            ids << c.config.fixtureId;
        }
        if (alone == false)
            configs << eightLamps(this, &MusicMode_Test::addFixture);
        engine.setFixtures(configs);
        engine.setLayout(headLayout(ids, true), smallStage());
        SourceRegistry reg;
        step(engine, reg, m_doc, 0, QString(), 0.0);

        Renderer renderer;
        MusicalState s;
        ShowPlan plan;
        plan.look = LookGroove;
        plan.energyBand = 4;
        plan.beatCoupled = true;
        plan.headSpeed = 133.0;
        plan.roles[RoleAir].intensity = plan.roles[RoleWash].intensity = 1.0;
        plan.roles[RoleBack].intensity = plan.roles[RoleBlinder].intensity = 1.0;
        s.section = SecGroove;
        s.hasClock = s.playing = true;
        s.beatSec = 0.5;
        double litTurn = 0.0, darkest = 1.0, back = -1.0, darkSec = 0.0;
        QVector<QPair<double, double> > last(4, qMakePair(-1.0, -1.0));
        const double change = 508.0;
        for (int i = 0; i < 400; i++)
        {
            s.nowMs = 1000 + i * 25;
            s.beat = 500.0 + i * 0.05;
            const bool second = s.beat >= change - 1e-6;
            plan.move.preset = second ? PosCrowdLeft : PosSky;
            renderer.render(plan, s, engine.rig());
            const double light = renderer.headLight();
            darkest = qMin(darkest, light);
            darkSec += light < 0.5 ? 0.025 : 0.0;
            if (second == false)
                QCOMPARE(light, 1.0);
            if (second && darkest <= 0.0 && light > 0.0 && back < 0.0)
                back = s.beat;
            for (const FixtureOutput &fo : renderer.outputs())
            {
                const int k = ids.indexOf(fo.fixtureId);
                if (k < 0)
                    continue;
                if (last.at(k).first >= 0.0 && second && fo.intensity > 0.3)
                    litTurn = qMax(litTurn, qMax(qAbs(fo.pan - last.at(k).first), qAbs(fo.tilt - last.at(k).second)));
                last[k] = qMakePair(fo.pan, fo.tilt);
            }
        }
        if (alone)
        {
            QCOMPARE(darkest, 1.0);     // nobody else gives light
            continue;
        }
        QCOMPARE(darkest, 0.0);
        QVERIFY2(litTurn < 0.8, qPrintable(QString("%1 steps per frame while lit").arg(litTurn)));
        QVERIFY2(darkSec > 0.2 && darkSec < 2.2, qPrintable(QString::number(darkSec)));
        QVERIFY2(qAbs(back - std::round(back)) < 0.11, qPrintable(QString("back at beat %1").arg(back)));
        QCOMPARE(renderer.headLight(), 1.0);
    }
}

void MusicMode_Test::libraryMatching()
{
    SongPackage a;
    a.valid = true;
    a.path = "a.smpkg";
    a.track.id = "sha256:aaa";
    a.ids << "sha256:aaa" << "isrc:XX1";
    a.artist = "Aatig, FISHER";
    a.title = "Take It Off";
    a.durationSec = 194.6;
    SongPackage b = a;
    b.path = "b.smpkg";
    b.track.id = "sha256:bbb";
    b.ids = QStringList() << "sha256:bbb";
    b.title = "Take It Off (Extended Mix)";
    b.durationSec = 312.0;

    TrackLibrary lib;
    lib.add(a);
    lib.add(b);
    QCOMPARE(lib.count(), 2);

    TrackInfo none;
    QCOMPARE(lib.match("sha256:aaa", none)->path, QString("a.smpkg"));
    QCOMPARE(lib.match("isrc:XX1", none)->path, QString("a.smpkg"));

    TrackInfo live;
    live.artist = "FISHER, Aatig";     // other order, other source
    live.title = "Take It Off";
    live.durationSec = 195.0;
    const SongPackage *m = lib.match("rekordbox:1234", live);
    QVERIFY(m != NULL);
    QCOMPARE(m->path, QString("a.smpkg"));

    live.title = "Take It Off (Extended Mix)";
    live.durationSec = 311.0;
    QCOMPARE(lib.match("x", live)->path, QString("b.smpkg"));

    // same name, different length: another edit, no match
    live.title = "Take It Off";
    live.durationSec = 170.0;
    QVERIFY(lib.match("x", live) == NULL);

    // "Artist - Title" in one field (player without tags)
    TrackInfo combined;
    combined.title = "Aatig, FISHER - Take It Off";
    QCOMPARE(lib.match("y", combined)->path, QString("a.smpkg"));

    TrackInfo other;
    other.artist = "Someone";
    other.title = "Different Song";
    QVERIFY(lib.match("z", other) == NULL);

    lib.remove("a.smpkg");
    QCOMPARE(lib.count(), 1);
}

void MusicMode_Test::packageDrivesEngine()
{
    QTemporaryDir tmp;
    QList<QPair<QString, QByteArray> > files;
    files << qMakePair(QString("manifest.json"), lightshowManifest(true))
          << qMakePair(QString("lightshow.json"), lightshowJson())
          << qMakePair(QString("mix/mix.flac"), QByteArray("x"));
    const QString zipPath = tmp.filePath("drive.smpkg");
    QVERIFY(writeStoredZip(zipPath, files));
    const SongPackage pkg = SongPackage::load(zipPath);
    QVERIFY(pkg.valid);

    // the playlist player feeds exactly this: package analysis + a deck clock
    MusicModeEngine engine;
    setupRig(engine);
    SourceRegistry reg;
    reg.registerSource("qlc-playlist", "QLC+ Playlist", "player", 120, 0);
    reg.setTrackAnalysis("smpkg-library", pkg.analysis, 150);
    reg.setAnnotations(pkg.trackId(), pkg.analysis.annotations);
    reg.setTrackLoaded("qlc-playlist", 1, pkg.track, 0);
    qint64 now = 0;
    bool hit = false;
    for (double pos = 43.0; pos < 48.0; pos += 0.033, now += 33)
    {
        DeckState d;
        d.deck = 1;
        d.trackId = pkg.trackId();
        d.playing = true;
        d.positionSec = pos;
        d.bpm = 128.0;
        d.localMs = now;
        reg.setDeckState("qlc-playlist", d, now);
        engine.render(m_doc, reg, now, reg.takeEvents(), reg.takeControls(), LiveFeatures());
        for (const Accent &acc : engine.plan().accents)
            if (acc.name.startsWith("DROP_HIT"))
                hit = true;
    }
    QVERIFY(engine.state().tier >= T3);     // annotations lift it to T4
    QCOMPARE(engine.state().section, int(SecDrop));
    QCOMPARE(engine.state().genre, int(GenreHouse));
    QVERIFY(hit);
    QVERIFY(engine.state().annotations.noStrobe);
}

QTEST_MAIN(MusicMode_Test)
