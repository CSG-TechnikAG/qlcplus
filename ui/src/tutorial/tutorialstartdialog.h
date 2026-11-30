/*
  Q Light Controller Plus
  tutorialstartdialog.h

  Level/chapter selection for the interactive tutorial, with a progress bar
  for every level.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at
      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef TUTORIALSTARTDIALOG_H
#define TUTORIALSTARTDIALOG_H

#include <QList>
#include <QString>

#include "appdialog.h"

class QVBoxLayout;

struct TutorialStartStep
{
    int index = 0;
    QString title;
    bool completed = false;
};

struct TutorialStartChapter
{
    QString id;
    QString title;
    QString subtitle;
    int completedSteps = 0;
    int totalSteps = 0;
    int currentStep = 0;
    QList<TutorialStartStep> steps;
    bool completed = false;
    bool skipped = false;
    bool implemented = true;
    bool inProgress = false;
    bool current = false;
};

class TutorialStartDialog final : public AppDialog
{
    Q_OBJECT

public:
    explicit TutorialStartDialog(const QList<TutorialStartChapter> &chapters,
                                 QWidget *parent = NULL);

signals:
    void startRequested(const QString &chapterId, bool restart, int stepIndex);
    void resetProgressRequested();

private:
    void addChapterCard(QVBoxLayout *layout, const TutorialStartChapter &chapter);

    QList<TutorialStartChapter> m_chapters;
};

#endif // TUTORIALSTARTDIALOG_H
