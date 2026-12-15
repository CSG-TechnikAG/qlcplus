/*
  Q Light Controller Plus
  tutorialfixturefactory.h

  Creates the example fixtures used by the interactive tutorial. Kept separate
  from the UI so the logic is easy to reuse and test.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef TUTORIALFIXTUREFACTORY_H
#define TUTORIALFIXTUREFACTORY_H

#include <QString>

#include "tutorialutils.h"

class QLCFixtureDef;
class QLCFixtureMode;
class Fixture;
class Doc;

namespace TutorialFixtureFactory
{

/** Brand/manufacturer and model of the fixture definition a tutorial family
 *  uses. The generic dimmer is the special definition "Generic / Generic". */
QString definitionManufacturer(TutorialUtils::FixtureKind kind);
QString definitionModel(TutorialUtils::FixtureKind kind);
QString definitionModeName(TutorialUtils::FixtureKind kind);

/** Find the fixture definition/mode used for the given tutorial family.
 *  Returns false if the definition is not installed. */
bool definitionForKind(Doc *doc, TutorialUtils::FixtureKind kind,
                       QLCFixtureDef **def, QLCFixtureMode **mode,
                       QString *modeName = NULL);

/** First free contiguous DMX address in universe 0. */
quint32 firstFreeAddress(Doc *doc, int channels);

/** Create and add a fixture to the document. Returns NULL on failure.
 *  The caller takes no ownership: Doc owns the fixture. */
Fixture *addFixture(Doc *doc, TutorialUtils::FixtureKind kind,
                    const QString &name, QString *error = NULL);

/** Add every logical lamp slot that is still missing, so the tutorial stage
 *  ends up with 3 dimmers, 6 LEDs and 2 moving heads.
 *  Returns the number of fixtures actually added. */
int addRemainingExampleLamps(Doc *doc);

} // namespace TutorialFixtureFactory

#endif // TUTORIALFIXTUREFACTORY_H
