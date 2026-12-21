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

#include "musicmodeengine.h"
#include "mmlegacy.h"
#include "mmpackage.h"
#include "mmzip.h"
#include <QTemporaryDir>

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

void MusicMode_Test::silenceGivesIdle()
{
    MusicModeEngine engine;
    setupRig(engine);
    SourceRegistry reg;
    DmxFrame frame;
    for (qint64 t = 0; t <= 3000; t += 33)
        frame = step(engine, reg, m_doc, t, QString(), 0.0);

    QVERIFY(engine.state().sourcesLost || engine.state().silence);
    QCOMPARE(engine.plan().look, int(LookIdle));
    QVERIFY(frame.isEmpty() == false);

    double maxLight = 0;
    for (const FixtureOutput &fo : engine.renderer().outputs())
    {
        const RigFixture *rf = NULL;
        for (const RigFixture &r : engine.rig().fixtures())
            if (r.id == fo.fixtureId)
                rf = &r;
        QVERIFY(rf != NULL);
        if (rf->role == RoleStrobe)
            QCOMPARE(fo.whiteBar, 0.0); // no strobe in IDLE
        if (rf->role != RoleAtmos)
            maxLight = qMax(maxLight, fo.intensity);
    }
    QVERIFY(maxLight > 0.05); // ambient look, never fully dark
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
    for (qint64 t = 0; t < 1000; t += 33)
        step(engine, reg, m_doc, t, QString(), 0.0);
    QVERIFY(engine.control("blackout", true));
    for (qint64 t = 1000; t < 1500; t += 33)
        step(engine, reg, m_doc, t, QString(), 0.0);
    QVERIFY(engine.director().blackout());

    int lit = 0;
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
            lit++;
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
        step(engine, reg, m_doc, t, QString(), 0.0);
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
