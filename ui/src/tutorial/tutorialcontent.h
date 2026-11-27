/*
  Q Light Controller Plus
  tutorialcontent.h

  The built-in tutorial chapters. Chapter 1 is the complete walkthrough
  implemented for this feature; chapters 2 and 3 are listed as locked levels
  so the level system can grow without changing the engine.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef TUTORIALCONTENT_H
#define TUTORIALCONTENT_H

#include <QList>
#include <QString>

#include "tutorialtypes.h"

namespace TutorialContent
{

/** All chapters, in display order. */
QList<Tutorial::Chapter> chapters();

/** Convenience lookup by chapter id. */
int indexOfChapter(const QString &id);

/** True when the current program language is German. */
bool isGermanLanguage();

/** Pick the English or German string depending on the program language. */
QString text(const Tutorial::Text &value);

} // namespace TutorialContent

#endif // TUTORIALCONTENT_H
