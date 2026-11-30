/*
  Q Light Controller Plus
  tutorialutils.h

  Pure helper functions shared by the tutorial engine, its UI and its tests.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef TUTORIALUTILS_H
#define TUTORIALUTILS_H

#include <QString>
#include <QList>
#include <QPair>

#include "qlcchannel.h"

class Fixture;
class Scene;
class QColor;

namespace TutorialUtils
{

/** The three fixture families used in chapter 1. */
enum class FixtureKind
{
    Dimmer = 0,
    LED,
    MovingHead
};

QString kindId(FixtureKind kind);

/** True when the fixture belongs to the requested tutorial family. */
bool fixtureMatchesKind(Fixture *fixture, FixtureKind kind);

/** Index of the first channel matching the given preset, or -1.
 *  When $group is not NoGroup the channel group is checked as well. */
int findChannelByPreset(Fixture *fixture, int preset,
                        int group = QLCChannel::NoGroup, bool allowFine = false);

/** Index of the main intensity channel (dimmer / master dimmer). */
int intensityChannel(Fixture *fixture);

/** Index of a colour channel by role ("red", "green", "blue", "white"...). */
int colourChannel(Fixture *fixture, const QString &role);

/** All colour channels of the fixture, in the order red/green/blue/white/
 *  amber/UV. Only available channels are returned. */
QList<int> colourChannels(Fixture *fixture);

/** Index of the main pan and tilt channels. -1 when not available. */
QPair<int, int> panTiltChannels(Fixture *fixture);

/** True when the channel is the fine (LSB) part of a 16bit pair. */
bool isFineChannel(const QLCChannel *channel);

/** Logical slot names for a fixture family, in placement order.
 *  These names are used by the tutorial instead of random names, so they
 *  always match the automatic 3D placement. */
QStringList fixtureSlotNames(FixtureKind kind);

/** Number of DMX channels the tutorial expects for a fixture family. */
int expectedChannels(FixtureKind kind);

/** Scene value for a fixture channel, or -1 when the channel is not stored. */
int sceneValue(const Scene *scene, quint32 fixtureId, int channel);

/** Read the RGB colour stored for a fixture in a scene. Returns false when
 *  one of the three channels is missing. */
bool sceneFixtureColour(const Scene *scene, Fixture *fixture, QColor &colour);

/** True when the fixture's intensity channel is on in the scene. Fixtures
 *  without an intensity channel are considered on. */
bool sceneFixtureIntensityOn(const Scene *scene, Fixture *fixture);

/** True when all fixtures have the requested colour and are switched on. */
bool sceneHasColour(const Scene *scene, const QList<Fixture *> &fixtures,
                    const QColor &colour, int tolerance = 30);

/** True when all fixtures have a colour set, are switched on and at least two
 *  distinct colours are used. */
bool sceneHasColourVariation(const Scene *scene, const QList<Fixture *> &fixtures);

/** True when every fixture's intensity channel is above zero. */
bool sceneDimmersOn(const Scene *scene, const QList<Fixture *> &fixtures);

/** True when every fixture has both pan and tilt stored in the scene. */
bool sceneHasHeadPosition(const Scene *scene, const QList<Fixture *> &fixtures);

} // namespace TutorialUtils

#endif // TUTORIALUTILS_H
