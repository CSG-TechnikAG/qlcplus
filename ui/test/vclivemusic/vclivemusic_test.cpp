/*
  Q Light Controller Plus - Test Unit
  vclivemusic_test.cpp

  Licensed under the Apache License, Version 2.0
*/

#include <QtTest>
#include <QBuffer>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalSpy>
#include <QTreeWidget>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QDropEvent>
#include <QRegularExpression>
#include <QToolButton>
#include <QSlider>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <QTemporaryDir>
#include <QTabWidget>
#include <QAbstractSpinBox>
#include <QCheckBox>
#include <QComboBox>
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
#include "vclivemusicproperties.h"
#include "channelsgroup.h"
#include "fixturegroup.h"
#include "genericdmxsource.h"
#include "genericfader.h"
#include "fadechannel.h"
#include "inputoutputmap.h"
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
#include "mmvisual.h"
#include "videoprovider.h"
#include "video.h"
#include "preview3d/fixturescene.h"
#include "musicplaylistplayer.h"
#include "musicplaylistdialog.h"
#include "musicplaylistview.h"
#include "musicshowlist.h"
#include "musicfocusdialog.h"
#include "preview3d/preview3d.h"
#include "preview3d/preview3dview.h"
#include "visuals/visualmanager.h"
#include "visuals/screenpanel.h"
#include "mastertimer.h"
#include "musicdataserver.h"
#include "mmzip.h"
#undef private
#undef protected
#include "../../../engine/test/common/resource_paths.h"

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

Fixture *VCLiveMusic_Test::addFixture(const QString &model, int type, int channels)
{
    QLCFixtureDef *def = m_doc->fixtureDefCache()->fixtureDef("Test", model);
    if (def == NULL)
    {
        def = new QLCFixtureDef();
        def->setManufacturer("Test");
        def->setModel(model);
        def->setType(QLCFixtureDef::FixtureType(type));
        QLCFixtureMode *mode = new QLCFixtureMode(def);
        mode->setName("Mode");
        const QLCChannel::Preset presets[] = { QLCChannel::IntensityRed, QLCChannel::IntensityGreen,
                                               QLCChannel::IntensityBlue, QLCChannel::IntensityWhite };
        for (int i = 0; i < channels; i++)
        {
            QLCChannel *ch = new QLCChannel();
            ch->setName(QString("Channel %1").arg(i));
            ch->setGroup(QLCChannel::Intensity);
            ch->setPreset(type == QLCFixtureDef::Dimmer ? QLCChannel::IntensityDimmer : presets[i % 4]);
            def->addChannel(ch);
            mode->insertChannel(ch, i);
        }
        def->addMode(mode);
        m_doc->fixtureDefCache()->addFixtureDef(def);
    }
    Fixture *fixture = new Fixture(m_doc);
    fixture->setFixtureDefinition(def, def->modes().first());
    fixture->setAddress(quint32(m_doc->fixtures().size() * 20));
    m_doc->addFixture(fixture);
    return fixture;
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
        QCOMPARE(preset.m_concept.riserFlashLimit, true);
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
    preset.m_concept.headSpeed = 45.0;
    preset.m_concept.riserFlashLimit = false;
    preset.m_concept.roles.insert(5, MusicMode::RoleWarm);
    preset.m_concept.classes.insert(5, MusicMode::ClassTungsten);
    QByteArray plain;
    QXmlStreamWriter plainWriter(&plain);
    QVERIFY(preset.saveXML(&plainWriter));
    QVERIFY(plain.contains("<Visuals") == false);       // nothing changed, nothing to store
    preset.m_concept.visuals.master = 0.6;
    preset.m_concept.visuals.safeMode = true;
    preset.m_concept.visuals.followBlackout = false;
    preset.m_concept.visuals.preview = true;
    preset.m_concept.visuals.families &= ~MusicMode::sceneBit(MusicMode::SceneGlitch);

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
    QCOMPARE(cs.headSpeed, 45.0);
    QCOMPARE(cs.riserFlashLimit, false);
    QCOMPARE(cs.localAudio, false);
    QCOMPARE(cs.energyBias, -1);
    QCOMPARE(cs.paletteLock, QString("GOLDEN_HOUR"));
    QCOMPARE(cs.customDj, true);
    QCOMPARE(cs.djX, 2.5);
    QCOMPARE(cs.djY, 1.25);
    QCOMPARE(cs.audienceSign, -1.0);
    QCOMPARE(cs.roles.value(5, -99), int(MusicMode::RoleWarm));
    QCOMPARE(cs.classes.value(5, -99), int(MusicMode::ClassTungsten));
    QVERIFY(cs.visuals == preset.m_concept.visuals);
    QCOMPARE(cs.visuals.families, 0xffffffffu & ~MusicMode::sceneBit(MusicMode::SceneGlitch));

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

    const quint32 id = addFixture("LED PAR", QLCFixtureDef::ColorChanger, 4)->id();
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

void VCLiveMusic_Test::playlistTransport()
{
    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    player->clear();
    QWidget parent;
    VCLiveMusic live(&parent, m_doc);
    live.addPreset(makePreset(1, "Show"));
    QCOMPARE(m_doc->mode(), Doc::Design);

    // no playlist: the buttons belong to SongRequest, off in Design mode
    QVERIFY(live.playlistControls() == false);
    QVERIFY(live.localAudioWanted());
    QVERIFY(live.m_stopButton->isVisibleTo(&live) == false);
    QVERIFY(live.m_playButton->isEnabledTo(&live) == false);

    // with songs they drive the playlist, also in Design mode
    MusicMode::SongPackage song;
    song.path = "/nowhere/song.smpkg";
    song.durationSec = 100.0;
    player->m_items << song << song;
    emit player->itemsChanged();
    QVERIFY(live.playlistControls());
    QVERIFY(live.localAudioWanted() == false);
    QVERIFY(live.m_stopButton->isVisibleTo(&live));
    QVERIFY(live.m_stopButton->isEnabledTo(&live) == false);
    QVERIFY(live.m_playButton->isEnabledTo(&live));
    QVERIFY(live.m_volumeSlider->isEnabledTo(&live));
    live.m_volumeSlider->setValue(40);
    QCOMPARE(player->volume(), 0.4);

    // a player that is running keeps the buttons while the playlist is stopped
    live.m_playback.playing = true;
    QVERIFY(live.playlistControls() == false);
    live.m_playback.playing = false;

    // running playlist: play turns into pause, stop and seek become available
    player->m_decks[0].index = 0;
    player->m_decks[0].heldPos = 1000;
    player->m_cur = 0;
    player->m_state = MusicPlaylistPlayer::Playing;
    emit player->stateChanged();
    QVERIFY(live.m_stopButton->isEnabledTo(&live));
    QVERIFY(live.m_nextButton->isEnabledTo(&live));
    QCOMPARE(live.m_playButton->toolTip(), VCLiveMusic::tr("Pause"));
    live.m_progressBar->resize(200, 8);
    QTest::mousePress(live.m_progressBar, Qt::LeftButton, Qt::NoModifier, QPoint(100, 4));
    QVERIFY(live.m_seekFraction > 0.45 && live.m_seekFraction < 0.55);
    QTest::mouseRelease(live.m_progressBar, Qt::LeftButton, Qt::NoModifier, QPoint(100, 4));
    QCOMPARE(live.m_seekFraction, -1.0);
    QCOMPARE(player->m_decks[0].heldPos, qint64(-1));   // the player was moved

    live.m_stopButton->click();
    QCOMPARE(player->state(), MusicPlaylistPlayer::Stopped);
    QVERIFY(live.m_stopButton->isEnabledTo(&live) == false);
    player->clear();
    player->setVolume(1.0);
}

void VCLiveMusic_Test::fixtureSync()
{
    const quint32 par = addFixture("LED PAR", QLCFixtureDef::ColorChanger, 4)->id();
    const quint32 bar = addFixture("LED Bar", QLCFixtureDef::LEDBarPixels, 4)->id();
    const quint32 dimmer = addFixture("Dimmer Box", QLCFixtureDef::Dimmer, 6)->id();

    QWidget parent;
    VCLiveMusic live(&parent, m_doc);
    QCOMPARE(live.presets().size(), 1);
    VCLiveMusicPreset *preset = live.currentPreset();
    QVERIFY(preset->fixtureConfig(par) != NULL);
    QVERIFY(preset->fixtureConfig(bar) != NULL);
    QVERIFY(preset->fixtureConfig(dimmer) == NULL);     // never on its own

    // new fixtures join, dimmers do not
    const quint32 par2 = addFixture("LED PAR", QLCFixtureDef::ColorChanger, 4)->id();
    const quint32 dimmer2 = addFixture("Dimmer Box", QLCFixtureDef::Dimmer, 6)->id();
    QVERIFY(preset->fixtureConfig(par2) != NULL);
    QVERIFY(preset->fixtureConfig(dimmer2) == NULL);

    // removed fixtures leave the preset and the rig
    live.renderConcept(false);
    QCOMPARE(live.conceptEngine()->rig().count(), 3);
    preset->m_concept.roles.insert(par2, MusicMode::RoleWarm);
    QVERIFY(m_doc->deleteFixture(par2));
    QVERIFY(preset->fixtureConfig(par2) == NULL);
    QVERIFY(preset->m_concept.roles.contains(par2) == false);
    live.renderConcept(false);
    QCOMPARE(live.conceptEngine()->rig().count(), 2);

    // a fixture unticked by the user stays out, also after save and load
    {
        VCLiveMusicPreset edited(*preset);
        edited.m_fixtures.removeAt(edited.m_fixtures.at(0).fixtureId == bar ? 0 : 1);
        edited.m_models.remove(bar);
        edited.m_excluded.insert(bar, VCLiveMusicPreset::fixtureSignature(m_doc->fixture(bar)));
        QCOMPARE(edited.syncFixtures(m_doc), false);
        QByteArray data;
        QXmlStreamWriter writer(&data);
        QVERIFY(edited.saveXML(&writer));
        QXmlStreamReader reader(data);
        QVERIFY(reader.readNextStartElement());
        VCLiveMusicPreset loaded;
        QVERIFY(loaded.loadXML(reader));
        loaded.syncFixtures(m_doc);
        QVERIFY(loaded.fixtureConfig(bar) == NULL);
        QVERIFY(loaded.fixtureConfig(par) != NULL);
    }

    // a preset of an older version: what it left out stays out
    VCLiveMusicPreset old(1);
    LiveMusic::FixtureConfig config;
    config.fixtureId = par;
    config.allChannels = false;
    config.allowedChannels << 0 << 1;
    old.m_fixtures << config;
    old.syncFixtures(m_doc);
    QCOMPARE(old.m_fixtures.size(), 1);
    QCOMPARE(old.fixtureConfig(par)->allowedChannels.size(), 2);

    // patched to another model: the old channel list is void
    QLCFixtureDef *other = m_doc->fixtureDefCache()->fixtureDef("Test", "LED Bar");
    m_doc->fixture(par)->setFixtureDefinition(other, other->modes().first());
    QVERIFY(old.syncFixtures(m_doc));
    QCOMPARE(old.fixtureConfig(par)->allChannels, true);

    // a dimmer patched to a real light joins the show
    m_doc->fixture(dimmer)->setFixtureDefinition(other, other->modes().first());
    QVERIFY(preset->fixtureConfig(dimmer) != NULL);
    QVERIFY(preset->fixtureConfig(dimmer2) == NULL);
}

void VCLiveMusic_Test::widgetBeforeFixtures()
{
    // a new workspace: first the widget, then the lights
    QWidget parent;
    VCLiveMusic live(&parent, m_doc);
    QVERIFY(live.presets().isEmpty());
    const quint32 par = addFixture("LED PAR", QLCFixtureDef::ColorChanger, 4)->id();
    QCOMPARE(live.presets().size(), 1);
    QVERIFY(live.conceptMode());
    QVERIFY(live.currentPreset()->fixtureConfig(par) != NULL);
    live.slotTick();
    QCOMPARE(live.conceptEngine()->rig().count(), 1);

    // remapping replaces every fixture without a signal
    Fixture *other = new Fixture(NULL);
    other->setID(par + 7);
    other->setName("other");
    QLCFixtureDef *def = m_doc->fixture(par)->fixtureDef();
    other->setFixtureDefinition(def, def->modes().first());
    m_doc->replaceFixtures(QList<Fixture *>() << other);
    delete other;
    live.slotTick();
    QVERIFY(live.currentPreset()->fixtureConfig(par) == NULL);
    QVERIFY(live.currentPreset()->fixtureConfig(par + 7) != NULL);
    QCOMPARE(live.conceptEngine()->rig().count(), 1);
    QCOMPARE(live.conceptEngine()->rig().fixtures().first().fixture, m_doc->fixture(par + 7));

    // no lights, no show
    QVERIFY(m_doc->deleteFixture(par + 7));
    live.slotTick();
    QCOMPARE(live.conceptEngine()->rig().count(), 0);
}

void VCLiveMusic_Test::headSpeedSlider()
{
    addFixture("LED PAR", QLCFixtureDef::ColorChanger, 4);
    QWidget parent;
    VCLiveMusic live(&parent, m_doc);
    live.resize(QSize(420, 300));
    QSlider *slider = live.findChild<QSlider *>("headSpeedSlider");
    QToolButton *test = live.findChild<QToolButton *>("headTestButton");
    QWidget *bar = live.findChild<QWidget *>("headBar");
    QVERIFY(slider != NULL && test != NULL && bar != NULL);

    // lamps only: nothing to move
    QVERIFY(live.currentPreset() != NULL);
    live.applyCurrentPreset();
    const bool before = bar->isVisibleTo(&live);

    // a moving head comes into the project
    QLCFixtureDef *def = new QLCFixtureDef();
    def->setManufacturer("Test");
    def->setModel("Head");
    def->setType(QLCFixtureDef::MovingHead);
    QLCFixtureMode *mode = new QLCFixtureMode(def);
    mode->setName("3ch");
    int n = 0;
    for (QLCChannel::Preset p : { QLCChannel::PositionPan, QLCChannel::PositionTilt, QLCChannel::IntensityMasterDimmer })
    {
        QLCChannel *ch = new QLCChannel();
        ch->setName(QString("c%1").arg(n));
        ch->setPreset(p);
        def->addChannel(ch);
        mode->insertChannel(ch, quint32(n++));
    }
    def->addMode(mode);
    Fixture *head = new Fixture(m_doc);
    head->setName("Head");
    head->setFixtureDefinition(def, mode);
    head->setUniverse(0);
    head->setAddress(400);
    QVERIFY(m_doc->addFixture(head));
    QTRY_VERIFY(bar->isVisibleTo(&live));
    QVERIFY(before == false);

    // the slider belongs to the preset and reaches the running show at once
    m_doc->resetModified();
    slider->setValue(45);
    QCOMPARE(live.currentPreset()->m_concept.headSpeed, 45.0);
    QVERIFY(m_doc->isModified());
    QCOMPARE(live.m_concept->settings().headSpeed, 45.0);
    live.applyCurrentPreset();
    QCOMPARE(slider->value(), 45);
    QCOMPARE(live.m_concept->settings().headSpeed, 45.0);

    live.enableWidgetUI(true);
    test->click();
    QVERIFY(live.m_concept->director().headTest());
    // with the show switched off only the head gets values
    QVERIFY(live.liveEnabled() == false);
    live.renderConcept(true);
    QVERIFY(live.m_lastFrameKeys.isEmpty() == false);
    for (const QPair<quint32, quint32> &key : live.m_lastFrameKeys)
        QCOMPARE(key.first, head->id());
    // leaving the operate mode ends the test
    live.enableWidgetUI(false);
    QVERIFY(live.m_concept->director().headTest() == false);
    QVERIFY(test->isChecked() == false);
}

void VCLiveMusic_Test::liveSliders()
{
    addFixture("LED PAR", QLCFixtureDef::ColorChanger, 4);
    QWidget parent;
    VCLiveMusic live(&parent, m_doc);
    live.resize(QSize(420, 300));
    live.applyCurrentPreset();
    live.enableWidgetUI(true);
    parent.setAttribute(Qt::WA_DontShowOnScreen);
    parent.resize(600, 500);
    parent.show();
    live.show();
    QWidget *bank = live.findChild<QWidget *>("controlBank");
    QVERIFY(bank != NULL && bank->isVisibleTo(&live));
    const MusicMode::ShowDirector &d = live.m_concept->director();
    QHash<int, QSlider *> sliders;
    QHash<int, QToolButton *> autos;
    for (int c = 0; c < MusicMode::CtlCount; c++)
    {
        const QString name = MusicMode::liveControlName(c);
        sliders[c] = bank->findChild<QSlider *>(name);
        autos[c] = bank->findChild<QToolButton *>(name + "Auto");
        QVERIFY2(sliders[c] != NULL && autos[c] != NULL, qPrintable(name));
        QVERIFY(autos[c]->isChecked());
    }

    const QString pictures = qEnvironmentVariable("LIVEMUSIC_PICTURES");
    if (pictures.isEmpty() == false)
    {
        Theme::instance()->apply(Theme::Dark, QColor("#2D8CFF"), false, false);
        sliders[MusicMode::CtlPulse]->setValue(80);
        for (int width : { 420, 300 })
        {
            live.resize(QSize(width, 200));
            live.fitControlBank(true, true);
            QCoreApplication::processEvents();
            live.grab().save(QString("%1/widget_%2.png").arg(pictures).arg(width));
        }
        live.resize(QSize(420, 300));
        live.m_concept->control("controls_auto", true);
        Theme::instance()->apply(Theme::Classic, QColor("#2D8CFF"), false, false);
        live.updateControlBank();
    }

    // on its own a slider follows the software and changes nothing in the project
    m_doc->resetModified();
    for (int i = 0; i < 40; i++)
        live.updateControlBank();
    for (int c = 0; c < MusicMode::CtlCount; c++)
    {
        const double shown = sliders[c]->value() / (c == MusicMode::CtlFlashLimit ? 1.0 : 100.0);
        QVERIFY2(qAbs(shown - d.control(c)) <= (c == MusicMode::CtlFlashLimit ? 0.5 : 0.011),
                 qPrintable(MusicMode::liveControlName(c)));
    }
    QVERIFY(m_doc->isModified() == false);

    // moved by hand: it stays, belongs to the preset and survives saving
    sliders[MusicMode::CtlDarkness]->setValue(82);
    QVERIFY(d.controlManual(MusicMode::CtlDarkness));
    QCOMPARE(d.control(MusicMode::CtlDarkness), 0.82);
    QCOMPARE(live.currentPreset()->m_concept.controls[MusicMode::CtlDarkness], 0.82);
    QVERIFY(autos[MusicMode::CtlDarkness]->isChecked() == false);
    QVERIFY(m_doc->isModified());
    sliders[MusicMode::CtlFlashLimit]->setValue(1);
    QCOMPARE(d.control(MusicMode::CtlFlashLimit), 1.0);
    live.applyCurrentPreset();
    QCOMPARE(d.control(MusicMode::CtlDarkness), 0.82);
    live.m_concept->reset();    // another song or the playlist from its start
    live.updateControlBank();
    QCOMPARE(d.control(MusicMode::CtlDarkness), 0.82);
    QCOMPARE(sliders[MusicMode::CtlDarkness]->value(), 82);

    QBuffer buffer;
    buffer.open(QIODevice::ReadWrite);
    QXmlStreamWriter writer(&buffer);
    live.currentPreset()->saveXML(&writer);
    buffer.seek(0);
    QXmlStreamReader reader(&buffer);
    reader.readNextStartElement();
    VCLiveMusicPreset copy;
    QVERIFY(copy.loadXML(reader));
    QCOMPARE(copy.m_concept.controls[MusicMode::CtlDarkness], 0.82);
    QCOMPARE(copy.m_concept.controls[MusicMode::CtlFlashLimit], 1.0);
    QCOMPARE(copy.m_concept.controls[MusicMode::CtlPulse], -1.0);

    // set through the API: the slider shows it
    live.m_concept->control("pulse", 0.25);
    live.updateControlBank();
    QCOMPARE(sliders[MusicMode::CtlPulse]->value(), 25);
    QCOMPARE(live.currentPreset()->m_concept.controls[MusicMode::CtlPulse], 0.25);

    // back to the software: one of them, then all
    autos[MusicMode::CtlDarkness]->click();
    QVERIFY(d.controlManual(MusicMode::CtlDarkness) == false);
    QVERIFY(d.controlManual(MusicMode::CtlPulse));
    // pressing AUTO again takes over the value it shows
    autos[MusicMode::CtlDarkness]->click();
    QVERIFY(d.controlManual(MusicMode::CtlDarkness));
    live.findChild<QToolButton *>("allAutoButton")->click();
    for (int c = 0; c < MusicMode::CtlCount; c++)
    {
        QVERIFY(d.controlManual(c) == false);
        QVERIFY(autos[c]->isChecked());
        QCOMPARE(live.currentPreset()->m_concept.controls[c], -1.0);
    }

    // too small for the sliders: hidden, and the button makes room
    live.resize(QSize(420, 150));
    QVERIFY(bank->isVisibleTo(&live) == false);
    live.findChild<QToolButton *>("showControlsButton")->click();
    QVERIFY(bank->isVisibleTo(&live));
    QVERIFY(live.height() > 150);

    // narrow: the sliders below each other, no text cut off
    live.resize(QSize(290, 500));
    QCoreApplication::processEvents();
    QVERIFY(bank->isVisibleTo(&live));
    QCOMPARE(sliders[0]->x(), sliders[MusicMode::CtlCount - 1]->x());
    for (const QToolButton *b : live.m_operatorBar->findChildren<QToolButton *>())
        QVERIFY2(b->width() >= b->minimumSizeHint().width() && live.m_operatorBar->rect().contains(b->geometry()), qPrintable(b->text()));

    // hidden on request
    live.findChild<QToolButton *>("showControlsButton")->click();
    QVERIFY(bank->isVisibleTo(&live) == false);
    QVERIFY(live.currentPreset()->m_concept.showControls == false);
}

void VCLiveMusic_Test::propertiesLayout()
{
    for (int i = 0; i < 6; i++)
        addFixture("LED PAR", QLCFixtureDef::ColorChanger, 6);
    VisualManager visuals(m_doc);
    visuals.scene()->add(ScreenSurface());
    QWidget parent;
    VCLiveMusic live(&parent, m_doc);
    live.applyCurrentPreset();
    const QString pictures = qEnvironmentVariable("LIVEMUSIC_PICTURES");

    for (int engine : { LiveMusicConceptSettings::EngineConcept, LiveMusicConceptSettings::EngineClassic })
    {
        live.currentPreset()->m_concept.engine = engine;
        VCLiveMusicProperties dialog(&live, m_doc);
        dialog.setAttribute(Qt::WA_DontShowOnScreen);
        dialog.show();
        QTabWidget *tabs = dialog.findChild<QTabWidget *>();
        QVERIFY(tabs != NULL);
        QStringList clipped;
        for (int t = 0; t < tabs->count(); t++)
        {
            tabs->setCurrentIndex(t);
            QCoreApplication::processEvents();
            if (pictures.isEmpty() == false)
                dialog.grab().save(QString("%1/%2_%3.png").arg(pictures).arg(engine).arg(t));
            for (QWidget *w : tabs->currentWidget()->findChildren<QWidget *>())
            {
                if (w->isVisible() == false)
                    continue;
                const QLabel *label = qobject_cast<QLabel *>(w);
                const bool checked = label != NULL || qobject_cast<QAbstractButton *>(w) != NULL
                        || qobject_cast<QComboBox *>(w) != NULL || qobject_cast<QAbstractSpinBox *>(w) != NULL;
                int need = w->minimumSizeHint().height();
                if (label != NULL && label->wordWrap())
                    need = label->heightForWidth(w->width());
                if (checked && (w->height() < need || w->width() < w->minimumSizeHint().width()))
                    clipped << QString("%1/%2: %3 %4x%5").arg(tabs->tabText(t), w->metaObject()->className(),
                                    w->property("text").toString()).arg(w->width()).arg(w->height());
            }
        }
        QVERIFY2(clipped.isEmpty(), qPrintable(clipped.join("\n")));
        // it must fit on a small laptop
        QVERIFY2(dialog.minimumSizeHint().height() <= 620 && dialog.height() <= 680 && dialog.width() <= 980,
                 qPrintable(QString("%1x%2, at least %3").arg(dialog.width()).arg(dialog.height())
                            .arg(dialog.minimumSizeHint().height())));
    }
}

void VCLiveMusic_Test::lockedChannels()
{
    // lamp 1 whole, lamp 2 without blue, lamp 3 locked: also while the show runs
    Fixture *lamps[3];
    for (Fixture *&lamp : lamps)
        lamp = addFixture("LED PAR", QLCFixtureDef::ColorChanger, 4);
    for (int engine : { LiveMusicConceptSettings::EngineConcept, LiveMusicConceptSettings::EngineClassic })
    {
        QWidget parent;
        VCLiveMusic live(&parent, m_doc);
        VCLiveMusicPreset *preset = live.currentPreset();
        QVERIFY(preset != NULL);
        preset->m_concept.engine = engine;
        live.m_playback.playing = true;
        live.applyCurrentPreset();
        const QList<Universe *> universes = m_doc->inputOutputMap()->universes();
        auto frame = [&]()
        {
            if (engine == LiveMusicConceptSettings::EngineConcept)
                live.renderConcept(true);
            else
            {
                const QMap<QPair<quint32, quint32>, uchar> f = live.m_engine->render(1.0, NULL);
                for (const QPair<quint32, quint32> &key : live.m_lastFrameKeys)
                    if (f.contains(key) == false)
                        live.m_source->unset(key.first, key.second);
                for (auto it = f.constBegin(); it != f.constEnd(); ++it)
                    live.m_source->set(it.key().first, it.key().second, it.value());
                live.m_source->setOutputEnabled(true);
                live.m_lastFrameKeys = f.keys();
            }
            live.m_source->writeDMX(NULL, universes);
            QSet<QPair<quint32, quint32> > held;
            for (const QSharedPointer<GenericFader> &fader : live.m_source->m_fadersMap)
                for (const FadeChannel &fc : fader->channels())
                    held.insert(qMakePair(fc.fixture(), fc.channel()));
            return held;
        };
        live.m_liveEnabled = true;
        QSet<QPair<quint32, quint32> > held = frame();
        for (const Fixture *lamp : lamps)
            QVERIFY(held.contains(qMakePair(lamp->id(), 2u)));

        LiveMusic::FixtureConfig *config = preset->fixtureConfig(lamps[1]->id());
        config->allChannels = false;
        config->allowedChannels = QSet<quint32>{ 0, 1, 3 };
        for (int i = preset->m_fixtures.size() - 1; i >= 0; i--)
            if (preset->m_fixtures.at(i).fixtureId == lamps[2]->id())
                preset->m_fixtures.removeAt(i);
        preset->m_excluded.insert(lamps[2]->id(), VCLiveMusicPreset::fixtureSignature(lamps[2]));
        live.applyCurrentPreset();
        held = frame();
        QVERIFY(held.contains(qMakePair(lamps[0]->id(), 2u)));
        QVERIFY(held.contains(qMakePair(lamps[1]->id(), 0u)));
        QVERIFY(held.contains(qMakePair(lamps[1]->id(), 2u)) == false);
        for (quint32 ch = 0; ch < 4; ch++)
            QVERIFY(held.contains(qMakePair(lamps[2]->id(), ch)) == false);
    }
}

void VCLiveMusic_Test::lockedChannelsInDialog()
{
    Fixture *lamps[3];
    for (int i = 0; i < 3; i++)
    {
        lamps[i] = addFixture("LED PAR", QLCFixtureDef::ColorChanger, 4);
        lamps[i]->setName(QString("PAR %1").arg(i + 1));
    }
    // a head whose position and shutter are controlled by hand
    QLCFixtureDef *def = new QLCFixtureDef();
    def->setManufacturer("Test");
    def->setModel("Spot");
    def->setType(QLCFixtureDef::MovingHead);
    QLCFixtureMode *mode = new QLCFixtureMode(def);
    mode->setName("Mode");
    const QPair<QString, QLCChannel::Preset> list[] = {
        { "Pan", QLCChannel::PositionPan }, { "Tilt", QLCChannel::PositionTilt },
        { "Dimmer", QLCChannel::IntensityDimmer }, { "Strobe", QLCChannel::ShutterStrobeSlowFast },
        { "Colour wheel", QLCChannel::ColorWheel }, { "Gobo wheel", QLCChannel::GoboWheel },
        { "Zoom", QLCChannel::BeamZoomSmallBig } };
    for (const QPair<QString, QLCChannel::Preset> &entry : list)
    {
        QLCChannel *ch = new QLCChannel();
        ch->setName(entry.first);
        ch->setPreset(entry.second);
        def->addChannel(ch);
        mode->insertChannel(ch, quint32(mode->channels().size()));
    }
    def->addMode(mode);
    m_doc->fixtureDefCache()->addFixtureDef(def);
    Fixture *spot = new Fixture(m_doc);
    spot->setName("Spot");
    spot->setFixtureDefinition(def, mode);
    spot->setAddress(200);
    QVERIFY(m_doc->addFixture(spot));
    ChannelsGroup *channels = new ChannelsGroup(m_doc);
    channels->setName("My blues");
    channels->addChannel(lamps[0]->id(), 2);
    channels->addChannel(lamps[1]->id(), 2);
    QVERIFY(m_doc->addChannelsGroup(channels));
    FixtureGroup *fixtures = new FixtureGroup(m_doc);
    fixtures->setName("Truss");
    fixtures->setSize(QSize(4, 4));
    fixtures->assignFixture(lamps[2]->id());
    QVERIFY(m_doc->addFixtureGroup(fixtures));

    QWidget parent;
    VCLiveMusic live(&parent, m_doc);
    live.applyCurrentPreset();
    VCLiveMusicProperties dialog(&live, m_doc);
    auto line = [&dialog](const QString &text)
    {
        const QList<QTreeWidgetItem *> found = dialog.m_groupTree->findItems(text, Qt::MatchExactly | Qt::MatchRecursive);
        return found.isEmpty() ? NULL : found.first();
    };
    // functions show up once for the whole stage; locking one leaves the rest of the head alone
    for (const char *name : { "Brightness", "Pan / tilt", "Shutter / strobe", "Gobo", "Zoom / focus" })
        QVERIFY2(line(name) != NULL, name);
    line("Pan / tilt")->setCheckState(0, Qt::Unchecked);
    QCOMPARE(dialog.currentPreset()->fixtureConfig(spot->id())->allowedChannels, (QSet<quint32>{ 2, 3, 4, 5, 6 }));
    line("Pan / tilt")->setCheckState(0, Qt::Checked);
    QCOMPARE(dialog.currentPreset()->fixtureConfig(spot->id())->allChannels, true);
    line("Pan / tilt")->setCheckState(0, Qt::Unchecked);
    QVERIFY(line("My blues") != NULL && line("Truss") != NULL && line("Colour") != NULL);
    for (const char *name : { "My blues", "Truss", "Colour" })
        QCOMPARE(line(name)->checkState(0), Qt::Checked);

    // a channel group
    line("My blues")->setCheckState(0, Qt::Unchecked);
    const VCLiveMusicPreset *preset = dialog.currentPreset();
    QCOMPARE(preset->fixtureConfig(lamps[0]->id())->allChannels, false);
    QCOMPARE(preset->fixtureConfig(lamps[0]->id())->allowedChannels, (QSet<quint32>{ 0, 1, 3 }));
    QCOMPARE(preset->fixtureConfig(lamps[2]->id())->allChannels, true);
    QCOMPARE(line("Colour")->checkState(0), Qt::PartiallyChecked);

    // a fixture group: the lamp stays out, also after a sync with the project
    line("Truss")->setCheckState(0, Qt::Unchecked);
    QVERIFY(preset->fixtureConfig(lamps[2]->id()) == NULL);
    QVERIFY(preset->m_excluded.contains(lamps[2]->id()));

    // a function of the whole stage and back: the locked lamp is not brought back
    line("Colour")->setCheckState(0, Qt::Unchecked);
    QCOMPARE(preset->m_fixtures.size(), 1);
    line("Colour")->setCheckState(0, Qt::Checked);
    QCOMPARE(preset->m_fixtures.size(), 3);
    QVERIFY(preset->fixtureConfig(lamps[2]->id()) == NULL);
    QCOMPARE(preset->fixtureConfig(lamps[1]->id())->allowedChannels, (QSet<quint32>{ 0, 1, 3 }));

    // one single channel by hand
    dialog.channelItems(dialog.m_fixtureTree->topLevelItem(1)).first()->setCheckState(0, Qt::Unchecked);
    QCoreApplication::processEvents();
    QCOMPARE(preset->fixtureConfig(lamps[1]->id())->allowedChannels, (QSet<quint32>{ 1, 3 }));

    const QString pictures = qEnvironmentVariable("LIVEMUSIC_PICTURES");
    if (pictures.isEmpty() == false)
    {
        dialog.setAttribute(Qt::WA_DontShowOnScreen);
        dialog.fillFixtureTree();
        dialog.findChild<QTabWidget *>()->setCurrentIndex(2);
        dialog.show();
        QCoreApplication::processEvents();
        dialog.grab().save(pictures + "/locks.png");
    }

    dialog.accept();
    live.currentPreset()->syncFixtures(m_doc);
    QCOMPARE(live.currentPreset()->fixtureConfig(lamps[1]->id())->allowedChannels, (QSet<quint32>{ 1, 3 }));
    QVERIFY(live.currentPreset()->fixtureConfig(lamps[2]->id()) == NULL);
}

void VCLiveMusic_Test::strobeMigration()
{
    auto load = [](const QByteArray &strobe, const QByteArray &allow)
    {
        QXmlStreamReader reader("<Preset ID=\"1\" Name=\"A\"><Settings Energy=\"50\" AllowStrobe=\"" + allow
                                + "\"/><Concept Engine=\"Concept\"" + strobe + "/></Preset>");
        reader.readNextStartElement();
        VCLiveMusicPreset preset;
        preset.loadXML(reader);
        return preset;
    };
    // saved before the switch had a meaning for this engine: new default
    VCLiveMusicPreset preset = load("", "False");
    QCOMPARE(preset.m_settings.allowStrobe, true);
    // chosen by the user since then
    QCOMPARE(load(" Strobe=\"False\"", "False").m_settings.allowStrobe, false);
    QCOMPARE(load(" Strobe=\"True\"", "True").m_settings.allowStrobe, true);

    QWidget parent;
    VCLiveMusic live(&parent, m_doc);
    preset.m_settings.allowStrobe = false;
    live.addPreset(preset);
    QCOMPARE(live.conceptEngine()->settings().allowStrobe, false);

    QByteArray data;
    QXmlStreamWriter writer(&data);
    QVERIFY(preset.saveXML(&writer));
    QVERIFY(data.contains("Strobe=\"False\""));
}

/** A song that needs no file. */
static MusicMode::SongPackage makeSong(const QString &title, const QString &artist, const QString &id,
                                       const QString &version = "4.14", double seconds = 200.0)
{
    MusicMode::SongPackage p;
    p.valid = true;
    p.path = QString("/songs/%1/%2 - %3.smpkg").arg(version, artist, title);
    p.title = title;
    p.artist = artist;
    p.mixFile = "mix.flac";
    p.durationSec = seconds;
    p.hasLightshow = true;
    p.analyzerVersion = version;
    p.track.id = id;
    p.track.title = title;
    p.track.artist = artist;
    p.ids << id;
    return p;
}

static QStringList titles()
{
    QStringList out;
    const MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    for (int i = 0; i < player->count(); i++)
        out << player->item(i).title;
    return out;
}

static void fillPlaylist(const QStringList &names)
{
    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    player->clear();
    for (const QString &name : names)
        player->insertPackage(makeSong(name, "Artist " + name, "id-" + name));
    player->m_similar.clear();
    emit player->itemsChanged();
}

void VCLiveMusic_Test::sameAndSimilarSongs()
{
    using MusicMode::SongPackage;
    QCOMPARE(SongPackage::baseTitle("Cola (Club Mix)"), QString("cola"));
    QCOMPARE(SongPackage::baseTitle("Smoke On The Water (Remastered 2012)"), QString("smoke on the water"));
    QCOMPARE(SongPackage::baseTitle("Hello - Radio Edit"), QString("hello"));
    QCOMPARE(SongPackage::baseTitle("Sweet Dreams (Are Made of This) (2005 Remaster)"), QString("sweet dreams are made of this"));
    QCOMPARE(SongPackage::baseTitle("Titanium feat. Sia"), QString("titanium"));
    QCOMPARE(SongPackage::baseTitle("Take on Me"), QString("take on me"));
    QCOMPARE(SongPackage::baseTitle("Dancing - With Somebody"), QString("dancing with somebody"));

    const SongPackage cola = makeSong("Cola", "CamelPhat, Elderbrook", "a");
    QCOMPARE(SongPackage::compare(cola, makeSong("Other name", "Nobody", "a")), SongPackage::Same);         // same audio
    QCOMPARE(SongPackage::compare(cola, makeSong("COLA", "Elderbrook, CamelPhat", "b", "4.12", 201.0)), SongPackage::Same);
    QCOMPARE(SongPackage::compare(cola, makeSong("Cola", "CamelPhat, Elderbrook", "b", "4.14", 260.0)), SongPackage::Similar);
    QCOMPARE(SongPackage::compare(cola, makeSong("Cola (Club Mix)", "CamelPhat", "c")), SongPackage::Similar);
    QCOMPARE(SongPackage::compare(cola, makeSong("Cola (Somebody Remix)", "Somebody, CamelPhat", "c")), SongPackage::Similar);
    QCOMPARE(SongPackage::compare(cola, makeSong("Cola", "Lana Del Rey", "d")), SongPackage::Different);     // another song
    QCOMPARE(SongPackage::compare(cola, makeSong("Breathe", "CamelPhat", "e")), SongPackage::Different);

    // 4.14 is newer than 4.9, and a file without music never wins
    QVERIFY(SongPackage::compareAnalysis(makeSong("A", "B", "x", "4.14"), makeSong("A", "B", "x", "4.9")) > 0);
    QCOMPARE(SongPackage::compareAnalysis(makeSong("A", "B", "x", "4.14"), makeSong("A", "B", "x", "4.14")), 0);
    SongPackage silent = makeSong("A", "B", "x", "5.0");
    silent.mixFile.clear();
    QVERIFY(SongPackage::compareAnalysis(silent, makeSong("A", "B", "x", "4.1")) < 0);
}

void VCLiveMusic_Test::doubleSongs()
{
    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    fillPlaylist(QStringList() << "One" << "Two" << "Three");
    player->m_report = MusicPlaylistPlayer::AddReport();

    // a higher analysis takes the place, a lower or equal one stays out
    player->insertPackage(makeSong("Two", "Artist Two", "id-Two", "4.15"));
    QCOMPARE(titles(), QStringList() << "One" << "Two" << "Three");
    QCOMPARE(player->item(1).analyzerVersion, QString("4.15"));
    player->insertPackage(makeSong("Two", "Artist Two", "id-Two", "4.9"));
    player->insertPackage(makeSong("Two", "Artist Two", "id-Two", "4.15"));
    QCOMPARE(player->count(), 3);
    QCOMPARE(player->item(1).analyzerVersion, QString("4.15"));
    QCOMPARE(player->lastReport().replaced, 1);
    QCOMPARE(player->lastReport().skipped, 2);
    QCOMPARE(player->lastReport().added, 0);

    // a remix joins, and both songs know each other
    player->insertPackage(makeSong("Two (Night Remix)", "Artist Two, DJ Night", "id-remix"));
    player->m_similar.clear();
    QCOMPARE(player->count(), 4);
    QCOMPARE(player->lastReport().similar, QStringList() << "Two (Night Remix)");
    QVERIFY(player->lastReport().text().contains("Two (Night Remix)"));
    QCOMPARE(player->similarTo(1), QList<int>() << 3);
    QCOMPARE(player->similarTo(3), QList<int>() << 1);
    QVERIFY(player->similarTo(0).isEmpty());

    // the song that plays keeps its show until it has ended
    player->m_decks[0].index = 0;
    player->insertPackage(makeSong("One", "Artist One", "id-One", "4.20"));
    QCOMPARE(player->item(0).analyzerVersion, QString("4.14"));
    QVERIFY(player->upgradeWaiting(0));
    QVERIFY(player->paths().first().contains("4.20"));      // but the new one is saved
    player->applyUpgrades();
    QVERIFY(player->upgradeWaiting(0));
    player->m_decks[0].index = 1;
    player->applyUpgrades();
    QCOMPARE(player->item(0).analyzerVersion, QString("4.20"));
    QVERIFY(player->upgradeWaiting(0) == false);
    QCOMPARE(player->count(), 4);
    player->m_decks[0].index = -1;
    player->clear();
}

void VCLiveMusic_Test::doubleSongsOnLoad()
{
    // the same file twice, as older versions saved it
    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    QSignalSpy spy(player, SIGNAL(itemsChanged()));
    player->setPaths(QStringList() << "/gone/a.smpkg" << "/gone/b.smpkg" << "/gone/a.smpkg" << "/gone/b.smpkg");
    QCOMPARE(player->paths(), QStringList() << "/gone/a.smpkg" << "/gone/b.smpkg");
    QCOMPARE(player->lastReport().cleaned, 2);
    QVERIFY(spy.count() >= 1);

    QByteArray data;
    QXmlStreamWriter writer(&data);
    QVERIFY(player->saveXML(&writer));
    QCOMPARE(data.count("<Song"), 2);
    player->clear();
}

void VCLiveMusic_Test::playNext()
{
    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    fillPlaylist(QStringList() << "A" << "B" << "C" << "D" << "E");
    player->m_decks[0].index = 1;       // B plays
    player->m_cur = 0;
    player->playNext(4);
    QCOMPARE(titles(), QStringList() << "A" << "B" << "E" << "C" << "D");
    player->playNext(0);                // from above: B moves up and keeps playing
    QCOMPARE(titles(), QStringList() << "B" << "A" << "E" << "C" << "D");
    QCOMPARE(player->currentIndex(), 0);
    player->playNext(0);                // the running song itself: nothing happens
    QCOMPARE(titles().first(), QString("B"));

    // while A fades in already, the wish comes after A
    player->m_decks[1].index = 1;
    player->m_fading = true;
    player->playNext(4);
    QCOMPARE(titles(), QStringList() << "B" << "A" << "D" << "E" << "C");
    QCOMPARE(player->m_decks[0].index, 0);
    QCOMPARE(player->m_decks[1].index, 1);
    player->playNext(1);
    QCOMPARE(titles().at(1), QString("A"));
    player->m_fading = false;
    player->m_decks[0].index = player->m_decks[1].index = -1;
    player->clear();
}

void VCLiveMusic_Test::showList()
{
    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    fillPlaylist(QStringList() << "One" << "Two" << "Beyonc\u00e9" << "Four");
    player->insertPackage(makeSong("Two (Extended Mix)", "Artist Two", "id-long"));
    player->m_similar.clear();
    emit player->itemsChanged();

    // the button is there for the running show only
    QWidget parent;
    VCLiveMusic live(&parent, m_doc);
    QToolButton *button = live.findChild<QToolButton *>("showListButton");
    QVERIFY(button != NULL);
    QVERIFY(button->isVisibleTo(&live) == false);
    m_doc->setMode(Doc::Operate);
    live.slotModeChanged(Doc::Operate);
    QVERIFY(button->isVisibleTo(&live));
    QVERIFY(button->isEnabledTo(&live));
    button->click();
    QVERIFY(MusicShowList::isOpen());
    MusicShowList *window = MusicShowList::s_window;
    MusicPlaylistView *view = window->findChild<MusicPlaylistView *>();
    QLineEdit *search = window->findChild<QLineEdit *>("playlistSearch");
    QVERIFY(view != NULL && search != NULL);
    QCOMPARE(view->topLevelItemCount(), 5);

    // search: parts of words, accents do not matter
    search->setText("beyon");
    QCOMPARE(view->visibleSongs(), 1);
    QVERIFY(view->topLevelItem(2)->isHidden() == false);
    search->setText("art two");
    QCOMPARE(view->visibleSongs(), 2);
    search->setText("nothing like this");
    QCOMPARE(view->visibleSongs(), 0);
    search->setText("two");

    // similar songs are marked
    QVERIFY(view->topLevelItem(1)->icon(MusicPlaylistView::ColTitle).isNull() == false);
    QVERIFY(view->topLevelItem(1)->toolTip(MusicPlaylistView::ColTitle).contains("Two (Extended Mix)"));
    QVERIFY(view->topLevelItem(0)->icon(MusicPlaylistView::ColTitle).isNull());

    // the menu works while the list is filtered
    player->m_decks[0].index = 0;
    QScopedPointer<QMenu> menu(view->createMenu(4));
    QAction *next = menu->findChild<QAction *>("playNext");
    QVERIFY(next != NULL && next->isEnabled());
    next->trigger();
    QCOMPARE(titles(), QStringList() << "One" << "Two (Extended Mix)" << "Two" << "Beyonc\u00e9" << "Four");
    QCOMPARE(view->visibleSongs(), 2);
    menu.reset(view->createMenu(3));
    menu->findChild<QAction *>("moveTop")->trigger();
    QCOMPARE(titles().first(), QString("Beyonc\u00e9"));
    QCOMPARE(player->currentIndex(), 1);

    // the running song cannot be removed by accident
    menu.reset(view->createMenu(1));
    QVERIFY(menu->findChild<QAction *>("remove")->isEnabled() == false);
    QVERIFY(menu->findChild<QAction *>("playNext")->isEnabled() == false);
    view->removeSong(1);
    QCOMPARE(player->count(), 5);
    menu.reset(view->createMenu(4));
    menu->findChild<QAction *>("remove")->trigger();
    QCOMPARE(player->count(), 4);

    button->click();
    QVERIFY(MusicShowList::isOpen() == false);
    player->m_decks[0].index = -1;
    player->clear();
    m_doc->setMode(Doc::Design);
}

void VCLiveMusic_Test::showListDrag()
{
    fillPlaylist(QStringList() << "A" << "B1" << "C" << "B2" << "D" << "B3");
    MusicPlaylistView view(true);
    view.resize(400, 300);
    view.show();
    view.moveSong(0, 3);
    QCOMPARE(titles(), QStringList() << "B1" << "C" << "A" << "B2" << "D" << "B3");
    QCOMPARE(view.selectedSong(), 2);
    view.moveSong(5, 0);
    QCOMPARE(titles(), QStringList() << "B3" << "B1" << "C" << "A" << "B2" << "D");
    view.moveSong(0, 6);
    view.moveSong(2, 2);                // dropped where it was
    view.moveSong(2, 3);
    QCOMPARE(titles(), QStringList() << "B1" << "C" << "A" << "B2" << "D" << "B3");

    // a real drop below the last line, while only the B songs are shown
    view.setFilter("b");
    QCOMPARE(view.visibleSongs(), 3);
    view.selectSong(0);
    const QRect last = view.visualItemRect(view.topLevelItem(5));
    QScopedPointer<QMimeData> mime(view.model()->mimeData(QModelIndexList() << view.model()->index(0, 0)));
    QDropEvent drop(QPointF(last.center().x(), last.bottom() + 20), Qt::MoveAction, mime.data(), Qt::LeftButton, Qt::NoModifier);
    QVERIFY(view.model()->rowCount() == 6);
    view.dropEvent(&drop);              // not from this list: refused
    QCoreApplication::processEvents();
    QCOMPARE(titles().first(), QString("B1"));
    view.moveSong(view.selectedSong(), 6);
    QCOMPARE(titles(), QStringList() << "C" << "A" << "B2" << "D" << "B3" << "B1");
    QCOMPARE(view.visibleSongs(), 3);
    MusicPlaylistPlayer::instance()->clear();
}

void VCLiveMusic_Test::djBooth()
{
    StageGeometry geometry(NULL, m_doc);
    geometry.setStageSize(4.0, 4.0);
    Preview3D preview(NULL, m_doc);
    preview.resize(900, 600);
    Preview3DView *view = preview.m_view;
    QVERIFY(view->hasBooth() == false);

    QWidget parent;
    QScopedPointer<VCLiveMusic> live(new VCLiveMusic(&parent, m_doc));
    live->addPreset(makePreset(1, "Club"));
    live->addPreset(makePreset(2, "Wedding"));
    live->setCurrentPresetIndex(0);
    live->slotTick();
    QVERIFY(view->hasBooth());
    QCOMPARE(view->booth(), QPointF(2.0, 4.0));         // middle of the front edge, audience at +y

    // every preset has its own place, and the view follows the preset
    live->currentPreset()->m_concept.audienceSign = -1.0;
    live->applyConceptPreset();
    live->slotTick();
    QCOMPARE(view->booth(), QPointF(2.0, 0.0));

    // drag it with the mouse
    preview.show();
    view->fitToRoom();
    view->grab();
    QPointF from, to;
    QVERIFY(view->worldToScreen(QVector3D(2.0f, 0.35f, 0.98f), from));
    QTest::mousePress(view, Qt::LeftButton, Qt::NoModifier, from.toPoint());
    QCOMPARE(int(view->m_dragMode), int(Preview3DView::DragBooth));
    for (int i = 1; i <= 10; i++)
        QTest::mouseMove(view, from.toPoint() + QPoint(6 * i, -4 * i));
    QTest::mouseRelease(view, Qt::LeftButton, Qt::NoModifier, from.toPoint() + QPoint(60, -40));
    const LiveMusicConceptSettings &club = live->presets().at(0)->m_concept;
    QVERIFY(club.customDj);
    QCOMPARE(QPointF(club.djX, club.djY), view->booth());
    QVERIFY((view->booth() - QPointF(2.0, 0.0)).manhattanLength() > 0.2);
    live->slotTick();
    const MusicMode::Vec3 booth = live->conceptEngine()->rig().toWorld(live->conceptEngine()->rig().boothPoint());
    QVERIFY(qAbs(booth.x - club.djX) < 0.001 && qAbs(booth.y - club.djY) < 0.001);

    live->setCurrentPresetIndex(1);
    live->slotTick();
    QCOMPARE(view->booth(), QPointF(2.0, 4.0));
    QVERIFY(live->presets().at(1)->m_concept.customDj == false);

    // in front of the stage it stands on the floor of the room
    QCOMPARE(view->boothGround(QPointF(2.0, 2.0)), 0.0);
    QCOMPARE(view->boothGround(QPointF(2.0, -1.0)), view->m_zFloor);
    QVERIFY(view->sceneFrame().props.size() > 10);
    preview.m_boothAction->setChecked(false);
    QVERIFY(view->sceneFrame().props.isEmpty());
    preview.m_boothAction->setChecked(true);
    QVERIFY(view->hasBooth());
    live.reset();
    QVERIFY(view->hasBooth() == false);
}

void VCLiveMusic_Test::focusAssistant()
{
    const QString file = QString(INTERNAL_FIXTUREDIR) + "Varytec/Varytec-Hero-Spot-90.qxf";
    QVERIFY2(m_doc->fixtureDefCache()->loadQXF(file), qPrintable(file));
    QLCFixtureDef *def = m_doc->fixtureDefCache()->fixtureDef("Varytec", "Hero Spot 90");
    QVERIFY(def != NULL && def->mode("16 Channel") != NULL);
    QList<quint32> ids;
    for (int i = 0; i < 2; i++)
    {
        Fixture *f = new Fixture(m_doc);
        f->setName(QString("Spot %1").arg(i + 1));
        f->setFixtureDefinition(def, def->mode("16 Channel"));
        f->setAddress(quint32(i * 16));
        QVERIFY(m_doc->addFixture(f));
        ids << f->id();
    }
    StageGeometry geometry(NULL, m_doc);
    geometry.setStageSize(4.0, 4.0);
    QWidget parent;
    VCLiveMusic live(&parent, m_doc);
    m_doc->setMode(Doc::Operate);
    live.slotModeChanged(Doc::Operate);
    live.slotTick();
    live.m_concept->control("head_speed", 300);
    QToolButton *button = live.findChild<QToolButton *>("focusButton");
    QVERIFY(button != NULL && button->isVisibleTo(live.m_headBar));
    QVERIFY(button->toolTip().contains("not measured"));

    button->click();
    MusicFocusDialog *dialog = live.m_focusDialog;
    QVERIFY(dialog != NULL);
    QVERIFY2(dialog->steps() >= 6, qPrintable(QString::number(dialog->steps())));   // two wheels, three places or more
    QPushButton *sharp = dialog->findChild<QPushButton *>("focusSharpButton");
    QSlider *slider = dialog->findChild<QSlider *>("focusSlider");
    QCOMPARE(dialog->findChild<QComboBox *>("focusLampCombo")->count(), 2);
    int value = 200;
    while (dialog->step() < dialog->steps())
    {
        const int before = dialog->step();
        slider->setValue(value);
        live.slotTick();
        dialog->slotRefresh();
        QVERIFY(sharp->isEnabled() == false);       // the head is on its way
        for (int i = 0; i < 200 && sharp->isEnabled() == false; i++)
        {
            QTest::qWait(15);
            live.slotTick();
            dialog->slotRefresh();
        }
        QVERIFY(sharp->isEnabled());
        // output although the show itself is off, with exactly this focus value
        QCOMPARE(live.liveEnabled(), false);
        QVERIFY(live.m_outputActive);
        QCOMPARE(int(live.conceptEngine()->plan().focusTest.value), value);
        sharp->click();
        QCOMPARE(dialog->step(), before + 1);
        value -= 10;
    }
    dialog->accept();
    live.slotTick();
    QVERIFY(live.conceptEngine()->director().focusTest().on == false);
    const MusicMode::FocusCurve curve = live.focusCurve("Varytec Hero Spot 90");
    QString measured;
    for (const MusicMode::FocusPoint &p : curve)
        measured += QString(" %1:%2m=%3").arg(p.wheel).arg(p.distance, 0, 'f', 2).arg(p.value);
    QVERIFY2(curve.size() >= 6, qPrintable(measured));
    live.slotTick();
    // both lamps use what was measured with one of them
    for (const MusicMode::RigFixture &rf : live.conceptEngine()->rig().fixtures())
        QCOMPARE(rf.focusCurve.size(), curve.size());
    QVERIFY(button->toolTip().contains("stay sharp"));

    // project file
    QByteArray data;
    QXmlStreamWriter writer(&data);
    QVERIFY(live.saveXML(&writer));
    VCLiveMusic loaded(&parent, m_doc);
    QBuffer buffer(&data);
    QVERIFY(buffer.open(QIODevice::ReadOnly));
    QXmlStreamReader reader(&buffer);
    QVERIFY(reader.readNextStartElement());
    QVERIFY(loaded.loadXML(reader));
    QVERIFY2(loaded.focusCurve("Varytec Hero Spot 90").size() == curve.size(), data.mid(data.indexOf("<GoboFocus"), 600).constData());
    QCOMPARE(loaded.focusCurve("Varytec Hero Spot 90").first().value, curve.first().value);

    // closed without saving, or by leaving Operate mode: nothing changes, the test ends
    live.showFocusDialog();
    QVERIFY(live.conceptEngine()->director().focusTest().on);
    m_doc->setMode(Doc::Design);
    live.slotModeChanged(Doc::Design);
    QVERIFY(live.m_focusDialog.isNull());
    QVERIFY(live.conceptEngine()->director().focusTest().on == false);
    QCOMPARE(live.focusCurve("Varytec Hero Spot 90").size(), curve.size());
}

void VCLiveMusic_Test::strobeSegmentsIn3D()
{
    QVERIFY(m_doc->fixtureDefCache()->loadQXF(QString(INTERNAL_FIXTUREDIR) + "Varytec/Varytec-Colors-NerveStrobe-HP.qxf"));
    QLCFixtureDef *def = m_doc->fixtureDefCache()->fixtureDef("Varytec", "Colors NerveStrobe HP");
    QVERIFY(def != NULL);
    Fixture *f = new Fixture(m_doc);
    f->setFixtureDefinition(def, def->mode("68 Channel"));
    f->setAddress(0);
    QVERIFY(m_doc->addFixture(f));
    FixtureScene scene(m_doc);
    scene.rebuild();
    const FixtureInstance *fi = scene.instance(f->id());
    QVERIFY(fi != NULL);
    QCOMPARE(int(fi->model), int(FixtureModel::Strobe));
    QCOMPARE(fi->ledCols, 6);
    QCOMPARE(fi->ledRows, 2);

    // segment 2 (top row) red, the white bar at half
    QByteArray values(512, 0);
    values[0] = char(128);
    values[3] = char(255);
    values[13] = values[14] = char(255);
    scene.setLive(true);
    f->setChannelValues(values);
    scene.updateLive();
    fi = scene.instance(f->id());
    const QList<Preview3DPropSnapshot> segments = strobeSegments(*fi, QQuaternion());
    QCOMPARE(segments.size(), 13);
    QCOMPARE(segments.at(1).color, QColor(255, 0, 0));
    QVERIFY(segments.at(0).color.red() < 60 && segments.at(7).color.red() < 60);
    QVERIFY(segments.at(1).pos.z() > segments.at(7).pos.z());               // 1-6 above 7-12
    QVERIFY(segments.at(0).pos.x() < segments.at(1).pos.x());
    QVERIFY(segments.at(12).color.green() > 120 && segments.at(12).color.green() < 220);
    QVERIFY(qAbs(segments.at(12).pos.z() - fi->pos.z()) < 0.001);           // the bar is in between

    values[3] = 0;                                                          // dimmer of all segments
    f->setChannelValues(values);
    scene.updateLive();
    QVERIFY(strobeSegments(*scene.instance(f->id()), QQuaternion()).at(1).color.red() < 60);
}

/** Pictures of a real project: LIVEMUSIC_PROJECT = the .qxw (only read), LIVEMUSIC_PICTURES = folder. */
/** From the widget to the Visual Director: live switch, blackout, classic engine. */
void VCLiveMusic_Test::screensFollowTheWidget()
{
    addFixture("Par", QLCFixtureDef::ColorChanger, 4);
    addFixture("Par", QLCFixtureDef::ColorChanger, 4);
    VisualManager visuals(m_doc);
    QWidget parent;
    QScopedPointer<VCLiveMusic> live(new VCLiveMusic(&parent, m_doc));
    QVERIFY(live->ensureDefaultPreset());
    live->currentPreset()->m_concept.localAudio = false;
    live->m_renderTimer->stop();        // the test beats the time itself

    MusicDataServer *hub = MusicDataServer::instance();
    hub->registry().registerSource("visuals", "Visuals", "player", 200, hub->nowMs());
    QElapsedTimer song;
    song.start();
    auto run = [&](int ms)
    {
        QElapsedTimer t;
        t.start();
        do
        {
            MusicMode::DeckState d;
            d.deck = 1;
            d.trackId = "visuals-song";
            d.playing = d.onAir = d.isMaster = d.gridValid = true;
            d.positionSec = 60.0 + song.elapsed() / 1000.0;
            d.bpm = d.originalBpm = 128.0;
            d.localMs = hub->nowMs();
            hub->registry().setDeckState("visuals", d, d.localMs);
            live->slotTick();
            QTest::qWait(15);
        } while (t.elapsed() < ms);
    };

    // nobody asked for screens: the widget has no extra work
    run(100);
    QCOMPARE(visuals.plan().serial, 0u);

    visuals.scene()->add(ScreenSurface());
    QTest::qWait(150);
    m_doc->setMode(Doc::Operate);
    live->m_renderTimer->stop();
    run(200);
    QCOMPARE(int(visuals.plan().output), int(MusicMode::OutBlack));     // the live switch is off
    live->setLiveEnabled(true);
    live->m_renderTimer->stop();
    run(300);
    QVERIFY(visuals.plan().serial > 0);
    QVERIFY(visuals.plan().output == MusicMode::OutShow || visuals.plan().output == MusicMode::OutIdle);
    QCOMPARE(visuals.plan().palette.id, live->conceptEngine()->plan().palette.id);

    // V19: in the same frame as the lamps
    live->conceptControl("blackout", true);
    live->slotTick();
    QVERIFY(live->conceptEngine()->plan().blackout);
    QCOMPARE(int(visuals.plan().output), int(MusicMode::OutBlack));
    QCOMPARE(visuals.plan().fadeSec, 0.0);
    live->conceptControl("blackout", false);
    run(100);
    QVERIFY(visuals.plan().output != MusicMode::OutBlack);

    // V18: live switch off: dark within a second
    live->setLiveEnabled(false);
    live->slotTick();
    QCOMPARE(int(visuals.plan().output), int(MusicMode::OutBlack));
    QVERIFY(visuals.plan().fadeSec > 0.0 && visuals.plan().fadeSec <= 1.0);
    live->setLiveEnabled(true);
    live->m_renderTimer->stop();
    run(100);

    // the classic engine plans no show: idle card, and the user learns why
    live->currentPreset()->m_concept.engine = LiveMusicConceptSettings::EngineClassic;
    live->applyConceptPreset();
    QTRY_COMPARE_WITH_TIMEOUT(int(visuals.plan().output), int(MusicMode::OutIdle), 1000);

    // the widget is deleted while everything runs
    live.reset();
    QTest::qWait(250);
    QCOMPARE(int(visuals.plan().output), int(MusicMode::OutIdle));
    hub->registry().removeSource("visuals");
    m_doc->setMode(Doc::Design);
}

void VCLiveMusic_Test::screensIn3D()
{
    StageGeometry geometry(NULL, m_doc);
    geometry.setStageSize(4.0, 4.0);
    VisualManager visuals(m_doc);
    Preview3D preview(NULL, m_doc);
    preview.resize(1100, 700);
    Preview3DView *view = preview.m_view;
    preview.show();
    QVERIFY(view->sceneFrame().props.isEmpty());

    preview.m_screenAction->setChecked(true);
    QVERIFY(preview.m_screenPanel->isVisible());
    ScreenSurface s;
    s.pos = QVector3D(2.0f, 1.0f, 1.5f);
    s.yaw = 180.0;                      // looks to the audience at -y
    const int id = visuals.scene()->add(s);
    QCOMPARE(view->sceneFrame().props.size(), 2);       // frame and dark face
    QCOMPARE(preview.m_screenPanel->selectedId(), id);

    // it shows the running picture, the way the audience sees it
    QImage picture(320, 180, QImage::Format_RGB32);
    picture.fill(Qt::blue);
    for (int y = 0; y < 180; y++)
        for (int x = 0; x < 160; x++)
            picture.setPixelColor(x, y, Qt::red);
    view->setScreenPicture(picture);
    const QList<Preview3DPropSnapshot> props = view->sceneFrame().props;
    QCOMPARE(props.size(), 1 + 16 * 9);
    for (const Preview3DPropSnapshot &p : props.mid(1))
        QCOMPARE(p.color.red() > p.color.blue(), p.pos.x() < 2.0f);     // seen from -y, left is at small x
    QVERIFY(view->grab().isNull() == false);

    // drag it
    view->fitToRoom();
    view->grab();
    QPointF from;
    QVERIFY(view->worldToScreen(s.pos, from));
    QTest::mousePress(view, Qt::LeftButton, Qt::NoModifier, from.toPoint());
    QCOMPARE(int(view->m_dragMode), int(Preview3DView::DragScreen));
    for (int i = 1; i <= 10; i++)
        QTest::mouseMove(view, from.toPoint() + QPoint(5 * i, 0));
    QTest::mouseRelease(view, Qt::LeftButton, Qt::NoModifier, from.toPoint() + QPoint(50, 0));
    const QVector3D now = visuals.scene()->screen(id)->pos;
    QVERIFY((now - s.pos).length() > 0.2f);
    QVERIFY(qAbs(now.z() - 1.5f) < 0.001f);     // the height stays

    // one panel at a time
    preview.m_trussAction->setChecked(true);
    QVERIFY(preview.m_screenPanel->isVisible() == false);
    QVERIFY(view->m_screenInteractive == false);
}

/** Buttons and state of the screens in the widget: only there with screens. */
void VCLiveMusic_Test::visualBar()
{
    addFixture("Par", QLCFixtureDef::ColorChanger, 4);
    VisualManager visuals(m_doc);
    QWidget parent;
    parent.resize(700, 700);
    VCLiveMusic live(&parent, m_doc);
    live.resize(QSize(400, 200));
    QVERIFY(live.ensureDefaultPreset());
    live.m_renderTimer->stop();
    parent.show();
    live.show();
    QToolButton *screens = live.m_operatorButtons.value("visuals"), *dark = live.m_operatorButtons.value("screens_blackout");
    QVERIFY(live.m_visualBar->isHidden() && screens->isHidden() && dark->isHidden());

    ScreenSurface wall;
    wall.name = "Wand";
    const int id = visuals.scene()->add(wall);
    QVERIFY(live.m_visualBar->isHidden() == false && screens->isHidden() == false && dark->isHidden() == false);
    QCOMPARE(live.m_visualStatus->toolTip(), QString("Visuals are off"));
    QVERIFY(live.m_visualPreview->isHidden());
    QCoreApplication::processEvents();
    // the new row must not push anything out of the widget
    QVERIFY2(live.m_presetContainer->geometry().bottom() < live.height(), qPrintable(QString("%1 of %2")
             .arg(live.m_presetContainer->geometry().bottom()).arg(live.height())));

    live.enableWidgetUI(true);          // the bar works in Operate mode
    screens->click();
    QVERIFY(visuals.scene()->isEnabled());
    // no display chosen: SCREENS alone fills none
    m_doc->setMode(Doc::Operate);
    for (const QWindow *w : QGuiApplication::allWindows())
        QVERIFY(w->title() != "QLC+ Visuals");
    m_doc->setMode(Doc::Design);
    live.enableWidgetUI(true);
    QVERIFY(live.m_popOutButton->isVisible() && live.m_popOutButton->isEnabled() == visuals.isSupported());
    dark->click();
    QVERIFY(visuals.director().blackout());
    QCOMPARE(live.conceptEngine()->director().blackout(), false);       // the lamps go on
    // and the other way round: changed elsewhere, shown here
    visuals.control("screens_blackout", false);
    visuals.control("visuals", false);
    QVERIFY(screens->isChecked() == false && dark->isChecked() == false);

    // small picture
    live.currentPreset()->m_concept.visuals.preview = true;
    visuals.control("visuals", true);
    QVERIFY(live.m_visualPreview->isVisible());
    QCoreApplication::processEvents();
    if (qEnvironmentVariableIsSet("LIVEMUSIC_PICTURES"))
        live.grab().save(qEnvironmentVariable("LIVEMUSIC_PICTURES") + "/widget_screens.png");
    QVERIFY(live.m_presetContainer->geometry().bottom() < live.height());

    // the preset decides about the screens, the next preset decides anew
    live.currentPreset()->m_concept.visuals.master = 0.5;
    live.applyConceptPreset();
    QTest::qWait(150);
    live.slotTick();                    // nothing plays: it counts from the next frame on
    QCOMPARE(visuals.director().settings().master, 0.5);
    visuals.control("visual_master", 0.2);
    QCOMPARE(visuals.director().master(), 0.2);
    live.applyConceptPreset();
    QCOMPARE(visuals.director().master(), 0.5);

    visuals.scene()->remove(id);
    QVERIFY(live.m_visualBar->isHidden() && screens->isHidden());
}

void VCLiveMusic_Test::visualPages()
{
    addFixture("Par", QLCFixtureDef::ColorChanger, 4);
    VisualManager visuals(m_doc);
    QWidget parent;
    VCLiveMusic live(&parent, m_doc);
    QVERIFY(live.ensureDefaultPreset());
    {
        VCLiveMusicProperties dialog(&live, m_doc);
        QStringList tabs;
        for (int i = 0; i < dialog.m_tabs->count(); i++)
            tabs << dialog.m_tabs->tabText(i);
        QVERIFY(tabs.contains("Visuals") && tabs.contains("Screens"));
        for (QCheckBox *c : dialog.m_familyChecks)
            QVERIFY(c->isChecked());
        dialog.findChild<QCheckBox *>("familyGLITCH")->setChecked(false);
        dialog.findChild<QSlider *>("visualMaster")->setValue(70);
        dialog.m_visualFollowCheck->setChecked(false);
        dialog.accept();
    }
    const LiveMusicVisualSettings &vs = live.currentPreset()->m_concept.visuals;
    QCOMPARE(vs.master, 0.7);
    QCOMPARE(vs.followBlackout, false);
    QCOMPARE(vs.families, 0xffffffffu & ~MusicMode::sceneBit(MusicMode::SceneGlitch));
    const MusicMode::VisualSettings s = live.visualSettings();
    QVERIFY((s.families & MusicMode::sceneBit(MusicMode::SceneGlitch)) == 0);
    QCOMPARE(s.master, 0.7);
    // opened and closed again: nothing changes
    const LiveMusicVisualSettings before = vs;
    {
        VCLiveMusicProperties dialog(&live, m_doc);
        dialog.accept();
    }
    QVERIFY(live.currentPreset()->m_concept.visuals == before);
}

void VCLiveMusic_Test::screenControlsInTheApi()
{
    addFixture("Par", QLCFixtureDef::ColorChanger, 4);
    VisualManager visuals(m_doc);
    ScreenSurface wall;
    const int id = visuals.scene()->add(wall);
    QWidget parent;
    VCLiveMusic live(&parent, m_doc);
    QVERIFY(live.ensureDefaultPreset());
    live.m_renderTimer->stop();
    QTest::qWait(150);
    MusicDataServer *hub = MusicDataServer::instance();
    auto send = [&](const QString &action, const QJsonValue &value)
    {
        // the way of a WebSocket client
        hub->registry().ingest(QJsonObject{ { "type", "control" }, { "action", action }, { "value", value } }, "remote", hub->nowMs());
        live.slotTick();
        return hub->showState().value("visuals").toObject();
    };
    QJsonObject v = send("visuals", true);
    QCOMPARE(v.value("enabled").toBool(), true);
    QCOMPARE(v.value("surfaces").toArray().size(), 1);
    QCOMPARE(v.value("surfaces").toArray().first().toObject().value("issue").toString(), QString("no display chosen"));
    QCOMPARE(v.value("surfacesOnline").toInt(), 0);
    QCOMPARE(send("screens_blackout", true).value("screensBlackout").toBool(), true);
    QCOMPARE(send("follow_light_blackout", false).value("followLightBlackout").toBool(true), false);
    QCOMPARE(send("scene_lock", "TUNNEL").value("sceneLock").toString(), QString("TUNNEL"));
    QCOMPARE(send("visual_master", 0.3).value("visualMaster").toDouble(), 0.3);
    QCOMPARE(send("camera_hold", true).value("cameraHold").toBool(), true);
    v = send("auto", true);
    QCOMPARE(v.value("sceneLock").toString(), QString("NONE"));
    QCOMPARE(v.value("cameraHold").toBool(true), false);
    v = send("surface", QJsonObject{ { "id", id }, { "enabled", false } });
    QCOMPARE(v.value("surfaces").toArray().first().toObject().value("enabled").toBool(true), false);
    QVERIFY(visuals.scene()->screen(id)->enabled == false);
    send("surface", QJsonObject{ { "id", 99 }, { "enabled", true } });      // no such screen: nothing happens
    // without screens the state looks like before
    visuals.scene()->clear();
    live.slotTick();
    QVERIFY(hub->showState().contains("visuals") == false);
    QVERIFY(hub->showState().contains("look"));
    hub->registry().removeSource("remote");
}

/** V23: a video that fills a display of ours. */
void VCLiveMusic_Test::videoTakesTheDisplay()
{
    VisualManager visuals(m_doc);
    ScreenSurface wall;
    wall.display.index = 0;
    const int id = visuals.scene()->add(wall);
    auto issue = [&]() { return visuals.screenIssue(*visuals.scene()->screen(id)); };
    const QString before = issue();
    QVERIFY(before.contains("video") == false);
    QScreen *screen = QGuiApplication::screens().first();
    {
        QObject video;
        visuals.setDisplayTaken(&video, screen, true);
        QCOMPARE(visuals.takenState(screen), 1);        // time to fade
        QTRY_COMPARE_WITH_TIMEOUT(visuals.takenState(screen), 2, 1500);
        if (visuals.isSupported())
            QVERIFY(issue().contains("video"));
        visuals.setDisplayTaken(&video, screen, false);
        QCOMPARE(visuals.takenState(screen), 0);
        QCOMPARE(issue(), before);
        visuals.setDisplayTaken(&video, screen, true);
    }
    QCOMPARE(visuals.takenState(screen), 0);            // the function was deleted while it played

    // the real function tells about it
    VideoProvider provider(m_doc, NULL);
    QSignalSpy taken(&provider, SIGNAL(displayTaken(QObject*,QScreen*,bool)));
    Video *video = new Video(m_doc);
    video->setFullscreen(true);
    m_doc->addFunction(video);
    if (qEnvironmentVariable("QT_QPA_PLATFORM") != "offscreen")
        return;                                         // would open a window on the display of the user
    QMetaObject::invokeMethod(video, "requestPlayback");
    QCOMPARE(taken.count(), 1);
    QCOMPARE(taken.first().at(2).toBool(), true);
    QMetaObject::invokeMethod(video, "requestStop");
    QVERIFY(taken.count() >= 2);
    QCOMPARE(taken.last().at(2).toBool(), false);
}

void VCLiveMusic_Test::realProject()
{
    const QString project = qEnvironmentVariable("LIVEMUSIC_PROJECT"), pictures = qEnvironmentVariable("LIVEMUSIC_PICTURES");
    if (project.isEmpty() || pictures.isEmpty())
        QSKIP("LIVEMUSIC_PROJECT and LIVEMUSIC_PICTURES are not set");
    QVERIFY(m_doc->fixtureDefCache()->loadMap(QDir(INTERNAL_FIXTUREDIR)));
    if (qEnvironmentVariableIsSet("MUSICMODE_FIXTURES"))
        QVERIFY(m_doc->fixtureDefCache()->load(QDir(qEnvironmentVariable("MUSICMODE_FIXTURES"))));
    StageGeometry geometry(NULL, m_doc);
    VisualManager visuals(m_doc);
    Preview3D preview(NULL, m_doc);
    preview.setAttribute(Qt::WA_DontShowOnScreen);
    preview.resize(1500, 900);
    QFile file(project);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QXmlStreamReader xml(&file);
    QVERIFY(xml.readNextStartElement());
    QElapsedTimer clock;
    clock.start();
    while (xml.readNextStartElement())
    {
        if (xml.name() == QLatin1String("Engine"))
            m_doc->loadXML(xml);
        else if (xml.name() == QLatin1String("VirtualConsole"))
            VirtualConsole::instance()->loadXML(xml);
        else if (xml.name() == QLatin1String("StageGeometry"))
            geometry.loadXML(xml);
        else if (xml.name() == QLatin1String("Preview3D"))
            preview.loadXML(xml);
        else
            xml.skipCurrentElement();
    }
    VirtualConsole::instance()->postLoad();
    MusicPlaylistPlayer *player = MusicPlaylistPlayer::instance();
    qDebug() << "loaded in" << clock.elapsed() << "ms, songs" << player->count() << player->lastReport().text();
    QVERIFY(player->count() > 0);
    for (int i = 0; i < player->count(); i++)
        for (int other : player->similarTo(i))
            qDebug() << "similar:" << player->item(i).title << "/" << player->item(other).title;

    VCLiveMusic *live = VCLiveMusic::showWidget();
    QVERIFY(live != NULL);
    live->slotTick();
    preview.show();
    Preview3DView *view = preview.m_view;
    auto shoot = [&](const QString &name, double yaw, double pitch, double dist, const QVector3D &target)
    {
        view->setCamera(yaw, pitch, dist, target);
        QCoreApplication::processEvents();
        view->grab().save(QString("%1/%2.png").arg(pictures, name));
    };
    double yaw, pitch, dist;
    QVector3D target;
    view->camera(yaw, pitch, dist, target);
    shoot("booth_saved_view", yaw, pitch, dist, target);
    view->m_boothHover = true;
    shoot("booth_near", yaw, 0.35, 5.5, QVector3D(2.0f, 0.4f, 0.9f));
    view->m_boothHover = false;

    // the show runs, but nothing reaches a real lamp: no output plugin is loaded
    connect(m_doc->inputOutputMap(), &InputOutputMap::universeWritten, this, [this](quint32 universe, const QByteArray &values)
    {
        for (Fixture *f : m_doc->fixtures())
            if (f->universe() == universe)
                f->setChannelValues(values);
    });
    m_doc->masterTimer()->start();
    m_doc->inputOutputMap()->startUniverses();
    live->currentPreset()->m_concept.localAudio = false;    // the room of the test is silent
    m_doc->setMode(Doc::Operate);
    live->setLiveEnabled(true);
    int song = 0;
    for (int i = 0; i < player->count(); i++)
        if (player->item(i).title.contains("Losing It"))
            song = i;
    player->m_decks[0].index = song;
    MusicDataServer *hub = MusicDataServer::instance();
    hub->registry().registerSource("picture", "Picture", "player", 200, hub->nowMs());
    hub->registry().setTrackLoaded("picture", 1, player->item(song).track, hub->nowMs());
    auto run = [&](double from, double seconds)
    {
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < seconds * 1000.0)
        {
            MusicMode::DeckState d;
            d.deck = 1;
            d.trackId = player->item(song).trackId();
            d.playing = d.onAir = d.isMaster = d.gridValid = true;
            d.positionSec = from + t.elapsed() / 1000.0;
            d.bpm = d.originalBpm = player->item(song).analysis.grid.bpm;
            d.localMs = hub->nowMs();
            hub->registry().setDeckState("picture", d, d.localMs);
            live->slotTick();
            QTest::qWait(20);
        }
    };
    live->conceptControl("dj_moment", true);
    run(80.0, 3.5);
    shoot("dj_moment", yaw, pitch, dist, target);
    int values = 0;
    for (Fixture *f : m_doc->fixtures())
        for (char v : f->channelValues())
            values += v != 0 ? 1 : 0;
    qDebug() << "camera" << yaw << pitch << "live" << preview.fixtureScene()->isLive() << "output" << live->m_outputActive
             << "frame" << live->m_lastFrameKeys.size() << "values" << values << "enabled" << live->isEnabled() << live->isDisabled();
    shoot("dj_moment_front", 0.0, 0.12, 8.5, QVector3D(2.0f, 1.0f, 1.4f));
    shoot("dj_moment_back", 3.1416, 0.25, 8.0, QVector3D(2.0f, 1.0f, 1.4f));
    live->grab().save(pictures + "/widget_operate.png");
    live->conceptControl("dj_moment", false);
    // a screen behind the stage shows the visuals; it has no display, so no window opens
    ScreenSurface wall;
    wall.pos = QVector3D(2.0f, 4.2f, 1.9f);
    wall.yaw = 180.0;
    wall.width = 4.2;
    wall.height = 2.36;
    visuals.scene()->add(wall);
    visuals.scene()->setEnabled(true);
    run(73.0, 3.9);
    shoot("screen_before_drop", 0.0, 0.12, 8.5, QVector3D(2.0f, 1.0f, 1.4f));
    run(76.9, 0.35);
    shoot("screen_drop", 0.0, 0.12, 8.5, QVector3D(2.0f, 1.0f, 1.4f));
    run(82.0, 2.0);
    shoot("screen_drive", 0.0, 0.12, 8.5, QVector3D(2.0f, 1.0f, 1.4f));
    qDebug() << visuals.statusText() << visuals.plan().label;
    visuals.scene()->clear();
    run(220.0, 1.0);
    for (int i = 0; i < 3; i++)
    {
        run(221.0 + 1.3 * i, 0.4);
        qDebug() << "look" << MusicMode::lookName(live->conceptEngine()->plan().look) << "panel" << live->conceptEngine()->plan().panelShow.type
                 << "position" << live->conceptEngine()->state().positionSec;
        for (const FixtureInstance &fi : preview.fixtureScene()->fixtures())
        {
            if (fi.model != FixtureModel::Strobe)
                continue;
            // look into the lamp
            const QVector3D out = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), fi.yaw)
                    .rotatedVector(QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), fi.pitch).rotatedVector(QVector3D(0, 1, 0)));
            shoot(QString("strobe_%1_%2").arg(fi.id).arg(i), std::atan2(out.x(), -out.y()), std::asin(out.z()), 1.1, fi.pos);
        }
    }

    MusicShowList::toggle(live);
    MusicShowList::s_window->grab().save(pictures + "/showlist.png");
    MusicShowList::s_window->findChild<QLineEdit *>("playlistSearch")->setText("mix");
    MusicShowList::s_window->grab().save(pictures + "/showlist_search.png");
    MusicShowList::toggle(live);
    MusicPlaylistDialog dialog;
    dialog.show();
    dialog.grab().save(pictures + "/playlist.png");
    live->setLiveEnabled(false);
    live->showFocusDialog();
    run(0.0, 4.0);
    live->m_focusDialog->grab().save(pictures + "/focus.png");
    shoot("focus_view", yaw, pitch, dist, target);
    delete live->m_focusDialog;

    m_doc->setMode(Doc::Design);
    m_doc->masterTimer()->stop();
    player->m_decks[0].index = -1;
    hub->registry().removeSource("picture");
    player->clear();
}

QTEST_MAIN(VCLiveMusic_Test)
