/*
  Q Light Controller Plus
  tutorialprogress.h

  Persistent tutorial progress. The progress file is stored in the user's
  application data directory and is written automatically after every step.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef TUTORIALPROGRESS_H
#define TUTORIALPROGRESS_H

#include <QString>
#include <QStringList>
#include <QMap>

/** Progress of a single tutorial chapter/level. */
struct TutorialChapterProgress
{
    QStringList completedSteps;
    int currentStep = 0;
    bool completed = false;
    bool skipped = false;

    bool isStepCompleted(const QString &stepId) const;
    void markStepCompleted(const QString &stepId);
    int completedCount() const;
};

/** All persisted tutorial progress. */
class TutorialProgress
{
public:
    TutorialProgress();

    /** Default progress file location in the user's application data dir. */
    static QString defaultFilePath();

    /** Also used by tests to point the manager at a temporary file. */
    void setFilePath(const QString &path);
    QString filePath() const;

    bool load();
    bool save() const;

    TutorialChapterProgress chapter(const QString &chapterId) const;
    void setChapter(const QString &chapterId, const TutorialChapterProgress &progress);
    void resetChapter(const QString &chapterId);
    void resetAll();

    QString lastChapter() const;
    int lastStep() const;
    void setLastPosition(const QString &chapterId, int step);

    /** Percentage of completed steps, 0..100. */
    int percent(const QString &chapterId, int stepCount) const;

private:
    QString m_filePath;
    QMap<QString, TutorialChapterProgress> m_chapters;
    QString m_lastChapter;
    int m_lastStep;
};

#endif // TUTORIALPROGRESS_H
