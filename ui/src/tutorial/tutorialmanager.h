/*
  Q Light Controller Plus
  tutorialmanager.h

  The interactive tutorial controller. It owns the step state machine, the
  validation rules, progress persistence and the floating UI (overlay and 3D
  popout). The tutorial content lives in tutorialcontent.cpp, so new chapters
  can be added without touching this class.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at
      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef TUTORIALMANAGER_H
#define TUTORIALMANAGER_H

#include <QObject>
#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <QPointer>
#include <functional>

#include "tutorialtypes.h"
#include "tutorialprogress.h"
#include "tutorialutils.h"

class TutorialOverlay;
class Tutorial3DPanel;
class TutorialStartDialog;
class TutorialOverlayData;
class AddFixture;
class MainShell;
class QTimer;
class App;
class Doc;
class Fixture;
class ConsoleChannel;
class Scene;
class VCButton;
class QWidget;

class TutorialManager final : public QObject
{
    Q_OBJECT

public:
    TutorialManager(App *app, Doc *doc, MainShell *shell, QObject *parent = NULL);
    ~TutorialManager();

    /** The active tutorial controller, if any. */
    static TutorialManager *instance();

    /** Open the chapter/level selection dialog. */
    void showStartDialog();

    /** Decorate the Add Fixture dialog and install tutorial validation while
     *  the current step asks the user to create a specific lamp. */
    void prepareAddFixtureDialog(AddFixture *dialog);

    /** Start (or resume) a chapter by id. Returns false if the user cancelled
     *  the save prompt or the chapter is not implemented. */
    bool startChapter(const QString &chapterId, bool restart, int stepIndex = -1);

    /** Hide the tutorial but keep the current step for later. */
    void pauseTutorial();

    /** Leave the tutorial completely and save the current progress. */
    void stopTutorial();

    bool isActive() const;
    int currentChapterIndex() const;
    int currentStepIndex() const;
    QString currentChapterId() const;
    QString currentStepId() const;

    const QList<Tutorial::Chapter> &chapters() const;
    TutorialProgress &progress();

    /** Where the tutorial project is stored. */
    static QString tutorialWorkspacePath();

    /** Used by the unit tests to exercise the validation helpers without a
     *  running UI. Returns the channel index or -1. */
    static int channelIndexForRole(Fixture *fixture, const QString &role);

signals:
    void tutorialStarted(const QString &chapterId);
    void tutorialFinished(const QString &chapterId);
    void tutorialPaused(const QString &chapterId);
    void stepChanged(int chapterIndex, int stepIndex);
    void progressChanged();

private slots:
    void slotPoll();
    void slotFixtureAdded(quint32 id);
    void slotFixtureRemoved(quint32 id);
    void slotModeChanged(int mode);
    void slotProjectSaved(const QString &fileName, bool saveAs);
    void slotCameraMoved();
    void slotNextRequested();
    void slotBackRequested();
    void slotSkipRequested();
    void slotActionRequested();
    void slotCloseRequested();
    void slotResetProgress();
    void slotFunctionStarted(quint32 id);
    void slotFunctionStopped(quint32 id);
    void slotBlackoutChanged(bool state);
    void slotControlAttemptedWithoutOperate();

private:
    bool prepareWorkspace(bool restart);
    void configureStage();
    void addTutorialTruss();
    void saveTutorialWorkspace(bool autosave);
    void saveProgress();
    void enterStep();
    void advanceStep();
    void applySkippedStepEffect(Tutorial::Step *step);
    void evaluateStep();
    void updateOverlay(bool force = false);
    void markCurrentStepCompleted();
    void finishChapter(bool skipped);
    void hideFloatingUi();
    bool fixtureDeletionAllowed(quint32 id);
    void showFixtureDeletionWarning();

    bool validatorSatisfied();
    void updateRuntimeSamples();
    bool allTrackedChannelsReset() const;

    Fixture *trackedFixture(TutorialUtils::FixtureKind kind) const;
    int countFixtures(TutorialUtils::FixtureKind kind) const;
    QString nextFreeSlotName(TutorialUtils::FixtureKind kind) const;
    bool slotNameUsed(const QString &name) const;
    QString fixtureValidationProblem() const;
    QString validateAddFixtureDialog(AddFixture *dialog) const;
    void captureFixtureNames();
    void normalizeTutorialFixtures();
    void layoutTutorialFixtures();
    void trackFixture(quint32 id);
    void placeFixture(Fixture *fixture);
    void addExampleFixtures();

    TutorialOverlayData buildOverlayData(bool &canContinue);
    void show3DPanel(bool show);

    QWidget *resolveTarget(const QString &key);
    QList<QWidget *> resolveTargets(const QString &key);
    QWidget *targetForFixtureConsole(TutorialUtils::FixtureKind kind);
    QWidget *targetForFixtureChannel(TutorialUtils::FixtureKind kind, bool reset);
    QWidget *targetForFixtureSlider(TutorialUtils::FixtureKind kind);
    QWidget *targetForFixtureValueInput(TutorialUtils::FixtureKind kind);
    QWidget *targetForFixtureRoleSlider(TutorialUtils::FixtureKind kind, const QString &role);
    QWidget *targetForFixtureRolePreset(TutorialUtils::FixtureKind kind, const QString &role);
    void applyTutorialInputLocks();
    void clearTutorialInputLocks();

    /* Chapter 2 / scene and Virtual Console helpers */
    QList<Fixture *> fixturesOfKind(TutorialUtils::FixtureKind kind) const;
    QList<Fixture *> slotFixtures(TutorialUtils::FixtureKind kind) const;
    QList<Fixture *> leftLeds() const;
    QList<Fixture *> rightLeds() const;
    QList<Scene *> scenes() const;
    Scene *sceneForKey(const QString &key) const;
    Scene *sceneForStep(const Tutorial::Step *step) const;
    QStringList sceneKeysForStep(const Tutorial::Step *step) const;
    Scene *findScene(const std::function<bool(Scene *)> &predicate) const;
    Scene *createSceneForKey(const QString &key, bool *changed);
    VCButton *findButtonForFunction(quint32 functionId) const;
    VCButton *findControlButton(int action) const;
    VCButton *createButtonForFunction(quint32 functionId, const QString &caption, bool *changed);
    VCButton *createControlButton(int action, const QString &caption, bool *changed);
    void watchVirtualConsoleButtons();
    void ensureTutorialState();
    void ensureKindCount(TutorialUtils::FixtureKind kind, int count, bool *changed);
    void ensureComboFixtures(bool *changed);
    void layoutCombinationFixtures();
    void updatePlaybackSamples();

    bool addCombinationFixtures();

    QString ui(const QString &en, const QString &de) const;
    QString statusText();
    QString placeholderText(const QString &text) const;
    Tutorial::Step *currentStep();

    App *m_app;
    Doc *m_doc;
    MainShell *m_shell;

    QList<Tutorial::Chapter> m_chapters;
    TutorialProgress m_progress;

    TutorialOverlay *m_overlay;
    Tutorial3DPanel *m_3dPanel;
    TutorialStartDialog *m_startDialog;
    QTimer *m_pollTimer;

    bool m_active;
    bool m_revisit;
    int m_chapterIndex;
    int m_stepIndex;
    bool m_overlayShownForStep;
    QString m_overlayStatus;
    QList<QPointer<QWidget>> m_overlayTargets;
    QPointer<ConsoleChannel> m_lockedChannel;
    bool m_lockedSliderEnabled;
    bool m_lockedInputEnabled;
    bool m_lockedPresetEnabled;
    QMap<QString, int> m_stepStartValues;

    QString m_workspacePath;
    QMap<TutorialUtils::FixtureKind, quint32> m_tutorialFixtures;
    QMap<TutorialUtils::FixtureKind, QString> m_fixtureNames;
    QMap<TutorialUtils::FixtureKind, int> m_fixtureBaseline;

    QString m_expectedSlotName;
    int m_expectedChannels;
    quint32 m_expectedAddress;
    TutorialUtils::FixtureKind m_expectedKind;

    bool m_operateVisited;
    bool m_operateWarning;
    bool m_projectSaved;
    bool m_cameraMoved;
    bool m_manualActionDone;
    QString m_invalidFixtureMessage;
    bool m_fixtureDeletionWarned;
    bool m_deletionBlockActive;
    bool m_suppressDeletionWarning;
    QSet<QString> m_ledColourStates;
    QSet<QString> m_movingHeadStates;

    bool m_repairingState;
    QSet<VCButton *> m_watchedButtons;
    QSet<quint32> m_runningSceneIds;
    bool m_playbackActiveSeen;
    bool m_playbackStoppedSeen;
    bool m_blackoutOnSeen;
    bool m_blackoutOffSeen;
    bool m_stopAllClicked;
    bool m_anySceneRunningSeen;
};

#endif // TUTORIALMANAGER_H
