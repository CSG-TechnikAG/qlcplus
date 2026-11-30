/*
  Q Light Controller Plus
  tutorialutils.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QStringList>
#include <QSet>
#include <QColor>

#include "tutorialutils.h"
#include "fixture.h"
#include "qlcfixturedef.h"
#include "qlcfixturemode.h"
#include "qlcchannel.h"
#include "scene.h"
#include "scenevalue.h"

namespace TutorialUtils
{

QString kindId(FixtureKind kind)
{
    switch (kind)
    {
    case FixtureKind::Dimmer:     return QStringLiteral("dimmer");
    case FixtureKind::LED:        return QStringLiteral("led");
    case FixtureKind::MovingHead: return QStringLiteral("movingHead");
    default:                      return QStringLiteral("dimmer");
    }
}

bool fixtureMatchesKind(Fixture *fixture, FixtureKind kind)
{
    if (fixture == NULL)
        return false;

    switch (kind)
    {
    case FixtureKind::Dimmer:
        return fixture->type() == QLCFixtureDef::Dimmer;
    case FixtureKind::LED:
        return fixture->type() == QLCFixtureDef::ColorChanger
            || fixture->type() == QLCFixtureDef::LEDBarBeams
            || fixture->type() == QLCFixtureDef::LEDBarPixels
            || fixture->type() == QLCFixtureDef::Strobe
            || fixture->type() == QLCFixtureDef::Flower;
    case FixtureKind::MovingHead:
        return fixture->type() == QLCFixtureDef::MovingHead;
    default:
        return false;
    }
}

bool isFineChannel(const QLCChannel *channel)
{
    return channel != NULL && channel->controlByte() == QLCChannel::LSB;
}

int findChannelByPreset(Fixture *fixture, int preset, int group, bool allowFine)
{
    if (fixture == NULL)
        return -1;

    for (quint32 i = 0; i < fixture->channels(); i++)
    {
        const QLCChannel *channel = fixture->channel(i);
        if (channel == NULL)
            continue;
        if (allowFine == false && isFineChannel(channel) == true)
            continue;
        if (channel->preset() != preset)
            continue;
        if (group != QLCChannel::NoGroup && channel->group() != group)
            continue;
        return int(i);
    }

    return -1;
}

int intensityChannel(Fixture *fixture)
{
    if (fixture == NULL)
        return -1;

    int index = findChannelByPreset(fixture, QLCChannel::IntensityMasterDimmer);
    if (index >= 0)
        return index;

    index = findChannelByPreset(fixture, QLCChannel::IntensityDimmer);
    if (index >= 0)
        return index;

    /* Generic dimmers have no preset, only the Intensity group */
    for (quint32 i = 0; i < fixture->channels(); i++)
    {
        const QLCChannel *channel = fixture->channel(i);
        if (channel != NULL && channel->group() == QLCChannel::Intensity
            && isFineChannel(channel) == false)
            return int(i);
    }

    return -1;
}

int colourChannel(Fixture *fixture, const QString &role)
{
    if (fixture == NULL)
        return -1;

    const QString r = role.toLower();
    int preset = QLCChannel::Custom;
    if (r == "red")        preset = QLCChannel::IntensityRed;
    else if (r == "green") preset = QLCChannel::IntensityGreen;
    else if (r == "blue")  preset = QLCChannel::IntensityBlue;
    else if (r == "white") preset = QLCChannel::IntensityWhite;
    else if (r == "amber") preset = QLCChannel::IntensityAmber;
    else if (r == "uv")    preset = QLCChannel::IntensityUV;

    if (preset != QLCChannel::Custom)
        return findChannelByPreset(fixture, preset);

    /* Fall back to the colour name inside the channel name */
    for (quint32 i = 0; i < fixture->channels(); i++)
    {
        const QLCChannel *channel = fixture->channel(i);
        if (channel != NULL && channel->name().toLower().contains(r))
            return int(i);
    }

    return -1;
}

QList<int> colourChannels(Fixture *fixture)
{
    QList<int> list;
    const QStringList roles = QStringList() << "red" << "green" << "blue"
                                            << "white" << "amber" << "uv";
    for (const QString &role : roles)
    {
        const int idx = colourChannel(fixture, role);
        if (idx >= 0)
            list.append(idx);
    }
    return list;
}

QPair<int, int> panTiltChannels(Fixture *fixture)
{
    QPair<int, int> pair(-1, -1);
    if (fixture == NULL)
        return pair;

    pair.first = findChannelByPreset(fixture, QLCChannel::PositionPan);
    if (pair.first < 0)
        pair.first = findChannelByPreset(fixture, QLCChannel::Custom, QLCChannel::Pan);

    pair.second = findChannelByPreset(fixture, QLCChannel::PositionTilt);
    if (pair.second < 0)
        pair.second = findChannelByPreset(fixture, QLCChannel::Custom, QLCChannel::Tilt);

    return pair;
}

QStringList fixtureSlotNames(FixtureKind kind)
{
    switch (kind)
    {
    case FixtureKind::LED:
        return QStringList() << QStringLiteral("Left LED 1")
                             << QStringLiteral("Left LED 2")
                             << QStringLiteral("Left LED 3")
                             << QStringLiteral("Right LED 1")
                             << QStringLiteral("Right LED 2")
                             << QStringLiteral("Right LED 3");
    case FixtureKind::MovingHead:
        return QStringList() << QStringLiteral("Front Moving Head 1")
                             << QStringLiteral("Front Moving Head 2");
    case FixtureKind::Dimmer:
    default:
        return QStringList() << QStringLiteral("Front Dimmer 1")
                             << QStringLiteral("Front Dimmer 2")
                             << QStringLiteral("Front Dimmer 3");
    }
}

int expectedChannels(FixtureKind kind)
{
    switch (kind)
    {
    case FixtureKind::LED:        return 8;
    case FixtureKind::MovingHead: return 16;
    case FixtureKind::Dimmer:
    default:                      return 1;
    }
}

int sceneValue(const Scene *scene, quint32 fixtureId, int channel)
{
    if (scene == NULL || channel < 0)
        return -1;

    for (const SceneValue &value : scene->values())
    {
        if (value.fxi == fixtureId && int(value.channel) == channel)
            return int(value.value);
    }
    return -1;
}

bool sceneFixtureColour(const Scene *scene, Fixture *fixture, QColor &colour)
{
    if (scene == NULL || fixture == NULL)
        return false;

    const int red = colourChannel(fixture, QStringLiteral("red"));
    const int green = colourChannel(fixture, QStringLiteral("green"));
    const int blue = colourChannel(fixture, QStringLiteral("blue"));
    if (red < 0 || green < 0 || blue < 0)
        return false;

    const int r = sceneValue(scene, fixture->id(), red);
    const int g = sceneValue(scene, fixture->id(), green);
    const int b = sceneValue(scene, fixture->id(), blue);
    if (r < 0 || g < 0 || b < 0)
        return false;

    colour = QColor(r, g, b);
    return true;
}

bool sceneFixtureIntensityOn(const Scene *scene, Fixture *fixture)
{
    if (scene == NULL || fixture == NULL)
        return false;

    const int channel = intensityChannel(fixture);
    if (channel < 0)
        return true;
    return sceneValue(scene, fixture->id(), channel) > 0;
}

bool sceneHasColour(const Scene *scene, const QList<Fixture *> &fixtures,
                    const QColor &colour, int tolerance)
{
    if (scene == NULL || fixtures.isEmpty())
        return false;

    for (Fixture *fixture : fixtures)
    {
        QColor actual;
        if (sceneFixtureColour(scene, fixture, actual) == false)
            return false;
        if (sceneFixtureIntensityOn(scene, fixture) == false)
            return false;
        if (qAbs(actual.red() - colour.red()) > tolerance ||
            qAbs(actual.green() - colour.green()) > tolerance ||
            qAbs(actual.blue() - colour.blue()) > tolerance)
            return false;
    }
    return true;
}

bool sceneHasColourVariation(const Scene *scene, const QList<Fixture *> &fixtures)
{
    if (scene == NULL || fixtures.isEmpty())
        return false;

    QSet<QRgb> colours;
    for (Fixture *fixture : fixtures)
    {
        QColor actual;
        if (sceneFixtureColour(scene, fixture, actual) == false)
            return false;
        if (sceneFixtureIntensityOn(scene, fixture) == false)
            return false;
        colours.insert(actual.rgb());
    }
    return colours.count() >= 2;
}

bool sceneDimmersOn(const Scene *scene, const QList<Fixture *> &fixtures)
{
    if (scene == NULL || fixtures.isEmpty())
        return false;

    for (Fixture *fixture : fixtures)
    {
        const int channel = intensityChannel(fixture);
        if (channel < 0 || sceneValue(scene, fixture->id(), channel) <= 0)
            return false;
    }
    return true;
}

bool sceneHasHeadPosition(const Scene *scene, const QList<Fixture *> &fixtures)
{
    if (scene == NULL || fixtures.isEmpty())
        return false;

    for (Fixture *fixture : fixtures)
    {
        const QPair<int, int> channels = panTiltChannels(fixture);
        if (channels.first < 0 || channels.second < 0)
            return false;
        if (sceneValue(scene, fixture->id(), channels.first) < 0 ||
            sceneValue(scene, fixture->id(), channels.second) < 0)
            return false;
    }
    return true;
}

} // namespace TutorialUtils
