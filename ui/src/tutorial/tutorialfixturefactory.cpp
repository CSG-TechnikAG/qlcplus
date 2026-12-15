/*
  Q Light Controller Plus
  tutorialfixturefactory.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QDebug>

#include "tutorialfixturefactory.h"
#include "doc.h"
#include "fixture.h"
#include "qlcfixturedef.h"
#include "qlcfixturedefcache.h"
#include "qlcfixturemode.h"

#define TUTORIAL_UNIVERSE 0

namespace TutorialFixtureFactory
{

QString definitionManufacturer(TutorialUtils::FixtureKind kind)
{
    switch (kind)
    {
    case TutorialUtils::FixtureKind::LED:
    case TutorialUtils::FixtureKind::MovingHead:
        return QStringLiteral("Varytec");
    case TutorialUtils::FixtureKind::Dimmer:
    default:
        return QStringLiteral("Generic");
    }
}

QString definitionModel(TutorialUtils::FixtureKind kind)
{
    switch (kind)
    {
    case TutorialUtils::FixtureKind::LED:
        return QStringLiteral("LED Typhoon PAR Outdoor (12x10)");
    case TutorialUtils::FixtureKind::MovingHead:
        return QStringLiteral("Hero Spot 90");
    case TutorialUtils::FixtureKind::Dimmer:
    default:
        return QStringLiteral("Generic");
    }
}

QString definitionModeName(TutorialUtils::FixtureKind kind)
{
    switch (kind)
    {
    case TutorialUtils::FixtureKind::LED:
        return QStringLiteral("8 channel");
    case TutorialUtils::FixtureKind::MovingHead:
        return QStringLiteral("16 Channel");
    case TutorialUtils::FixtureKind::Dimmer:
    default:
        return QString();
    }
}

bool definitionForKind(Doc *doc, TutorialUtils::FixtureKind kind,
                       QLCFixtureDef **def, QLCFixtureMode **mode,
                       QString *modeName)
{
    if (def != NULL)
        *def = NULL;
    if (mode != NULL)
        *mode = NULL;
    if (modeName != NULL)
        modeName->clear();

    if (doc == NULL || doc->fixtureDefCache() == NULL)
        return false;

    if (kind == TutorialUtils::FixtureKind::Dimmer)
        return false; // generic dimmers are generated on the fly

    const QString manufacturer = definitionManufacturer(kind);
    const QString model = definitionModel(kind);
    const QString wantedMode = definitionModeName(kind);

    QLCFixtureDef *fixtureDef = doc->fixtureDefCache()->fixtureDef(manufacturer, model);
    if (fixtureDef == NULL)
    {
        qWarning() << "[Tutorial] Fixture definition not found:" << manufacturer << model;
        return false;
    }

    QLCFixtureMode *fixtureMode = fixtureDef->mode(wantedMode);
    if (fixtureMode == NULL)
    {
        const QList<QLCFixtureMode *> modes = fixtureDef->modes();
        if (modes.isEmpty() == true)
            return false;
        fixtureMode = modes.first();
    }

    if (def != NULL)
        *def = fixtureDef;
    if (mode != NULL)
        *mode = fixtureMode;
    if (modeName != NULL)
        *modeName = fixtureMode->name();

    return true;
}

quint32 firstFreeAddress(Doc *doc, int channels)
{
    if (doc == NULL || channels <= 0)
        return 0;

    for (quint32 addr = 0; addr + quint32(channels) <= 512; addr++)
    {
        bool free = true;
        for (int i = 0; i < channels; i++)
        {
            const quint32 absolute = (TUTORIAL_UNIVERSE * 512) + addr + quint32(i);
            if (doc->fixtureForAddress(absolute) != Fixture::invalidId())
            {
                free = false;
                break;
            }
        }

        if (free == true)
            return addr;
    }

    return 0;
}

Fixture *addFixture(Doc *doc, TutorialUtils::FixtureKind kind,
                    const QString &name, QString *error)
{
    if (doc == NULL)
    {
        if (error != NULL)
            *error = QStringLiteral("No document");
        return NULL;
    }

    Fixture *fixture = new Fixture(doc);
    fixture->setUniverse(TUTORIAL_UNIVERSE);

    if (kind == TutorialUtils::FixtureKind::Dimmer)
    {
        const int channels = 1;
        QLCFixtureDef *def = fixture->genericDimmerDef(channels);
        QLCFixtureMode *mode = fixture->genericDimmerMode(def, channels);
        fixture->setFixtureDefinition(def, mode);
    }
    else
    {
        QLCFixtureDef *def = NULL;
        QLCFixtureMode *mode = NULL;
        if (definitionForKind(doc, kind, &def, &mode) == false)
        {
            if (error != NULL)
                *error = QStringLiteral("Fixture definition not available");
            delete fixture;
            return NULL;
        }
        fixture->setFixtureDefinition(def, mode);
    }

    const quint32 address = firstFreeAddress(doc, fixture->channels());
    fixture->setAddress(address);
    fixture->setName(name);

    if (doc->addFixture(fixture) == false)
    {
        if (error != NULL)
            *error = QStringLiteral("Unable to add fixture to the document");
        delete fixture;
        return NULL;
    }

    return fixture;
}

int addRemainingExampleLamps(Doc *doc)
{
    if (doc == NULL)
        return 0;

    int added = 0;
    const QList<TutorialUtils::FixtureKind> kinds =
        QList<TutorialUtils::FixtureKind>() << TutorialUtils::FixtureKind::Dimmer
                                            << TutorialUtils::FixtureKind::LED
                                            << TutorialUtils::FixtureKind::MovingHead;

    for (TutorialUtils::FixtureKind kind : kinds)
    {
        const QStringList slotNames = TutorialUtils::fixtureSlotNames(kind);
        for (const QString &name : slotNames)
        {
            bool used = false;
            for (Fixture *fixture : doc->fixtures())
            {
                if (fixture->name().compare(name, Qt::CaseInsensitive) == 0)
                {
                    used = true;
                    break;
                }
            }
            if (used == true)
                continue;

            if (addFixture(doc, kind, name) != NULL)
                added++;
        }
    }

    return added;
}

} // namespace TutorialFixtureFactory
