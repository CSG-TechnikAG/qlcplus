/*
  Q Light Controller Plus
  preview3dview.h

  A lightweight, dependency-free 3D viewport for the "3D Preview" tab.
  It software-renders the room, the stage deck and the trusses with an orbit
  camera (rotate / pan / zoom) and auto-fits the room on first show.

  When the truss panel is active the viewport also handles truss interaction:
  dragging a piece moves it (linked pieces follow) and dragging from an
  attachment ring links two pieces together.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef PREVIEW3DVIEW_H
#define PREVIEW3DVIEW_H

#include <QWidget>
#include <QVector3D>
#include <QPointF>
#include <QPointer>
#include <QImage>
#include <QList>
#include <QColor>
#include <QString>
#include <QSize>
#include <QElapsedTimer>
#include <QTimer>

#include "preview3draster.h"
#include "preview3dsceneframe.h"
#include "preview3drenderbackend.h"
#include "collision/collisionworld.h"

class QPainter;
class TrussScene;
class FixtureScene;
class ScreenScene;
class Preview3DCommands;

/**
 * A small software 3D renderer used by the "3D Preview" tab.
 *
 * World frame (metres): x = right, y = forward, z = up. The stage plane is
 * z = 0 and the room floor is at z = -stageHeight, matching the Stage
 * Geometry model.
 *
 * Controls:
 *   - left drag                   -> orbit (yaw / pitch)
 *   - middle / right / shift drag -> pan
 *   - mouse wheel                 -> zoom
 *   - left drag on a truss        -> move it (panel active)
 *   - left drag from a ring       -> link two trusses (panel active)
 */
class Preview3DView final : public QWidget
{
    Q_OBJECT

public:
    explicit Preview3DView(QWidget *parent = NULL);
    ~Preview3DView();

    /** Room footprint + floor/top heights, and the stage footprint (metres). */
    void setScene(double roomX0, double roomX1,
                  double roomY0, double roomY1,
                  double zFloor, double zTop,
                  double stageX, double stageY);

    /** Re-fit the current room into the viewport (keeps the orientation). */
    void fitToRoom();
    /** Restore the default orientation and fit the room. */
    void resetView();

    bool isGridVisible() const { return m_showGrid; }
    void setGridVisible(bool on);

    /** Show static beams in design mode (operate mode always shows live beams). */
    void setBeamPreview(bool on);

    /** Trusses to render. */
    void setTrussScene(TrussScene *scene);
    /** Mark the static beam occluders as changed (truss edits/load). */
    void invalidateOccluders();

    /** Switch beam collision between the CPU BVH world (default) and the legacy capsule test. */
    void setBvhBeamCollision(bool on);
    bool bvhBeamCollision() const { return m_useBvhCollision; }
    /** Enable/disable truss picking, dragging and linking. */
    void setTrussInteractive(bool on);
    bool isTrussInteractive() const { return m_trussInteractive; }

    void setSelectedTruss(int id);
    int selectedTruss() const { return m_selectedId; }

    /** Route viewport edits through the command/undo controller. */
    void setEditCommands(Preview3DCommands *commands);
    /** Fixtures to render. */
    void setFixtureScene(FixtureScene *scene);

    /** Select the active render backend. NULL or a software backend keeps the
     *  direct software path. */
    void setRenderBackend(Preview3DRenderBackend *backend);

    /** Shadow/haze options used by GPU scene snapshots. */
    void setRenderSettings(const Preview3DRenderSettings &settings);
    /** Ambient base light level (0..1), independent from fixture output. */
    void setAmbientLevel(double level);
    /** Imported environment descriptor/model and fallback notice (empty = usable). */
    void setEnvironment(const preview3d::EnvironmentDesc &environment,
                        const QSharedPointer<const preview3d::EnvironmentAsset> &asset,
                        const QString &fallbackNotice);
    preview3d::EnvironmentDesc environmentDescriptor() const { return m_environment; }
    QString environmentNotice() const;
    /** Enable/disable fixture picking and dragging. */
    void setFixtureInteractive(bool on);
    bool isFixtureInteractive() const { return m_fixtureInteractive; }
    void setSelectedFixture(int id);
    int selectedFixture() const { return m_selectedFixture; }

    /** The DJ booth: middle of its front edge in metres. The DJ behind it looks
     *  to +y (\a audienceSign 1) or -y (-1). It can always be dragged. */
    void setBooth(const QPointF &front, double audienceSign, const QString &label = QString());
    void hideBooth();
    bool hasBooth() const { return m_boothVisible; }
    QPointF booth() const { return m_booth; }

    /** Screens of the visuals, drawn with the picture they show now. */
    void setScreenScene(ScreenScene *scene);
    void setScreenPicture(const QImage &picture);
    /** Enable/disable picking and dragging of screens. */
    void setScreenInteractive(bool on);
    void setSelectedScreen(int id);
    int selectedScreen() const { return m_selectedScreen; }

    /** Project a world point to widget coordinates (false if behind the camera). */
    bool worldToScreen(const QVector3D &world, QPointF &screen) const;

    /** Immutable snapshot consumed by GPU render backends (M1+). */
    Preview3DSceneFrame sceneFrame() const;

    /** Counters and timing from the last rendered frame (M0 baseline). */
    const Preview3DRenderStats &lastRenderStats() const { return m_lastRenderStats; }

    /** Camera state, for saving/restoring the view. */
    void camera(double &yaw, double &pitch, double &dist, QVector3D &target) const;
    void setCamera(double yaw, double pitch, double dist, const QVector3D &target);

    /** Where a beam stops: distance, world point and the surface normal. */
    struct BeamHit
    {
        double t = 0.0;
        QVector3D point;
        QVector3D normal = QVector3D(0.0, 0.0, 1.0);
    };
    BeamHit beamHit(const QVector3D &origin, const QVector3D &dir) const;
    /** Nearest occluder/surface distance for one beam ray (per-edge collision). */
    double beamRay(const QVector3D &origin, const QVector3D &dir) const;
    /** Distance a beam travels before hitting the stage deck, floor, wall or truss. */
    double beamLength(const QVector3D &origin, const QVector3D &dir) const;

signals:
    /** Emitted when the user changes the camera (rotate / pan / zoom). */
    void viewChanged();
    /** Emitted when the selected truss changes (click in the viewport). */
    void trussSelected(int id);
    /** Emitted when the selected fixture changes (click in the viewport). */
    void fixtureSelected(int id);
    /** Emitted when the user has put the DJ booth somewhere else. */
    void boothMoved(double x, double y);
    /** Emitted when the selected screen changes (click in the viewport). */
    void screenSelected(int id);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    enum DragMode { DragNone, DragOrbit, DragPan, DragMove, DragLink, DragBooth, DragScreen };

    void updateCamera();
    void glideCamera();
    void startGliding();
    void stopCamera();
    QVector3D toCamera(const QVector3D &world) const;
    QPointF projectCamera(const QVector3D &cam) const;
    bool project(const QVector3D &world, QPointF &out) const;
    bool screenToGround(const QPoint &screen, double zPlane, QVector3D &out) const;

    void drawPolygon(QPainter &p, const QList<QVector3D> &world,
                     const QColor &fill, const QColor &edge, double edgeWidth) const;
    void drawLine(QPainter &p, const QVector3D &a, const QVector3D &b,
                  const QColor &color, double width,
                  Qt::PenStyle style = Qt::SolidLine) const;
    /** Draw one vertical stage leg (a thin box) with back-face culling. */
    void drawLeg(QPainter &p, double x, double y, double half,
                 double zTop, double zBottom) const;
    /** Perimeter feet: one every metre, plus the edge when it isn't a whole metre. */
    QList<QPointF> stageFeet() const;

    bool pickPort(const QPoint &screen, int &trussId, int &port, double &dist) const;
    bool pickTruss(const QPoint &screen, int &trussId, double &dist) const;

    void renderScene(QPainter &p);

    bool projectDepth(const QVector3D &world, QPointF &screen, double &invW) const;
    void rasterPolygon(SoftwareRaster &r, const QList<QVector3D> &world,
                       const QColor &fill, const QColor &edge, double edgeWidth) const;
    void rasterLine(SoftwareRaster &r, const QVector3D &a, const QVector3D &b,
                    const QColor &color, double width,
                    Qt::PenStyle style = Qt::SolidLine) const;
    void rasterFloor(SoftwareRaster &r) const;
    /** Dashed wireframe of the room volume (12 edges), to show the height. */
    void rasterRoomBox(SoftwareRaster &r) const;
    void rasterStage(SoftwareRaster &r) const;
    void rasterMolletons(SoftwareRaster &r) const;
    void rasterTrusses(SoftwareRaster &r) const;
    void rasterFixtures(SoftwareRaster &r) const;
    void rebuildOccluders() const;
    QList<Preview3DMolletonSurfaceSnapshot> molletonSurfaceSnapshots() const;
    void rasterBox(SoftwareRaster &r, const QVector3D &center, const QQuaternion &rot,
                   const QVector3D &size, const QColor &fill, const QColor &edge) const;
    /** A capped cylinder whose axis is the rotated local +Y (beam direction). */
    void rasterCylinder(SoftwareRaster &r, const QVector3D &center, const QQuaternion &rot,
                        double radius, double length, const QColor &fill, const QColor &edge,
                        int segments) const;
    /** A hemisphere whose up axis is the rotated local +Y. */
    void rasterDome(SoftwareRaster &r, const QVector3D &base, const QQuaternion &rot,
                    double radius, double height, int segments, int rings,
                    const QColor &fill, const QColor &edge) const;
    /** A flat disk facing the rotated local +Y (a lens / indicator). */
    void rasterDisk(SoftwareRaster &r, const QVector3D &center, const QQuaternion &rot,
                    double radius, const QColor &fill, const QColor &edge) const;
    /** A translucent beam cone emitted along the rotated local +Y. */
    void rasterFixtureBeam(SoftwareRaster &r, const QVector3D &origin, const QQuaternion &rot,
                           double beamDeg, const QColor &color, double length = 3.0,
                           int alpha = 50, const QList<QColor> &colors = QList<QColor>(),
                           const QString &gobo = QString(),
                           double goboRotation = 0.0,
                           double colorWheelPhase = 0.0) const;
    /** A translucent rectangular beam (frustum) emitted along the rotated local +Y. */
    void rasterRectBeam(SoftwareRaster &r, const QVector3D &origin, const QQuaternion &rot,
                        double halfW, double halfH, double length, double spread,
                        const QColor &color, int alpha = 30) const;
    /** Four barn-door flaps hinged around a lens (theatre lantern). */
    void rasterBarnDoors(SoftwareRaster &r, const QVector3D &center, const QQuaternion &rot,
                         double radius, double length, double tilt) const;
    bool pickFixture(const QPoint &screen, int &id, double &dist) const;
    /** Booth, equipment and DJ as simple bodies. */
    QList<Preview3DPropSnapshot> boothProps() const;
    /** Height of the ground the booth stands on: stage or floor of the room. */
    double boothGround(const QPointF &front) const;
    bool pickBooth(const QPoint &screen) const;
    /** Frame and picture of every screen as simple bodies. */
    QList<Preview3DPropSnapshot> screenProps() const;
    QList<Preview3DScreenSnapshot> litScreens() const;
    void rasterScreens(SoftwareRaster &r);
    /** Id of the nearest screen under the mouse, -1 = none. */
    int pickScreen(const QPoint &screen) const;
    void rasterProps(SoftwareRaster &r) const;
    void renderBoothLabel(QPainter &p);
    void renderTrussGizmos(QPainter &p);
    void renderOverlay(QPainter &p);
    void renderEnvironmentNotice(QPainter &p, bool gpuFrame);

    // geometry (metres)
    double m_rx0, m_rx1, m_ry0, m_ry1;
    double m_zFloor, m_zTop;
    double m_stageX, m_stageY;

    // orbit camera
    double m_yaw, m_pitch, m_dist;
    QVector3D m_target;
    // Mouse and wheel move this one, the camera follows it softly.
    struct CameraGoal { double yaw, pitch, dist; QVector3D target; } m_goal;
    QTimer m_glideTimer;
    QElapsedTimer m_glideClock;
    QElapsedTimer m_dragClock;
    QPointF m_dragSpeed;                    //!< pixels per second
    QVector3D m_eye, m_right, m_up, m_fwd;
    double m_fovY, m_near;

    bool m_hasFitted;
    bool m_userMoved;
    bool m_showGrid;
    bool m_beamPreview;

    DragMode m_dragMode;
    QPoint m_lastMouse;

    // truss interaction
    TrussScene *m_scene;
    bool m_trussInteractive;
    int m_selectedId;
    int m_dragTrussId;
    int m_dragPort;
    QVector3D m_dragLastGround;
    int m_hoverTrussId;
    int m_hoverPort;

    // fixture interaction
    FixtureScene *m_fixtureScene;
    Preview3DCommands *m_editCommands = NULL;
    Preview3DRenderBackend *m_renderBackend;
    Preview3DRenderSettings m_renderSettings;
    double m_ambientLevel = 0.15;
    preview3d::EnvironmentDesc m_environment;
    QSharedPointer<const preview3d::EnvironmentAsset> m_environmentAsset;
    QString m_environmentFallbackNotice;
    bool m_fixtureInteractive;
    int m_selectedFixture;
    bool m_dragFixture;

    // DJ booth
    bool m_boothVisible;
    bool m_boothHover;
    QPointF m_booth;
    QPointF m_boothGrab;        //!< from the mouse to the booth while dragging
    double m_boothSign;
    QString m_boothLabel;

    // screens of the visuals
    QPointer<ScreenScene> m_screenScene;
    QImage m_screenPicture;     //!< what the visuals show
    QList<QImage> m_screenLevels;   //!< and smaller copies of it, for the software renderer
    bool m_screenInteractive;
    int m_selectedScreen;

    // palette
    QColor m_bgTop, m_bgBottom;
    QColor m_floorFill, m_floorGrid, m_floorEdge, m_roomBoxEdge;
    QColor m_stageTop, m_stageTopGrid, m_stageSide, m_stageEdge;
    QColor m_legColor, m_legEdge;
    QColor m_trussBrace;
    QColor m_selectColor;

    SoftwareRaster m_raster;
    Preview3DRenderStats m_lastRenderStats;
    QImage m_vignette;

    // Beam collision occluders (truss segments), rebuilt each frame.
    struct Occluder
    {
        QVector3D a;
        QVector3D b;
        double radius;
    };
    mutable QList<Occluder> m_occluders;
    mutable bool m_occludersDirty;
    bool m_useBvhCollision;
    mutable preview3d::CollisionWorld m_beamCollision;

    QElapsedTimer m_fpsTimer;
    QElapsedTimer m_frameTimer;
    int m_fpsFrames;
    double m_fps;
    double m_lastFrameMs;
};

#endif // PREVIEW3DVIEW_H
