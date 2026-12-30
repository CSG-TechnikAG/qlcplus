/*
  Q Light Controller Plus
  vrinteraction_test.h
*/

#ifndef VRINTERACTION_TEST_H
#define VRINTERACTION_TEST_H

#include <QObject>

class VrInteraction_Test final : public QObject
{
    Q_OBJECT

private slots:
    void panelInputAndRendering();
    void panelRayIntersection();
    void hostUiCommandsAndDisabledStates();
    void originRigMovementTurnAndStageStep();
    void interactionSelectionGrabRollbackAndTimeout();
    void interactionGizmoSnappingAndTrackingLoss();
    void interactionTrussTools();
    void interactionLinkedOutlineTriggerDragAndDrawing();
    void interactionFixtureToolsAndModeLock();
    void environmentAlignmentCoarseDragAndTwoPoint();
    void overlayPaintsPanelsControllersAndGhost();
    void hostSceneZeroDmxStaysDarkAndBeamToggle();
    void stageMolletonToolOverlayAndHostFrame();
    void screensSnapshotToolHostFrameAndMenus();
    void aimingDragAndGripRotationAllObjects();
    void trussJunctionAndJointGeometry();
    void settingsTabsAndFpsTarget();
    void handsAndControllerModelsRender();
    void steadyPointer();
    void handGestures();
    void airStickAndPanelAnchor();
    void clickDoesNotMoveObject();
    void vrSmoothAnimationPass();
};

#endif
