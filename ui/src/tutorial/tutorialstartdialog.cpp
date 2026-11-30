/*
  Q Light Controller Plus
  tutorialstartdialog.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at
      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QProgressBar>
#include <QScrollArea>
#include <QFrame>
#include <QFont>
#include <QComboBox>
#include <QLabel>

#include "tutorialstartdialog.h"
#include "tutorialcontent.h"
#include "appcard.h"
#include "appicons.h"
#include "theme.h"

TutorialStartDialog::TutorialStartDialog(const QList<TutorialStartChapter> &chapters,
                                         QWidget *parent)
    : AppDialog(TutorialContent::isGermanLanguage()
                    ? QStringLiteral("Interaktives Tutorial")
                    : QStringLiteral("Interactive tutorial"),
                parent)
    , m_chapters(chapters)
{
    setHeaderIcon("sparkles", 26);
    setSubtitle(TutorialContent::isGermanLanguage()
        ? QStringLiteral("Lerne QLC+ Schritt für Schritt. Dein Fortschritt wird automatisch gespeichert.")
        : QStringLiteral("Learn QLC+ step by step. Your progress is saved automatically."));
    setMinimumSize(680, 560);

    QPushButton *close = closeButton();
    close->setObjectName("tutorialDialogClose");
    close->setText(TutorialContent::isGermanLanguage() ? QStringLiteral("Schließen")
                                                        : QStringLiteral("Close"));
    close->setProperty("uiRole", "secondary");

    QScrollArea *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    QWidget *contents = new QWidget(scroll);
    QVBoxLayout *layout = new QVBoxLayout(contents);
    layout->setContentsMargins(0, 0, 4, 0);
    layout->setSpacing(12);

    QLabel *intro = new QLabel(contents);
    intro->setObjectName("tutorialIntro");
    intro->setWordWrap(true);
    intro->setText(TutorialContent::isGermanLanguage()
        ? QStringLiteral("Wähle ein Kapitel und einen Einstiegspunkt. Kapitel 1 und 2 sind vollständig verfügbar; Kapitel 3 folgt.")
        : QStringLiteral("Choose a chapter and a starting point. Chapters 1 and 2 are fully available; chapter 3 is coming next."));
    layout->addWidget(intro);

    for (const TutorialStartChapter &chapter : m_chapters)
        addChapterCard(layout, chapter);

    layout->addStretch(1);
    scroll->setWidget(contents);
    contentLayout()->addWidget(scroll, 1);

    QPushButton *reset = addFooterButton(
        TutorialContent::isGermanLanguage() ? QStringLiteral("Fortschritt zurücksetzen")
                                            : QStringLiteral("Reset progress"),
        false, true);
    reset->setObjectName("tutorialResetButton");
    connect(reset, &QPushButton::clicked, this, [this]()
    {
        emit resetProgressRequested();
        accept();
    });
}

void TutorialStartDialog::addChapterCard(QVBoxLayout *layout, const TutorialStartChapter &chapter)
{
    const bool german = TutorialContent::isGermanLanguage();

    AppCard *card = new AppCard(this);
    card->setObjectName("tutorialChapterCard");
    card->setTitle(chapter.title);
    card->setSubtitle(chapter.subtitle);

    QVBoxLayout *cardLayout = card->contentLayout();
    cardLayout->setSpacing(8);

    if (chapter.implemented == false)
    {
        QHBoxLayout *lockRow = new QHBoxLayout();
        lockRow->setSpacing(8);

        QLabel *lockIcon = new QLabel(card);
        lockIcon->setObjectName("tutorialChapterLockIcon");
        lockIcon->setPixmap(AppIcons::pixmap("lock", 18,
                                             Theme::instance()->color(Theme::Danger)));
        lockRow->addWidget(lockIcon);

        QLabel *locked = new QLabel(card);
        locked->setObjectName("tutorialChapterLockedText");
        locked->setText(german ? QStringLiteral("Demnächst verfügbar")
                               : QStringLiteral("Coming soon"));
        lockRow->addWidget(locked);
        lockRow->addStretch(1);
        cardLayout->addLayout(lockRow);

        QPushButton *button = new QPushButton(german ? QStringLiteral("Gesperrt")
                                                     : QStringLiteral("Locked"), card);
        button->setObjectName("tutorialChapterLocked");
        button->setIcon(AppIcons::icon("lock", 16, AppIcons::Destructive));
        button->setEnabled(false);
        button->setMinimumHeight(34);
        cardLayout->addWidget(button, 0, Qt::AlignRight);
        layout->addWidget(card);
        return;
    }

    QHBoxLayout *statusRow = new QHBoxLayout();
    statusRow->setSpacing(8);

    QLabel *status = new QLabel(card);
    status->setObjectName("tutorialChapterStatus");
    QString statusText;
    if (chapter.completed == true)
        statusText = german ? QStringLiteral("Abgeschlossen")
                            : QStringLiteral("Completed");
    else if (chapter.skipped == true)
        statusText = german ? QStringLiteral("Übersprungen")
                            : QStringLiteral("Skipped");
    else if (chapter.inProgress == true)
        statusText = german ? QStringLiteral("Angefangen")
                            : QStringLiteral("In progress");
    else
        statusText = german ? QStringLiteral("Noch nicht gestartet")
                            : QStringLiteral("Not started");
    status->setText(statusText);
    statusRow->addWidget(status);
    statusRow->addStretch(1);

    QLabel *count = new QLabel(card);
    count->setObjectName("tutorialChapterCount");
    count->setText(QString("%1 / %2").arg(chapter.completedSteps).arg(chapter.totalSteps));
    statusRow->addWidget(count);
    cardLayout->addLayout(statusRow);

    QProgressBar *bar = new QProgressBar(card);
    bar->setObjectName("tutorialChapterProgress");
    bar->setRange(0, qMax(1, chapter.totalSteps));
    bar->setValue(qBound(0, chapter.completedSteps, qMax(1, chapter.totalSteps)));
    bar->setTextVisible(false);
    bar->setFixedHeight(10);
    cardLayout->addWidget(bar);

    QPushButton *start = new QPushButton(card);
    start->setObjectName("tutorialChapterStart");
    start->setProperty("uiRole", "primary");
    start->setMinimumHeight(34);
    start->setMinimumWidth(240);

    QComboBox *stepCombo = NULL;
    if (chapter.steps.isEmpty() == false)
    {
        QLabel *stepLabel = new QLabel(card);
        stepLabel->setObjectName("tutorialChapterStepLabel");
        stepLabel->setText(german ? QStringLiteral("Start bei:")
                                  : QStringLiteral("Start at:"));
        cardLayout->addWidget(stepLabel);

        stepCombo = new QComboBox(card);
        stepCombo->setObjectName("tutorialChapterStep");
        for (const TutorialStartStep &step : chapter.steps)
        {
            QString text = QString("%1. %2").arg(step.index + 1).arg(step.title);
            if (step.completed == true)
                text += german ? QStringLiteral("  ✓") : QStringLiteral("  ✓");
            stepCombo->addItem(text, step.index);
        }

        int defaultIndex = 0;
        if (chapter.inProgress == true)
            defaultIndex = qBound(0, chapter.currentStep, chapter.steps.count() - 1);
        stepCombo->setCurrentIndex(defaultIndex);
        cardLayout->addWidget(stepCombo);
    }

    bool restart = false;
    if (chapter.completed == true || chapter.skipped == true)
    {
        start->setText(german ? QStringLiteral("Ab gewähltem Schritt wiederholen")
                              : QStringLiteral("Replay from selected step"));
        restart = true;
    }
    else if (chapter.completedSteps > 0)
    {
        start->setText(german ? QStringLiteral("Bei gewähltem Schritt fortsetzen")
                              : QStringLiteral("Continue at selected step"));
    }
    else
    {
        start->setText(german ? QStringLiteral("Bei gewähltem Schritt starten")
                              : QStringLiteral("Start at selected step"));
    }

    const QString chapterId = chapter.id;
    connect(start, &QPushButton::clicked, this, [this, chapterId, restart, stepCombo]()
    {
        emit startRequested(chapterId, restart,
                            stepCombo != NULL ? stepCombo->currentData().toInt() : -1);
        accept();
    });

    cardLayout->addWidget(start, 0, Qt::AlignRight);
    layout->addWidget(card);
}
