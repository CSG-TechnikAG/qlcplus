/*
  Q Light Controller Plus
  vrinteraction.h

  Host-side VR selection, manipulation, snapping, truss/fixture tools and
  optimistic edit request state machine. The interaction layer never mutates
  scene data directly: committed actions emit EditRequest messages and wait for
  authoritative results from the main app.
*/

#ifndef VRINTERACTION_H
#define VRINTERACTION_H

#include <QHash>
#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <QVariantMap>
#include <QVector3D>
#include <QQuaternion>
#include <functional>

#include "scene/preview3dscene.h"
#include "lighting/fixturedescriptor.h"
#include "protocol/vrprotocol.h"

namespace preview3d
{
namespace vr
{

enum class VrObjectType
{
    None = 0,
    Truss,
    Fixture,
    TrussPort,
    Screen
};

struct VrSelection
{
    VrObjectType type = VrObjectType::None;
    int id = 0;
    int subPart = 0;

    bool isValid() const { return type != VrObjectType::None && id > 0; }
    bool operator==(const VrSelection &o) const
    {
        return type == o.type && id == o.id && subPart == o.subPart;
    }
    bool operator!=(const VrSelection &o) const { return !(*this == o); }
};

enum class VrDragKind
{
    None = 0,
    Grab,
    PlaneXY,
    AxisX,
    AxisY,
    AxisZ,
    RotateZ
};

enum class VrTool
{
    Select = 0,
    CreateTruss,
    Link,
    PlaceFixture,
    AlignEnvironment,
    Molleton,
    Screen,
    Screens = Screen
};

struct VrInteractionConfig
{
    double gridSnap = 0.25;
    int angleSnap = 15;
    double portSnapDistance = 0.25;
    bool haptics = true;
};

struct VrControllerFrame
{
    bool valid = false;
    QVector3D aimOrigin;
    QVector3D aimDirection = QVector3D(0, 1, 0);
    bool gripValid = false;
    QVector3D gripPos;
    QQuaternion gripRot;
    bool triggerDown = false;
    bool triggerPressed = false;
    bool triggerReleased = false;
    bool gripDown = false;
    bool gripPressed = false;
    bool gripReleased = false;
    bool cancelPressed = false;
    bool menuPressed = false;
};

struct VrInputFrame
{
    VrControllerFrame dominant;
    VrControllerFrame secondary;
    bool trackingValid = true;
    bool uiRayConsumed = false;
    double timeSeconds = 0.0;
};

struct VrGhostPreview
{
    bool active = false;
    bool isTruss = false;
    bool isScreen = false;
    int trussId = 0;
    int screenId = 0;
    FixturePlacementKey fixtureKey;
    QVector3D pos;
    QQuaternion rot;
    QVector3D size = QVector3D(0.3f, 0.3f, 0.3f);
    double length = 0.0;
    double yaw = 0.0;
    double pitch = 0.0;
    QColor color = QColor(120, 220, 255);
};

struct VrLinkPortPreview
{
    QVector3D pos;
    QVector3D direction = QVector3D(1, 0, 0);
    bool linked = false;
    bool hovered = false;
    bool source = false;
};

struct VrInteractionPreview
{
    VrSelection selected;
    VrSelection hover;
    VrTool tool = VrTool::Select;
    VrDragKind drag = VrDragKind::None;
    bool dragging = false;
    bool waiting = false;
    bool operateMode = false;
    bool trackingValid = true;
    bool hasNotice = false;
    bool noticeIsError = false;
    QString notice;
    bool lastResultValid = false;
    bool lastResultAccepted = false;
    quint64 lastResultTransaction = 0;
    QString lastResultReason;
    VrGhostPreview ghost;
    bool hasEnvironmentPreview = false;
    EnvironmentDesc environmentPreview;
    int hoverMolleton = -1;
    QList<VrLinkPortPreview> linkPorts;
};

class VrInteraction
{
public:
    VrInteraction();

    void reset();
    void setScene(const Preview3DScene &scene,
                  const QHash<quint32, FixtureDescriptor> &descriptors = QHash<quint32, FixtureDescriptor>());
    const Preview3DScene &scene() const { return m_scene; }

    void setConfig(const VrInteractionConfig &config) { m_config = config; }
    const VrInteractionConfig &config() const { return m_config; }
    void setOperateMode(bool on);
    bool isOperateMode() const { return m_operateMode; }
    void setTool(VrTool tool);
    VrTool tool() const { return m_tool; }
    void setCreateTrussParams(const TrussPiece &prototype) { m_trussPrototype = prototype; }
    void setCreateScreenParams(const ScreenDesc &screen) { m_screenPrototype = screen; }
    const ScreenDesc &createScreenParams() const { return m_screenPrototype; }
    void setPlaceFixtureId(quint32 fixtureId) { m_placeFixtureId = fixtureId; }
    quint32 placeFixtureId() const { return m_placeFixtureId; }
    void setSnap(double gridSize, int angleDegrees);
    void setNotice(const QString &text, bool error);
    void clearSelection();
    bool select(const VrSelection &selection);
    void setSelectionInternal(const VrSelection &selection) { m_selected = selection; }

    void processInput(const VrInputFrame &frame);
    bool takeRequest(EditRequestMessage &request);
    int pendingRequestCount() const { return m_pending.size(); }
    void deliverEditResult(const EditResultMessage &result);
    void handleRequestTimeout(quint64 transactionId,
                              const QString &reason = QStringLiteral("timeout"));

    bool pick(const QVector3D &origin, const QVector3D &direction,
              VrSelection &selection, bool includePorts = true) const;
    bool raySurfaceHit(const QVector3D &origin, const QVector3D &direction,
                       QVector3D &hit, QVector3D &normal, bool *hitTruss = nullptr) const;
    QVector3D snapPosition(const QVector3D &position) const;
    double snapAngleDeg(double degrees) const;
    double snapTrussAngleDeg(double degrees) const;
    QVector3D selectionCenter(const VrSelection &selection) const;
    void selectionOutline(const VrSelection &selection, QVector3D &center,
                          QVector3D &halfExtents, QQuaternion &orientation) const;

    void beginGrab();
    void beginGrabWithTrigger();
    void beginGizmoDrag(VrDragKind kind);
    void updateDragGrip(const QVector3D &gripWorldPos);
    void updateDragRay(const QVector3D &origin, const QVector3D &direction);
    void commitDrag();
    void cancelDrag(const QString &reason = QString());
    bool isDragging() const { return m_drag != VrDragKind::None; }

    bool requestUndo();
    bool requestRedo();
    bool requestDeleteSelection();
    bool requestUnlinkTruss(int trussId, int port);
    bool requestPlaceOnFloor(int trussId);
    bool requestSetTrussProperties(int trussId, const QVariantMap &properties);
    bool requestMoveTruss(int trussId, const QVector3D &pos);
    bool requestRotateTruss(int trussId, double yawDeg);
    bool requestPlaceFixture(quint32 fixtureId, const QVector3D &pos,
                             double yaw, double pitch);
    bool requestSetFixtureProperties(const FixturePlacementKey &key,
                                     const QVariantMap &properties);
    bool requestRemoveFixture(const FixturePlacementKey &key);
    bool requestMoveScreen(int screenId, const QVector3D &pos);
    bool requestRotateScreen(int screenId, double yawDeg, double pitchDeg = qQNaN());
    bool requestSetScreenProperties(int screenId, const QVariantMap &properties);
    bool requestAddScreen(const ScreenDesc &screen);
    bool requestRemoveScreen(int screenId);
    bool requestSetScreensEnabled(bool enabled);
    bool requestCreateTruss(const TrussPiece &prototype, const QVector3D &pos,
                            double yaw, int snapTrussId = -1, int snapPort = -1,
                            bool snapToGrid = true);
    bool requestCreateTrussOriented(const TrussPiece &prototype, const QVector3D &pos,
                                    const QQuaternion &rotation);
    bool requestCreateTrussLinked(const TrussPiece &prototype, const QVector3D &pos,
                                  const QQuaternion &rotation,
                                  int hostId, int hostPort);
    bool requestLinkPorts(int aId, int aPort, int bId, int bPort);
    bool requestSetEnvironment(const EnvironmentDesc &environment);
    bool requestSetMolleton(int side, bool enabled);

    void setEnvironmentRaycastCallback(
            std::function<bool(const QVector3D &, const QVector3D &,
                               QVector3D &, QVector2D &)> callback)
    {
        m_environmentRaycast = callback;
    }
    void setEnvironmentAlignModelPoint(const QVector2D &modelLocalPoint);
    void setEnvironmentAlignRealPoint(const QVector2D &roomCenterRelativePoint);
    void cancelEnvironmentAlignment();
    int environmentAlignPointCount() const { return m_alignCount; }
    static bool solveEnvironmentAlignment(const QVector2D &modelA, const QVector2D &modelB,
                                          const QVector2D &realA, const QVector2D &realB,
                                          double &yawDeg, QVector2D &offset);

    VrInteractionPreview preview() const;

private:
    const TrussPiece *findTruss(int id) const;
    const FixturePlacement *findPlacement(const FixturePlacementKey &key) const;
    const FixturePlacement *findFixture(quint32 fixtureId) const;
    const ScreenDesc *findScreen(int id) const;
    bool pickPort(const QVector3D &origin, const QVector3D &direction,
                  VrSelection &out, double &bestScore, bool includeLinked = false) const;
    bool portIsLinked(const VrSelection &selection) const;
    bool pickTruss(const QVector3D &origin, const QVector3D &direction,
                   VrSelection &out, double &bestScore) const;
    bool pickFixture(const QVector3D &origin, const QVector3D &direction,
                     VrSelection &out, double &bestScore) const;
    bool pickScreen(const QVector3D &origin, const QVector3D &direction,
                    VrSelection &out, double &bestScore) const;
    bool pickGizmo(const QVector3D &origin, const QVector3D &direction,
                   VrDragKind &kind) const;
    int pickMolleton(const QVector3D &origin, const QVector3D &direction) const;
    VrDragKind gizmoHit(const VrSelection &selection, const QVector3D &center,
                        const QVector3D &origin, const QVector3D &direction) const;
    quint64 sendRequest(const QString &commandType, const QVariantMap &params);
    void updateCreateGhost(const VrInputFrame &frame);
    void updateCreateDraw(const VrInputFrame &frame);
    void cancelCreateDraw();
    void updatePlaceGhost(const VrInputFrame &frame);
    void updateScreenGhost(const VrInputFrame &frame);
    void updateDragAim(const QVector3D &origin, const QVector3D &direction);
    void updateGripAimRotation(const QVector3D &origin, const QVector3D &direction);
    QString trussTypeNameForRequest(const TrussPiece &prototype) const;

    Preview3DScene m_scene;
    QHash<quint32, FixtureDescriptor> m_descriptors;
    VrInteractionConfig m_config;
    bool m_operateMode = false;
    bool m_trackingValid = true;
    VrTool m_tool = VrTool::Select;
    TrussPiece m_trussPrototype;
    ScreenDesc m_screenPrototype;
    quint32 m_placeFixtureId = 0;
    VrSelection m_selected;
    VrSelection m_hover;
    int m_hoverMolleton = -1;
    VrDragKind m_drag = VrDragKind::None;
    VrSelection m_dragSelection;
    QVector3D m_dragStartPos;
    QVector3D m_dragPos;
    QQuaternion m_dragRot;
    QVector3D m_dragOffset;
    QVector3D m_dragGripStart;
    QVector3D m_lastGripPos;
    bool m_lastGripValid = false;
    QVector3D m_dragStartRayPoint;
    double m_dragStartAngle = 0.0;
    bool m_rotateRayValid = false;
    double m_rotateRayStartAngle = 0.0;
    bool m_grabWithTrigger = false;
    int m_dragHand = 0;
    bool m_everTracked = false;
    QString m_trackingNotice;           //!< shown while tracking is lost
    bool m_dragAimValid = false;
    bool m_dragAimMoved = false;        //!< a click stays a click until the pointer really moves
    QVector3D m_dragAimOriginStart;
    QVector3D m_dragAimDirStart;
    QVector3D m_dragAimOffset;
    float m_dragAimDistance = 0.0f;
    QVector3D m_dragAimLastOrigin;
    QVector3D m_dragAimLastDir;
    bool m_gripRotateMode = false;
    double m_gripStartYaw = 0.0;
    double m_gripAimStartAngle = 0.0;
    bool m_gripAimValid = false;
    QVector3D m_gripAimLastOrigin;
    QVector3D m_gripAimLastDir;
    QVector3D m_lastAimOrigin;
    QVector3D m_lastAimDir = QVector3D(0, 1, 0);
    bool m_lastAimValid = false;
    VrGhostPreview m_ghost;
    bool m_ghostForDrag = false;
    bool m_createDrawing = false;
    bool m_createDrawMoved = false;
    VrGhostPreview m_createInitialGhost;
    QVector3D m_createDrawStart;
    QVector3D m_createDrawPortOrigin;
    QVector3D m_createDrawPortDir;
    int m_createDrawHost = 0;
    int m_createDrawPort = -1;
    double m_createDrawProjectionRef = 0.0;
    VrSelection m_linkSource;
    bool m_hasLinkSource = false;
    std::function<bool(const QVector3D &, const QVector3D &,
                       QVector3D &, QVector2D &)> m_environmentRaycast;
    bool m_envPreviewActive = false;
    EnvironmentDesc m_envPreview;
    quint64 m_envTransaction = 0;
    bool m_envDragging = false;
    QVector3D m_envDragStartHit;
    QVector3D m_envDragStartOffset;
    void updateEnvironmentDrag(const VrInputFrame &frame);
    void cancelEnvironmentDrag(const QString &reason = QString());
    QVector2D m_alignModel[2];
    QVector2D m_alignReal[2];
    bool m_alignHasModel = false;
    bool m_alignHasReal = false;
    int m_alignCount = 0;
    QList<EditRequestMessage> m_requests;
    QSet<quint64> m_pending;
    quint64 m_nextTransactionId = 0;
    quint64 m_dragTransaction = 0;
    QString m_notice;
    bool m_noticeError = false;
    bool m_lastResultValid = false;
    bool m_lastResultAccepted = false;
    quint64 m_lastResultTx = 0;
    QString m_lastResultReason;
};

} // namespace vr
} // namespace preview3d

#endif // VRINTERACTION_H
