/*
  Q Light Controller Plus
  preview3d.h

  "3D Preview" main tab: a live 3D view of the room and stage. The geometry is
  read from the Stage Geometry model, which mirrors the Fixture Monitor setup
  fields, so the view adapts to size changes in real time.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef PREVIEW3D_H
#define PREVIEW3D_H

#include <QWidget>
#include <QSharedPointer>
#include <QMap>
#include <QList>

#include "preview3drenderbackend.h"
#include "environment/environmentasset.h"
#include "vr/vrsettings.h"
#include "vr/vrsupervisor.h"

#define KXMLQLCPreview3D          QStringLiteral("Preview3D")

class Preview3DView;
class TrussPanel;
class TrussScene;
class FixturePanel;
class ScreenPanel;
class FixtureScene;
class QLabel;
class QToolBar;
class QAction;
class QSplitter;
class QComboBox;
class QDoubleSpinBox;
class QXmlStreamReader;
class QXmlStreamWriter;
class Doc;
class Preview3DRenderBackend;
class Preview3DCommands;
class Preview3DEnvironmentDialog;
class QTimer;
class AppSegmentedControl;
namespace preview3d { class EnvironmentImportJob; }

/** @addtogroup ui_preview3d UI
 * @{
 */

class Preview3D final : public QWidget
{
    Q_OBJECT

public:
    Preview3D(QWidget *parent, Doc *doc);
    ~Preview3D();

    /** The (single) 3D Preview tab, or NULL. */
    static Preview3D *instance();

    /** The truss model (for tests / other views). */
    TrussScene *trussScene() const { return m_trussScene; }
    /** The fixture model (for tests / other views). */
    FixtureScene *fixtureScene() const { return m_fixtureScene; }
    /** The command/undo controller adapter (for tests / other views). */
    Preview3DCommands *editCommands() const { return m_editCommands; }

    bool undo();
    bool redo();

    /** Warning set when a project with a newer Preview3D schema was loaded. */
    QString schemaWarning() const { return m_schemaWarning; }
    bool loadHadNewerSchema() const { return m_newerSchema; }

    /** Start from scratch. */
    void clearContents();

    /** Show the DJ booth where the current Live Music preset has it. */
    void refreshBooth();

    /** D2: Design-mode Live preview toggle (default off). */
    bool isLivePreviewEnabled() const;
    void setLivePreviewEnabled(bool on);

    /** Environment dialog/state accessors (for tests and integrations). */
    Preview3DEnvironmentDialog *environmentDialog() const { return m_environmentDialog; }
    void showEnvironmentDialog();
    QSharedPointer<const preview3d::EnvironmentAsset> environmentAsset() const { return m_environmentAsset; }
    QString environmentFallbackNotice() const { return m_environmentFallbackNotice; }
    preview3d::EnvironmentDesc environmentDescriptor() const;

    /** VR supervisor/settings accessors (for tests and integrations). */
    preview3d::vr::VrSupervisor *vrSupervisor() const { return m_vrSupervisor; }
    preview3d::vr::VrSettings vrSettings() const { return m_vrSettings; }
    void applyVrSettings(const preview3d::vr::VrSettings &settings,
                         bool persistGlobal = true,
                         bool markDocument = true);
    QAction *vrAction() const { return m_vrAction; }
    QByteArray buildVrSceneSnapshot() const;

    /*********************************************************************
     * Load & Save
     *********************************************************************/
    bool loadXML(QXmlStreamReader &root);
    bool saveXML(QXmlStreamWriter *doc) const;

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private slots:
    void slotGeometryChanged();
    void slotFit();
    void slotReset();
    void slotGridToggled(bool on);
    void slotBeamPreviewToggled(bool on);
    void slotLivePreviewToggled(bool on);
    void slotTrussToggled(bool on);
    void slotFixtureToggled(bool on);
    void slotScreensToggled(bool on);
    void slotPanelSelectorChanged(int index);
    void slotBoothMoved(double x, double y);
    void slotTrussSceneChanged();
    void slotFixtureSceneChanged();
    void slotScreenSceneChanged();
    void slotRendererChanged(int index);
    void slotScreenSizeChanged(int index);
    void slotSettings();
    void slotCapturePreview();
    void slotUndo();
    void slotRedo();
    void slotEnvironment();
    void slotEnvironmentEdited(const preview3d::EnvironmentDesc &environment);
    void slotEnvironmentApplyRequested(const preview3d::EnvironmentDesc &environment,
                                       const QByteArray &assetBytes,
                                       const QString &linkedPath,
                                       const QString &linkedHash);
    void slotVrToggled();
    void slotVrSnapshotFlush();
    void slotVrSceneChanged();
    void slotVrLiveChanged();
    void slotVrEditRequest(const preview3d::vr::EditRequestMessage &request);
    void updateUndoActions();
    void updateSceneExtensions();

private:
    void refresh();
    /** The pictures for the screens in the view cost time: only while it is visible. */
    void updateScreenPictures();
    void applyRenderSettings(const Preview3DRenderSettings &settings);
    void rebuildRenderBackend();
    void updateRenderStatus();
    QString diagnosticsText() const;
    void refreshEnvironment();
    void refreshEnvironmentDialogState();
    void setActivePanel(int panel);
    QString sceneInfoText() const;
    void updateVrUi();
    void cancelEnvironmentJob();
    void startLinkedEnvironmentImport(const preview3d::EnvironmentDesc &environment,
                                      const QString &resolvedPath,
                                      const QString &rawHash);
    QString projectDirectory() const;
    QString resolveLinkedPath(const QString &path) const;

    static Preview3D *s_instance;
    Doc *m_doc;
    bool m_loading;
    Preview3DView *m_view;
    TrussPanel *m_trussPanel;
    TrussScene *m_trussScene;
    FixturePanel *m_fixturePanel;
    FixtureScene *m_fixtureScene;
    ScreenPanel *m_screenPanel;
    QComboBox *m_screenSizeCombo;       //!< resolution of the pictures on the displays
    QSplitter *m_splitter;
    QLabel *m_renderStatusLabel;
    QToolBar *m_toolbar;
    AppSegmentedControl *m_panelSelector = NULL;
    int m_activePanel = 0;
    QAction *m_fitAction;
    QAction *m_resetAction;
    QAction *m_gridAction;
    QAction *m_beamPreviewAction;
    QAction *m_livePreviewAction;
    QAction *m_trussAction;
    QAction *m_fixtureAction;
    QAction *m_boothAction;
    QAction *m_screenAction;
    QAction *m_settingsAction;
    QComboBox *m_rendererCombo;
    QAction *m_environmentAction = NULL;
    Preview3DCommands *m_editCommands = NULL;
    Preview3DEnvironmentDialog *m_environmentDialog = NULL;
    QSharedPointer<const preview3d::EnvironmentAsset> m_environmentAsset;
    preview3d::vr::VrSupervisor *m_vrSupervisor = NULL;
    preview3d::vr::VrSettings m_vrSettings;
    QAction *m_vrAction = NULL;
    QTimer *m_vrSnapshotTimer = NULL;
    QMap<quint64, preview3d::vr::EditResultMessage> m_vrEditResults;
    QList<quint64> m_vrEditOrder;
    preview3d::EnvironmentDesc m_environmentApplied;
    QString m_environmentFallbackNotice;
    QString m_loadedEnvironmentHash;
    QString m_loadedEnvironmentNotice;
    preview3d::EnvironmentImportJob *m_environmentJob = NULL;
    QString m_environmentJobPath;
    QString m_environmentJobHash;
    QString m_environmentJobExpectedHash;
    quint64 m_environmentGeneration = 0;
    bool m_environmentRefreshing = false;
    QString m_schemaWarning;
    bool m_newerSchema = false;
    mutable bool m_allowNewerSchemaSave = false;
    QAction *m_undoAction = NULL;
    QAction *m_redoAction = NULL;
    Preview3DRenderSettings m_renderSettings;
    Preview3DRenderBackend *m_renderBackend;
    Preview3DRenderer m_activeRenderer;
    QString m_renderDiagnostic;
};

/** @} */

#endif // PREVIEW3D_H
