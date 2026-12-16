/*
  Q Light Controller Plus - Unit test
  livemusicengine_test.cpp

  Licensed under the Apache License, Version 2.0
*/

#include <QtTest>
#include <QDir>
#include <QtMath>

#include "qlcfixturedefcache.h"
#include "qlcfixturehead.h"
#include "qlcfixturemode.h"
#include "qlcfixturedef.h"
#include "qlccapability.h"
#include "livemusicengine.h"
#include "qlcfile.h"
#include "fixture.h"
#include "doc.h"
#include "monitorproperties.h"

#include "livemusicengine_test.h"
#include "../common/resource_paths.h"

namespace
{

struct DecodedBeamTarget
{
    double x;
    double y;
};

DecodedBeamTarget decodeBeamTarget(const LiveMusic::CalibratedMovingHead &head,
                                   const QMap<QPair<quint32, quint32>, uchar> &frame,
                                   quint32 fixtureId, double planeZ = 0.0)
{
    const double panValue = double(frame.value(
                QPair<quint32, quint32>(fixtureId, 0), 0))
            + double(frame.value(QPair<quint32, quint32>(fixtureId, 1), 0)) / 256.0;
    const double tiltValue = double(frame.value(
                QPair<quint32, quint32>(fixtureId, 2), 0))
            + double(frame.value(QPair<quint32, quint32>(fixtureId, 3), 0)) / 256.0;
    const double pan = head.panK * panValue + head.panT;
    const double tilt = head.tiltK * tiltValue + head.tiltT;
    const double dx = qSin(tilt) * qCos(pan);
    const double dy = qSin(tilt) * qSin(pan);
    const double dz = -qCos(tilt);
    const double s = qAbs(dz) > 1e-6 ? (planeZ - head.z) / dz : 0.0;
    return DecodedBeamTarget{ head.x + dx * s, head.y + dy * s };
}

double stageEdgeDistance(const DecodedBeamTarget &target,
                         double sx, double sy)
{
    return qMin(qMin(qAbs(target.y), qAbs(target.x - sx)),
                qMin(qAbs(target.y - sy), qAbs(target.x)));
}

double perimeterPosition(const DecodedBeamTarget &target,
                         double sx, double sy)
{
    const double dist[4] = {
        qAbs(target.y), qAbs(target.x - sx),
        qAbs(target.y - sy), qAbs(target.x)
    };
    int edge = 0;
    for (int i = 1; i < 4; i++)
        if (dist[i] < dist[edge])
            edge = i;

    const double perimeter = 2.0 * (sx + sy);
    double position = 0.0;
    switch (edge)
    {
    case 0: position = target.x; break;
    case 1: position = sx + target.y; break;
    case 2: position = sx + sy + (sx - target.x); break;
    default: position = 2.0 * sx + sy + (sy - target.y); break;
    }
    position = std::fmod(position, perimeter);
    if (position < 0.0)
        position += perimeter;
    return position;
}

} // anonymous namespace

void LiveMusicEngine_Test::initTestCase()
{
    m_doc = new Doc(this);
    QDir dir(INTERNAL_FIXTUREDIR);
    dir.setFilter(QDir::Files);
    dir.setNameFilters(QStringList() << QString("*%1").arg(KExtFixture));
    QVERIFY(m_doc->fixtureDefCache()->loadMap(dir) == true);
}

void LiveMusicEngine_Test::cleanupTestCase()
{
    delete m_doc;
}

void LiveMusicEngine_Test::init()
{
    m_doc->clearContents();
}

void LiveMusicEngine_Test::cleanup()
{
}

Fixture *LiveMusicEngine_Test::addFixture(const QString &manufacturer,
                                          const QString &model,
                                          const QString &modeName,
                                          quint32 address)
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

LiveMusic::Song LiveMusicEngine_Test::makeSong()
{
    LiveMusic::Song song;
    song.id = "test-song";
    song.title = "Test Anthem";
    song.artist = "Unit Test";
    song.genre = "Dance";
    song.duration = 120.0;
    song.bpm = 120.0;
    song.beatOffset = 0.0;
    song.lowConfidence = false;

    LiveMusic::Part intro;
    intro.start = 0.0;
    intro.end = 8.0;
    intro.type = "intro";
    intro.label = "Intro";
    intro.energyDb = -22.0;
    song.parts.append(intro);

    LiveMusic::Part verse;
    verse.start = 8.0;
    verse.end = 40.0;
    verse.type = "verse";
    verse.label = "Verse 1";
    verse.energyDb = -12.0;
    song.parts.append(verse);

    LiveMusic::Part chorus;
    chorus.start = 40.0;
    chorus.end = 90.0;
    chorus.type = "chorus";
    chorus.label = "Chorus 1";
    chorus.energyDb = -8.0;
    song.parts.append(chorus);

    LiveMusic::Part outro;
    outro.start = 90.0;
    outro.end = 120.0;
    outro.type = "outro";
    outro.label = "Outro";
    outro.energyDb = -20.0;
    song.parts.append(outro);

    LiveMusic::Drop drop;
    drop.time = 10.0;
    drop.confidence = 0.9;
    drop.type = "drop";
    drop.label = "Drop";
    song.drops.append(drop);

    return song;
}

LiveMusic::Playback LiveMusicEngine_Test::makePlayback()
{
    LiveMusic::Playback playback;
    playback.active = true;
    playback.playing = true;
    playback.position = 0.0;
    playback.duration = 120.0;
    playback.id = "test-song";
    playback.title = "Test Anthem";
    playback.artist = "Unit Test";
    playback.genre = "Dance";
    return playback;
}

void LiveMusicEngine_Test::styleDetection()
{
    LiveMusic::Song song;
    song.title = "The HampsterDance Song";
    QCOMPARE(LiveMusic::LiveMusicEngine::detectStyle(song), int(LiveMusic::StyleParty));

    song.title.clear();
    song.genre = "House / Techno";
    QCOMPARE(LiveMusic::LiveMusicEngine::detectStyle(song), int(LiveMusic::StyleEDM));

    song.genre = "Jazz";
    QCOMPARE(LiveMusic::LiveMusicEngine::detectStyle(song), int(LiveMusic::StyleJazz));

    song.genre.clear();
    QCOMPARE(LiveMusic::LiveMusicEngine::detectStyle(song), int(LiveMusic::StyleUnknown));

    song.genre = "Deutschrap";
    QCOMPARE(LiveMusic::LiveMusicEngine::detectStyle(song), int(LiveMusic::StyleHipHop));

    song.genre = "Hardstyle / Rawstyle";
    QCOMPARE(LiveMusic::LiveMusicEngine::detectStyle(song), int(LiveMusic::StyleEDM));

    song.genre = "Reggae";
    QCOMPARE(LiveMusic::LiveMusicEngine::detectStyle(song), int(LiveMusic::StyleReggae));

    song.genre = "Klassik";
    QCOMPARE(LiveMusic::LiveMusicEngine::detectStyle(song), int(LiveMusic::StyleAcoustic));

    // Without a genre tag, audio characteristics should still give a useful
    // guess instead of blindly returning Unknown.
    LiveMusic::Song fast;
    fast.bpm = 128.0;
    fast.duration = 180.0;
    fast.loudness = -9.0;
    fast.dynamicRange = 5.0;
    for (int i = 0; i < 20; i++)
    {
        LiveMusic::TimelinePoint p;
        p.time = i * 9.0;
        p.rmsDb = -10.0;
        p.low = 0.75;
        p.mid = 0.55;
        p.high = 0.55;
        fast.timeline.append(p);
    }
    QCOMPARE(LiveMusic::LiveMusicEngine::detectStyle(fast), int(LiveMusic::StyleEDM));
}

void LiveMusicEngine_Test::channelAllowance()
{
    Fixture *head = addFixture("Lixada", "Mini Gobo Moving Head", "11 Channel", 0);
    QVERIFY(head != NULL);

    LiveMusic::LiveMusicEngine engine(m_doc);
    LiveMusic::FixtureConfig config;
    config.fixtureId = head->id();
    config.allChannels = false;
    config.allowedChannels.insert(0); // Pan
    config.allowedChannels.insert(1); // Pan fine
    engine.setFixtures(QList<LiveMusic::FixtureConfig>() << config);
    engine.setSettings(LiveMusic::ShowSettings());
    engine.setSong(makeSong());
    engine.setPlayback(makePlayback());

    const QMap<QPair<quint32, quint32>, uchar> frame = engine.render(12.34);
    QVERIFY(frame.isEmpty() == false);
    for (QMap<QPair<quint32, quint32>, uchar>::const_iterator it = frame.constBegin();
         it != frame.constEnd(); ++it)
    {
        QCOMPARE(it.key().first, head->id());
        QVERIFY(it.key().second == 0 || it.key().second == 1);
    }

    // An explicitly empty allowance must not emit anything at all.
    config.allowedChannels.clear();
    engine.setFixtures(QList<LiveMusic::FixtureConfig>() << config);
    QVERIFY(engine.render(12.34).isEmpty());
}

void LiveMusicEngine_Test::beatAndDrop()
{
    Fixture *par = addFixture("Showtec", "Compact Par 18 MKII", "4 Channel", 0);
    QVERIFY(par != NULL);

    LiveMusic::LiveMusicEngine engine(m_doc);
    LiveMusic::FixtureConfig config;
    config.fixtureId = par->id();
    config.allChannels = true;

    LiveMusic::ShowSettings settings;
    settings.allowStrobe = true;
    engine.setFixtures(QList<LiveMusic::FixtureConfig>() << config);
    engine.setSettings(settings);
    engine.setSong(makeSong());
    engine.setPlayback(makePlayback());

    LiveMusic::FrameInfo info;
    const QMap<QPair<quint32, quint32>, uchar> dropFrame = engine.render(10.05, &info);
    QVERIFY(dropFrame.isEmpty() == false);
    QCOMPARE(info.section, int(LiveMusic::SectionDrop));
    QVERIFY(info.drop > 0.5);
    QVERIFY(info.bpm == 120.0);
    QVERIFY(info.beatPhase >= 0.0 && info.beatPhase < 1.0);

    // Same beat phase, but long after the drop: the drop pulse must be gone.
    LiveMusic::FrameInfo laterInfo;
    const QMap<QPair<quint32, quint32>, uchar> laterFrame = engine.render(20.05, &laterInfo);
    QVERIFY(laterFrame.isEmpty() == false);
    QCOMPARE(laterInfo.beatPhase, info.beatPhase);
    QVERIFY(laterInfo.drop < info.drop);

    // Movement changes between beat positions.
    QVERIFY(engine.render(12.00).value(QPair<quint32, quint32>(par->id(), 0)) !=
            engine.render(12.20).value(QPair<quint32, quint32>(par->id(), 0)));
}

void LiveMusicEngine_Test::stageRoles()
{
    Fixture *head = addFixture("Lixada", "Mini Gobo Moving Head", "11 Channel", 0);
    Fixture *par = addFixture("Showtec", "Compact Par 18 MKII", "6 Channel", 20);
    Fixture *hazer = addFixture("Antari", "F-5D Fazer", "1 Channel", 40);
    QVERIFY(head != NULL);
    QVERIFY(par != NULL);
    QVERIFY(hazer != NULL);

    LiveMusic::LiveMusicEngine engine(m_doc);
    QList<LiveMusic::FixtureConfig> configs;
    Fixture *fixtureList[3] = { head, par, hazer };
    for (int i = 0; i < 3; i++)
    {
        Fixture *fixture = fixtureList[i];
        LiveMusic::FixtureConfig config;
        config.fixtureId = fixture->id();
        config.allChannels = true;
        configs << config;
    }

    LiveMusic::ShowSettings settings;
    settings.allowStrobe = true;
    settings.allowGobo = true;
    settings.allowPrism = true;
    settings.allowBeam = true;
    settings.allowSmoke = true;
    settings.allowMovement = true;
    settings.energy = 85;

    engine.setFixtures(configs);
    engine.setSettings(settings);
    engine.setSong(makeSong());
    engine.setPlayback(makePlayback());

    const QMap<QPair<quint32, quint32>, uchar> frame = engine.render(10.05);
    QVERIFY(frame.size() > 10);

    // Movement: pan/tilt channels of the moving head are driven.
    QVERIFY(frame.contains(QPair<quint32, quint32>(head->id(), 0)));
    QVERIFY(frame.contains(QPair<quint32, quint32>(head->id(), 2)));
    // Colour: RGB of the par, colour wheel of the head.
    QVERIFY(frame.contains(QPair<quint32, quint32>(par->id(), 1)));
    QVERIFY(frame.contains(QPair<quint32, quint32>(par->id(), 2)));
    QVERIFY(frame.contains(QPair<quint32, quint32>(par->id(), 3)));
    QVERIFY(frame.contains(QPair<quint32, quint32>(head->id(), 4)));
    // Gobo / shutter of the moving head.
    QVERIFY(frame.contains(QPair<quint32, quint32>(head->id(), 5)));
    QVERIFY(frame.contains(QPair<quint32, quint32>(head->id(), 9)));
    // Haze output during the drop.
    QVERIFY(frame.contains(QPair<quint32, quint32>(hazer->id(), 0)));
    QVERIFY(frame.value(QPair<quint32, quint32>(hazer->id(), 0)) > 0);

    const QMap<QString, QList<quint32> > roles =
            engine.defaultRoles(head->id());
    QVERIFY(roles.value("movement").contains(0));
    QVERIFY(roles.value("color").contains(4));
    QVERIFY(roles.value("gobo").contains(5));
    QVERIFY(roles.value("shutter").isEmpty() == false);
}

void LiveMusicEngine_Test::sectionAndScene()
{
    LiveMusic::LiveMusicEngine engine(m_doc);
    engine.setSong(makeSong());
    engine.setPlayback(makePlayback());

    LiveMusic::FrameInfo info = engine.frameInfo(2.0);
    QCOMPARE(info.section, int(LiveMusic::SectionIntro));
    info = engine.frameInfo(42.0);
    QCOMPARE(info.section, int(LiveMusic::SectionChorus));
    info = engine.frameInfo(95.0);
    QCOMPARE(info.section, int(LiveMusic::SectionOutro));

    QVERIFY(LiveMusic::sceneName(info.scene).isEmpty() == false);
    QVERIFY(QString(LiveMusic::styleName(info.style)).isEmpty() == false);
}


void LiveMusicEngine_Test::segmentedFixtures()
{
    // The built-in Varytec Colors NerveStrobe HP 68ch mode exposes 12
    // individual RGBW segments. Every segment must be addressed separately.
    Fixture *nerve = addFixture("Varytec", "Colors NerveStrobe HP", "68 Channel", 0);
    QVERIFY(nerve != NULL);
    QCOMPARE(nerve->heads(), 12);

    LiveMusic::LiveMusicEngine engine(m_doc);
    LiveMusic::FixtureConfig config;
    config.fixtureId = nerve->id();
    config.allChannels = true;
    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleEDM;
    settings.energy = 100;
    settings.intensityLimit = 100;
    settings.changeBars = 1;
    settings.allowColor = true;
    settings.allowStrobe = true;
    engine.setFixtures(QList<LiveMusic::FixtureConfig>() << config);
    engine.setSettings(settings);
    engine.setSong(makeSong());
    engine.setPlayback(makePlayback());

    bool allChannelsPresent = true;
    bool segmentsDiffer = false;
    bool macroOff = true;
    for (double pos = 10.0; pos < 30.0; pos += 0.07)
    {
        const QMap<QPair<quint32, quint32>, uchar> frame = engine.render(pos);
        for (quint32 ch = 8; ch <= 67; ch++)
        {
            if (frame.contains(QPair<quint32, quint32>(nerve->id(), ch)) == false)
                allChannelsPresent = false;
        }
        if (frame.contains(QPair<quint32, quint32>(nerve->id(), 5)))
        {
            if (frame.value(QPair<quint32, quint32>(nerve->id(), 5)) > 5)
                macroOff = false;
        }
        for (int h = 0; h < 12; h++)
        {
            const quint32 dim = 8 + h * 5;
            const uchar first = frame.value(QPair<quint32, quint32>(nerve->id(), dim));
            for (int j = h + 1; j < 12; j++)
            {
                const quint32 other = 8 + j * 5;
                if (frame.value(QPair<quint32, quint32>(nerve->id(), other)) != first)
                    segmentsDiffer = true;
            }
        }
    }
    QVERIFY(allChannelsPresent);
    QVERIFY(segmentsDiffer);
    QVERIFY(macroOff);

    // Build a 3-segment RGBW fixture with a 0..169 dimmer controller similar
    // to the Eurolite LED CLS-18 15-channel mode.
    m_doc->clearContents();
    QLCFixtureDef *def = new QLCFixtureDef();
    def->setManufacturer("Test");
    def->setModel("CLS-18 Segment Test");
    def->setType(QLCFixtureDef::ColorChanger);

    QLCChannel *dimmer = new QLCChannel();
    dimmer->setName("Dimmer Controller");
    dimmer->setGroup(QLCChannel::Intensity);
    dimmer->setPreset(QLCChannel::IntensityMasterDimmer);
    dimmer->addCapability(new QLCCapability(0, 169, "Dimmer"));
    dimmer->addCapability(new QLCCapability(170, 229, "Speed"));
    def->addChannel(dimmer);

    QLCChannel *strobe = new QLCChannel();
    strobe->setName("Strobe");
    strobe->setGroup(QLCChannel::Shutter);
    strobe->setPreset(QLCChannel::ShutterStrobeSlowFast);
    def->addChannel(strobe);

    const char *colourNames[4] = { "Red", "Green", "Blue", "White" };
    const QLCChannel::PrimaryColour colours[4] = {
        QLCChannel::Red, QLCChannel::Green, QLCChannel::Blue, QLCChannel::White };
    const QLCChannel::Preset presets[4] = {
        QLCChannel::IntensityRed, QLCChannel::IntensityGreen,
        QLCChannel::IntensityBlue, QLCChannel::IntensityWhite };

    QList<quint32> segmentChannels;
    for (int s = 0; s < 3; s++)
    {
        for (int c = 0; c < 4; c++)
        {
            QLCChannel *ch = new QLCChannel();
            ch->setName(QString("%1 %2").arg(colourNames[c]).arg(s + 1));
            ch->setGroup(QLCChannel::Intensity);
            ch->setColour(colours[c]);
            ch->setPreset(presets[c]);
            def->addChannel(ch);
        }
    }

    QLCFixtureMode *mode = new QLCFixtureMode(def);
    mode->setName("15 Channel");
    QLCChannel *ch = def->channels().at(0);
    mode->insertChannel(ch, 0);
    ch = def->channels().at(1);
    mode->insertChannel(ch, 1);
    const QList<QLCChannel *> allChannels = def->channels();
    for (int i = 2; i < allChannels.size(); i++)
        mode->insertChannel(allChannels.at(i), i);

    for (int s = 0; s < 3; s++)
    {
        QLCFixtureHead head;
        const quint32 base = 2 + s * 4;
        for (quint32 c = 0; c < 4; c++)
        {
            head.addChannel(base + c);
            segmentChannels.append(base + c);
        }
        mode->insertHead(-1, head);
    }
    def->addMode(mode);
    QVERIFY(m_doc->fixtureDefCache()->addFixtureDef(def) == true);

    Fixture *cls = addFixture("Test", "CLS-18 Segment Test", "15 Channel", 0);
    QVERIFY(cls != NULL);
    QCOMPARE(cls->heads(), 3);

    LiveMusic::LiveMusicEngine engine2(m_doc);
    config.fixtureId = cls->id();
    engine2.setFixtures(QList<LiveMusic::FixtureConfig>() << config);
    engine2.setSettings(settings);
    engine2.setSong(makeSong());
    engine2.setPlayback(makePlayback());

    bool dimmerRangeOk = true;
    bool rgbPresent = true;
    bool rgbVaries = false;
    for (double pos = 10.0; pos < 30.0; pos += 0.07)
    {
        const QMap<QPair<quint32, quint32>, uchar> frame = engine2.render(pos);
        if (frame.contains(QPair<quint32, quint32>(cls->id(), 0))
                && frame.value(QPair<quint32, quint32>(cls->id(), 0)) > 169)
            dimmerRangeOk = false;
        foreach (quint32 channel, segmentChannels)
        {
            if (frame.contains(QPair<quint32, quint32>(cls->id(), channel)) == false)
                rgbPresent = false;
        }
        for (int s = 0; s < 3; s++)
        {
            const quint32 red = 2 + s * 4;
            const uchar first = frame.value(QPair<quint32, quint32>(cls->id(), red));
            for (int t = s + 1; t < 3; t++)
            {
                const quint32 other = 2 + t * 4;
                if (frame.value(QPair<quint32, quint32>(cls->id(), other)) != first)
                    rgbVaries = true;
            }
        }
    }
    QVERIFY(dimmerRangeOk);
    QVERIFY(rgbPresent);
    QVERIFY(rgbVaries);
}

void LiveMusicEngine_Test::effectLibrary()
{
    QVERIFY(int(LiveMusic::SceneCount) >= 38);
    QSet<QString> names;
    for (int i = 0; i < int(LiveMusic::SceneCount); i++)
    {
        const QString name = LiveMusic::sceneName(i);
        QVERIFY(name.isEmpty() == false);
        QVERIFY(names.contains(name) == false);
        names.insert(name);
    }

    QSet<QString> modeNames;
    for (int i = LiveMusic::ColorAuto; i <= LiveMusic::ColorOcean; i++)
    {
        const QString name = LiveMusic::colorModeName(i);
        QVERIFY(name.isEmpty() == false);
        QVERIFY(modeNames.contains(name) == false);
        modeNames.insert(name);
    }

    // Render a long section of a multi-segment bar and make sure the engine
    // explores several scenes and actually turns segments off (dark states)
    // rather than leaving every lamp on all the time.
    Fixture *nerve = addFixture("Varytec", "Colors NerveStrobe HP", "68 Channel", 0);
    QVERIFY(nerve != NULL);

    LiveMusic::LiveMusicEngine engine(m_doc);
    LiveMusic::FixtureConfig config;
    config.fixtureId = nerve->id();
    config.allChannels = true;
    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleEDM;
    settings.energy = 90;
    settings.changeBars = 1;
    engine.setFixtures(QList<LiveMusic::FixtureConfig>() << config);
    engine.setSettings(settings);
    engine.setSong(makeSong());
    engine.setPlayback(makePlayback());

    QSet<int> scenes;
    bool sawOffSegment = false;
    for (double pos = 40.0; pos < 90.0; pos += 0.19)
    {
        LiveMusic::FrameInfo info;
        const QMap<QPair<quint32, quint32>, uchar> frame = engine.render(pos, &info);
        scenes.insert(info.scene);
        int minLevel = 255;
        int maxLevel = 0;
        for (int h = 0; h < 12; h++)
        {
            const int v = int(frame.value(QPair<quint32, quint32>(nerve->id(), 8 + h * 5)));
            minLevel = qMin(minLevel, v);
            maxLevel = qMax(maxLevel, v);
        }
        if (maxLevel > 10 && minLevel < maxLevel * 0.65)
            sawOffSegment = true;
    }
    QVERIFY(scenes.size() >= 3);
    QVERIFY(sawOffSegment);
}


void LiveMusicEngine_Test::safetyLimits()
{
    QSet<QString> sceneNames;
    sceneNames << "Ambient Glow" << "Colour Fade" << "Soft Chase"
               << "Moonlight" << "Sunrise" << "Drift" << "Room Wash";
    for (int i = 0; i < int(LiveMusic::SceneCount); i++)
    {
        if (sceneNames.contains(LiveMusic::sceneName(i)))
            sceneNames.remove(LiveMusic::sceneName(i));
    }
    QVERIFY(sceneNames.isEmpty());

    Fixture *par = addFixture("Showtec", "Compact Par 18 MKII", "6 Channel", 0);
    Fixture *hazer = addFixture("Antari", "F-5D Fazer", "1 Channel", 20);
    QVERIFY(par != NULL);
    QVERIFY(hazer != NULL);

    LiveMusic::Song song = makeSong();
    song.duration = 120.0;
    song.parts.clear();
    LiveMusic::Part intro;
    intro.start = 0.0; intro.end = 10.0; intro.type = "intro"; intro.label = "Intro";
    intro.energyDb = -22.0;
    LiveMusic::Part chorus;
    chorus.start = 10.0; chorus.end = 90.0; chorus.type = "chorus"; chorus.label = "Chorus 1";
    chorus.energyDb = -8.0;
    LiveMusic::Part outro;
    outro.start = 90.0; outro.end = 120.0; outro.type = "outro"; outro.label = "Outro";
    outro.energyDb = -20.0;
    song.parts << intro << chorus << outro;
    song.drops.clear();
    LiveMusic::Drop drop;
    drop.time = 10.0;
    drop.confidence = 0.95;
    drop.type = "drop";
    drop.label = "Drop";
    song.drops.append(drop);

    LiveMusic::Playback playback = makePlayback();
    playback.duration = 120.0;

    LiveMusic::LiveMusicEngine engine(m_doc);
    LiveMusic::FixtureConfig c1;
    c1.fixtureId = par->id();
    c1.allChannels = true;
    LiveMusic::FixtureConfig c2;
    c2.fixtureId = hazer->id();
    c2.allChannels = true;
    engine.setFixtures(QList<LiveMusic::FixtureConfig>() << c1 << c2);
    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleEDM;
    settings.energy = 90;
    settings.changeBars = 2;
    settings.allowStrobe = true;
    settings.allowSmoke = true;
    settings.maxStrobeSeconds = 3.0;
    settings.maxFogSeconds = 3.0;
    engine.setSettings(settings);
    engine.setSong(song);
    engine.setPlayback(playback);

    auto strobeTime = [&](double limit) -> double
    {
        settings.maxStrobeSeconds = limit;
        engine.setSettings(settings);
        // Sum strobe time per scene rendition; the hard limit applies to
        // each rendition individually.
        QMap<double, double> perRendition;
        double maxRendition = 0.0;
        for (double pos = 0.0; pos < 90.0; pos += 0.05)
        {
            const QMap<QPair<quint32, quint32>, uchar> frame = engine.render(pos);
            if (frame.value(QPair<quint32, quint32>(par->id(), 4)) > 0)
            {
                const LiveMusic::FrameInfo fi = engine.frameInfo(pos);
                const double key = fi.sceneStart;
                perRendition[key] += 0.05;
                if (perRendition.value(key) > maxRendition)
                    maxRendition = perRendition.value(key);
            }
        }
        return maxRendition;
    };

    const double defaultStrobe = strobeTime(3.0);
    QVERIFY(defaultStrobe > 0.0);
    QVERIFY(defaultStrobe <= 3.06);
    const double shortStrobe = strobeTime(1.0);
    QVERIFY(shortStrobe > 0.0);
    QVERIFY(shortStrobe <= 1.06);
    QVERIFY(shortStrobe < defaultStrobe);
    QCOMPARE(strobeTime(0.0), 0.0);

    // Fog: several cues are available, but the total output time per song
    // must always stay below the configured budget.
    song.duration = 120.0;
    song.parts.clear();
    const double starts[] = { 0.0, 10.0, 30.0, 50.0, 70.0, 90.0 };
    const double ends[] = { 10.0, 30.0, 50.0, 70.0, 90.0, 120.0 };
    const char *types[] = { "intro", "verse", "chorus", "drop", "chorus", "outro" };
    for (int i = 0; i < 6; i++)
    {
        LiveMusic::Part part;
        part.start = starts[i];
        part.end = ends[i];
        part.type = types[i];
        part.label = types[i];
        part.energyDb = -12.0;
        song.parts.append(part);
    }
    LiveMusic::Drop extra1 = drop;
    extra1.time = 30.0;
    extra1.confidence = 0.9;
    LiveMusic::Drop extra2 = drop;
    extra2.time = 50.0;
    extra2.confidence = 0.95;
    LiveMusic::Drop extra3 = drop;
    extra3.time = 75.0;
    extra3.confidence = 0.8;
    song.drops << extra1 << extra2 << extra3;
    playback.duration = 120.0;
    engine.setSong(song);
    engine.setPlayback(playback);

    auto fogTime = [&](double limit) -> double
    {
        settings.maxFogSeconds = limit;
        engine.setSettings(settings);
        double total = 0.0;
        for (double pos = 0.0; pos < 120.0; pos += 0.05)
        {
            const QMap<QPair<quint32, quint32>, uchar> frame = engine.render(pos);
            if (frame.value(QPair<quint32, quint32>(hazer->id(), 0)) > 0)
                total += 0.05;
        }
        return total;
    };

    const double defaultFog = fogTime(3.0);
    QVERIFY(defaultFog > 0.0);
    QVERIFY(defaultFog <= 3.06);
    const double shortFog = fogTime(1.0);
    QVERIFY(shortFog > 0.0);
    QVERIFY(shortFog <= 1.06);
    QVERIFY(shortFog < defaultFog);
    QCOMPARE(fogTime(0.0), 0.0);
}

void LiveMusicEngine_Test::calmAndConsistency()
{
    const QList<int> calmScenes = {
        LiveMusic::SceneAmbientGlow, LiveMusic::SceneColorFade,
        LiveMusic::SceneSoftChase, LiveMusic::SceneMoonlight,
        LiveMusic::SceneSunrise, LiveMusic::SceneDrift,
        LiveMusic::SceneRoomWash, LiveMusic::SceneBreathe,
        LiveMusic::SceneSmokeBreak, LiveMusic::SceneTwinkle,
        LiveMusic::SceneFireflies
    };
    const QList<int> flashyScenes = {
        LiveMusic::SceneStrobeDrop, LiveMusic::SceneWhiteOut,
        LiveMusic::SceneStrobeChase, LiveMusic::SceneSparkle,
        LiveMusic::SceneBlink, LiveMusic::SceneBallyhoo,
        LiveMusic::ScenePrismRush, LiveMusic::SceneGoboSpin,
        LiveMusic::ScenePinwheel, LiveMusic::SceneChecker,
        LiveMusic::SceneAlternating, LiveMusic::SceneHeartbeat
    };

    LiveMusic::Song song;
    song.id = "calm-consistency";
    song.title = "Morning Light";
    song.artist = "Quiet Test";
    song.genre = "Acoustic";
    song.duration = 120.0;
    song.bpm = 84.0;
    song.loudness = -20.0;
    song.dynamicRange = 12.0;
    song.lowConfidence = false;
    song.bpmConfidence = 0.7;
    for (int i = 0; i < 5; i++)
    {
        LiveMusic::Part intro;
        if (i == 0)
        {
            intro.start = 0.0; intro.end = 4.0; intro.type = "intro"; intro.label = "Intro";
            song.parts.append(intro);
        }
        LiveMusic::Part verse;
        verse.start = 4.0 + i * 22.0;
        verse.end = verse.start + 12.0;
        verse.type = "verse";
        verse.label = QString("Verse %1").arg(i + 1);
        song.parts.append(verse);
        LiveMusic::Part chorus;
        chorus.start = verse.end;
        chorus.end = chorus.start + 10.0;
        chorus.type = "chorus";
        chorus.label = QString("Chorus %1").arg(i + 1);
        song.parts.append(chorus);
    }
    song.parts.last().end = song.duration;

    LiveMusic::LiveMusicEngine engine(m_doc);
    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleAuto;
    settings.changeBars = 4;
    engine.setSettings(settings);
    engine.setSong(song);
    LiveMusic::Playback playback = makePlayback();
    playback.duration = song.duration;
    engine.setPlayback(playback);

    QSet<int> verseScenes;
    int calmCount = 0;
    for (int i = 0; i < 5; i++)
    {
        const double pos = 4.0 + i * 22.0 + 4.5;
        const LiveMusic::FrameInfo info = engine.frameInfo(pos);
        verseScenes.insert(info.scene);
        if (calmScenes.contains(info.scene))
            calmCount++;
    }
    QVERIFY(verseScenes.size() <= 3);
    QVERIFY(calmCount >= 3);

    // Calm songs should strongly favour calm scenes over flashy scenes.
    int sampled = 0;
    int flashy = 0;
    for (int s = 0; s < 12; s++)
    {
        LiveMusic::Song calm;
        calm.id = QString("calm-%1").arg(s);
        calm.title = QString("Gentle Track %1").arg(s);
        calm.artist = "Test";
        calm.genre = s % 2 == 0 ? "Acoustic" : "Jazz";
        calm.duration = 180.0;
        calm.bpm = 80.0 + (s % 5) * 4.0;
        calm.loudness = -21.0;
        calm.dynamicRange = 12.0;
        LiveMusic::Part p;
        p.start = 0.0;
        p.end = 180.0;
        p.type = "verse";
        p.label = "Verse 1";
        calm.parts.append(p);
        LiveMusic::LiveMusicEngine e(m_doc);
        LiveMusic::ShowSettings cs;
        cs.style = LiveMusic::StyleAuto;
        e.setSettings(cs);
        e.setSong(calm);
        e.setPlayback(playback);
        for (double t = 10.0; t < 170.0; t += 12.0)
        {
            const LiveMusic::FrameInfo fi = e.frameInfo(t);
            sampled++;
            if (flashyScenes.contains(fi.scene))
                flashy++;
        }
    }
    QVERIFY(sampled > 50);
    QVERIFY2(flashy * 4 < sampled, qPrintable(QString("flashy=%1 sampled=%2").arg(flashy).arg(sampled)));
}

void LiveMusicEngine_Test::movementAndGating()
{
    Fixture *head = addFixture("Lixada", "Mini Gobo Moving Head", "11 Channel", 0);
    Fixture *derby = addFixture("Varytec", "LED Derby ST", "4 Channel", 20);
    QVERIFY(head != NULL);
    QVERIFY(derby != NULL);

    LiveMusic::LiveMusicEngine engine(m_doc);
    LiveMusic::FixtureConfig hc;
    hc.fixtureId = head->id();
    hc.allChannels = true;
    LiveMusic::FixtureConfig dc;
    dc.fixtureId = derby->id();
    dc.allChannels = true;
    engine.setFixtures(QList<LiveMusic::FixtureConfig>() << hc << dc);

    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleEDM;
    settings.energy = 85;
    settings.changeBars = 4;
    settings.allowMovement = true;
    settings.allowStrobe = true;
    settings.allowGobo = true;
    settings.allowPrism = true;
    settings.allowBeam = true;
    engine.setSettings(settings);

    LiveMusic::Song calm = makeSong();
    calm.id = "calm-gate";
    calm.title = "Quiet";
    calm.artist = "Test";
    calm.genre = "Acoustic";
    calm.bpm = 80.0;
    calm.duration = 60.0;
    calm.parts.clear();
    calm.drops.clear();
    LiveMusic::Part p;
    p.start = 0.0; p.end = 60.0; p.type = "intro"; p.label = "Intro";
    calm.parts.append(p);
    LiveMusic::Playback playback = makePlayback();
    playback.duration = 60.0;
    engine.setSong(calm);
    engine.setPlayback(playback);

    const QMap<QPair<quint32, quint32>, uchar> intro = engine.render(3.0);
    QCOMPARE(int(intro.value(QPair<quint32, quint32>(derby->id(), 2))), 0);
    QVERIFY(intro.value(QPair<quint32, quint32>(derby->id(), 0)) <= 5);
    QCOMPARE(int(intro.value(QPair<quint32, quint32>(head->id(), 5))), 0);
    const uchar panA = intro.value(QPair<quint32, quint32>(head->id(), 0));
    const QMap<QPair<quint32, quint32>, uchar> intro2 = engine.render(3.2);
    const int panIntroDelta = qAbs(int(intro2.value(QPair<quint32, quint32>(head->id(), 0))) - int(panA));
    QVERIFY2(panIntroDelta <= 6, qPrintable(QString("intro pan delta %1").arg(panIntroDelta)));

    LiveMusic::Song energetic = makeSong();
    energetic.id = "energy-gate";
    energetic.title = "Dance All Night";
    energetic.artist = "Test";
    energetic.genre = "EDM";
    energetic.bpm = 128.0;
    energetic.duration = 64.0;
    energetic.parts.clear();
    energetic.drops.clear();
    LiveMusic::Part introPart;
    introPart.start = 0.0; introPart.end = 8.0; introPart.type = "intro"; introPart.label = "Intro";
    LiveMusic::Part chorusPart;
    chorusPart.start = 8.0; chorusPart.end = 36.0; chorusPart.type = "chorus"; chorusPart.label = "Chorus";
    LiveMusic::Part dropPart;
    dropPart.start = 36.0; dropPart.end = 64.0; dropPart.type = "drop"; dropPart.label = "Drop";
    energetic.parts << introPart << chorusPart << dropPart;
    LiveMusic::Drop drop;
    drop.time = 36.0; drop.confidence = 0.95; drop.type = "drop"; drop.label = "Drop";
    energetic.drops << drop;
    playback.duration = 64.0;
    engine.setSong(energetic);
    engine.setPlayback(playback);

    int maxPanDelta = 0;
    bool moved = false;
    int previousPan = -1;
    bool derbyEverOn = false;
    bool derbyEverOff = false;
    for (double pos = 8.0; pos < 60.0; pos += 0.2)
    {
        const QMap<QPair<quint32, quint32>, uchar> frame = engine.render(pos);
        const int pan = int(frame.value(QPair<quint32, quint32>(head->id(), 0)));
        if (previousPan >= 0)
        {
            const int delta = qAbs(pan - previousPan);
            maxPanDelta = qMax(maxPanDelta, delta);
            if (delta > 0)
                moved = true;
        }
        previousPan = pan;
        const int motor = int(frame.value(QPair<quint32, quint32>(derby->id(), 2)));
        if (motor > 0) derbyEverOn = true;
        else derbyEverOff = true;
    }
    QVERIFY(moved);
    QVERIFY2(maxPanDelta <= 45, qPrintable(QString("max pan delta %1").arg(maxPanDelta)));
    QVERIFY(derbyEverOff);
    QVERIFY2(derbyEverOn, "effect fixture should activate during energetic chorus/drop");
}

void LiveMusicEngine_Test::calibratedMovingHeadPaths()
{
    Fixture *head0 = addFixture("Lixada", "Mini Gobo Moving Head", "11 Channel", 0);
    Fixture *head1 = addFixture("Lixada", "Mini Gobo Moving Head", "11 Channel", 20);
    Fixture *head2 = addFixture("Lixada", "Mini Gobo Moving Head", "11 Channel", 40);
    Fixture *head3 = addFixture("Lixada", "Mini Gobo Moving Head", "11 Channel", 60);
    QVERIFY(head0 != NULL && head1 != NULL && head2 != NULL && head3 != NULL);

    LiveMusic::StageCalibration calibration;
    calibration.stageWidth = 4.0;
    calibration.stageDepth = 4.0;
    calibration.roomMinX = -1.2;
    calibration.roomMaxX = 5.3;
    calibration.roomMinY = -3.0;
    calibration.roomMaxY = 4.0;
    calibration.roomMinZ = -0.5;
    calibration.roomMaxZ = 4.0;

    struct HeadCal
    {
        Fixture *fixture;
        double x, y, z, panK, panT, tiltK, tiltT;
    };
    const HeadCal headData[4] = {
        { head0, -0.750210, 1.044629, 2.190489, -0.037203567873, -6.15911046407, -0.0147491529201, 1.80922942486 },
        { head1,  0.543723, 0.395811, 2.697280, -0.0369199496551, -1.49197260621, -0.0153237483103, -4.35239302008 },
        { head2,  3.166745, 0.138667, 2.113582, -0.0368448641614, -1.65238843885, -0.0153218039806, -4.37817434559 },
        { head3,  4.159523, 1.177935, 2.493350, -0.0368471813027,  0.0893519450089, -0.0150259252571, -4.36988415778 }
    };
    for (int i = 0; i < 4; i++)
    {
        LiveMusic::CalibratedMovingHead head;
        head.fixtureId = headData[i].fixture->id();
        head.x = headData[i].x;
        head.y = headData[i].y;
        head.z = headData[i].z;
        head.panK = headData[i].panK;
        head.panT = headData[i].panT;
        head.tiltK = headData[i].tiltK;
        head.tiltT = headData[i].tiltT;
        calibration.heads.insert(head.fixtureId, head);
    }

    LiveMusic::Song song = makeSong();
    song.id = "calibrated-path-song";
    song.title = "Calibrated Paths";
    song.artist = "Test";
    song.genre = "EDM";
    song.duration = 120.0;
    song.bpm = 120.0;
    song.beatOffset = 0.0;
    song.lowConfidence = false;
    song.bpmConfidence = 0.85;
    song.parts.clear();
    song.drops.clear();
    LiveMusic::Part verse;
    verse.start = 0.0;
    verse.end = 120.0;
    verse.type = "verse";
    verse.label = "Verse 1";
    song.parts << verse;

    LiveMusic::Playback playback = makePlayback();
    playback.duration = song.duration;

    LiveMusic::LiveMusicEngine engine(m_doc);
    QList<LiveMusic::FixtureConfig> configs;
    for (int i = 0; i < 4; i++)
    {
        LiveMusic::FixtureConfig config;
        config.fixtureId = headData[i].fixture->id();
        config.allChannels = true;
        configs << config;
    }
    engine.setFixtures(configs);
    engine.setStageCalibration(calibration);
    engine.setSong(song);
    engine.setPlayback(playback);

    // Explicit stage path: every calibrated head follows the stage edge and
    // stays exactly one quarter of the perimeter apart.
    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleEDM;
    settings.movementStyle = LiveMusic::MovePath;
    settings.energy = 100;
    settings.changeBars = 4;
    settings.allowMovement = true;
    settings.allowStrobe = false;
    engine.setSettings(settings);

    const double quarter = (calibration.stageWidth + calibration.stageDepth) / 2.0;
    const double perimeter = 2.0 * (calibration.stageWidth + calibration.stageDepth);
    QVector<DecodedBeamTarget> firstTargets;
    for (int sample = 0; sample < 2; sample++)
    {
        const double position = 2.0 + sample * 1.25;
        const QMap<QPair<quint32, quint32>, uchar> frame = engine.render(position);
        QVector<double> coords;
        QVector<DecodedBeamTarget> targets;
        for (int i = 0; i < 4; i++)
        {
            const LiveMusic::CalibratedMovingHead *head =
                    calibration.head(headData[i].fixture->id());
            QVERIFY(head != NULL);
            QVERIFY(frame.contains(QPair<quint32, quint32>(head->fixtureId, 0)));
            QVERIFY(frame.contains(QPair<quint32, quint32>(head->fixtureId, 2)));
            const DecodedBeamTarget target = decodeBeamTarget(*head, frame,
                                                               head->fixtureId, 0.0);
            QVERIFY2(stageEdgeDistance(target, calibration.stageWidth,
                                       calibration.stageDepth) < 0.08,
                     qPrintable(QString("head %1 not on stage edge at %2,%3")
                                .arg(i).arg(target.x, 0, 'f', 3)
                                .arg(target.y, 0, 'f', 3)));
            coords << perimeterPosition(target, calibration.stageWidth,
                                        calibration.stageDepth);
            targets << target;
        }
        std::sort(coords.begin(), coords.end());
        for (int i = 0; i < coords.size(); i++)
        {
            const double next = (i + 1 < coords.size())
                    ? coords.at(i + 1) : coords.at(0) + perimeter;
            const double gap = next - coords.at(i);
            QVERIFY2(qAbs(gap - quarter) < 0.10,
                     qPrintable(QString("edge spacing %1 != %2")
                                .arg(gap).arg(quarter)));
        }
        if (sample == 0)
            firstTargets = targets;
        else
        {
            bool moved = false;
            for (int i = 0; i < targets.size(); i++)
            {
                if (qAbs(targets.at(i).x - firstTargets.at(i).x) > 0.02
                        || qAbs(targets.at(i).y - firstTargets.at(i).y) > 0.02)
                {
                    moved = true;
                    break;
                }
            }
            QVERIFY2(moved, "stage path did not move between samples");
        }
    }

    // Auto rotation: over consecutive renditions the show uses stage-contained
    // shapes, the equal-spacing stage path, and wild sweeps beyond the stage
    // footprint through the room.
    settings.movementStyle = LiveMusic::MoveAuto;
    engine.setSettings(settings);
    bool sawStageContained = false;
    bool sawStageEdgePath = false;
    bool sawWildRoom = false;
    for (double position = 1.0; position < 100.0; position += 0.25)
    {
        const QMap<QPair<quint32, quint32>, uchar> frame = engine.render(position);
        bool allInsideStage = true;
        bool allOnEdge = true;
        bool spacingOk = true;
        bool anyWildOutside = false;
        QVector<double> coords;
        for (int i = 0; i < 4; i++)
        {
            const LiveMusic::CalibratedMovingHead *head =
                    calibration.head(headData[i].fixture->id());
            const DecodedBeamTarget target = decodeBeamTarget(*head, frame,
                                                               head->fixtureId, 0.0);
            if (target.x < -0.08 || target.x > calibration.stageWidth + 0.08
                    || target.y < -0.08 || target.y > calibration.stageDepth + 0.08)
            {
                allInsideStage = false;
                if (target.x < -0.30 || target.x > calibration.stageWidth + 0.30
                        || target.y < -0.30
                        || target.y > calibration.stageDepth + 0.30)
                {
                    anyWildOutside = true;
                }
            }
            if (stageEdgeDistance(target, calibration.stageWidth,
                                  calibration.stageDepth) > 0.10)
                allOnEdge = false;
            coords << perimeterPosition(target, calibration.stageWidth,
                                        calibration.stageDepth);
        }
        std::sort(coords.begin(), coords.end());
        for (int i = 0; i < coords.size(); i++)
        {
            const double next = (i + 1 < coords.size())
                    ? coords.at(i + 1) : coords.at(0) + perimeter;
            if (qAbs((next - coords.at(i)) - quarter) > 0.12)
                spacingOk = false;
        }
        if (allInsideStage)
            sawStageContained = true;
        if (allOnEdge && spacingOk)
            sawStageEdgePath = true;
        if (anyWildOutside)
            sawWildRoom = true;
        if (sawStageContained && sawStageEdgePath && sawWildRoom)
            break;
    }
    QVERIFY2(sawStageContained, "auto movement never stayed on the stage");
    QVERIFY2(sawStageEdgePath, "auto movement never used the equal-spacing stage edge path");
    QVERIFY2(sawWildRoom, "auto movement never roamed through the room");
}

void LiveMusicEngine_Test::segmentedBpm()
{
    LiveMusic::Song song = makeSong();
    song.bpm = 120.0;
    song.duration = 30.0;
    LiveMusic::BpmSegment s1;
    s1.start = 0.0; s1.end = 10.0; s1.bpm = 90.0; s1.confidence = 0.9;
    LiveMusic::BpmSegment s2;
    s2.start = 10.0; s2.end = 20.0; s2.bpm = 150.0; s2.confidence = 0.9;
    LiveMusic::BpmSegment s3;
    s3.start = 20.0; s3.end = 30.0; s3.bpm = 80.0; s3.confidence = 0.9;
    song.bpmSegments << s1 << s2 << s3;

    LiveMusic::LiveMusicEngine engine(m_doc);
    engine.setSong(song);
    engine.setPlayback(makePlayback());
    QVERIFY(qAbs(engine.frameInfo(5.0).bpm - 90.0) < 0.01);
    QVERIFY(qAbs(engine.frameInfo(15.0).bpm - 150.0) < 0.01);
    QVERIFY(qAbs(engine.frameInfo(25.0).bpm - 80.0) < 0.01);

    // Beat position stays continuous across a tempo boundary.
    const LiveMusic::FrameInfo before = engine.frameInfo(9.999);
    const LiveMusic::FrameInfo after = engine.frameInfo(10.001);
    const double beatBefore = before.beat + before.beatPhase;
    const double beatAfter = after.beat + after.beatPhase;
    QVERIFY(qAbs(beatAfter - beatBefore) < 0.1);
}


void LiveMusicEngine_Test::shutterAndLayers()
{
    Fixture *head = addFixture("Varytec", "Hero Spot 90", "16 Channel", 0);
    Fixture *par = addFixture("Varytec", "LED Typhoon PAR Outdoor (12x10)", "10 channel", 30);
    QVERIFY(head != NULL);
    QVERIFY(par != NULL);

    LiveMusic::LiveMusicEngine engine(m_doc);
    LiveMusic::FixtureConfig hc;
    hc.fixtureId = head->id();
    hc.allChannels = true;
    LiveMusic::FixtureConfig pc;
    pc.fixtureId = par->id();
    pc.allChannels = true;
    engine.setFixtures(QList<LiveMusic::FixtureConfig>() << hc << pc);

    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleParty;
    settings.energy = 100;
    settings.changeBars = 4;
    settings.allowColor = true;
    settings.allowMovement = true;
    settings.allowGobo = true;
    settings.allowPrism = true;
    settings.allowBeam = true;
    settings.allowStrobe = true;
    engine.setSettings(settings);
    engine.setSong(makeSong());
    engine.setPlayback(makePlayback());

    bool checkedOpenShutter = false;
    bool checkedLayers = false;
    for (double pos = 10.0; pos < 90.0 && (checkedOpenShutter == false || checkedLayers == false); pos += 0.1)
    {
        const LiveMusic::FrameInfo fi = engine.frameInfo(pos);
        const QMap<QPair<quint32, quint32>, uchar> frame = engine.render(pos);
        const int shutter = int(frame.value(QPair<quint32, quint32>(head->id(), 6)));
        const int gobo = int(frame.value(QPair<quint32, quint32>(head->id(), 8)));
        const int gobo2 = int(frame.value(QPair<quint32, quint32>(head->id(), 9)));
        const int goboRot = int(frame.value(QPair<quint32, quint32>(head->id(), 10)));
        const int prism = int(frame.value(QPair<quint32, quint32>(head->id(), 12)));
        const int colorSelection = int(frame.value(QPair<quint32, quint32>(par->id(), 7)));
        const int colorMacros = int(frame.value(QPair<quint32, quint32>(par->id(), 8)));

        // Combined shutter/strobe channels must be open (not closed at 0)
        // whenever the fixture is lit and not strobing.
        if (fi.scene != LiveMusic::SceneStrobeDrop
                && fi.scene != LiveMusic::SceneWhiteOut
                && fi.scene != LiveMusic::SceneStrobeChase)
        {
            QVERIFY2(shutter >= 251, qPrintable(QString("shutter %1 at %2").arg(shutter).arg(pos)));
            checkedOpenShutter = true;
        }

        // RGB PARs must keep their colour-selection macro in the "No"
        // range, and never add an unintended white macro on top.
        QVERIFY2(colorSelection <= 19, qPrintable(QString("colour macro %1").arg(colorSelection)));
        QVERIFY2(colorMacros <= 6, qPrintable(QString("colour macros %1").arg(colorMacros)));

        if (fi.scene != LiveMusic::SceneGoboSpin && fi.scene != LiveMusic::ScenePrismRush)
        {
            QVERIFY2(gobo <= 5, qPrintable(QString("gobo %1 scene %2").arg(gobo).arg(fi.sceneName)));
            QVERIFY2(gobo2 <= 7, qPrintable(QString("gobo2 %1").arg(gobo2)));
            QVERIFY2(goboRot <= 9, qPrintable(QString("gobo rotation %1").arg(goboRot)));
            QVERIFY2(prism <= 7, qPrintable(QString("prism %1").arg(prism)));
            checkedLayers = true;
        }
    }
    QVERIFY(checkedOpenShutter);
    QVERIFY(checkedLayers);
}

void LiveMusicEngine_Test::energyBalance()
{
    Fixture *par = addFixture("Showtec", "Compact Par 18 MKII", "6 Channel", 0);
    QVERIFY(par != NULL);

    auto averageBrightness = [&](const LiveMusic::Song &song, int style) -> double
    {
        LiveMusic::LiveMusicEngine engine(m_doc);
        LiveMusic::FixtureConfig config;
        config.fixtureId = par->id();
        config.allChannels = true;
        engine.setFixtures(QList<LiveMusic::FixtureConfig>() << config);
        LiveMusic::ShowSettings settings;
        settings.style = style;
        settings.energy = 100;
        settings.allowStrobe = true;
        engine.setSettings(settings);
        engine.setSong(song);
        engine.setPlayback(makePlayback());
        double sum = 0.0;
        int count = 0;
        for (double pos = 10.0; pos < song.duration - 5.0; pos += 0.25)
        {
            const QMap<QPair<quint32, quint32>, uchar> frame = engine.render(pos);
            // On this PAR the RGB channels stay open and the master dimmer
            // (channel 0) carries the actual output level.
            const int dimmer = int(frame.value(QPair<quint32, quint32>(par->id(), 0)));
            sum += dimmer / 255.0;
            count++;
        }
        return count > 0 ? sum / count : 0.0;
    };

    LiveMusic::Song energetic;
    energetic.id = "energy-energetic";
    energetic.title = "Party Anthem";
    energetic.artist = "Test";
    energetic.genre = "EDM";
    energetic.duration = 90.0;
    energetic.bpm = 128.0;
    energetic.loudness = -9.0;
    energetic.dynamicRange = 6.0;
    energetic.lowConfidence = false;
    energetic.bpmConfidence = 0.7;
    LiveMusic::Part eIntro; eIntro.start = 0.0; eIntro.end = 10.0; eIntro.type = "intro"; eIntro.label = "Intro";
    LiveMusic::Part eVerse; eVerse.start = 10.0; eVerse.end = 35.0; eVerse.type = "verse"; eVerse.label = "Verse 1";
    LiveMusic::Part eChorus; eChorus.start = 35.0; eChorus.end = 65.0; eChorus.type = "chorus"; eChorus.label = "Chorus 1";
    LiveMusic::Part eDrop; eDrop.start = 65.0; eDrop.end = 90.0; eDrop.type = "drop"; eDrop.label = "Drop";
    energetic.parts << eIntro << eVerse << eChorus << eDrop;
    LiveMusic::Drop drop;
    drop.time = 65.0; drop.confidence = 0.95; drop.type = "drop"; drop.label = "Drop";
    energetic.drops << drop;

    LiveMusic::Song calm;
    calm.id = "energy-calm";
    calm.title = "Morning Light";
    calm.artist = "Test";
    calm.genre = "Acoustic";
    calm.duration = 90.0;
    calm.bpm = 82.0;
    calm.loudness = -21.0;
    calm.dynamicRange = 12.0;
    calm.lowConfidence = false;
    calm.bpmConfidence = 0.7;
    LiveMusic::Part cIntro; cIntro.start = 0.0; cIntro.end = 10.0; cIntro.type = "intro"; cIntro.label = "Intro";
    LiveMusic::Part cVerse; cVerse.start = 10.0; cVerse.end = 35.0; cVerse.type = "verse"; cVerse.label = "Verse 1";
    LiveMusic::Part cChorus; cChorus.start = 35.0; cChorus.end = 65.0; cChorus.type = "chorus"; cChorus.label = "Chorus 1";
    LiveMusic::Part cOutro; cOutro.start = 65.0; cOutro.end = 90.0; cOutro.type = "outro"; cOutro.label = "Outro";
    calm.parts << cIntro << cVerse << cChorus << cOutro;

    const double energeticLevel = averageBrightness(energetic, LiveMusic::StyleAuto);
    const double calmLevel = averageBrightness(calm, LiveMusic::StyleAuto);
    QVERIFY2(energeticLevel > calmLevel * 1.15,
             qPrintable(QString("energetic=%1 calm=%2").arg(energeticLevel).arg(calmLevel)));
    QVERIFY(energeticLevel > 0.15);

    // Energetic songs must not be stuck in only calm scenes.
    LiveMusic::LiveMusicEngine engine(m_doc);
    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleAuto;
    settings.energy = 100;
    settings.changeBars = 4;
    engine.setSettings(settings);
    engine.setSong(energetic);
    engine.setPlayback(makePlayback());
    QSet<int> scenes;
    QSet<int> calmScenes;
    calmScenes << LiveMusic::SceneAmbientGlow << LiveMusic::SceneColorFade
               << LiveMusic::SceneSoftChase << LiveMusic::SceneMoonlight
               << LiveMusic::SceneSunrise << LiveMusic::SceneDrift
               << LiveMusic::SceneRoomWash << LiveMusic::SceneBreathe
               << LiveMusic::SceneSmokeBreak << LiveMusic::SceneTwinkle
               << LiveMusic::SceneFireflies;
    int active = 0;
    int calmCount = 0;
    int sampled = 0;
    for (double pos = 10.0; pos < 88.0; pos += 2.0)
    {
        const LiveMusic::FrameInfo fi = engine.frameInfo(pos);
        scenes.insert(fi.scene);
        sampled++;
        if (calmScenes.contains(fi.scene))
            calmCount++;
        else
            active++;
    }
    QVERIFY(scenes.size() >= 4);
    QVERIFY2(active * 3 >= sampled * 2,
             qPrintable(QString("active=%1 calm=%2 sampled=%3").arg(active).arg(calmCount).arg(sampled)));
}


void LiveMusicEngine_Test::structureAndTempoStability()
{
    LiveMusic::Song song;
    song.id = "structure-test";
    song.title = "Riser Drop Test";
    song.artist = "Test";
    song.genre = "EDM";
    song.duration = 100.0;
    song.bpm = 120.0;
    song.beatOffset = 0.0;
    song.lowConfidence = false;
    song.bpmConfidence = 0.7;

    LiveMusic::Part intro; intro.start = 0.0; intro.end = 10.0;
    intro.type = "intro"; intro.label = "Intro";
    LiveMusic::Part verse; verse.start = 10.0; verse.end = 40.0;
    verse.type = "verse"; verse.label = "Verse 1";
    LiveMusic::Part chorus; chorus.start = 40.0; chorus.end = 90.0;
    chorus.type = "chorus"; chorus.label = "Chorus 1";
    LiveMusic::Part outro; outro.start = 90.0; outro.end = 100.0;
    outro.type = "outro"; outro.label = "Outro";
    song.parts << intro << verse << chorus << outro;

    LiveMusic::Drop buildMarker;
    buildMarker.time = 20.0; buildMarker.confidence = 0.55;
    buildMarker.type = "build-up"; buildMarker.label = "Build-up";
    LiveMusic::Drop drop;
    drop.time = 30.0; drop.confidence = 0.6;
    drop.type = "drop"; drop.label = "Drop";
    song.drops << buildMarker << drop;

    Fixture *par = addFixture("Showtec", "Compact Par 18 MKII", "6 Channel", 0);
    QVERIFY(par != NULL);

    LiveMusic::LiveMusicEngine engine(m_doc);
    LiveMusic::FixtureConfig config;
    config.fixtureId = par->id();
    config.allChannels = true;
    engine.setFixtures(QList<LiveMusic::FixtureConfig>() << config);
    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleEDM;
    settings.energy = 100;
    settings.changeBars = 4;
    settings.allowStrobe = true;
    engine.setSettings(settings);
    engine.setSong(song);
    LiveMusic::Playback playback = makePlayback();
    playback.duration = song.duration;
    engine.setPlayback(playback);

    // A build-up marker is a riser, not a drop: the build section starts at
    // the marker and uses the dedicated build look until the real drop.
    const LiveMusic::FrameInfo rise = engine.frameInfo(20.05);
    QCOMPARE(rise.section, int(LiveMusic::SectionBuild));
    QVERIFY(rise.drop < 0.05);
    QCOMPARE(engine.frameInfo(25.0).section, int(LiveMusic::SectionBuild));
    QCOMPARE(engine.frameInfo(29.0).section, int(LiveMusic::SectionBuild));
    QCOMPARE(engine.frameInfo(25.0).scene, int(LiveMusic::SceneBuild));
    QCOMPARE(engine.frameInfo(29.0).scene, int(LiveMusic::SceneBuild));

    // Real drop impact uses a strong drop look, then hands over to the
    // underlying section (here verse, then chorus) instead of staying in
    // drop mode for the rest of the song.
    const LiveMusic::FrameInfo hit = engine.frameInfo(30.05);
    QCOMPARE(hit.section, int(LiveMusic::SectionDrop));
    QVERIFY(hit.scene == LiveMusic::SceneStrobeDrop
            || hit.scene == LiveMusic::SceneWhiteOut
            || hit.scene == LiveMusic::SceneStrobeChase);
    const QMap<QPair<quint32, quint32>, uchar> dropFrame = engine.render(30.05);
    QVERIFY(dropFrame.value(QPair<quint32, quint32>(par->id(), 4)) > 0);

    const LiveMusic::FrameInfo afterDrop = engine.frameInfo(39.5);
    QCOMPARE(afterDrop.section, int(LiveMusic::SectionVerse));
    QVERIFY(afterDrop.scene != LiveMusic::SceneStrobeDrop
            && afterDrop.scene != LiveMusic::SceneStrobeChase
            && afterDrop.scene != LiveMusic::SceneWhiteOut);
    const LiveMusic::FrameInfo postChorus = engine.frameInfo(45.0);
    QCOMPARE(postChorus.section, int(LiveMusic::SectionChorus));
    QVERIFY(postChorus.scene != LiveMusic::SceneStrobeDrop
            && postChorus.scene != LiveMusic::SceneStrobeChase
            && postChorus.scene != LiveMusic::SceneWhiteOut);

    // Scene timing must never clamp into the future.
    for (double pos = 0.0; pos < 100.0; pos += 0.25)
    {
        const LiveMusic::FrameInfo fi = engine.frameInfo(pos);
        QVERIFY2(fi.sceneStart <= fi.position + 1e-6,
                 qPrintable(QString("sceneStart %1 > pos %2 at %3")
                            .arg(fi.sceneStart).arg(fi.position).arg(pos)));
        QVERIFY2(fi.sceneEnd > fi.position,
                 qPrintable(QString("sceneEnd %1 <= pos %2").arg(fi.sceneEnd).arg(pos)));
    }

    // Noisy low-confidence tempo windows between real beat sections must not
    // drive the beat/effects: fall back to the global BPM, treat the passage
    // as unstable and slow down scene changes instead of cycling rapidly.
    LiveMusic::Song noisy = song;
    noisy.drops.clear();
    noisy.bpmSegments.clear();
    noisy.bpmConfidence = 0.65;
    for (int i = 0; i < 10; i++)
    {
        LiveMusic::BpmSegment seg;
        seg.start = i * 10.0;
        seg.end = (i + 1) * 10.0;
        seg.bpm = (i % 2 == 0) ? 165.0 : 90.0;
        seg.confidence = 0.08;
        noisy.bpmSegments.append(seg);
    }
    noisy.lowConfidence = false;
    engine.setSong(noisy);

    for (double pos = 5.0; pos < 95.0; pos += 5.0)
    {
        const LiveMusic::FrameInfo fi = engine.frameInfo(pos);
        QVERIFY2(qAbs(fi.bpm - 120.0) < 0.01,
                 qPrintable(QString("bpm %1 at %2").arg(fi.bpm).arg(pos)));
        QCOMPARE(fi.tempoStable, false);
    }
    int sceneChanges = 0;
    int previousScene = -1;
    for (double pos = 10.0; pos < 90.0; pos += 0.25)
    {
        const LiveMusic::FrameInfo fi = engine.frameInfo(pos);
        if (previousScene >= 0 && fi.scene != previousScene)
            sceneChanges++;
        previousScene = fi.scene;
    }
    // changeBars=4 is doubled to 8 bars during the unstable passage; 80s at
    // 120 BPM is only 40 bars, so there must be far fewer than 10 changes.
    QVERIFY2(sceneChanges <= 8, qPrintable(QString("changes=%1").arg(sceneChanges)));
}


void LiveMusicEngine_Test::sceneStability()
{
    Fixture *par = addFixture("Showtec", "Compact Par 18 MKII", "6 Channel", 0);
    Fixture *derby = addFixture("Varytec", "LED Derby ST", "4 Channel", 20);
    QVERIFY(par != NULL);
    QVERIFY(derby != NULL);

    LiveMusic::Song song = makeSong();
    song.id = "stability-test";
    song.title = "Flicker Test";
    song.artist = "Test";
    song.duration = 60.0;
    song.lowConfidence = false;
    song.bpmConfidence = 0.7;
    song.parts.clear();
    song.drops.clear();
    LiveMusic::Part verse;
    verse.start = 0.0; verse.end = 60.0;
    verse.type = "verse"; verse.label = "Verse 1";
    song.parts.append(verse);

    // Rapidly alternating timeline energy around every threshold used by
    // the selector. A stable rendition must not chase these values.
    for (double t = 0.0; t <= 60.0; t += 0.25)
    {
        LiveMusic::TimelinePoint p;
        p.time = t;
        const bool loud = int(t * 4.0) % 2 == 0;
        p.rmsDb = loud ? -9.0 : -38.0;
        p.low = loud ? 0.85 : 0.10;
        p.mid = loud ? 0.70 : 0.12;
        p.high = loud ? 0.60 : 0.15;
        p.novelty = 0.0;
        song.timeline.append(p);
    }

    LiveMusic::LiveMusicEngine engine(m_doc);
    LiveMusic::FixtureConfig c1;
    c1.fixtureId = par->id();
    c1.allChannels = true;
    LiveMusic::FixtureConfig c2;
    c2.fixtureId = derby->id();
    c2.allChannels = true;
    engine.setFixtures(QList<LiveMusic::FixtureConfig>() << c1 << c2);
    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleEDM;
    settings.energy = 100;
    settings.changeBars = 4;
    settings.allowStrobe = true;
    engine.setSettings(settings);
    engine.setSong(song);
    LiveMusic::Playback playback = makePlayback();
    playback.duration = song.duration;
    engine.setPlayback(playback);

    int sceneChanges = 0;
    int lastScene = -1;
    int derbyChanges = 0;
    bool lastDerbyOn = false;
    bool derbyInit = false;
    // 12 seconds at 30 fps; scene slot is 4 bars = 8 seconds at 120 BPM.
    for (int step = 0; step <= 360; step++)
    {
        const double pos = 10.0 + double(step) / 30.0;
        const QMap<QPair<quint32, quint32>, uchar> frame = engine.render(pos);
        const LiveMusic::FrameInfo fi = engine.frameInfo(pos);
        if (lastScene >= 0 && fi.scene != lastScene)
            sceneChanges++;
        lastScene = fi.scene;
        const bool derbyOn = frame.value(QPair<quint32, quint32>(derby->id(), 0)) > 10;
        if (derbyInit && derbyOn != lastDerbyOn)
            derbyChanges++;
        lastDerbyOn = derbyOn;
        derbyInit = true;
    }
    QVERIFY2(sceneChanges <= 2, qPrintable(QString("scene changes %1").arg(sceneChanges)));
    QVERIFY2(derbyChanges <= 2, qPrintable(QString("derby gating changes %1").arg(derbyChanges)));
}


void LiveMusicEngine_Test::riserAndSegmentedBpm()
{
    LiveMusic::Song song = makeSong();
    song.id = "riser-segments";
    song.title = "Riser Segment Test";
    song.artist = "Test";
    song.genre = "EDM";
    song.bpm = 100.0;
    song.bpmConfidence = 0.7;
    song.lowConfidence = false;
    song.duration = 60.0;
    song.parts.clear();
    song.drops.clear();
    LiveMusic::Part verse;
    verse.start = 0.0; verse.end = 60.0;
    verse.type = "verse"; verse.label = "Verse 1";
    song.parts.append(verse);

    LiveMusic::BpmSegment s1;
    s1.start = 0.0; s1.end = 30.0; s1.bpm = 100.0; s1.confidence = 0.45;
    LiveMusic::BpmSegment s2;
    s2.start = 30.0; s2.end = 45.0; s2.bpm = 120.0; s2.confidence = 0.55;
    LiveMusic::BpmSegment s3;
    s3.start = 45.0; s3.end = 60.0; s3.bpm = 90.0; s3.confidence = 0.40;
    song.bpmSegments << s1 << s2 << s3;

    LiveMusic::Riser riser;
    riser.start = 10.0;
    riser.peak = 14.0;
    riser.end = 16.0;
    riser.startBpm = 100.0;
    riser.peakBpm = 360.0;
    riser.endBpm = 100.0;
    riser.confidence = 0.7;
    song.risers.append(riser);

    Fixture *par = addFixture("Showtec", "Compact Par 18 MKII", "6 Channel", 0);
    QVERIFY(par != NULL);
    LiveMusic::LiveMusicEngine engine(m_doc);
    LiveMusic::FixtureConfig config;
    config.fixtureId = par->id();
    config.allChannels = true;
    engine.setFixtures(QList<LiveMusic::FixtureConfig>() << config);
    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleEDM;
    settings.energy = 100;
    engine.setSettings(settings);
    engine.setSong(song);
    LiveMusic::Playback playback = makePlayback();
    playback.duration = song.duration;
    engine.setPlayback(playback);

    // Segmented BPM is followed locally (with a stable beat grid).
    QVERIFY(qAbs(engine.frameInfo(5.0).bpm - 100.0) < 0.5);
    QVERIFY(qAbs(engine.frameInfo(35.0).bpm - 120.0) < 0.5);
    QVERIFY(qAbs(engine.frameInfo(50.0).bpm - 90.0) < 0.5);
    QVERIFY(engine.frameInfo(35.0).beat > engine.frameInfo(5.0).beat);

    const LiveMusic::FrameInfo rise = engine.frameInfo(12.0);
    QCOMPARE(rise.section, int(LiveMusic::SectionBuild));
    QCOMPARE(rise.scene, int(LiveMusic::SceneBuild));
    QCOMPARE(engine.frameInfo(15.0).scene, int(LiveMusic::SceneBuild));

    // After the riser returns to the normal tempo the regular verse resumes.
    const LiveMusic::FrameInfo after = engine.frameInfo(16.5);
    QCOMPARE(after.section, int(LiveMusic::SectionVerse));
    QVERIFY(after.scene != LiveMusic::SceneBuild);
    QVERIFY(after.sceneStart <= after.position + 1e-6);
}

void LiveMusicEngine_Test::confidenceWeighting()
{
    Fixture *par = addFixture("Showtec", "Compact Par 18 MKII", "6 Channel", 0);
    QVERIFY(par != NULL);

    LiveMusic::LiveMusicEngine engine(m_doc);
    LiveMusic::FixtureConfig config;
    config.fixtureId = par->id();
    config.allChannels = true;
    engine.setFixtures(QList<LiveMusic::FixtureConfig>() << config);
    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleEDM;
    settings.energy = 70;
    settings.allowStrobe = false;
    settings.changeBars = 4;
    engine.setSettings(settings);

    LiveMusic::Song base = makeSong();
    base.id = "confidence-drop";
    base.title = "Confidence Drop";
    base.artist = "Test";
    base.genre = "EDM";
    base.duration = 60.0;
    base.bpm = 120.0;
    base.parts.clear();
    base.drops.clear();
    base.risers.clear();
    LiveMusic::Part verse;
    verse.start = 0.0; verse.end = 60.0;
    verse.type = "verse"; verse.label = "Verse 1";
    base.parts << verse;

    LiveMusic::Song strong = base;
    LiveMusic::Drop strongDrop;
    strongDrop.time = 10.0;
    strongDrop.confidence = 0.95;
    strongDrop.type = "drop";
    strongDrop.label = "Drop";
    strong.drops << strongDrop;

    LiveMusic::Song weak = base;
    LiveMusic::Drop weakDrop = strongDrop;
    weakDrop.confidence = 0.25;
    weak.drops << weakDrop;

    LiveMusic::Playback playback = makePlayback();
    playback.duration = strong.duration;
    engine.setPlayback(playback);

    engine.setSong(strong);
    const LiveMusic::FrameInfo strongInfo = engine.frameInfo(15.0);
    const LiveMusic::FrameInfo strongPlacement = engine.frameInfo(10.5);
    engine.setSong(weak);
    const LiveMusic::FrameInfo weakInfo = engine.frameInfo(15.0);
    const LiveMusic::FrameInfo weakPlacement = engine.frameInfo(10.5);
    QCOMPARE(strongInfo.section, int(LiveMusic::SectionDrop));
    QVERIFY2(weakInfo.section != int(LiveMusic::SectionDrop),
             "low-confidence drop impact should end earlier");
    QVERIFY(strongPlacement.drop > weakPlacement.drop + 0.20);

    // Riser confidence scales the build brightness instead of treating a
    // weak and a strong detection identically.
    LiveMusic::Song strongRiser = base;
    LiveMusic::Riser riser;
    riser.start = 10.0; riser.peak = 14.0; riser.end = 16.0;
    riser.startBpm = 120.0; riser.peakBpm = 280.0; riser.endBpm = 120.0;
    riser.confidence = 0.95;
    strongRiser.risers << riser;
    LiveMusic::Song weakRiser = strongRiser;
    weakRiser.risers[0].confidence = 0.20;

    auto rgbSum = [&](const QMap<QPair<quint32, quint32>, uchar> &frame) -> int
    {
        return int(frame.value(QPair<quint32, quint32>(par->id(), 1)))
             + int(frame.value(QPair<quint32, quint32>(par->id(), 2)))
             + int(frame.value(QPair<quint32, quint32>(par->id(), 3)));
    };
    engine.setSong(strongRiser);
    const int strongLevel = rgbSum(engine.render(14.2));
    engine.setSong(weakRiser);
    const int weakLevel = rgbSum(engine.render(14.2));
    QVERIFY2(strongLevel > weakLevel + 30,
             qPrintable(QString("strong riser level %1 weak %2")
                        .arg(strongLevel).arg(weakLevel)));
}

void LiveMusicEngine_Test::saturatedColorsAndRiserVariants()
{
    Fixture *par = addFixture("Showtec", "Compact Par 18 MKII", "6 Channel", 0);
    QVERIFY(par != NULL);

    LiveMusic::Song song = makeSong();
    song.id = "saturated-risers";
    song.title = "Saturated Riser Test";
    song.artist = "Test";
    song.genre = "EDM";
    song.duration = 90.0;
    song.bpm = 120.0;
    song.lowConfidence = false;
    song.bpmConfidence = 0.85;
    song.parts.clear();
    song.drops.clear();
    LiveMusic::Part verse;
    verse.start = 0.0; verse.end = 90.0;
    verse.type = "verse"; verse.label = "Verse 1";
    song.parts << verse;
    const double riserStarts[3] = { 10.0, 30.0, 50.0 };
    for (int i = 0; i < 3; i++)
    {
        LiveMusic::Riser riser;
        riser.start = riserStarts[i];
        riser.peak = riser.start + 4.0;
        riser.end = riser.start + 6.0;
        riser.startBpm = 120.0;
        riser.peakBpm = 300.0;
        riser.endBpm = 120.0;
        riser.confidence = 0.85;
        song.risers << riser;
    }

    LiveMusic::LiveMusicEngine engine(m_doc);
    LiveMusic::FixtureConfig config;
    config.fixtureId = par->id();
    config.allChannels = true;
    engine.setFixtures(QList<LiveMusic::FixtureConfig>() << config);
    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleEDM;
    settings.colorMode = LiveMusic::ColorRainbow;
    settings.energy = 100;
    settings.changeBars = 1;
    settings.allowColor = true;
    settings.allowStrobe = false;
    engine.setSettings(settings);
    engine.setSong(song);
    LiveMusic::Playback playback = makePlayback();
    playback.duration = song.duration;
    engine.setPlayback(playback);

    // Every riser uses one stable variation for its complete duration, but
    // consecutive risers should not all look identical.
    QSet<int> riserVariants;
    for (int i = 0; i < 3; i++)
    {
        const double start = riserStarts[i];
        const LiveMusic::FrameInfo a = engine.frameInfo(start - 0.1);
        const LiveMusic::FrameInfo b = engine.frameInfo(start + 1.0);
        const LiveMusic::FrameInfo c = engine.frameInfo(start + 4.5);
        const LiveMusic::FrameInfo d = engine.frameInfo(start + 5.8);
        QCOMPARE(a.scene, int(LiveMusic::SceneBuild));
        QCOMPARE(b.scene, int(LiveMusic::SceneBuild));
        QCOMPARE(c.scene, int(LiveMusic::SceneBuild));
        QCOMPARE(d.scene, int(LiveMusic::SceneBuild));
        QCOMPARE(a.riserVariant, b.riserVariant);
        QCOMPARE(b.riserVariant, c.riserVariant);
        QCOMPARE(c.riserVariant, d.riserVariant);
        riserVariants.insert(b.riserVariant);
    }
    QCOMPARE(riserVariants.size(), 3);

    auto colorSaturation = [&](const QMap<QPair<quint32, quint32>, uchar> &frame,
                               double &saturation, int &maximum) -> bool
    {
        const int r = int(frame.value(QPair<quint32, quint32>(par->id(), 1)));
        const int g = int(frame.value(QPair<quint32, quint32>(par->id(), 2)));
        const int b = int(frame.value(QPair<quint32, quint32>(par->id(), 3)));
        maximum = qMax(r, qMax(g, b));
        const int minimum = qMin(r, qMin(g, b));
        saturation = maximum > 0 ? double(maximum - minimum) / double(maximum) : 0.0;
        return maximum > 20;
    };

    // All effects, including the brighter riser peaks, must stay saturated
    // instead of mixing toward blinding white.
    int checked = 0;
    for (double pos = 0.5; pos < song.duration - 0.5; pos += 0.37)
    {
        const QMap<QPair<quint32, quint32>, uchar> frame = engine.render(pos);
        double saturation = 0.0;
        int maximum = 0;
        if (colorSaturation(frame, saturation, maximum) == false)
            continue;
        checked++;
        QVERIFY2(saturation >= 0.52,
                 qPrintable(QString("washed-out effect at %1: max=%2 sat=%3")
                            .arg(pos).arg(maximum).arg(saturation)));
    }
    QVERIFY(checked > 100);

    // Even an explicitly white colour setting is turned into a saturated
    // effect colour rather than blinding the audience.
    settings.colorMode = LiveMusic::ColorSingle;
    settings.primaryColor = QColor(Qt::white);
    settings.allowStrobe = false;
    engine.setSettings(settings);
    engine.setSong(song);
    bool sawCustomColor = false;
    for (double pos = 11.0; pos < 15.0; pos += 0.23)
    {
        const QMap<QPair<quint32, quint32>, uchar> frame = engine.render(pos);
        double saturation = 0.0;
        int maximum = 0;
        if (colorSaturation(frame, saturation, maximum) == false)
            continue;
        sawCustomColor = true;
        QVERIFY2(saturation >= 0.52,
                 qPrintable(QString("custom white at %1: max=%2 sat=%3")
                            .arg(pos).arg(maximum).arg(saturation)));
    }
    QVERIFY(sawCustomColor);
}

void LiveMusicEngine_Test::nerveWhiteBarAccents()
{
    Fixture *nerve = addFixture("Varytec", "Colors NerveStrobe HP",
                                "68 Channel", 0);
    QVERIFY(nerve != NULL);

    LiveMusic::Song song;
    song.id = "nerve-white-bar";
    song.title = "White Bar Accents";
    song.artist = "Test";
    song.genre = "EDM";
    song.duration = 100.0;
    song.bpm = 120.0;
    song.beatOffset = 0.0;
    song.lowConfidence = false;
    song.bpmConfidence = 0.85;
    LiveMusic::Part verse;
    verse.start = 0.0; verse.end = 100.0;
    verse.type = "verse"; verse.label = "Verse 1";
    song.parts << verse;

    const int accentCount = 6;
    QList<double> riserStarts;
    QList<double> riserEnds;
    QList<double> dropTimes;
    for (int i = 0; i < accentCount; i++)
    {
        const double start = 8.0 + i * 14.0;
        LiveMusic::Riser riser;
        riser.start = start;
        riser.peak = start + 4.0;
        riser.end = start + 6.0;
        riser.startBpm = 120.0;
        riser.peakBpm = 320.0;
        riser.endBpm = 120.0;
        riser.confidence = 0.85;
        song.risers << riser;
        riserStarts << riser.start;
        riserEnds << riser.end;

        LiveMusic::Drop drop;
        drop.time = riser.end;
        drop.confidence = 0.90;
        drop.type = "drop";
        drop.label = "Drop";
        song.drops << drop;
        dropTimes << drop.time;
    }

    LiveMusic::LiveMusicEngine engine(m_doc);
    LiveMusic::FixtureConfig config;
    config.fixtureId = nerve->id();
    config.allChannels = true;
    engine.setFixtures(QList<LiveMusic::FixtureConfig>() << config);
    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleEDM;
    settings.colorMode = LiveMusic::ColorRainbow;
    settings.energy = 100;
    settings.changeBars = 4;
    settings.allowColor = true;
    settings.allowStrobe = true;
    settings.maxStrobeSeconds = 3.0;
    engine.setSettings(settings);
    engine.setSong(song);
    LiveMusic::Playback playback = makePlayback();
    playback.duration = song.duration;
    engine.setPlayback(playback);

    const QPair<quint32, quint32> dimKey(nerve->id(), 0);
    const QPair<quint32, quint32> strobeKey(nerve->id(), 1);
    auto isHardwareStrobe = [](int value) -> bool
    {
        return value >= 128 && value <= 250;
    };
    auto readState = [&](const QMap<QPair<quint32, quint32>, uchar> &frame,
                         int &dimmer, int &strobe)
    {
        dimmer = int(frame.value(dimKey, 0));
        strobe = int(frame.value(strobeKey, 0));
    };

    // White bar channels must still be selectable in the UI roles.
    const QMap<QString, QList<quint32> > roles = engine.defaultRoles(nerve->id());
    QVERIFY(roles.value("intensity").contains(0));
    QVERIFY(roles.value("shutter").contains(1));
    QVERIFY(roles.value("shutter").contains(2));

    const double step = 0.05;
    int strobeRisers = 0;
    int pulseRisers = 0;
    int offRisers = 0;
    double maxRiserStrobeTime = 0.0;

    for (int i = 0; i < accentCount; i++)
    {
        const double from = riserStarts.at(i) + 0.15;
        const double to = riserEnds.at(i) - 0.02;
        int activeFrames = 0;
        int hardwareStrobeFrames = 0;
        int steadyFrames = 0;
        double maxActive = 0.0;
        QSet<int> activeLevels;
        for (double pos = from; pos <= to; pos += step)
        {
            int dimmer = 0, strobe = 0;
            readState(engine.render(pos), dimmer, strobe);
            QVERIFY2(dimmer >= 0 && dimmer <= 255, "dimmer out of range");
            if (dimmer > 0)
            {
                activeFrames++;
                maxActive = qMax(maxActive, double(dimmer));
                activeLevels.insert(dimmer);
                if (isHardwareStrobe(strobe))
                {
                    hardwareStrobeFrames++;
                    // Hardware strobe must never fire before the climax
                    // safety window of the riser.
                    QVERIFY2(pos >= riserEnds.at(i) - settings.maxStrobeSeconds
                                     - 0.07,
                             qPrintable(QString("white bar strobe too early at %1")
                                        .arg(pos)));
                }
                else
                {
                    QVERIFY2(strobe <= 5,
                             qPrintable(QString("unexpected strobe value %1 at %2")
                                        .arg(strobe).arg(pos)));
                    steadyFrames++;
                }
            }
            else
            {
                QVERIFY2(strobe >= 6 && strobe <= 10,
                         qPrintable(QString("white bar not closed when off (%1 at %2)")
                                    .arg(strobe).arg(pos)));
            }
        }
        const double strobeTime = hardwareStrobeFrames * step;
        maxRiserStrobeTime = qMax(maxRiserStrobeTime, strobeTime);
        QVERIFY2(strobeTime <= settings.maxStrobeSeconds + 0.11,
                 qPrintable(QString("riser %1 white bar strobe time %2")
                            .arg(i).arg(strobeTime)));

        // A single riser keeps one behaviour: it is either off, a steady
        // pulsing accent or a hardware strobe accent, never a mixture.
        if (activeFrames == 0)
            offRisers++;
        else if (hardwareStrobeFrames > 0)
        {
            QCOMPARE(steadyFrames, 0);
            strobeRisers++;
        }
        else
        {
            QVERIFY(steadyFrames > 0);
            pulseRisers++;
            // Pulses must actually vary rather than sitting at full white.
            QVERIFY2(activeLevels.size() >= 3,
                     qPrintable(QString("riser %1 white bar levels=%2")
                                .arg(i).arg(activeLevels.size())));
            QVERIFY2(maxActive < 255.0,
                     qPrintable(QString("riser %1 white bar pinned at %2")
                                .arg(i).arg(maxActive)));
        }
    }
    QVERIFY2(offRisers >= 1, "white bar should not be used on every riser");
    QVERIFY2(strobeRisers >= 1, "white bar hardware strobe missing in build-ups");
    QVERIFY2(pulseRisers >= 1, "white bar steady/pulsing accent missing in build-ups");

    int strobeDrops = 0;
    int pulseDrops = 0;
    int offDrops = 0;
    double maxDropStrobeTime = 0.0;
    for (int i = 0; i < accentCount; i++)
    {
        const double from = dropTimes.at(i) + 0.05;
        const double to = dropTimes.at(i) + settings.maxStrobeSeconds - 0.05;
        int activeFrames = 0;
        int hardwareStrobeFrames = 0;
        int steadyFrames = 0;
        QSet<int> activeLevels;
        for (double pos = from; pos <= to; pos += step)
        {
            int dimmer = 0, strobe = 0;
            readState(engine.render(pos), dimmer, strobe);
            if (dimmer > 0)
            {
                activeFrames++;
                activeLevels.insert(dimmer);
                if (isHardwareStrobe(strobe))
                    hardwareStrobeFrames++;
                else
                    steadyFrames++;
            }
            else
            {
                QVERIFY2(strobe >= 6 && strobe <= 10,
                         qPrintable(QString("drop white bar not closed (%1 at %2)")
                                    .arg(strobe).arg(pos)));
            }
        }
        const double strobeTime = hardwareStrobeFrames * step;
        maxDropStrobeTime = qMax(maxDropStrobeTime, strobeTime);
        QVERIFY2(strobeTime <= settings.maxStrobeSeconds + 0.11,
                 qPrintable(QString("drop %1 white bar strobe time %2")
                            .arg(i).arg(strobeTime)));
        if (activeFrames == 0)
            offDrops++;
        else if (hardwareStrobeFrames > 0)
        {
            QCOMPARE(steadyFrames, 0);
            strobeDrops++;
        }
        else
        {
            QVERIFY(steadyFrames > 0);
            pulseDrops++;
            QVERIFY2(activeLevels.size() >= 2,
                     qPrintable(QString("drop %1 white bar levels=%2")
                                .arg(i).arg(activeLevels.size())));
        }
    }
    QVERIFY2(offDrops >= 1, "white bar should not be used on every drop");
    QVERIFY2(strobeDrops >= 1, "white bar hardware strobe missing in drops");
    QVERIFY2(pulseDrops >= 1, "white bar steady/pulsing accent missing in drops");
    QVERIFY(maxRiserStrobeTime > 0.0);
    QVERIFY(maxDropStrobeTime > 0.0);

    // Across the complete song the white bar is off for a meaningful share
    // of the time and is never left at full output continuously.
    int totalSamples = 0;
    int activeSamples = 0;
    int offSamples = 0;
    for (double pos = 0.5; pos < song.duration - 0.5; pos += 0.2)
    {
        int dimmer = 0, strobe = 0;
        readState(engine.render(pos), dimmer, strobe);
        totalSamples++;
        if (dimmer > 0)
            activeSamples++;
        else
            offSamples++;
    }
    QVERIFY(totalSamples > 100);
    QVERIFY2(activeSamples > 0, "white bar never used");
    QVERIFY2(offSamples > totalSamples / 4,
             qPrintable(QString("white bar off samples %1/%2")
                        .arg(offSamples).arg(totalSamples)));
    QVERIFY2(activeSamples < totalSamples * 3 / 4,
             qPrintable(QString("white bar active samples %1/%2")
                        .arg(activeSamples).arg(totalSamples)));

    // With strobing disabled the white bar still performs rhythmic accents
    // through its dimmer, but its hardware strobe channel is never used.
    settings.allowStrobe = false;
    engine.setSettings(settings);
    int nonStrobeActive = 0;
    for (double pos = 0.5; pos < song.duration - 0.5; pos += 0.1)
    {
        int dimmer = 0, strobe = 0;
        readState(engine.render(pos), dimmer, strobe);
        QVERIFY2(isHardwareStrobe(strobe) == false,
                 qPrintable(QString("white bar strobed with allowStrobe=false at %1")
                            .arg(pos)));
        if (dimmer > 0)
            nonStrobeActive++;
    }
    QVERIFY2(nonStrobeActive > 10,
             "white bar accents should still pulse without hardware strobe");

    // A short strobe budget is enforced across each complete riser/drop.
    settings.allowStrobe = true;
    settings.maxStrobeSeconds = 1.0;
    engine.setSettings(settings);
    const double fineStep = 0.025;
    int oneSecondStrobeFrames = 0;
    for (int i = 0; i < accentCount; i++)
    {
        int riserStrobeFrames = 0;
        for (double pos = riserStarts.at(i) + 0.15;
             pos <= riserEnds.at(i) - 0.02; pos += fineStep)
        {
            int dimmer = 0, strobe = 0;
            readState(engine.render(pos), dimmer, strobe);
            if (dimmer > 0 && isHardwareStrobe(strobe))
            {
                riserStrobeFrames++;
                oneSecondStrobeFrames++;
            }
        }
        const double riserStrobeTime = riserStrobeFrames * fineStep;
        QVERIFY2(riserStrobeTime <= 1.0 + 0.11,
                 qPrintable(QString("riser %1 strobe time %2 with 1s budget")
                            .arg(i).arg(riserStrobeTime)));

        int dropStrobeFrames = 0;
        for (double pos = dropTimes.at(i) + 0.05;
             pos <= dropTimes.at(i) + 3.5; pos += fineStep)
        {
            int dimmer = 0, strobe = 0;
            readState(engine.render(pos), dimmer, strobe);
            if (dimmer > 0 && isHardwareStrobe(strobe))
            {
                dropStrobeFrames++;
                if (pos > dropTimes.at(i) + 1.0 + 0.10)
                {
                    QVERIFY2(false, qPrintable(
                            QString("drop %1 white bar strobe after 1s budget at %2")
                            .arg(i).arg(pos)));
                }
            }
        }
        const double dropStrobeTime = dropStrobeFrames * fineStep;
        QVERIFY2(dropStrobeTime <= 1.0 + 0.11,
                 qPrintable(QString("drop %1 strobe time %2 with 1s budget")
                            .arg(i).arg(dropStrobeTime)));
    }
    QVERIFY2(oneSecondStrobeFrames > 0,
             "short safety budget should still allow a white bar accent");

    // Zero strobe budget disables the hardware strobe entirely.
    settings.maxStrobeSeconds = 0.0;
    engine.setSettings(settings);
    for (double pos = 0.5; pos < song.duration - 0.5; pos += 0.2)
    {
        int dimmer = 0, strobe = 0;
        readState(engine.render(pos), dimmer, strobe);
        QVERIFY2(isHardwareStrobe(strobe) == false,
                 qPrintable(QString("white bar strobed with zero budget at %1")
                            .arg(pos)));
    }
}

void LiveMusicEngine_Test::calmBalladAndQuietParts()
{
    Fixture *par = addFixture("Showtec", "Compact Par 18 MKII", "6 Channel", 0);
    QVERIFY(par != NULL);

    LiveMusic::LiveMusicEngine engine(m_doc);
    LiveMusic::FixtureConfig config;
    config.fixtureId = par->id();
    config.allChannels = true;
    engine.setFixtures(QList<LiveMusic::FixtureConfig>() << config);
    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleAuto;
    settings.colorMode = LiveMusic::ColorRainbow;
    settings.energy = 100;
    settings.changeBars = 4;
    settings.allowColor = true;
    settings.allowStrobe = true;
    engine.setSettings(settings);

    // A gentle ballad whose genre tag points at Rock rather than Acoustic.
    // The audio analysis shows little low-end/kick energy and low transient
    // novelty, which must still be recognised as a calm song.
    LiveMusic::Song ballad;
    ballad.id = "sound-of-silence-ballad";
    ballad.title = "The Sound of Silence";
    ballad.artist = "Simon & Garfunkel";
    ballad.genre = "Folk Rock";
    ballad.duration = 120.0;
    ballad.bpm = 106.0;
    ballad.beatOffset = 0.0;
    ballad.loudness = -18.0;
    ballad.dynamicRange = 9.0;
    ballad.lowConfidence = false;
    ballad.bpmConfidence = 0.65;
    LiveMusic::Part intro; intro.start = 0.0; intro.end = 8.0;
    intro.type = "intro"; intro.label = "Intro";
    LiveMusic::Part verse1; verse1.start = 8.0; verse1.end = 40.0;
    verse1.type = "verse"; verse1.label = "Verse 1";
    LiveMusic::Part chorus; chorus.start = 40.0; chorus.end = 72.0;
    chorus.type = "chorus"; chorus.label = "Chorus";
    LiveMusic::Part verse2; verse2.start = 72.0; verse2.end = 104.0;
    verse2.type = "verse"; verse2.label = "Verse 2";
    LiveMusic::Part outro; outro.start = 104.0; outro.end = 120.0;
    outro.type = "outro"; outro.label = "Outro";
    ballad.parts << intro << verse1 << chorus << verse2 << outro;
    for (double t = 0.0; t <= 120.0; t += 1.0)
    {
        LiveMusic::TimelinePoint p;
        p.time = t;
        p.rmsDb = -22.0;
        p.low = 0.14;
        p.mid = 0.34;
        p.high = 0.30;
        p.novelty = 0.14;
        ballad.timeline.append(p);
    }

    LiveMusic::Playback playback = makePlayback();
    playback.duration = ballad.duration;
    engine.setSong(ballad);
    engine.setPlayback(playback);

    const QSet<int> calmScenes = {
        int(LiveMusic::SceneAmbientGlow), int(LiveMusic::SceneColorFade),
        int(LiveMusic::SceneSoftChase), int(LiveMusic::SceneMoonlight),
        int(LiveMusic::SceneSunrise), int(LiveMusic::SceneDrift),
        int(LiveMusic::SceneRoomWash), int(LiveMusic::SceneBreathe),
        int(LiveMusic::SceneSmokeBreak), int(LiveMusic::SceneTwinkle),
        int(LiveMusic::SceneFireflies)
    };
    const QSet<int> fadeWaveScenes = {
        int(LiveMusic::SceneAmbientGlow), int(LiveMusic::SceneColorFade),
        int(LiveMusic::SceneSoftChase), int(LiveMusic::SceneMoonlight),
        int(LiveMusic::SceneSunrise), int(LiveMusic::SceneDrift),
        int(LiveMusic::SceneRoomWash), int(LiveMusic::SceneBreathe)
    };
    const QSet<int> flashyScenes = {
        int(LiveMusic::SceneStrobeDrop), int(LiveMusic::SceneWhiteOut),
        int(LiveMusic::SceneStrobeChase), int(LiveMusic::SceneSparkle),
        int(LiveMusic::SceneBlink), int(LiveMusic::SceneBallyhoo),
        int(LiveMusic::ScenePrismRush), int(LiveMusic::SceneGoboSpin),
        int(LiveMusic::ScenePinwheel), int(LiveMusic::SceneChecker),
        int(LiveMusic::SceneAlternating), int(LiveMusic::SceneHeartbeat),
        int(LiveMusic::SceneLeftRightBeats)
    };

    int total = 0;
    int calmCount = 0;
    int fadeWaveCount = 0;
    int flashyCount = 0;
    QSet<int> seenScenes;
    QSet<int> seenFadeWaveScenes;
    for (double pos = 0.5; pos < ballad.duration - 0.5; pos += 0.43)
    {
        const LiveMusic::FrameInfo fi = engine.frameInfo(pos);
        seenScenes.insert(fi.scene);
        total++;
        if (calmScenes.contains(fi.scene))
            calmCount++;
        if (fadeWaveScenes.contains(fi.scene))
        {
            fadeWaveCount++;
            seenFadeWaveScenes.insert(fi.scene);
        }
        if (flashyScenes.contains(fi.scene))
            flashyCount++;
    }
    QVERIFY(total > 100);
    QVERIFY2(calmCount * 4 >= total * 3,
             qPrintable(QString("ballad calm=%1 total=%2").arg(calmCount).arg(total)));
    QVERIFY2(fadeWaveCount * 5 >= total * 3,
             qPrintable(QString("ballad fade/wave=%1 total=%2")
                        .arg(fadeWaveCount).arg(total)));
    QVERIFY2(seenFadeWaveScenes.size() >= 2,
             qPrintable(QString("ballad fade/wave scene variety=%1")
                        .arg(seenFadeWaveScenes.size())));
    QVERIFY2(flashyCount * 12 < total,
             qPrintable(QString("ballad flashy=%1 total=%2")
                        .arg(flashyCount).arg(total)));

    // Even on calm scenes the slow fade/wave motion must not be overridden
    // by a strong beat pulse: on-beat vs late-beat brightness stays gentle.
    int swingSamples = 0;
    double swingSum = 0.0;
    for (double pos = 8.5; pos < 100.0 && swingSamples < 80; pos += 0.25)
    {
        const LiveMusic::FrameInfo fi = engine.frameInfo(pos);
        if (fadeWaveScenes.contains(fi.scene) == false)
            continue;
        const double beatDur = 60.0 / qMax(20.0, fi.bpm);
        const double beatStart = pos - fi.beatPhase * beatDur;
        const double onPos = beatStart + 0.015;
        const double offPos = beatStart + 0.82 * beatDur;
        const LiveMusic::FrameInfo onInfo = engine.frameInfo(onPos);
        const LiveMusic::FrameInfo offInfo = engine.frameInfo(offPos);
        if (onInfo.sceneStart != offInfo.sceneStart)
            continue;
        const int onLevel = int(engine.render(onPos).value(
                QPair<quint32, quint32>(par->id(), 0)));
        const int offLevel = int(engine.render(offPos).value(
                QPair<quint32, quint32>(par->id(), 0)));
        const int peak = qMax(onLevel, offLevel);
        if (peak < 8)
            continue;
        swingSum += qAbs(onLevel - offLevel) / double(peak);
        swingSamples++;
    }
    QVERIFY(swingSamples >= 10);
    const double averageSwing = swingSum / double(swingSamples);
    QVERIFY2(averageSwing < 0.30,
             qPrintable(QString("calm beat swing=%1 samples=%2")
                        .arg(averageSwing).arg(swingSamples)));

    // Quiet verse inside an otherwise energetic song should also switch to
    // calm fade/wave looks instead of keeping the loud chorus's beat effects.
    LiveMusic::Song mixed;
    mixed.id = "quiet-verse-mixed";
    mixed.title = "Quiet Verse Insert";
    mixed.artist = "Test";
    mixed.genre = "EDM";
    mixed.duration = 80.0;
    mixed.bpm = 124.0;
    mixed.beatOffset = 0.0;
    mixed.loudness = -10.0;
    mixed.dynamicRange = 6.0;
    mixed.lowConfidence = false;
    mixed.bpmConfidence = 0.75;
    LiveMusic::Part quietPart;
    quietPart.start = 0.0; quietPart.end = 40.0;
    quietPart.type = "verse"; quietPart.label = "Quiet Verse";
    LiveMusic::Part loudPart;
    loudPart.start = 40.0; loudPart.end = 80.0;
    loudPart.type = "chorus"; loudPart.label = "Loud Chorus";
    mixed.parts << quietPart << loudPart;
    for (double t = 0.0; t <= 80.0; t += 1.0)
    {
        LiveMusic::TimelinePoint p;
        p.time = t;
        const bool quiet = t < 40.0;
        p.rmsDb = quiet ? -24.0 : -9.0;
        p.low = quiet ? 0.10 : 0.78;
        p.mid = quiet ? 0.26 : 0.55;
        p.high = quiet ? 0.22 : 0.50;
        p.novelty = quiet ? 0.08 : 0.72;
        mixed.timeline.append(p);
    }
    playback.duration = mixed.duration;
    engine.setSong(mixed);
    engine.setPlayback(playback);

    int quietTotal = 0, quietCalm = 0;
    for (double pos = 4.0; pos < 36.0; pos += 0.37)
    {
        const LiveMusic::FrameInfo fi = engine.frameInfo(pos);
        quietTotal++;
        if (calmScenes.contains(fi.scene))
            quietCalm++;
    }
    QVERIFY2(quietCalm * 5 >= quietTotal * 4,
             qPrintable(QString("quiet verse calm=%1 total=%2")
                        .arg(quietCalm).arg(quietTotal)));

    int loudTotal = 0, loudCalm = 0;
    for (double pos = 44.0; pos < 76.0; pos += 0.37)
    {
        const LiveMusic::FrameInfo fi = engine.frameInfo(pos);
        loudTotal++;
        if (calmScenes.contains(fi.scene))
            loudCalm++;
    }
    QVERIFY2(loudCalm * 4 < loudTotal,
             qPrintable(QString("loud chorus calm=%1 total=%2")
                        .arg(loudCalm).arg(loudTotal)));
}

void LiveMusicEngine_Test::strongBeatLeftRightVariation()
{
    Fixture *left = addFixture("Showtec", "Compact Par 18 MKII", "6 Channel", 0);
    Fixture *right = addFixture("Showtec", "Compact Par 18 MKII", "6 Channel", 6);
    QVERIFY(left != NULL);
    QVERIFY(right != NULL);
    m_doc->monitorProperties()->setFixturePosition(
                left->id(), 0, 0, QVector3D(1000.0f, 2000.0f, 0.0f));
    m_doc->monitorProperties()->setFixturePosition(
                right->id(), 0, 0, QVector3D(5000.0f, 2000.0f, 0.0f));

    LiveMusic::LiveMusicEngine engine(m_doc);
    LiveMusic::FixtureConfig c1;
    c1.fixtureId = left->id();
    c1.allChannels = true;
    LiveMusic::FixtureConfig c2;
    c2.fixtureId = right->id();
    c2.allChannels = true;
    engine.setFixtures(QList<LiveMusic::FixtureConfig>() << c1 << c2);
    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleEDM;
    settings.colorMode = LiveMusic::ColorRainbow;
    settings.energy = 100;
    settings.changeBars = 1;
    settings.allowColor = true;
    settings.allowStrobe = false;
    engine.setSettings(settings);

    bool foundSong = false;
    int startBeat = -1;
    for (int seed = 0; seed < 40 && foundSong == false; seed++)
    {
        LiveMusic::Song song;
        song.id = QString("strong-beat-%1").arg(seed);
        song.title = QString("Strong Beat Anthem %1").arg(seed);
        song.artist = "Test";
        song.genre = "EDM";
        song.duration = 60.0;
        song.bpm = 120.0;
        song.beatOffset = 0.0;
        song.loudness = -8.0;
        song.dynamicRange = 5.0;
        song.lowConfidence = false;
        song.bpmConfidence = 0.85;
        LiveMusic::Part verse;
        verse.start = 0.0; verse.end = 16.0;
        verse.type = "verse"; verse.label = "Verse 1";
        LiveMusic::Part chorus;
        chorus.start = 16.0; chorus.end = 60.0;
        chorus.type = "chorus"; chorus.label = "Chorus 1";
        song.parts << verse << chorus;
        for (double t = 0.0; t <= 60.0; t += 1.0)
        {
            LiveMusic::TimelinePoint p;
            p.time = t;
            p.rmsDb = -9.0;
            p.low = 0.78;
            p.mid = 0.55;
            p.high = 0.50;
            p.novelty = 0.72;
            song.timeline.append(p);
        }
        LiveMusic::Playback playback = makePlayback();
        playback.duration = song.duration;
        engine.setSong(song);
        engine.setPlayback(playback);

        for (int b = 8; b < 112 && startBeat < 0 && foundSong == false; b++)
        {
            bool fourInRow = true;
            for (int k = 0; k < 4; k++)
            {
                const LiveMusic::FrameInfo fi =
                        engine.frameInfo((b + k) * 0.5 + 0.01);
                if (fi.scene != int(LiveMusic::SceneLeftRightBeats))
                {
                    fourInRow = false;
                    break;
                }
            }
            if (fourInRow)
            {
                startBeat = b;
                foundSong = true;
            }
        }
    }
    QVERIFY2(foundSong, "strong beat did not select the left/right beat scene");

    // 120 BPM -> 0.5 s per beat. Across four beats the active side must go
    // left, right, left, right while the inactive side briefly blacks out.
    const double beatDur = 0.5;
    for (int k = 0; k < 4; k++)
    {
        const double beatTime = (startBeat + k) * beatDur;
        const double early = beatTime + 0.015;
        const double late = beatTime + 0.36;
        const LiveMusic::FrameInfo earlyInfo = engine.frameInfo(early);
        QCOMPARE(earlyInfo.scene, int(LiveMusic::SceneLeftRightBeats));
        const QMap<QPair<quint32, quint32>, uchar> earlyFrame =
                engine.render(early);
        const QMap<QPair<quint32, quint32>, uchar> lateFrame =
                engine.render(late);
        const int leftEarly = int(earlyFrame.value(
                QPair<quint32, quint32>(left->id(), 0)));
        const int rightEarly = int(earlyFrame.value(
                QPair<quint32, quint32>(right->id(), 0)));
        const int leftLate = int(lateFrame.value(
                QPair<quint32, quint32>(left->id(), 0)));
        const int rightLate = int(lateFrame.value(
                QPair<quint32, quint32>(right->id(), 0)));
        if ((k % 2) == 0)
        {
            QVERIFY2(leftEarly > rightEarly + 40,
                     qPrintable(QString("beat %1 left=%2 right=%3")
                                .arg(k).arg(leftEarly).arg(rightEarly)));
            QVERIFY2(rightEarly <= 4,
                     qPrintable(QString("beat %1 right off=%2")
                                .arg(k).arg(rightEarly)));
            QVERIFY2(rightLate > rightEarly,
                     qPrintable(QString("beat %1 right afterglow=%2 early=%3")
                                .arg(k).arg(rightLate).arg(rightEarly)));
        }
        else
        {
            QVERIFY2(rightEarly > leftEarly + 40,
                     qPrintable(QString("beat %1 left=%2 right=%3")
                                .arg(k).arg(leftEarly).arg(rightEarly)));
            QVERIFY2(leftEarly <= 4,
                     qPrintable(QString("beat %1 left off=%2")
                                .arg(k).arg(leftEarly)));
            QVERIFY2(leftLate > leftEarly,
                     qPrintable(QString("beat %1 left afterglow=%2 early=%3")
                                .arg(k).arg(leftLate).arg(leftEarly)));
        }
    }

    // Strong-beat sections must still rotate through several other effects
    // rather than repeating only the side-to-side look.
    QSet<int> strongScenes;
    for (double pos = 16.5; pos < 59.0; pos += 0.5)
        strongScenes.insert(engine.frameInfo(pos).scene);
    QVERIFY(strongScenes.size() >= 3);
    QVERIFY(strongScenes.contains(int(LiveMusic::SceneLeftRightBeats)));
}

void LiveMusicEngine_Test::detailedCalmPartsAndDimmerFade()
{
    Fixture *par = addFixture("Showtec", "Compact Par 18 MKII", "6 Channel", 0);
    QVERIFY(par != NULL);

    Fixture *dimmer = new Fixture(m_doc);
    QLCFixtureDef *dimmerDef = dimmer->genericDimmerDef(4);
    QLCFixtureMode *dimmerMode = dimmer->genericDimmerMode(dimmerDef, 4);
    dimmer->setFixtureDefinition(dimmerDef, dimmerMode);
    dimmer->setAddress(6);
    dimmer->setUniverse(0);
    QVERIFY(m_doc->addFixture(dimmer) == true);
    dimmer->setName("Generic Dimmer 4ch");

    LiveMusic::Song song = makeSong();
    song.id = "detailed-calm-boring-fix";
    song.title = "Detailed Calm";
    song.artist = "Test";
    song.genre = "EDM";
    song.duration = 120.0;
    song.bpm = 106.0;
    song.beatOffset = 0.0;
    song.loudness = -18.0;
    song.dynamicRange = 12.0;
    song.lowConfidence = false;
    song.bpmConfidence = 0.75;
    song.hasBeatAnalysis = true;
    song.hasConstantBeat = true; // overridden per part below
    song.energy = 0.34;
    song.noteRate = 3.5;
    song.fastNoteRate = 0.5;
    song.speed = 0.38;
    song.beatStrength = 0.05;
    song.beatRegularity = 0.12;
    song.parts.clear();
    song.drops.clear();
    song.risers.clear();
    for (int i = 0; i < 2; i++)
    {
        LiveMusic::Part part;
        part.start = i * 60.0;
        part.end = part.start + 60.0;
        part.type = i == 0 ? "verse" : "chorus";
        part.label = i == 0 ? "Verse 1" : "Chorus 1";
        part.energyDb = -22.0;
        part.energy = i == 0 ? 0.30 : 0.34;
        part.lowEnergy = 0.18;
        part.brightness = 0.35;
        part.bpm = 106.0;
        part.noteRate = i == 0 ? 3.2 : 3.8;
        part.fastNoteRate = 0.5;
        part.speed = i == 0 ? 0.36 : 0.40;
        part.beatStrength = 0.05;
        part.beatRegularity = 0.12;
        part.hasConstantBeat = false;
        part.isolatedBeats = 3;
        song.parts << part;
    }
    const double beatTimes[] = { 10.0, 25.0, 40.0, 55.0, 70.0, 85.0, 100.0 };
    for (int i = 0; i < 7; i++)
    {
        LiveMusic::BeatEvent beat;
        beat.time = beatTimes[i];
        beat.strength = 0.85;
        beat.confidence = 0.8;
        beat.isolated = true;
        song.beats << beat;
    }

    LiveMusic::LiveMusicEngine engine(m_doc);
    QList<LiveMusic::FixtureConfig> configs;
    LiveMusic::FixtureConfig pcfg;
    pcfg.fixtureId = par->id();
    pcfg.allChannels = true;
    configs << pcfg;
    LiveMusic::FixtureConfig dcfg;
    dcfg.fixtureId = dimmer->id();
    dcfg.allChannels = true;
    configs << dcfg;
    engine.setFixtures(configs);

    LiveMusic::ShowSettings settings;
    // Force EDM style: the calm decision must come from the detailed section
    // analysis rather than from a convenient genre tag.
    settings.style = LiveMusic::StyleEDM;
    settings.colorMode = LiveMusic::ColorRainbow;
    settings.energy = 100;
    settings.changeBars = 4;
    settings.allowColor = true;
    settings.allowStrobe = false;
    engine.setSettings(settings);
    engine.setSong(song);
    LiveMusic::Playback playback = makePlayback();
    playback.duration = song.duration;
    engine.setPlayback(playback);

    const QSet<int> gentleScenes = {
        int(LiveMusic::SceneAmbientGlow), int(LiveMusic::SceneColorFade),
        int(LiveMusic::SceneSoftChase), int(LiveMusic::SceneMoonlight),
        int(LiveMusic::SceneSunrise), int(LiveMusic::SceneDrift),
        int(LiveMusic::SceneRoomWash), int(LiveMusic::SceneBreathe),
        int(LiveMusic::SceneColorWave), int(LiveMusic::SceneRipple),
        int(LiveMusic::SceneTwinkle), int(LiveMusic::SceneFireflies),
        int(LiveMusic::SceneSmokeBreak)
    };
    const QSet<int> waveScenes = {
        int(LiveMusic::SceneSoftChase), int(LiveMusic::SceneDrift),
        int(LiveMusic::SceneColorWave), int(LiveMusic::SceneRipple)
    };
    const QSet<int> fadeScenes = {
        int(LiveMusic::SceneAmbientGlow), int(LiveMusic::SceneColorFade),
        int(LiveMusic::SceneBreathe), int(LiveMusic::SceneMoonlight),
        int(LiveMusic::SceneSunrise), int(LiveMusic::SceneRoomWash)
    };

    QSet<int> seenScenes;
    int gentleCount = 0;
    int total = 0;
    for (double pos = 4.0; pos < 58.0; pos += 0.43)
    {
        const int scene = engine.frameInfo(pos).scene;
        seenScenes.insert(scene);
        if (gentleScenes.contains(scene)) gentleCount++;
        total++;
    }
    QVERIFY2(gentleCount == total,
             qPrintable(QString("unexpected active scene in calm part %1/%2")
                        .arg(gentleCount).arg(total)));
    QVERIFY2(seenScenes.size() >= 4,
             qPrintable(QString("calm scene variety=%1").arg(seenScenes.size())));
    bool sawWave = false, sawFade = false;
    foreach (int scene, seenScenes)
    {
        if (waveScenes.contains(scene)) sawWave = true;
        if (fadeScenes.contains(scene)) sawFade = true;
    }
    QVERIFY2(sawWave, "calm low-energy song should use gentle waves");
    QVERIFY2(sawFade, "calm low-energy song should use fading effects");

    // Isolated hits are audible/visible accents even without a constant beat.
    int eventLevel = 0, quietLevel = 0;
    for (int i = 1; i < 7; i++)
    {
        const double t = beatTimes[i];
        const LiveMusic::FrameInfo onInfo = engine.frameInfo(t + 0.02);
        const LiveMusic::FrameInfo offInfo = engine.frameInfo(t - 0.22);
        if (onInfo.sceneStart != offInfo.sceneStart)
            continue;
        eventLevel = int(engine.render(t + 0.02).value(
                QPair<quint32, quint32>(par->id(), 0)));
        quietLevel = int(engine.render(t - 0.22).value(
                QPair<quint32, quint32>(par->id(), 0)));
        if (eventLevel > quietLevel + 3)
            break;
    }
    QVERIFY2(eventLevel > quietLevel + 3,
             qPrintable(QString("isolated beat accent on=%1 before=%2")
                        .arg(eventLevel).arg(quietLevel)));

    // Generic incandescent dimmers fade slowly and smoothly in calm parts.
    QVector<int> dimmerValues;
    for (double pos = 4.0; pos < 58.0; pos += 0.25)
    {
        dimmerValues.append(int(engine.render(pos).value(
                QPair<quint32, quint32>(dimmer->id(), 0))));
    }
    QVERIFY(dimmerValues.size() > 100);
    int minDim = 255, maxDim = 0, maxStep = 0;
    for (int i = 0; i < dimmerValues.size(); i++)
    {
        minDim = qMin(minDim, dimmerValues[i]);
        maxDim = qMax(maxDim, dimmerValues[i]);
        if (i > 0)
            maxStep = qMax(maxStep, qAbs(dimmerValues[i] - dimmerValues[i - 1]));
    }
    QVERIFY2(maxDim - minDim >= 15,
             qPrintable(QString("dimmer fade range %1..%2").arg(minDim).arg(maxDim)));
    QVERIFY2(maxDim <= 160,
             qPrintable(QString("calm dimmer too bright max=%1").arg(maxDim)));
    QVERIFY2(maxStep <= 24,
             qPrintable(QString("dimmer fade too abrupt step=%1").arg(maxStep)));
}

void LiveMusicEngine_Test::nerveWhiteBarCalmFade()
{
    Fixture *nerve = addFixture("Varytec", "Colors NerveStrobe HP",
                                "68 Channel", 0);
    QVERIFY(nerve != NULL);

    LiveMusic::Song song = makeSong();
    song.id = "nerve-calm-whitebar";
    song.title = "Slow Ballad";
    song.artist = "Test";
    song.genre = "Folk Rock";
    song.duration = 120.0;
    song.bpm = 106.0;
    song.beatOffset = 0.0;
    song.loudness = -18.0;
    song.dynamicRange = 12.0;
    song.lowConfidence = false;
    song.bpmConfidence = 0.75;
    song.hasBeatAnalysis = true;
    song.hasConstantBeat = false;
    song.energy = 0.32;
    song.noteRate = 3.0;
    song.fastNoteRate = 0.4;
    song.speed = 0.35;
    song.beatStrength = 0.04;
    song.beatRegularity = 0.10;
    song.parts.clear();
    song.drops.clear();
    song.risers.clear();
    LiveMusic::Part part;
    part.start = 0.0;
    part.end = 120.0;
    part.type = "verse";
    part.label = "Verse 1";
    part.energyDb = -22.0;
    part.energy = 0.32;
    part.lowEnergy = 0.16;
    part.brightness = 0.32;
    part.bpm = 106.0;
    part.noteRate = 3.0;
    part.fastNoteRate = 0.4;
    part.speed = 0.35;
    part.beatStrength = 0.04;
    part.beatRegularity = 0.10;
    part.hasConstantBeat = false;
    part.isolatedBeats = 4;
    song.parts << part;
    for (double t = 10.0; t < 110.0; t += 22.0)
    {
        LiveMusic::BeatEvent beat;
        beat.time = t;
        beat.strength = 0.85;
        beat.confidence = 0.8;
        beat.isolated = true;
        song.beats << beat;
    }

    LiveMusic::LiveMusicEngine engine(m_doc);
    LiveMusic::FixtureConfig config;
    config.fixtureId = nerve->id();
    config.allChannels = true;
    engine.setFixtures(QList<LiveMusic::FixtureConfig>() << config);
    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleAuto;
    settings.colorMode = LiveMusic::ColorRainbow;
    settings.energy = 100;
    settings.changeBars = 4;
    settings.allowColor = true;
    settings.allowStrobe = false;
    engine.setSettings(settings);
    engine.setSong(song);
    LiveMusic::Playback playback = makePlayback();
    playback.duration = song.duration;
    engine.setPlayback(playback);

    int active = 0, off = 0, maxDim = 0, strobeFrames = 0;
    for (double pos = 0.25; pos < 119.5; pos += 0.2)
    {
        const QMap<QPair<quint32, quint32>, uchar> frame = engine.render(pos);
        const int dim = int(frame.value(QPair<quint32, quint32>(nerve->id(), 0), 0));
        const int strobe = int(frame.value(QPair<quint32, quint32>(nerve->id(), 1), 0));
        if (dim > 0)
        {
            active++;
            maxDim = qMax(maxDim, dim);
            if (strobe >= 128 && strobe <= 250)
                strobeFrames++;
        }
        else
        {
            off++;
        }
    }
    QVERIFY2(active > 0, "calm song never used the white bar");
    QVERIFY2(off > active, "white bar should be used sparingly, not always");
    QVERIFY2(maxDim <= 140,
             qPrintable(QString("calm white bar too bright max=%1").arg(maxDim)));
    QVERIFY2(strobeFrames == 0,
             "calm white bar fade must not fire hardware strobe");
}

QTEST_MAIN(LiveMusicEngine_Test)

void LiveMusicEngine_Test::wholeStageCoverageAndBeat()
{
    struct Placed
    {
        Fixture *fixture;
        int group; // 0 left, 1 right, 2 front
    };
    QList<Placed> placed;
    const double xs[] = { 1300, 1300, 1300, 1300,
                          5100, 5100, 5100, 5100,
                          3200, 1400, 5000 };
    const double ys[] = { 1600, 2200, 2800, 3400,
                          1600, 2200, 2800, 3400,
                          4700, 4600, 4640 };
    const int groups[] = { 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2 };
    quint32 address = 0;
    for (int i = 0; i < 11; i++)
    {
        Fixture *fixture = addFixture("Showtec", "Compact Par 18 MKII",
                                      "6 Channel", address);
        QVERIFY(fixture != NULL);
        address += 6;
        m_doc->monitorProperties()->setFixturePosition(
                    fixture->id(), 0, 0,
                    QVector3D(float(xs[i]), float(ys[i]), 2.5f));
        Placed p;
        p.fixture = fixture;
        p.group = groups[i];
        placed.append(p);
    }

    LiveMusic::Song song = makeSong();
    song.id = "stage-coverage";
    song.title = "Whole Stage";
    song.artist = "Test";
    song.genre = "Dance";
    song.duration = 60.0;
    song.bpm = 128.0;
    song.beatOffset = 0.0;
    song.lowConfidence = false;
    song.bpmConfidence = 0.7;
    song.parts.clear();
    song.drops.clear();
    LiveMusic::Part verse;
    verse.start = 0.0; verse.end = 30.0;
    verse.type = "verse"; verse.label = "Verse 1";
    LiveMusic::Part chorus;
    chorus.start = 30.0; chorus.end = 60.0;
    chorus.type = "chorus"; chorus.label = "Chorus 1";
    song.parts << verse << chorus;

    LiveMusic::LiveMusicEngine engine(m_doc);
    QList<LiveMusic::FixtureConfig> configs;
    foreach (const Placed &p, placed)
    {
        LiveMusic::FixtureConfig config;
        config.fixtureId = p.fixture->id();
        config.allChannels = true;
        configs << config;
    }
    engine.setFixtures(configs);
    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleParty;
    settings.colorMode = LiveMusic::ColorRainbow;
    settings.energy = 100;
    settings.changeBars = 2;
    settings.allowStrobe = false;
    settings.allowColor = true;
    settings.allowMovement = true;
    settings.allowSmoke = false;
    engine.setSettings(settings);
    engine.setSong(song);
    LiveMusic::Playback playback = makePlayback();
    playback.duration = song.duration;
    playback.title = song.title;
    playback.artist = song.artist;
    engine.setPlayback(playback);

    auto brightness = [&](const QMap<QPair<quint32, quint32>, uchar> &frame,
                          Fixture *fixture) -> int
    {
        return int(frame.value(QPair<quint32, quint32>(fixture->id(), 0)));
    };

    QVector<int> darkFrames(placed.size(), 0);
    int maxDarkFrames = 0;
    double groupBeatOn[3] = { 0.0, 0.0, 0.0 };
    double groupBeatOff[3] = { 0.0, 0.0, 0.0 };
    int beatSamples = 0;
    const double fps = 30.0;
    for (int step = 0; step <= int(song.duration * fps); step++)
    {
        const double pos = double(step) / fps;
        const QMap<QPair<quint32, quint32>, uchar> frame = engine.render(pos);
        for (int i = 0; i < placed.size(); i++)
        {
            const int v = brightness(frame, placed.at(i).fixture);
            if (v < 4)
            {
                darkFrames[i]++;
                maxDarkFrames = qMax(maxDarkFrames, darkFrames[i]);
            }
            else
            {
                darkFrames[i] = 0;
            }
        }
    }
    // No lamp may sit dark for more than a short accent gap.
    QVERIFY2(maxDarkFrames <= int(0.25 * fps),
             qPrintable(QString("longest dark run = %1 frames").arg(maxDarkFrames)));

    // Beat pulse must be readable on every stage area (left, right, front).
    const double beatDuration = 60.0 / song.bpm;
    const int firstBeat = int(std::ceil(32.0 / beatDuration));
    for (int b = 0; b < 50; b++)
    {
        const double beatTime = (firstBeat + b) * beatDuration;
        const double onPos = beatTime + 0.015;
        const double offPos = beatTime + 0.82 * beatDuration;
        if (onPos > 58.0 || offPos > 58.0)
            break;
        const LiveMusic::FrameInfo onInfo = engine.frameInfo(onPos);
        const LiveMusic::FrameInfo offInfo = engine.frameInfo(offPos);
        if (onInfo.sceneStart != offInfo.sceneStart)
            continue;
        const QMap<QPair<quint32, quint32>, uchar> onFrame = engine.render(onPos);
        const QMap<QPair<quint32, quint32>, uchar> offFrame = engine.render(offPos);
        for (int i = 0; i < placed.size(); i++)
        {
            const int g = placed.at(i).group;
            groupBeatOn[g] += brightness(onFrame, placed.at(i).fixture);
            groupBeatOff[g] += brightness(offFrame, placed.at(i).fixture);
        }
        beatSamples++;
    }
    QVERIFY(beatSamples > 10);
    for (int g = 0; g < 3; g++)
    {
        QVERIFY2(groupBeatOn[g] > groupBeatOff[g] * 1.05,
                 qPrintable(QString("group %1 on=%2 off=%3")
                            .arg(g).arg(groupBeatOn[g]).arg(groupBeatOff[g])));
    }
}

static double testSceneCycleBeats(int scene)
{
    switch (scene)
    {
    case LiveMusic::ScenePulse: return 1.0;
    case LiveMusic::SceneColorChase: return 4.0;
    case LiveMusic::SceneRainbowSweep: return 4.0;
    case LiveMusic::SceneDualTone: return 4.0;
    case LiveMusic::SceneStrobeDrop: return 1.0;
    case LiveMusic::SceneGoboSpin: return 3.0;
    case LiveMusic::ScenePrismRush: return 2.0;
    case LiveMusic::SceneFanWave: return 4.0;
    case LiveMusic::SceneFigureEight: return 3.0;
    case LiveMusic::SceneSmokeBreak: return 5.0;
    case LiveMusic::SceneBuild: return 4.0;
    case LiveMusic::SceneWhiteOut: return 8.0;
    case LiveMusic::SceneBallyhoo: return 4.0;
    case LiveMusic::SceneMarquee: return 8.0;
    case LiveMusic::SceneAlternating: return 4.0;
    case LiveMusic::SceneColorWave: return 3.5;
    case LiveMusic::SceneRipple: return 3.0;
    case LiveMusic::SceneSparkle: return 4.0;
    case LiveMusic::SceneTwinkle: return 4.0;
    case LiveMusic::SceneComet: return 6.0;
    case LiveMusic::SceneScannerSweep: return 8.0;
    case LiveMusic::SceneColorWipe: return 12.0;
    case LiveMusic::ScenePinwheel: return 8.0;
    case LiveMusic::SceneSplitChase: return 4.0;
    case LiveMusic::SceneStrobeChase: return 1.0;
    case LiveMusic::SceneBreathe: return 8.0;
    case LiveMusic::SceneHeartbeat: return 1.0;
    case LiveMusic::SceneBlink: return 4.0;
    case LiveMusic::SceneChecker: return 4.0;
    case LiveMusic::SceneVULevels: return 4.0;
    case LiveMusic::SceneFireflies: return 4.0;
    case LiveMusic::SceneAmbientGlow: return 16.0;
    case LiveMusic::SceneColorFade: return 24.0;
    case LiveMusic::SceneSoftChase: return 16.0;
    case LiveMusic::SceneMoonlight: return 20.0;
    case LiveMusic::SceneSunrise: return 32.0;
    case LiveMusic::SceneDrift: return 28.0;
    case LiveMusic::SceneRoomWash: return 16.0;
    default: return 4.0;
    }
}

void LiveMusicEngine_Test::effectDurationsAndSpecialEvents()
{
    // Long calm effects must run their full cycle instead of being cut at
    // the regular scene-slot boundary.
    bool sawLongEffect = false;
    for (int s = 0; s < 8 && sawLongEffect == false; s++)
    {
        LiveMusic::Song song;
        song.id = QString("long-effect-%1").arg(s);
        song.title = QString("Quiet Waves %1").arg(s);
        song.artist = "Test";
        song.genre = "Acoustic";
        song.duration = 180.0;
        song.bpm = 90.0;
        song.loudness = -20.0;
        song.dynamicRange = 12.0;
        song.lowConfidence = false;
        song.bpmConfidence = 0.75;
        LiveMusic::Part part;
        part.start = 0.0; part.end = 180.0;
        part.type = "verse"; part.label = "Verse 1";
        song.parts << part;

        LiveMusic::LiveMusicEngine engine(m_doc);
        LiveMusic::ShowSettings settings;
        settings.style = LiveMusic::StyleAuto;
        settings.energy = 80;
        settings.changeBars = 4;
        engine.setSettings(settings);
        engine.setSong(song);
        LiveMusic::Playback playback = makePlayback();
        playback.duration = song.duration;
        engine.setPlayback(playback);

        // Collect complete renditions by scanning their boundary times.
        QList<double> starts;
        double last = -1.0;
        for (double pos = 0.0; pos < song.duration - 0.1; pos += 0.1)
        {
            const LiveMusic::FrameInfo fi = engine.frameInfo(pos);
            if (fi.sceneStart != last)
            {
                starts.append(fi.sceneStart);
                last = fi.sceneStart;
            }
        }
        for (int i = 0; i < starts.size(); i++)
        {
            const double start = starts.at(i);
            const LiveMusic::FrameInfo begin = engine.frameInfo(start + 0.02);
            const double end = begin.sceneEnd;
            if (end >= song.duration - 0.05)
                continue;
            const double durationBeats = (end - start) * song.bpm / 60.0;
            const double cycle = testSceneCycleBeats(begin.scene);
            const double expected = qMax(16.0, cycle);
            QVERIFY2(durationBeats >= expected - 0.4,
                     qPrintable(QString("scene %1 lasted %2 beats, expected %3")
                                .arg(LiveMusic::sceneName(begin.scene))
                                .arg(durationBeats).arg(expected)));
            if (cycle > 16.0)
                sawLongEffect = true;
        }
    }
    QVERIFY(sawLongEffect);

    // A long effect must not be triggered when the next riser is too close.
    LiveMusic::Song riserSong;
    riserSong.id = "special-before-riser";
    riserSong.title = "Riser Soon";
    riserSong.artist = "Test";
    riserSong.genre = "EDM";
    riserSong.duration = 60.0;
    riserSong.bpm = 120.0;
    riserSong.lowConfidence = false;
    riserSong.bpmConfidence = 0.8;
    LiveMusic::Part verse;
    verse.start = 0.0; verse.end = 60.0;
    verse.type = "verse"; verse.label = "Verse 1";
    riserSong.parts << verse;
    LiveMusic::Riser riser;
    riser.start = 8.0;
    riser.peak = 10.0;
    riser.end = 11.0;
    riser.startBpm = 120.0;
    riser.peakBpm = 260.0;
    riser.endBpm = 120.0;
    riser.confidence = 0.8;
    riserSong.risers << riser;

    LiveMusic::LiveMusicEngine engine2(m_doc);
    LiveMusic::ShowSettings settings2;
    settings2.style = LiveMusic::StyleEDM;
    settings2.energy = 100;
    settings2.changeBars = 4;
    settings2.allowStrobe = false;
    engine2.setSettings(settings2);
    engine2.setSong(riserSong);
    LiveMusic::Playback playback2 = makePlayback();
    playback2.duration = riserSong.duration;
    engine2.setPlayback(playback2);

    const double specialStart = riser.start - 0.25;
    const double availableBeats = specialStart * riserSong.bpm / 60.0;
    for (double pos = 0.0; pos < specialStart - 0.05; pos += 0.15)
    {
        const LiveMusic::FrameInfo fi = engine2.frameInfo(pos);
        const double cycle = testSceneCycleBeats(fi.scene);
        QVERIFY2(cycle <= availableBeats + 0.05,
                 qPrintable(QString("scene %1 cycle %2 triggered with only %3 beats before riser at %4")
                            .arg(LiveMusic::sceneName(fi.scene))
                            .arg(cycle).arg(availableBeats).arg(pos)));
        QVERIFY(fi.sceneEnd <= specialStart + 0.05);
    }
    // The riser itself gets its dedicated build look and runs to its end.
    const LiveMusic::FrameInfo buildInfo = engine2.frameInfo(8.5);
    QCOMPARE(buildInfo.section, int(LiveMusic::SectionBuild));
    QCOMPARE(buildInfo.scene, int(LiveMusic::SceneBuild));
    const LiveMusic::FrameInfo after = engine2.frameInfo(11.2);
    QVERIFY(after.scene != LiveMusic::SceneBuild);
    QVERIFY(after.sceneStart >= riser.end - 0.05);

    // If a riser is really close, even short-cycle scenes are still chosen
    // only if their cycle fits; otherwise the fallback pulse is complete.
    LiveMusic::Song tight = riserSong;
    tight.id = "special-tight";
    tight.risers[0].start = 3.0;
    tight.risers[0].peak = 4.0;
    tight.risers[0].end = 4.5;
    engine2.setSong(tight);
    const double tightStart = 2.75;
    const double tightBeats = tightStart * tight.bpm / 60.0;
    for (double pos = 0.0; pos < tightStart - 0.05; pos += 0.15)
    {
        const LiveMusic::FrameInfo fi = engine2.frameInfo(pos);
        QVERIFY2(testSceneCycleBeats(fi.scene) <= tightBeats + 0.05,
                 qPrintable(QString("tight scene %1 cycle %2 available %3")
                            .arg(LiveMusic::sceneName(fi.scene))
                            .arg(testSceneCycleBeats(fi.scene)).arg(tightBeats)));
    }
}

void LiveMusicEngine_Test::riserBuildSurge()
{
    QList<Fixture *> fixtures;
    const double xs[] = { 1300.0, 3200.0, 5100.0 };
    quint32 address = 0;
    for (int i = 0; i < 3; i++)
    {
        Fixture *par = addFixture("Showtec", "Compact Par 18 MKII",
                                  "6 Channel", address);
        QVERIFY(par != NULL);
        address += 6;
        m_doc->monitorProperties()->setFixturePosition(
                    par->id(), 0, 0, QVector3D(float(xs[i]), 4600.0f, 2.5f));
        fixtures.append(par);
    }

    LiveMusic::Song song = makeSong();
    song.id = "riser-surge";
    song.title = "Big Riser";
    song.artist = "Test";
    song.genre = "EDM";
    song.duration = 60.0;
    song.bpm = 120.0;
    song.lowConfidence = false;
    song.bpmConfidence = 0.8;
    song.parts.clear();
    song.drops.clear();
    LiveMusic::Part verse;
    verse.start = 0.0; verse.end = 60.0;
    verse.type = "verse"; verse.label = "Verse 1";
    song.parts << verse;
    LiveMusic::Riser riser;
    riser.start = 10.0;
    riser.peak = 14.0;
    riser.end = 16.0;
    riser.startBpm = 120.0;
    riser.peakBpm = 300.0;
    riser.endBpm = 120.0;
    riser.confidence = 0.85;
    song.risers << riser;

    LiveMusic::LiveMusicEngine engine(m_doc);
    QList<LiveMusic::FixtureConfig> configs;
    foreach (Fixture *fixture, fixtures)
    {
        LiveMusic::FixtureConfig config;
        config.fixtureId = fixture->id();
        config.allChannels = true;
        configs << config;
    }
    engine.setFixtures(configs);
    LiveMusic::ShowSettings settings;
    settings.style = LiveMusic::StyleEDM;
    settings.energy = 100;
    settings.changeBars = 4;
    settings.allowStrobe = false;
    engine.setSettings(settings);
    engine.setSong(song);
    LiveMusic::Playback playback = makePlayback();
    playback.duration = song.duration;
    engine.setPlayback(playback);

    auto totalBrightness = [&](double pos) -> double
    {
        const QMap<QPair<quint32, quint32>, uchar> frame = engine.render(pos);
        double sum = 0.0;
        foreach (Fixture *fixture, fixtures)
            sum += int(frame.value(QPair<quint32, quint32>(fixture->id(), 0)));
        return sum;
    };
    auto minimumBrightness = [&](double pos) -> int
    {
        const QMap<QPair<quint32, quint32>, uchar> frame = engine.render(pos);
        int best = 255;
        foreach (Fixture *fixture, fixtures)
            best = qMin(best, int(frame.value(
                    QPair<quint32, quint32>(fixture->id(), 0))));
        return best;
    };

    const double early = totalBrightness(10.05);
    const double mid = totalBrightness(12.0);
    const double peak = totalBrightness(14.5);
    QVERIFY(early > 0.0);
    QVERIFY2(mid > early * 1.10, qPrintable(QString("early=%1 mid=%2").arg(early).arg(mid)));
    QVERIFY2(peak > early * 1.35, qPrintable(QString("early=%1 peak=%2").arg(early).arg(peak)));
    // Every side/front fixture participates in the build at every stage.
    for (double pos = 10.05; pos < 16.0; pos += 0.25)
    {
        QVERIFY2(minimumBrightness(pos) > 20,
                 qPrintable(QString("dark fixture during build at %1").arg(pos)));
    }
}
