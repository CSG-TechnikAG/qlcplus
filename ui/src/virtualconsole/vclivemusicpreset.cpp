/*
  Q Light Controller Plus
  vclivemusicpreset.cpp

  Licensed under the Apache License, Version 2.0
*/

#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <QDebug>

#include <algorithm>

#include "vclivemusicpreset.h"
#include "qlcfile.h"
#include "vcwidget.h"

VCLiveMusicPreset::VCLiveMusicPreset(quint8 id)
    : m_id(id)
{
}

VCLiveMusicPreset::VCLiveMusicPreset(const VCLiveMusicPreset &preset)
{
    *this = preset;
}

VCLiveMusicPreset::~VCLiveMusicPreset()
{
}

VCLiveMusicPreset &VCLiveMusicPreset::operator=(const VCLiveMusicPreset &preset)
{
    if (this != &preset)
    {
        m_id = preset.m_id;
        m_name = preset.m_name;
        m_fixtures = preset.m_fixtures;
        m_settings = preset.m_settings;
        m_concept = preset.m_concept;
        m_keySequence = preset.m_keySequence;

        if (preset.m_inputSource.isNull() == false)
        {
            m_inputSource = QSharedPointer<QLCInputSource>(
                        new QLCInputSource(preset.m_inputSource->universe(),
                                           preset.m_inputSource->channel()));
            m_inputSource->setFeedbackValue(QLCInputFeedback::LowerValue,
                    preset.m_inputSource->feedbackValue(QLCInputFeedback::LowerValue));
            m_inputSource->setFeedbackValue(QLCInputFeedback::UpperValue,
                    preset.m_inputSource->feedbackValue(QLCInputFeedback::UpperValue));
        }
    }
    return *this;
}

bool VCLiveMusicPreset::operator<(const VCLiveMusicPreset &right) const
{
    return m_id < right.m_id;
}

bool VCLiveMusicPreset::compare(const VCLiveMusicPreset *left,
                                const VCLiveMusicPreset *right)
{
    return *left < *right;
}

LiveMusic::FixtureConfig *VCLiveMusicPreset::fixtureConfig(quint32 fixtureId)
{
    for (int i = 0; i < m_fixtures.size(); i++)
    {
        if (m_fixtures[i].fixtureId == fixtureId)
            return &m_fixtures[i];
    }
    return NULL;
}

const LiveMusic::FixtureConfig *VCLiveMusicPreset::fixtureConfig(quint32 fixtureId) const
{
    for (int i = 0; i < m_fixtures.size(); i++)
    {
        if (m_fixtures[i].fixtureId == fixtureId)
            return &m_fixtures[i];
    }
    return NULL;
}

bool VCLiveMusicPreset::loadXML(QXmlStreamReader &root)
{
    if (root.name() != KXMLQLCVCLiveMusicPreset)
    {
        qWarning() << Q_FUNC_INFO << "Live Music preset node not found";
        return false;
    }

    const QXmlStreamAttributes attrs = root.attributes();
    if (attrs.hasAttribute(KXMLQLCVCLiveMusicPresetID))
        m_id = attrs.value(KXMLQLCVCLiveMusicPresetID).toString().toUInt();
    if (attrs.hasAttribute(KXMLQLCVCLiveMusicPresetName))
        m_name = attrs.value(KXMLQLCVCLiveMusicPresetName).toString();

    while (root.readNextStartElement())
    {
        if (root.name() == KXMLQLCVCLiveMusicFixture)
        {
            const QXmlStreamAttributes fAttrs = root.attributes();
            LiveMusic::FixtureConfig config;
            config.fixtureId = fAttrs.value(KXMLQLCVCLiveMusicFixtureID).toString().toUInt();
            config.allChannels = fAttrs.value(KXMLQLCVCLiveMusicAllChannels).toString() != KXMLQLCFalse;
            if (fAttrs.hasAttribute(KXMLQLCVCLiveMusicIntensityLimit))
                config.intensityLimit = fAttrs.value(KXMLQLCVCLiveMusicIntensityLimit).toString().toInt();
            if (fAttrs.hasAttribute(KXMLQLCVCLiveMusicMovementRange))
                config.movementRange = fAttrs.value(KXMLQLCVCLiveMusicMovementRange).toString().toInt();
            config.invertPan = fAttrs.value(KXMLQLCVCLiveMusicInvertPan).toString() == KXMLQLCTrue;
            config.invertTilt = fAttrs.value(KXMLQLCVCLiveMusicInvertTilt).toString() == KXMLQLCTrue;

            while (root.readNextStartElement())
            {
                if (root.name() == KXMLQLCVCLiveMusicChannel)
                    config.allowedChannels.insert(root.readElementText().toUInt());
                else
                    root.skipCurrentElement();
            }
            m_fixtures.append(config);
        }
        else if (root.name() == KXMLQLCVCLiveMusicSettings)
        {
            const QXmlStreamAttributes sAttrs = root.attributes();
            m_settings.style = sAttrs.value(KXMLQLCVCLiveMusicStyle).toString().toInt();
            m_settings.colorMode = sAttrs.value(KXMLQLCVCLiveMusicColorMode).toString().toInt();
            m_settings.movementStyle = sAttrs.value(KXMLQLCVCLiveMusicMovementStyle).toString().toInt();
            m_settings.energy = sAttrs.value(KXMLQLCVCLiveMusicEnergy).toString().toInt();
            m_settings.intensityLimit = sAttrs.value(KXMLQLCVCLiveMusicGlobalIntensity).toString().toInt();
            m_settings.movementRange = sAttrs.value(KXMLQLCVCLiveMusicGlobalMovement).toString().toInt();
            m_settings.allowColor = sAttrs.value(KXMLQLCVCLiveMusicAllowColor).toString() != KXMLQLCFalse;
            m_settings.allowMovement = sAttrs.value(KXMLQLCVCLiveMusicAllowMovement).toString() != KXMLQLCFalse;
            m_settings.allowStrobe = sAttrs.value(KXMLQLCVCLiveMusicAllowStrobe).toString() != KXMLQLCFalse;
            m_settings.allowGobo = sAttrs.value(KXMLQLCVCLiveMusicAllowGobo).toString() != KXMLQLCFalse;
            m_settings.allowPrism = sAttrs.value(KXMLQLCVCLiveMusicAllowPrism).toString() != KXMLQLCFalse;
            m_settings.allowBeam = sAttrs.value(KXMLQLCVCLiveMusicAllowBeam).toString() != KXMLQLCFalse;
            m_settings.allowSmoke = sAttrs.value(KXMLQLCVCLiveMusicAllowSmoke).toString() != KXMLQLCFalse;
            m_settings.changeBars = sAttrs.value(KXMLQLCVCLiveMusicChangeBars).toString().toInt();
            const QString primary = sAttrs.value(KXMLQLCVCLiveMusicPrimaryColor).toString();
            const QString secondary = sAttrs.value(KXMLQLCVCLiveMusicSecondaryColor).toString();
            if (primary.isEmpty() == false)
                m_settings.primaryColor = QColor(primary);
            if (secondary.isEmpty() == false)
                m_settings.secondaryColor = QColor(secondary);
            if (sAttrs.hasAttribute(KXMLQLCVCLiveMusicMaxStrobe))
                m_settings.maxStrobeSeconds = qBound(0.0,
                        sAttrs.value(KXMLQLCVCLiveMusicMaxStrobe).toString().toDouble(), 60.0);
            if (sAttrs.hasAttribute(KXMLQLCVCLiveMusicMaxFog))
                m_settings.maxFogSeconds = qBound(0.0,
                        sAttrs.value(KXMLQLCVCLiveMusicMaxFog).toString().toDouble(), 60.0);
            root.skipCurrentElement();
        }
        else if (root.name() == KXMLQLCVCLiveMusicConcept)
        {
            const QXmlStreamAttributes c = root.attributes();
            LiveMusicConceptSettings &cs = m_concept;
            cs.engine = c.value("Engine").toString().compare("Classic", Qt::CaseInsensitive) == 0
                    ? LiveMusicConceptSettings::EngineClassic : LiveMusicConceptSettings::EngineConcept;
            if (c.hasAttribute("Venue"))
            {
                const int v = MusicMode::venueFromName(c.value("Venue").toString());
                if (v >= 0)
                    cs.venue = v;
            }
            if (c.hasAttribute("Genre"))
            {
                const QString g = c.value("Genre").toString();
                cs.genreOverride = g.compare("AUTO", Qt::CaseInsensitive) == 0 ? -1 : MusicMode::genreFromText(g);
            }
            auto flag = [&c](const char *name, bool def)
            {
                return c.hasAttribute(QLatin1String(name)) ? c.value(QLatin1String(name)).toString() == KXMLQLCTrue : def;
            };
            cs.harmonic = flag("Harmonic", cs.harmonic);
            cs.expertFlash = flag("ExpertFlash", cs.expertFlash);
            cs.atmosphere = flag("Atmosphere", cs.atmosphere);
            cs.fogEnabled = flag("Fog", cs.fogEnabled);
            cs.localAudio = flag("LocalAudio", cs.localAudio);
            cs.variety = flag("Variety", cs.variety);
            cs.fullBlackout = flag("FullBlackout", cs.fullBlackout);
            cs.customDj = flag("CustomDJ", cs.customDj);
            if (c.hasAttribute("ExpertFlashHz"))
                cs.expertFlashHz = qBound(3.0, c.value("ExpertFlashHz").toString().toDouble(), 10.0);
            if (c.hasAttribute("EnergyBias"))
                cs.energyBias = qBound(-2, c.value("EnergyBias").toString().toInt(), 2);
            cs.paletteLock = c.value("Palette").toString();
            if (c.hasAttribute("DJX"))
                cs.djX = c.value("DJX").toString().toDouble();
            if (c.hasAttribute("DJY"))
                cs.djY = c.value("DJY").toString().toDouble();
            if (c.hasAttribute("AudienceSign"))
                cs.audienceSign = c.value("AudienceSign").toString().toDouble() < 0 ? -1.0 : 1.0;
            if (c.hasAttribute("EyeLow"))
                cs.eyeLow = c.value("EyeLow").toString().toDouble();
            if (c.hasAttribute("EyeHigh"))
                cs.eyeHigh = c.value("EyeHigh").toString().toDouble();
            while (root.readNextStartElement())
            {
                if (root.name() == KXMLQLCVCLiveMusicConceptRole)
                {
                    const QXmlStreamAttributes r = root.attributes();
                    const quint32 id = r.value("Fixture").toString().toUInt();
                    const int role = r.hasAttribute("Role") ? MusicMode::roleFromName(r.value("Role").toString()) : -1;
                    const int cls = r.hasAttribute("Class") ? MusicMode::fixtureClassFromName(r.value("Class").toString()) : 0;
                    if (role >= 0)
                        cs.roles.insert(id, role);
                    if (cls > 0)
                        cs.classes.insert(id, cls);
                }
                root.skipCurrentElement();
            }
        }
        else if (root.name() == KXMLQLCVCWidgetInput)
        {
            m_inputSource = VCWidget::getXMLInput(root);
            root.skipCurrentElement();
        }
        else if (root.name() == KXMLQLCVCWidgetKey)
        {
            m_keySequence = VCWidget::stripKeySequence(QKeySequence(root.readElementText()));
        }
        else
        {
            qWarning() << Q_FUNC_INFO << "Unknown Live Music preset tag:" << root.name().toString();
            root.skipCurrentElement();
        }
    }

    if (m_settings.changeBars < 1)
        m_settings.changeBars = 4;
    if (m_settings.changeBars > 16)
        m_settings.changeBars = 16;

    return true;
}

bool VCLiveMusicPreset::saveXML(QXmlStreamWriter *doc) const
{
    Q_ASSERT(doc != NULL);

    doc->writeStartElement(KXMLQLCVCLiveMusicPreset);
    doc->writeAttribute(KXMLQLCVCLiveMusicPresetID, QString::number(m_id));
    doc->writeAttribute(KXMLQLCVCLiveMusicPresetName, m_name);

    foreach (const LiveMusic::FixtureConfig &config, m_fixtures)
    {
        doc->writeStartElement(KXMLQLCVCLiveMusicFixture);
        doc->writeAttribute(KXMLQLCVCLiveMusicFixtureID, QString::number(config.fixtureId));
        doc->writeAttribute(KXMLQLCVCLiveMusicAllChannels,
                            config.allChannels ? KXMLQLCTrue : KXMLQLCFalse);
        doc->writeAttribute(KXMLQLCVCLiveMusicIntensityLimit,
                            QString::number(config.intensityLimit));
        doc->writeAttribute(KXMLQLCVCLiveMusicMovementRange,
                            QString::number(config.movementRange));
        doc->writeAttribute(KXMLQLCVCLiveMusicInvertPan,
                            config.invertPan ? KXMLQLCTrue : KXMLQLCFalse);
        doc->writeAttribute(KXMLQLCVCLiveMusicInvertTilt,
                            config.invertTilt ? KXMLQLCTrue : KXMLQLCFalse);
        if (config.allChannels == false)
        {
            QList<quint32> channels = config.allowedChannels.values();
            std::sort(channels.begin(), channels.end());
            foreach (quint32 channel, channels)
                doc->writeTextElement(KXMLQLCVCLiveMusicChannel, QString::number(channel));
        }
        doc->writeEndElement();
    }

    doc->writeStartElement(KXMLQLCVCLiveMusicSettings);
    doc->writeAttribute(KXMLQLCVCLiveMusicStyle, QString::number(m_settings.style));
    doc->writeAttribute(KXMLQLCVCLiveMusicColorMode, QString::number(m_settings.colorMode));
    doc->writeAttribute(KXMLQLCVCLiveMusicMovementStyle, QString::number(m_settings.movementStyle));
    doc->writeAttribute(KXMLQLCVCLiveMusicEnergy, QString::number(m_settings.energy));
    doc->writeAttribute(KXMLQLCVCLiveMusicGlobalIntensity, QString::number(m_settings.intensityLimit));
    doc->writeAttribute(KXMLQLCVCLiveMusicGlobalMovement, QString::number(m_settings.movementRange));
    doc->writeAttribute(KXMLQLCVCLiveMusicAllowColor, m_settings.allowColor ? KXMLQLCTrue : KXMLQLCFalse);
    doc->writeAttribute(KXMLQLCVCLiveMusicAllowMovement, m_settings.allowMovement ? KXMLQLCTrue : KXMLQLCFalse);
    doc->writeAttribute(KXMLQLCVCLiveMusicAllowStrobe, m_settings.allowStrobe ? KXMLQLCTrue : KXMLQLCFalse);
    doc->writeAttribute(KXMLQLCVCLiveMusicAllowGobo, m_settings.allowGobo ? KXMLQLCTrue : KXMLQLCFalse);
    doc->writeAttribute(KXMLQLCVCLiveMusicAllowPrism, m_settings.allowPrism ? KXMLQLCTrue : KXMLQLCFalse);
    doc->writeAttribute(KXMLQLCVCLiveMusicAllowBeam, m_settings.allowBeam ? KXMLQLCTrue : KXMLQLCFalse);
    doc->writeAttribute(KXMLQLCVCLiveMusicAllowSmoke, m_settings.allowSmoke ? KXMLQLCTrue : KXMLQLCFalse);
    doc->writeAttribute(KXMLQLCVCLiveMusicChangeBars, QString::number(m_settings.changeBars));
    if (m_settings.primaryColor.isValid())
        doc->writeAttribute(KXMLQLCVCLiveMusicPrimaryColor, m_settings.primaryColor.name());
    if (m_settings.secondaryColor.isValid())
        doc->writeAttribute(KXMLQLCVCLiveMusicSecondaryColor, m_settings.secondaryColor.name());
    doc->writeAttribute(KXMLQLCVCLiveMusicMaxStrobe,
                        QString::number(m_settings.maxStrobeSeconds, 'f', 2));
    doc->writeAttribute(KXMLQLCVCLiveMusicMaxFog,
                        QString::number(m_settings.maxFogSeconds, 'f', 2));
    doc->writeEndElement();

    const LiveMusicConceptSettings &cs = m_concept;
    doc->writeStartElement(KXMLQLCVCLiveMusicConcept);
    doc->writeAttribute("Engine", cs.engine == LiveMusicConceptSettings::EngineClassic ? "Classic" : "Concept");
    doc->writeAttribute("Venue", MusicMode::venueName(cs.venue));
    doc->writeAttribute("Genre", cs.genreOverride < 0 ? QString("AUTO") : MusicMode::genreName(cs.genreOverride));
    doc->writeAttribute("Harmonic", cs.harmonic ? KXMLQLCTrue : KXMLQLCFalse);
    doc->writeAttribute("ExpertFlash", cs.expertFlash ? KXMLQLCTrue : KXMLQLCFalse);
    doc->writeAttribute("ExpertFlashHz", QString::number(cs.expertFlashHz, 'f', 1));
    doc->writeAttribute("Atmosphere", cs.atmosphere ? KXMLQLCTrue : KXMLQLCFalse);
    doc->writeAttribute("Fog", cs.fogEnabled ? KXMLQLCTrue : KXMLQLCFalse);
    doc->writeAttribute("LocalAudio", cs.localAudio ? KXMLQLCTrue : KXMLQLCFalse);
    doc->writeAttribute("Variety", cs.variety ? KXMLQLCTrue : KXMLQLCFalse);
    doc->writeAttribute("FullBlackout", cs.fullBlackout ? KXMLQLCTrue : KXMLQLCFalse);
    doc->writeAttribute("EnergyBias", QString::number(cs.energyBias));
    if (cs.paletteLock.isEmpty() == false)
        doc->writeAttribute("Palette", cs.paletteLock);
    doc->writeAttribute("CustomDJ", cs.customDj ? KXMLQLCTrue : KXMLQLCFalse);
    doc->writeAttribute("DJX", QString::number(cs.djX, 'f', 3));
    doc->writeAttribute("DJY", QString::number(cs.djY, 'f', 3));
    doc->writeAttribute("AudienceSign", cs.audienceSign < 0 ? "-1" : "1");
    doc->writeAttribute("EyeLow", QString::number(cs.eyeLow, 'f', 2));
    doc->writeAttribute("EyeHigh", QString::number(cs.eyeHigh, 'f', 2));
    QList<quint32> ids = cs.roles.keys();
    for (quint32 id : cs.classes.keys())
        if (ids.contains(id) == false)
            ids << id;
    std::sort(ids.begin(), ids.end());
    for (quint32 id : ids)
    {
        doc->writeStartElement(KXMLQLCVCLiveMusicConceptRole);
        doc->writeAttribute("Fixture", QString::number(id));
        if (cs.roles.contains(id))
            doc->writeAttribute("Role", MusicMode::roleName(cs.roles.value(id)));
        if (cs.classes.contains(id))
            doc->writeAttribute("Class", MusicMode::fixtureClassName(cs.classes.value(id)));
        doc->writeEndElement();
    }
    doc->writeEndElement();

    if (m_inputSource.isNull() == false && m_inputSource->isValid())
        VCWidget::saveXMLInput(doc, m_inputSource);

    if (m_keySequence.isEmpty() == false)
        doc->writeTextElement(KXMLQLCVCWidgetKey, m_keySequence.toString());

    doc->writeEndElement();
    return true;
}
