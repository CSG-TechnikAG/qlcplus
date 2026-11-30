/*
  Q Light Controller Plus
  tutorialprogress.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QCoreApplication>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonValue>
#include <QSaveFile>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QDebug>

#include "tutorialprogress.h"

#define TUTORIAL_PROGRESS_VERSION 8

bool TutorialChapterProgress::isStepCompleted(const QString &stepId) const
{
    return completedSteps.contains(stepId);
}

void TutorialChapterProgress::markStepCompleted(const QString &stepId)
{
    if (stepId.isEmpty() == false && completedSteps.contains(stepId) == false)
        completedSteps.append(stepId);
}

int TutorialChapterProgress::completedCount() const
{
    return completedSteps.count();
}

TutorialProgress::TutorialProgress()
    : m_lastStep(0)
{
    m_filePath = defaultFilePath();
}

QString TutorialProgress::defaultFilePath()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (base.isEmpty() == true)
        base = QDir::homePath() + QStringLiteral("/.qlcplus");
    return base + QStringLiteral("/tutorial/progress.json");
}

void TutorialProgress::setFilePath(const QString &path)
{
    m_filePath = path;
}

QString TutorialProgress::filePath() const
{
    return m_filePath;
}

bool TutorialProgress::load()
{
    m_chapters.clear();
    m_lastChapter.clear();
    m_lastStep = 0;

    QFile file(m_filePath);
    if (file.exists() == false)
        return false;

    if (file.open(QIODevice::ReadOnly) == false)
    {
        qWarning() << "[Tutorial] Unable to open progress file" << m_filePath;
        return false;
    }

    const QByteArray data = file.readAll();
    file.close();

    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError || doc.isObject() == false)
    {
        qWarning() << "[Tutorial] Invalid progress file:" << error.errorString();
        return false;
    }

    const QJsonObject root = doc.object();
    const int fileVersion = root.value("version").toInt(0);
    if (fileVersion <= 0)
    {
        qWarning() << "[Tutorial] Progress file has no version, starting fresh";
        return false;
    }
    if (fileVersion != TUTORIAL_PROGRESS_VERSION)
    {
        /* The JSON schema has stayed compatible while chapters and steps were
         * added. Keep older progress instead of discarding it; the manager
         * clamps step indices and restores the associated project state. */
        qWarning() << "[Tutorial] Migrating progress file version" << fileVersion;
    }

    m_lastChapter = root.value("lastChapter").toString();
    m_lastStep = root.value("lastStep").toInt(0);

    const QJsonObject chapters = root.value("chapters").toObject();
    for (auto it = chapters.constBegin(); it != chapters.constEnd(); ++it)
    {
        const QJsonObject obj = it.value().toObject();
        TutorialChapterProgress progress;
        progress.currentStep = obj.value("currentStep").toInt(0);
        progress.completed = obj.value("completed").toBool(false);
        progress.skipped = obj.value("skipped").toBool(false);
        const QJsonArray steps = obj.value("completedSteps").toArray();
        for (const QJsonValue &value : steps)
        {
            const QString stepId = value.toString();
            if (stepId.isEmpty() == false)
                progress.completedSteps.append(stepId);
        }
        m_chapters.insert(it.key(), progress);
    }

    return true;
}

bool TutorialProgress::save() const
{
    const QFileInfo info(m_filePath);
    QDir dir = info.absoluteDir();
    if (dir.exists() == false && dir.mkpath(".") == false)
    {
        qWarning() << "[Tutorial] Unable to create progress directory" << dir.absolutePath();
        return false;
    }

    QJsonObject root;
    root.insert("version", TUTORIAL_PROGRESS_VERSION);
    root.insert("lastChapter", m_lastChapter);
    root.insert("lastStep", m_lastStep);

    QJsonObject chapters;
    for (auto it = m_chapters.constBegin(); it != m_chapters.constEnd(); ++it)
    {
        QJsonObject obj;
        obj.insert("currentStep", it.value().currentStep);
        obj.insert("completed", it.value().completed);
        obj.insert("skipped", it.value().skipped);
        QJsonArray steps;
        for (const QString &stepId : it.value().completedSteps)
            steps.append(stepId);
        obj.insert("completedSteps", steps);
        chapters.insert(it.key(), obj);
    }
    root.insert("chapters", chapters);

    QSaveFile file(m_filePath);
    if (file.open(QIODevice::WriteOnly) == false)
    {
        qWarning() << "[Tutorial] Unable to write progress file" << m_filePath;
        return false;
    }

    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (file.commit() == false)
    {
        qWarning() << "[Tutorial] Unable to commit progress file" << m_filePath;
        return false;
    }

    return true;
}

TutorialChapterProgress TutorialProgress::chapter(const QString &chapterId) const
{
    return m_chapters.value(chapterId, TutorialChapterProgress());
}

void TutorialProgress::setChapter(const QString &chapterId, const TutorialChapterProgress &progress)
{
    m_chapters.insert(chapterId, progress);
}

void TutorialProgress::resetChapter(const QString &chapterId)
{
    m_chapters.remove(chapterId);
}

void TutorialProgress::resetAll()
{
    m_chapters.clear();
    m_lastChapter.clear();
    m_lastStep = 0;
}

QString TutorialProgress::lastChapter() const
{
    return m_lastChapter;
}

int TutorialProgress::lastStep() const
{
    return m_lastStep;
}

void TutorialProgress::setLastPosition(const QString &chapterId, int step)
{
    m_lastChapter = chapterId;
    m_lastStep = step;
}

int TutorialProgress::percent(const QString &chapterId, int stepCount) const
{
    if (stepCount <= 0)
        return 0;
    const int completed = chapter(chapterId).completedCount();
    return qBound(0, (completed * 100) / stepCount, 100);
}
