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

} // namespace TutorialUtils

#endif // TUTORIALUTILS_H
