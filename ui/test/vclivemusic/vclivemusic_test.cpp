/*
  Q Light Controller Plus - Test Unit
  vclivemusic_test.cpp

  Licensed under the Apache License, Version 2.0
*/

#include <QtTest>
#include <QBuffer>
#include <QLabel>
#include <QPushButton>
#include <QSignalSpy>
#include <QTreeWidget>
#include <QRegularExpression>
#include <QToolButton>
#include <QSlider>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QtEndian>
#include <cmath>

#define protected public
#define private public
#include "virtualconsole.h"
#include "vclivemusic.h"
#include "vclivemusicpreset.h"
#include "songrequestclient.h"
#include "components/appswitch.h"
#include "flowlayout.h"
#include "vclivemusic_test.h"
#include "qlcinputsource.h"
#include "vcwidget.h"
#include "theme.h"
#include "qlcfixturedef.h"
#include "qlcfixturemode.h"
#include "qlcchannel.h"
#include "fixture.h"
#include "stagegeometry/stagegeometry.h"
#include "doc.h"
#include "musicmodeengine.h"
#include "preview3d/fixturescene.h"
#include "musicplaylistplayer.h"
#include "musicplaylistdialog.h"
#include "musicdataserver.h"
#include "mmzip.h"
#undef private
#undef protected

void VCLiveMusic_Test::initTestCase()
{
    m_doc = NULL;
}

void VCLiveMusic_Test::init()
{
    m_doc = new Doc(this);
    new VirtualConsole(NULL, m_doc);
}

void VCLiveMusic_Test::cleanup()
{
    delete VirtualConsole::instance();
    delete m_doc;
}

VCLiveMusicPreset VCLiveMusic_Test::makePreset(quint8 id, const QString &name)
{
    VCLiveMusicPreset preset(id);
    preset.m_name = name;
    preset.m_settings.style = LiveMusic::StyleEDM;
    preset.m_settings.colorMode = LiveMusic::ColorDuotone;
    preset.m_settings.movementStyle = LiveMusic::MoveCircle;
    preset.m_settings.energy = 77;
    preset.m_settings.intensityLimit = 82;
    preset.m_settings.movementRange = 63;
    preset.m_settings.allowStrobe = true;
    preset.m_settings.allowGobo = false;
    preset.m_settings.primaryColor = QColor("#ff0000");
    preset.m_settings.secondaryColor = QColor("#00ff00");
    preset.m_settings.changeBars = 8;
    preset.m_settings.maxStrobeSeconds = 2.5;
    preset.m_settings.maxFogSeconds = 1.5;

    LiveMusic::FixtureConfig config;
    config.fixtureId = 7;
    config.allChannels = false;
    config.allowedChannels.insert(2);
    config.allowedChannels.insert(4);
    config.intensityLimit = 45;
    config.movementRange = 35;
    config.invertPan = true;
    preset.m_fixtures.append(config);

    preset.m_keySequence = QKeySequence(Qt::Key_F5);
    return preset;
}

void VCLiveMusic_Test::initial()
{
    QWidget parent;
    VCLiveMusic live(&parent, m_doc);

    QCOMPARE(live.type(), int(VCWidget::LiveMusicWidget));
    QCOMPARE(VCWidget::typeToString(VCWidget::LiveMusicWidget), QString("Live Music"));
    QCOMPARE(live.liveEnabled(), false);
    QCOMPARE(live.presets().size(), 0);
    QCOMPARE(live.currentPresetIndex(), -1);
}

void VCLiveMusic_Test::presets()
{
    QWidget parent;
    VCLiveMusic live(&parent, m_doc);

    live.addPreset(makePreset(1, "Warm"));
    VCLiveMusicPreset second = makePreset(2, "Party");
    second.m_settings.style = LiveMusic::StyleParty;
    live.addPreset(second);

    QCOMPARE(live.presets().size(), 2);
    QCOMPARE(live.currentPresetIndex(), 0);
    QCOMPARE(live.currentPreset()->m_name, QString("Warm"));

    live.setCurrentPresetIndex(1);
    QCOMPARE(live.currentPreset()->m_name, QString("Party"));
    QCOMPARE(live.currentPreset()->m_settings.style, int(LiveMusic::StyleParty));
    QCOMPARE(live.currentPreset()->m_fixtures.size(), 1);
    QCOMPARE(live.currentPreset()->m_fixtures.first().allowedChannels.size(), 2);

    live.setLiveEnabled(true);
    QCOMPARE(live.liveEnabled(), true);
    live.setLiveEnabled(false);
    QCOMPARE(live.liveEnabled(), false);
}

void VCLiveMusic_Test::saveLoad()
{
    QWidget parent;
    VCLiveMusic live(&parent, m_doc);
    live.addPreset(makePreset(1, "Warm"));
    live.setCurrentPresetIndex(0);
    live.setLiveEnabled(true);
    live.setEnableKeySequence(QKeySequence(Qt::Key_F9));

    QSharedPointer<QLCInputSource> source(new QLCInputSource(2, 12));
    source->setFeedbackValue(QLCInputFeedback::UpperValue, 200);
    source->setFeedbackValue(QLCInputFeedback::LowerValue, 10);
    live.setInputSource(source, VCLiveMusic::enableInputSourceId);

    QByteArray data;
    QXmlStreamWriter writer(&data);
    QVERIFY(live.saveXML(&writer) == true);
    QVERIFY(data.contains("LiveMusic"));

    QWidget parent2;
    VCLiveMusic loaded(&parent2, m_doc);
    QBuffer buffer(&data);
    QVERIFY(buffer.open(QIODevice::ReadOnly) == true);
    QXmlStreamReader reader(&buffer);
    QVERIFY(reader.readNextStartElement() == true);
    QCOMPARE(reader.name().toString(), QString("LiveMusic"));
    QVERIFY(loaded.loadXML(reader) == true);

    QCOMPARE(loaded.liveEnabled(), true);
    QCOMPARE(loaded.m_enableSwitch->isChecked(), true);
    QTRY_COMPARE_WITH_TIMEOUT(loaded.m_enableSwitch->m_progress, 1.0, 500);
    QCOMPARE(loaded.presets().size(), 1);
    QCOMPARE(loaded.currentPreset()->m_name, QString("Warm"));
    QCOMPARE(loaded.currentPreset()->m_settings.energy, 77);
    QCOMPARE(loaded.currentPreset()->m_settings.intensityLimit, 82);
    QCOMPARE(loaded.currentPreset()->m_settings.movementRange, 63);
    QCOMPARE(loaded.currentPreset()->m_settings.allowGobo, false);
    QCOMPARE(loaded.currentPreset()->m_settings.changeBars, 8);
    QCOMPARE(loaded.currentPreset()->m_settings.maxStrobeSeconds, 2.5);
    QCOMPARE(loaded.currentPreset()->m_settings.maxFogSeconds, 1.5);
    QCOMPARE(loaded.currentPreset()->m_fixtures.first().fixtureId, 7u);
    QCOMPARE(loaded.currentPreset()->m_fixtures.first().allowedChannels.size(), 2);
    QCOMPARE(loaded.currentPreset()->m_fixtures.first().invertPan, true);
    QCOMPARE(loaded.enableKeySequence(), QKeySequence(Qt::Key_F9));

    QSharedPointer<QLCInputSource> loadedSource =
            loaded.inputSource(VCLiveMusic::enableInputSourceId);
    QVERIFY(loadedSource.isNull() == false);
    QCOMPARE(loadedSource->universe(), 2u);
    QCOMPARE(loadedSource->channel(), 12u);

    loaded.setLiveEnabled(false);
    loaded.setInputSource(QSharedPointer<QLCInputSource>(),
                          VCLiveMusic::enableInputSourceId);
}

void VCLiveMusic_Test::externalInput()
{
    QWidget parent;
    VCLiveMusic live(&parent, m_doc);
    live.addPreset(makePreset(1, "First"));
    VCLiveMusicPreset second = makePreset(2, "Second");
    live.addPreset(second);

    QSharedPointer<QLCInputSource> enable(new QLCInputSource(0, 4));
    QSharedPointer<QLCInputSource> preset(new QLCInputSource(0, 5));
    live.setInputSource(enable, VCLiveMusic::enableInputSourceId);
    live.setInputSource(preset, 2); // preset ID 2

    m_doc->setMode(Doc::Operate);
    live.setEnabled(true);

    live.slotInputValueChanged(0, 4, 255);
    QCOMPARE(live.liveEnabled(), true);
    live.slotInputValueChanged(0, 4, 0);
    QCOMPARE(live.liveEnabled(), false);

    live.slotInputValueChanged(0, 5, 255);
    QCOMPARE(live.currentPresetIndex(), 1);
    QCOMPARE(live.currentPreset()->m_name, QString("Second"));

    live.setLiveEnabled(false);
    live.setInputSource(QSharedPointer<QLCInputSource>(),
                        VCLiveMusic::enableInputSourceId);
    live.setInputSource(QSharedPointer<QLCInputSource>(), 2);
    m_doc->setMode(Doc::Design);
}


void VCLiveMusic_Test::analysisParsing()
{
    QJsonObject root;
    root.insert("bpm", 118.0);
    root.insert("durationSeconds", 180.0);
    root.insert("energy", 0.34);
    root.insert("noteRate", 3.4);
    root.insert("fastNoteRate", 0.8);
    root.insert("speed", 0.41);
    root.insert("beatStrength", 0.12);
    root.insert("beatRegularity", 0.18);
    root.insert("hasConstantBeat", false);
    root.insert("hasBeatAnalysis", true);

    QJsonArray parts;
    QJsonObject part;
    part.insert("startSeconds", 10.0);
    part.insert("endSeconds", 50.0);
    part.insert("type", "verse");
    part.insert("label", "Verse 1");
    part.insert("energyDb", -21.5);
    part.insert("energy", 0.36);
    part.insert("lowEnergy", 0.17);
    part.insert("brightness", 0.42);
    part.insert("bpm", 112.0);
    part.insert("noteRate", 3.2);
    part.insert("fastNoteRate", 0.7);
    part.insert("speed", 0.39);
    part.insert("beatStrength", 0.11);
    part.insert("beatRegularity", 0.16);
    part.insert("hasConstantBeat", false);
    part.insert("isolatedBeats", 3);
    parts.append(part);
    root.insert("parts", parts);

    QJsonArray beats;
    QJsonObject beat;
    beat.insert("time", 25.0);
    beat.insert("strength", 0.82);
    beat.insert("confidence", 0.74);
    beat.insert("isolated", true);
    beats.append(beat);
    root.insert("beats", beats);

    QJsonArray timeline;
    QJsonObject point;
    point.insert("time", 25.0);
    point.insert("rmsDb", -22.0);
    point.insert("lowEnergy", 0.18);
    point.insert("midEnergy", 0.32);
    point.insert("highEnergy", 0.27);
    point.insert("novelty", 0.14);
    point.insert("beatStrength", 0.22);
    point.insert("noteRate", 3.6);
    point.insert("fastNoteRate", 0.9);
    timeline.append(point);
    root.insert("timeline", timeline);

    LiveMusic::Song song = SongRequestClient::analysisFromJson(
                "analysis-detail-key", root, QJsonObject());
    QVERIFY(song.hasBeatAnalysis);
    QCOMPARE(song.hasConstantBeat, false);
    QVERIFY(qAbs(song.energy - 0.34) < 0.001);
    QVERIFY(qAbs(song.noteRate - 3.4) < 0.001);
    QVERIFY(qAbs(song.fastNoteRate - 0.8) < 0.001);
    QVERIFY(qAbs(song.speed - 0.41) < 0.001);
    QVERIFY(qAbs(song.beatStrength - 0.12) < 0.001);
    QVERIFY(qAbs(song.beatRegularity - 0.18) < 0.001);
    QCOMPARE(song.beats.size(), 1);
    QVERIFY(qAbs(song.beats.first().time - 25.0) < 0.001);
    QCOMPARE(song.beats.first().isolated, true);
    QCOMPARE(song.parts.size(), 1);
    const LiveMusic::Part &parsedPart = song.parts.first();
    QVERIFY(qAbs(parsedPart.energy - 0.36) < 0.001);
    QVERIFY(qAbs(parsedPart.lowEnergy - 0.17) < 0.001);
    QVERIFY(qAbs(parsedPart.brightness - 0.42) < 0.001);
    QVERIFY(qAbs(parsedPart.bpm - 112.0) < 0.001);
    QVERIFY(qAbs(parsedPart.noteRate - 3.2) < 0.001);
    QVERIFY(qAbs(parsedPart.fastNoteRate - 0.7) < 0.001);
    QVERIFY(qAbs(parsedPart.speed - 0.39) < 0.001);
    QVERIFY(qAbs(parsedPart.beatStrength - 0.11) < 0.001);
    QVERIFY(qAbs(parsedPart.beatRegularity - 0.16) < 0.001);
    QCOMPARE(parsedPart.hasConstantBeat, false);
    QCOMPARE(parsedPart.isolatedBeats, 3);
    QCOMPARE(song.timeline.size(), 1);
    QVERIFY(qAbs(song.timeline.first().beatStrength - 0.22) < 0.001);
    QVERIFY(qAbs(song.timeline.first().noteRate - 3.6) < 0.001);
    QVERIFY(qAbs(song.timeline.first().fastNoteRate - 0.9) < 0.001);
}

void VCLiveMusic_Test::legacyWhiteBarPresetMigration()
{
    QLCFixtureDef *def = new QLCFixtureDef();
    def->setManufacturer("Test");
    def->setModel("White Bar Test");
    def->setType(QLCFixtureDef::ColorChanger);

    auto addChannel = [def](const QString &name, QLCChannel::Group group,
                            QLCChannel::Preset preset)
    {
        QLCChannel *ch = new QLCChannel();
        ch->setName(name);
        ch->setGroup(group);
        ch->setPreset(preset);
        def->addChannel(ch);
    };
    addChannel("White Bar Dimmer", QLCChannel::Intensity,
               QLCChannel::IntensityDimmer);
    addChannel("White Bar Strobe", QLCChannel::Shutter,
               QLCChannel::ShutterStrobeSlowFast);
    addChannel("White Bar Constant Strobe Pulse", QLCChannel::Shutter,
               QLCChannel::Custom);
    addChannel("Dimmer", QLCChannel::Intensity,
               QLCChannel::IntensityDimmer);
    addChannel("Red", QLCChannel::Intensity, QLCChannel::IntensityRed);

    QLCFixtureMode *mode = new QLCFixtureMode(def);
    const QList<QLCChannel *> defChannels = def->channels();
    for (int i = 0; i < defChannels.size(); i++)
        mode->insertChannel(defChannels.at(i), i);
    def->addMode(mode);
    QVERIFY(m_doc->fixtureDefCache()->addFixtureDef(def) == true);

    Fixture *fixture = new Fixture(m_doc);
    fixture->setFixtureDefinition(def, mode);
    fixture->setAddress(0);
    fixture->setUniverse(0);
    QVERIFY(m_doc->addFixture(fixture) == true);

    QWidget parent;
    VCLiveMusic live(&parent, m_doc);
    VCLiveMusicPreset preset(1);
    preset.m_name = "Legacy";
    LiveMusic::FixtureConfig config;
    config.fixtureId = fixture->id();
    config.allChannels = false;
    config.allowedChannels.insert(3);
    config.allowedChannels.insert(4);
    preset.m_fixtures.append(config);
    live.addPreset(preset);

    QByteArray data;
    QXmlStreamWriter writer(&data);
    QVERIFY(live.saveXML(&writer) == true);

    QWidget parent2;
    VCLiveMusic loaded(&parent2, m_doc);
    QBuffer buffer(&data);
    QVERIFY(buffer.open(QIODevice::ReadOnly) == true);
    QXmlStreamReader reader(&buffer);
    QVERIFY(reader.readNextStartElement() == true);
    QVERIFY(loaded.loadXML(reader) == true);

    const VCLiveMusicPreset *legacyPreset = NULL;
    for (VCLiveMusicPreset *candidate : loaded.presets())
    {
        if (candidate->m_name == "Legacy")
        {
            legacyPreset = candidate;
            break;
        }
    }
    QVERIFY(legacyPreset != NULL);
    const LiveMusic::FixtureConfig *loadedConfig =
            legacyPreset->fixtureConfig(fixture->id());
    QVERIFY(loadedConfig != NULL);
    QVERIFY(loadedConfig->allChannels == false);
    QVERIFY(loadedConfig->allowedChannels.contains(0));
    QVERIFY(loadedConfig->allowedChannels.contains(1));
    QVERIFY(loadedConfig->allowedChannels.contains(2));
    QVERIFY(loadedConfig->allowedChannels.contains(3));
    QVERIFY(loadedConfig->allowedChannels.contains(4));
}

void VCLiveMusic_Test::stageCalibrationWiring()
{
    QLCFixtureDef *def = new QLCFixtureDef();
    def->setManufacturer("Test");
    def->setModel("Calibrated Moving Head");
    def->setType(QLCFixtureDef::MovingHead);

    auto addChannel = [def](const QString &name, QLCChannel::Group group,
                            QLCChannel::Preset preset)
    {
        QLCChannel *ch = new QLCChannel();
        ch->setName(name);
        ch->setGroup(group);
        ch->setPreset(preset);
        def->addChannel(ch);
    };
    addChannel("Pan", QLCChannel::Pan, QLCChannel::PositionPan);
    addChannel("Tilt", QLCChannel::Tilt, QLCChannel::PositionTilt);
    addChannel("Dimmer", QLCChannel::Intensity,
               QLCChannel::IntensityDimmer);

    QLCFixtureMode *mode = new QLCFixtureMode(def);
    const QList<QLCChannel *> defChannels = def->channels();
    for (int i = 0; i < defChannels.size(); i++)
        mode->insertChannel(defChannels.at(i), i);
    def->addMode(mode);
    QVERIFY(m_doc->fixtureDefCache()->addFixtureDef(def) == true);

    Fixture *fixture = new Fixture(m_doc);
    fixture->setFixtureDefinition(def, mode);
    fixture->setAddress(0);
    fixture->setUniverse(0);
    QVERIFY(m_doc->addFixture(fixture) == true);

    StageGeometry geometry(NULL, m_doc);
    geometry.setStageSize(5.0, 4.0);
    QWidget parent;
    VCLiveMusic live(&parent, m_doc);
    StageGeometryFixture *gf = geometry.m_engine->fixtureById(fixture->id());
    QVERIFY(gf != NULL);
    gf->fixture = StageGeom::Fixture::fromRanges(1.5, 2.0, 2.5,
                                                 540.0, 0.0, 260.0, 0.0);
    gf->calibrated = true;
    // The Live Music widget follows Stage Geometry changes automatically.
    emit geometry.fixturesChanged();

    const LiveMusic::StageCalibration calibration =
            live.m_engine->stageCalibration();
    QVERIFY(calibration.isValid());
    QVERIFY(qAbs(calibration.stageWidth - 5.0) < 0.001);
    QVERIFY(qAbs(calibration.stageDepth - 4.0) < 0.001);
    QVERIFY(calibration.roomMaxX > calibration.roomMinX);
    QVERIFY(calibration.roomMaxY > calibration.roomMinY);
    QVERIFY(calibration.heads.contains(fixture->id()));
    const LiveMusic::CalibratedMovingHead *head =
            calibration.head(fixture->id());
    QVERIFY(head != NULL);
    QVERIFY(qAbs(head->x - 1.5) < 0.001);
    QVERIFY(qAbs(head->y - 2.0) < 0.001);
    QVERIFY(qAbs(head->z - 2.5) < 0.001);
    QVERIFY(qAbs(head->panK - gf->fixture.pan().k()) < 1e-9);
    QVERIFY(qAbs(head->tiltT - gf->fixture.tilt().t()) < 1e-9);
}

void VCLiveMusic_Test::uiPolish()
{
    QWidget parent;
    VCLiveMusic live(&parent, m_doc);

    QVERIFY(live.m_enableSwitch != NULL);
    QVERIFY(live.m_enableSwitch->isCheckable());
    QVERIFY(live.m_playButton != NULL);
    QVERIFY(live.m_prevButton != NULL);
    QVERIFY(live.m_nextButton != NULL);
    QVERIFY(live.m_volumeSlider != NULL);
    QVERIFY(live.m_volumeButton != NULL);
    QVERIFY(live.m_thumbnail != NULL);
    QVERIFY(live.m_beatIndicator != NULL);
    QCOMPARE(live.m_beatIndicator->objectName(), QString("LiveMusicBeatIndicator"));
    QCOMPARE(live.m_beatIndicator->property("beatActive").toBool(), false);
    QVERIFY(live.m_volumeSlider->minimum() == 0);
    QVERIFY(live.m_volumeSlider->maximum() == 100);

    // Beat indicator blinks with the engine's detected beat and marks
    // downbeats, without switching on when playback is paused.
    live.m_song.bpm = 128.0;
    live.m_playback.playing = true;
    LiveMusic::FrameInfo beatInfo;
    beatInfo.bpm = 128.0;
    beatInfo.beat = 0;
    beatInfo.beatPhase = 0.0;
    beatInfo.tempoStable = true;
    live.m_lastUIUpdate = 0;
    live.updateUI(beatInfo);
    QCOMPARE(live.m_beatIndicator->property("beatActive").toBool(), true);
    QCOMPARE(live.m_beatIndicator->property("beatDownbeat").toBool(), true);
    QCOMPARE(live.m_beatIndicator->property("beatBpm").toDouble(), 128.0);

    beatInfo.beat = 1;
    beatInfo.beatPhase = 0.5;
    live.m_lastUIUpdate = 0;
    live.updateUI(beatInfo);
    QCOMPARE(live.m_beatIndicator->property("beatActive").toBool(), true);
    QCOMPARE(live.m_beatIndicator->property("beatDownbeat").toBool(), false);

    live.m_playback.playing = false;
    live.m_lastUIUpdate = 0;
    live.updateUI(beatInfo);
    QCOMPARE(live.m_beatIndicator->property("beatActive").toBool(), false);
    live.m_playback.playing = false;

    // The info line shows the local (segmented) BPM when it differs from the
    // global song BPM.
    live.m_song.bpm = 100.0;
    live.m_playback.playing = true;
    beatInfo.bpm = 125.0;
    live.m_lastUIUpdate = 0;
    live.updateUI(beatInfo);
    QVERIFY2(live.m_infoLabel->text().contains(QString::number(125.0, 'f', 1)),
             qPrintable(live.m_infoLabel->text()));
    live.m_playback.playing = false;

    live.setLiveEnabled(true);
    QVERIFY(live.m_enableSwitch->isChecked() == true);
    live.setLiveEnabled(false);
    QVERIFY(live.m_enableSwitch->isChecked() == false);

    live.m_playback.id = "ui-test-song";
    QImage image(64, 36, QImage::Format_RGB32);
    image.fill(Qt::red);
    live.slotThumbnailReady("ui-test-song", image);
    live.slotThumbnailReady("other-song", QImage());

    // SongRequest response shapes used by the library importer.
    QJsonObject root;
    root.insert("songs", QJsonArray() << QJsonObject({{"title", "One"}}) << QJsonObject({{"title", "Two"}}));
    QCOMPARE(SongRequestClient::songsFromResponse(root).size(), 2);
    QJsonObject nested;
    nested.insert("data", QJsonObject({{"items", QJsonArray() << QJsonObject({{"title", "Nested"}})}}));
    QCOMPARE(SongRequestClient::songsFromResponse(nested).size(), 1);

    QJsonObject analysis;
    analysis.insert("bpm", 120.0);
    analysis.insert("bpmSegments", QJsonArray()
                    << QJsonObject({{"startSeconds", 0.0}, {"endSeconds", 10.0}, {"bpm", 110.0}, {"confidence", 0.8}})
                    << QJsonObject({{"startSeconds", 10.0}, {"endSeconds", 20.0}, {"bpm", 128.0}, {"confidence", 0.9}})
                    << QJsonObject({{"startSeconds", 20.0}, {"endSeconds", 19.0}, {"bpm", 100.0}, {"confidence", 0.5}}));
    const LiveMusic::Song parsed = SongRequestClient::analysisFromJson(
                "test-key", analysis, QJsonObject());
    QCOMPARE(parsed.bpmSegments.size(), 2);
    QCOMPARE(parsed.bpmSegments.at(0).bpm, 110.0);
    QCOMPARE(parsed.bpmSegments.at(1).start, 10.0);
    QCOMPARE(parsed.bpmSegments.at(1).end, 20.0);
    QCOMPARE(parsed.bpmSegments.at(1).bpm, 128.0);

    QJsonObject riserRoot = analysis;
    riserRoot.insert("risers", QJsonArray()
                     << QJsonObject({{"startSeconds", 20.0}, {"peakSeconds", 23.0},
                                     {"endSeconds", 25.0}, {"startBpm", 128.0},
                                     {"peakBpm", 420.0}, {"endBpm", 128.0},
                                     {"confidence", 0.8}}));
    const LiveMusic::Song parsedRiser = SongRequestClient::analysisFromJson(
                "test-key", riserRoot, QJsonObject());
    QCOMPARE(parsedRiser.risers.size(), 1);
    QCOMPARE(parsedRiser.risers.first().peak, 23.0);
    QCOMPARE(parsedRiser.risers.first().peakBpm, 420.0);
}

void VCLiveMusic_Test::uiLayoutAndToggle()
{
    Theme::instance()->apply(Theme::Dark, QColor("#2D8CFF"), false, false);

    QWidget parent;
    parent.resize(500, 300);
    VCLiveMusic live(&parent, m_doc);
    live.addPreset(makePreset(1, "A fairly wide preset name"));
    live.resize(QSize(400, 185));
    parent.show();
    live.show();
    QApplication::processEvents();

    QVERIFY(live.m_presetContainer->height() >= live.m_presetLayout->heightForWidth(live.m_presetContainer->width()));
    QVERIFY(live.m_presetButtons.isEmpty() == false);
    for (QPushButton *button : live.m_presetButtons.keys())
    {
        const QRect buttonGeometry = button->geometry();
        QVERIFY2(live.m_presetContainer->rect().contains(buttonGeometry) == true,
                 qPrintable(QString("preset button clipped: %1,%2 %3x%4 in %5x%6")
                            .arg(buttonGeometry.x()).arg(buttonGeometry.y())
                            .arg(buttonGeometry.width()).arg(buttonGeometry.height())
                            .arg(live.m_presetContainer->width())
                            .arg(live.m_presetContainer->height())));
        QVERIFY(buttonGeometry.bottom() < live.m_presetContainer->height());
    }

    // Programmatic state changes must update the AppSwitch visual state
    // without requiring a user click to animate it into position.
    live.setLiveEnabled(true);
    QCOMPARE(live.m_enableSwitch->isChecked(), true);
    QCOMPARE(live.m_enableSwitch->m_progress, 1.0);

    live.setLiveEnabled(false);
    QCOMPARE(live.m_enableSwitch->isChecked(), false);
    QCOMPARE(live.m_enableSwitch->m_progress, 0.0);

    Theme::instance()->apply(Theme::Classic, QColor("#2D8CFF"), false, false);
}

void VCLiveMusic_Test::conceptPresetXml()
{
    // a preset saved before the concept engine existed runs the concept engine
    const QByteArray legacy =
            "<Preset ID=\"1\" Name=\"Old\">"
            "<Fixture ID=\"3\" AllChannels=\"True\"/>"
            "<Settings Style=\"0\" Energy=\"50\"/>"
            "</Preset>";
    {
        QXmlStreamReader reader(legacy);
        QVERIFY(reader.readNextStartElement());
        VCLiveMusicPreset preset;
        QVERIFY(preset.loadXML(reader));
        QCOMPARE(preset.m_concept.engine, int(LiveMusicConceptSettings::EngineConcept));
        QCOMPARE(preset.m_concept.venue, int(MusicMode::VenueClub));
        QCOMPARE(preset.m_concept.genreOverride, -1);
    }

    VCLiveMusicPreset preset(2);
    preset.m_name = "Wedding";
    LiveMusic::FixtureConfig fc;
    fc.fixtureId = 5;
    preset.m_fixtures << fc;
    preset.m_concept.engine = LiveMusicConceptSettings::EngineClassic;
    preset.m_concept.venue = MusicMode::VenueEvent;
    preset.m_concept.genreOverride = MusicMode::GenrePop;
    preset.m_concept.harmonic = true;
    preset.m_concept.atmosphere = false;
    preset.m_concept.localAudio = false;
    preset.m_concept.energyBias = -1;
    preset.m_concept.paletteLock = "GOLDEN_HOUR";
    preset.m_concept.customDj = true;
    preset.m_concept.djX = 2.5;
    preset.m_concept.djY = 1.25;
    preset.m_concept.audienceSign = -1.0;
    preset.m_concept.roles.insert(5, MusicMode::RoleWarm);
    preset.m_concept.classes.insert(5, MusicMode::ClassTungsten);

    QByteArray data;
    QXmlStreamWriter writer(&data);
    QVERIFY(preset.saveXML(&writer));
    QVERIFY(data.contains("<Concept"));

    QXmlStreamReader reader(data);
    QVERIFY(reader.readNextStartElement());
    VCLiveMusicPreset loaded;
    QVERIFY(loaded.loadXML(reader));
    const LiveMusicConceptSettings &cs = loaded.m_concept;
    QCOMPARE(cs.engine, int(LiveMusicConceptSettings::EngineClassic));
    QCOMPARE(cs.venue, int(MusicMode::VenueEvent));
    QCOMPARE(cs.genreOverride, int(MusicMode::GenrePop));
    QCOMPARE(cs.harmonic, true);
    QCOMPARE(cs.atmosphere, false);
    QCOMPARE(cs.localAudio, false);
    QCOMPARE(cs.energyBias, -1);
    QCOMPARE(cs.paletteLock, QString("GOLDEN_HOUR"));
    QCOMPARE(cs.customDj, true);
    QCOMPARE(cs.djX, 2.5);
    QCOMPARE(cs.djY, 1.25);
    QCOMPARE(cs.audienceSign, -1.0);
    QCOMPARE(cs.roles.value(5, -99), int(MusicMode::RoleWarm));
    QCOMPARE(cs.classes.value(5, -99), int(MusicMode::ClassTungsten));

    // the widget follows the preset engine mode
    QWidget parent;
    VCLiveMusic live(&parent, m_doc);
    live.addPreset(loaded);
    live.setCurrentPresetIndex(0);
    QCOMPARE(live.conceptMode(), false);
    loaded.m_concept.engine = LiveMusicConceptSettings::EngineConcept;
    live.resetPresets();
    live.addPreset(loaded);
    live.setCurrentPresetIndex(0);
    QCOMPARE(live.conceptMode(), true);
    QVERIFY(live.conceptEngine() != NULL);
    QCOMPARE(live.conceptEngine()->settings().venue, int(MusicMode::VenueEvent));
    live.conceptControl("blackout", true);
    QCOMPARE(live.conceptEngine()->director().blackout(), true);
}

void VCLiveMusic_Test::engineSignalsReachUi()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 3, 0)
    QTest::failOnWarning(QRegularExpression("signal not found"));
#endif
    StageGeometry geometry(NULL, m_doc);
    FixtureScene scene(m_doc);
    QCOMPARE(geometry.m_engine->fixtureCount(), 0);
    QCOMPARE(scene.fixtures().size(), 0);

    // pointer-to-member connect() from the UI library to engine signals:
    // on Windows these need QLC_ENGINE_API on the sender's class
    QLCFixtureDef *def = new QLCFixtureDef();
    def->setManufacturer("Test");
    def->setModel("Signal Moving Head");
    def->setType(QLCFixtureDef::MovingHead);
    QLCChannel *pan = new QLCChannel();
    pan->setName("Pan");
    pan->setGroup(QLCChannel::Pan);
    pan->setPreset(QLCChannel::PositionPan);
    def->addChannel(pan);
    QLCChannel *tilt = new QLCChannel();
    tilt->setName("Tilt");
    tilt->setGroup(QLCChannel::Tilt);
    tilt->setPreset(QLCChannel::PositionTilt);
    def->addChannel(tilt);
    QLCFixtureMode *mode = new QLCFixtureMode(def);
    mode->insertChannel(pan, 0);
    mode->insertChannel(tilt, 1);
    def->addMode(mode);
    QVERIFY(m_doc->fixtureDefCache()->addFixtureDef(def));

    Fixture *fixture = new Fixture(m_doc);
    fixture->setFixtureDefinition(def, mode);
    QVERIFY(m_doc->addFixture(fixture));
    const quint32 id = fixture->id();
    QCOMPARE(geometry.m_engine->fixtureCount(), 1);     // Doc::fixtureAdded
    QCOMPARE(scene.fixtures().size(), 1);

    // replaceFixtures() deletes the watched fixture without a signal
    {
        QObject owner;
        Fixture *copy = new Fixture(&owner);
        copy->setID(id);
        copy->setFixtureDefinition(def, mode);
        QVERIFY(m_doc->replaceFixtures(QList<Fixture *>() << copy));
    }
    scene.rebuild();
    QCOMPARE(scene.fixtures().size(), 1);

    QVERIFY(m_doc->deleteFixture(id));
    QCOMPARE(geometry.m_engine->fixtureCount(), 0);     // Doc::fixtureRemoved
    QCOMPARE(scene.fixtures().size(), 0);
}

void VCLiveMusic_Test::playlistFromEmptyWidget()
{
    // a widget added before any fixture: no preset, Design mode
    QWidget parent;
    VCLiveMusic live(&parent, m_doc);
    QCOMPARE(m_doc->mode(), Doc::Design);
    QCOMPARE(live.presets().size(), 0);
    QToolButton *button = live.findChild<QToolButton *>("playlistButton");
    QVERIFY(button != NULL);
    QVERIFY(button->isVisibleTo(&live));
    QVERIFY(button->isEnabledTo(&live));
    QCOMPARE(VCLiveMusic::showWidget(), &live);
    QCOMPARE(live.showIssue(), VCLiveMusic::NoFixtures);
    live.startShow();
    QCOMPARE(m_doc->mode(), Doc::Design);

    Fixture *fixture = new Fixture(m_doc);
    fixture->setChannels(4);
    QVERIFY(m_doc->addFixture(fixture));
    const quint32 id = fixture->id();
    button->click();
    QCOMPARE(live.presets().size(), 1);
    QCOMPARE(live.conceptMode(), true);
    QCOMPARE(live.showIssue(), VCLiveMusic::NotStarted);

    QPushButton *start = parent.findChild<QPushButton *>("startShow");
    QVERIFY(start != NULL);
    QVERIFY(start->isVisibleTo(start->window()));
    start->click();
    QCOMPARE(m_doc->mode(), Doc::Operate);
    QCOMPARE(live.liveEnabled(), true);
    QCOMPARE(live.showIssue(), VCLiveMusic::ShowReady);
    QVERIFY(start->isVisibleTo(start->window()) == false);

    m_doc->setMode(Doc::Design);
    QVERIFY(m_doc->deleteFixture(id));
    QCOMPARE(live.showIssue(), VCLiveMusic::NoFixtures);
}

static QByteArray makeWav(double seconds)
{
    const int rate = 44100, channels = 2;
    const int frames = int(seconds * rate);
    QByteArray pcm(frames * channels * 2, '\0');
    qint16 *p = reinterpret_cast<qint16 *>(pcm.data());
    for (int i = 0; i < frames; i++)
    {
        const qint16 v = qint16(3000.0 * std::sin(2.0 * 3.14159265 * 220.0 * i / rate));
        p[2 * i] = v;
        p[2 * i + 1] = v;
    }
    QByteArray h;
    auto u32 = [&h](quint32 v) { char b[4]; qToLittleEndian(v, b); h.append(b, 4); };
    auto u16 = [&h](quint16 v) { char b[2]; qToLittleEndian(v, b); h.append(b, 2); };
    h.append("RIFF"); u32(quint32(36 + pcm.size())); h.append("WAVE");
    h.append("fmt "); u32(16); u16(1); u16(channels); u32(rate); u32(rate * channels * 2);
    u16(channels * 2); u16(16);
    h.append("data"); u32(quint32(pcm.size()));
    return h + pcm;
}

static bool writeZip(const QString &path, const QList<QPair<QString, QByteArray> > &files)
{
    QFile f(path);
    if (f.open(QIODevice::WriteOnly) == false)
        return false;
    QByteArray out, cd;
    auto le16 = [](QByteArray &b, quint16 v) { char c[2]; qToLittleEndian(v, c); b.append(c, 2); };
    auto le32 = [](QByteArray &b, quint32 v) { char c[4]; qToLittleEndian(v, c); b.append(c, 4); };
    for (const QPair<QString, QByteArray> &e : files)
    {
        const QByteArray name = e.first.toUtf8();
        const quint32 crc = MusicMode::crc32(e.second), off = quint32(out.size()), n = quint32(e.second.size());
        le32(out, 0x04034b50u); le16(out, 20); le16(out, 0x0800); le16(out, 0); le16(out, 0); le16(out, 0);
        le32(out, crc); le32(out, n); le32(out, n); le16(out, quint16(name.size())); le16(out, 0);
        out.append(name).append(e.second);
        le32(cd, 0x02014b50u); le16(cd, 20); le16(cd, 20); le16(cd, 0x0800); le16(cd, 0); le16(cd, 0);
        le16(cd, 0); le32(cd, crc); le32(cd, n); le32(cd, n); le16(cd, quint16(name.size()));
        le16(cd, 0); le16(cd, 0); le16(cd, 0); le16(cd, 0); le32(cd, 0); le32(cd, off);
        cd.append(name);
    }
    const quint32 cdOff = quint32(out.size());
    out.append(cd);
    le32(out, 0x06054b50u); le16(out, 0); le16(out, 0); le16(out, quint16(files.size()));
    le16(out, quint16(files.size())); le32(out, quint32(cd.size())); le32(out, cdOff); le16(out, 0);
    return f.write(out) == out.size();
}

void VCLiveMusic_Test::playlistPlayback()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QJsonObject manifest{ { "format", "stem-mixer-package" }, { "format_version", 1 },
                          { "title", "Unit - Sine" }, { "duration", 6.0 },
                          { "groups", QJsonArray() }, { "checksums", QJsonObject() },
                          { "lightshow", QJsonObject{ { "file", "lightshow.json" }, { "tier", 3 },
                                                      { "mix", QJsonObject{ { "file", "mix/mix.wav" },
                                                                            { "codec", "wav" } } } } } };
    QJsonObject lightshow{
        { "format", "stem-mixer-lightshow" }, { "format_version", 1 },
        { "track", QJsonObject{ { "id", "sha256:unit-sine" }, { "title", "Sine" }, { "artist", "Unit" },
                                { "durationSec", 6.0 }, { "bpm", 120.0 } } },
        { "analysis", QJsonObject{ { "tier", 3 },
                                   { "beatGrid", QJsonObject{ { "bpm", 120.0 }, { "firstBeatSec", 0.0 } } },
                                   { "sections", QJsonArray{ QJsonObject{ { "startSec", 0.0 }, { "endSec", 6.0 },
                                                                          { "type", "GROOVE" } } } } } } };
    QList<QPair<QString, QByteArray> > files;
    files << qMakePair(QString("manifest.json"), QJsonDocument(manifest).toJson())
          << qMakePair(QString("lightshow.json"), QJsonDocument(lightshow).toJson())
          << qMakePair(QString("mix/mix.wav"), makeWav(6.0));
    const QString pkgPath = tmp.filePath("Unit - Sine.smpkg");
    QVERIFY(writeZip(pkgPath, files));

    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    player->setPaths(QStringList() << pkgPath);
    QCOMPARE(player->count(), 1);
    QVERIFY2(player->item(0).valid, qPrintable(player->item(0).error));
    QVERIFY(player->item(0).hasMix());
    MusicDataServer *hub = MusicDataServer::instance();
    QVERIFY(hub->registry().hasAnalysis("sha256:unit-sine"));
    QVERIFY(hub->registry().analysis("sha256:unit-sine").tier >= MusicMode::T3);

    // workspace round trip through the Live Music widget
    {
        QWidget parent;
        VCLiveMusic live(&parent, m_doc);
        QByteArray data;
        QXmlStreamWriter writer(&data);
        QVERIFY(live.saveXML(&writer));
        QVERIFY(data.contains("<Playlist"));
        QVERIFY(data.contains("Unit - Sine.smpkg"));
        player->clear();
        QCOMPARE(player->count(), 0);
        QBuffer buffer(&data);
        QVERIFY(buffer.open(QIODevice::ReadOnly));
        QXmlStreamReader reader(&buffer);
        QVERIFY(reader.readNextStartElement());
        QWidget parent2;
        VCLiveMusic loaded(&parent2, m_doc);
        QVERIFY(loaded.loadXML(reader));
        QCOMPARE(player->count(), 1);
        QCOMPARE(QFileInfo(player->paths().first()).fileName(), QString("Unit - Sine.smpkg"));
    }

    // the playlist window lists the song with its analysis
    {
        QWidget host;
        MusicPlaylistDialog::showPlaylist(&host);
        QTreeWidget *list = host.findChild<QTreeWidget *>();
        QVERIFY(list != NULL);
        QCOMPARE(list->topLevelItemCount(), 1);
        QCOMPARE(list->topLevelItem(0)->text(1), QString("Sine"));
        QCOMPARE(list->topLevelItem(0)->text(2), QString("Unit"));
        QCOMPARE(list->topLevelItem(0)->text(3), QString("120.0"));
        QVERIFY(list->topLevelItem(0)->text(6).startsWith("Light show T3"));
    }

    // real playback (needs the multimedia backend and an audio device)
    // string based: staticMetaObject of the UI library is not exported on Windows
    QSignalSpy errors(player, SIGNAL(errorOccurred(QString)));
    QString error;
    player->setVolume(0.0);
    player->play(0);
    const bool advanced = QTest::qWaitFor([&]() { return player->position() > 1.0 || errors.isEmpty() == false; },
                                          8000);
    if (errors.isEmpty() == false)
        error = errors.first().first().toString();
    if (error.isEmpty() == false || advanced == false)
    {
        player->stop();
        QSKIP(qPrintable(QString("no audio playback here: %1").arg(error.isEmpty() ? "timeout" : error)));
    }
    QCOMPARE(player->state(), MusicPlaylistPlayer::Playing);
    QCOMPARE(player->currentIndex(), 0);
    const MusicMode::SourceInfo *src = hub->registry().source(MusicPlaylistPlayer::sourceId());
    QVERIFY(src != NULL);
    QCOMPARE(src->priority, 120);
    const MusicMode::DeckState *ds = hub->registry().deckState(MusicMode::DeckRef(MusicPlaylistPlayer::sourceId(), 1));
    QVERIFY(ds != NULL);
    QVERIFY(ds->playing);
    QCOMPARE(ds->trackId, QString("sha256:unit-sine"));
    // the deck clock follows the audio clock
    QVERIFY(qAbs(ds->positionAt(hub->nowMs()) - player->position()) < 0.15);

    player->pause();
    QCOMPARE(player->state(), MusicPlaylistPlayer::Paused);
    const double paused = player->position();
    QTest::qWait(300);
    QVERIFY(qAbs(player->position() - paused) < 0.002);     // frozen, no jump
    player->play();
    QVERIFY(player->position() >= paused - 0.002);          // goes on from there
    QTest::qWait(300);
    QVERIFY(player->position() > paused + 0.1);
    QVERIFY(player->position() < paused + 0.6);
    player->pause();
    player->seek(4.0);
    player->play();
    QVERIFY(QTest::qWaitFor([&]() { return player->position() > 4.2; }, 3000));

    // end of the last song stops the playlist and removes the source
    QVERIFY(QTest::qWaitFor([&]() { return player->state() == MusicPlaylistPlayer::Stopped; }, 6000));
    QVERIFY(hub->registry().source(MusicPlaylistPlayer::sourceId()) == NULL);
    player->clear();
}

QTEST_MAIN(VCLiveMusic_Test)
