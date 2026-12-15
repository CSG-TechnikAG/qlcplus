/*
  Q Light Controller Plus - Unit test
  tutorial_test.h

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at
      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef TUTORIAL_TEST_H
#define TUTORIAL_TEST_H

#include <QObject>
#include <QStringList>

#include <QtTest>

class Doc;

class Tutorial_Test final : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();

    void chapterContent();
    void languageSelection();
    void deterministicNames();
    void fixtureDefinitions();
    void fixtureModelLabel();

    void progressRoundTrip();
    void progressMigration();
    void progressCorruptFile();
    void progressReset();

    void fixtureFactory();
    void deletionGuard();
    void sceneHelpers();
    void liveBeamState();
    void startDialogCards();
    void startDialogLightButtons();
    void tutorialPanelActions();

private:
    Doc *m_doc;
    QStringList m_createdFiles;
};

#endif // TUTORIAL_TEST_H
