/*
  Q Light Controller Plus
  fixturescene.h

  The fixture model shared by the 3D Preview viewport and its fixture panel.
  Horizontal placement (x/y) and yaw come from the Fixture Monitor, so the two
  views stay in sync; the vertical placement (height) and tilt are 3D-only and
  are persisted with the 3D Preview.

  Live values are produced by the headless FixtureLightSolver through
  FixtureDescriptorAdapter. FixtureScene keeps the legacy FixtureInstance
  fields as an adapter for the software/OpenGL renderers.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef FIXTURESCENE_H
#define FIXTURESCENE_H

#include <QPointer>
#include <QObject>
#include <QList>
#include <QMap>
#include <QHash>
#include <QVector3D>
#include <QColor>
#include <QString>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <QElapsedTimer>

#include "lighting/fixturedescriptor.h"
#include "lighting/fixturelightsolver.h"
#include "lighting/smokesimulation.h"

class Doc;
class Fixture;
class QTimer;

#define KXMLQLCPreview3DFixtures QStringLiteral("Fixtures")
#define KXMLQLCPreview3DFixture  QStringLiteral("Fixture")

/** Coarse visual category, used by the 3D renderer to pick a fixture model. */
enum class FixtureModel
{
    Dimmer,     ///< multi-channel dimmer pack / rack chassis
    Lamp,       ///< single-channel conventional (theatre) lantern
    Par,        ///< par can (cylinder + lens + yoke)
    Bar,        ///< LED bar (housing + lens grid, one beam per column)
    Derby,      ///< spinning effect / derby (dome + radiating beams)
    MovingHead, ///< pan/tilt head (base + yoke + drum)
    Scanner,    ///< mirror scanner (base + mirror + reflected beam)
    Strobe,     ///< strobe / blinder (housing + linear flash tube)
    Laser,      ///< laser projector (housing + aperture + narrow beams)
    Smoke       ///< fog / haze machine (chassis + nozzle + fluid tank)
};

/** One fixture placement in the 3D Preview. */
struct FixtureInstance
{
    quint32 id = 0;
    int headIndex = 0;                  // monitor placement identity
    int linkedIndex = 0;
    QString name;
    QVector3D pos;                      // world metres (x, y, z)
    double yaw = 0.0;                   // degrees, from the Fixture Monitor
    double pitch = 0.0;                 // degrees, 3D only (0 = horizontal, +90 = up)
    bool placed = false;                // present in the Fixture Monitor
    bool visible = true;
    QColor color = QColor(210, 205, 190);
    QVector3D size = QVector3D(0.25, 0.25, 0.25);   // metres (x, y, z)
    double beamDeg = 25.0;              // full beam angle
    FixtureModel model = FixtureModel::Par;
    int ledCols = 1;                    // LED bar / matrix columns (layout width)
    int ledRows = 1;                    // LED bar / matrix rows (layout height)
    bool hasWhiteBar = false;           // hybrid fixture with dedicated white bar
    bool hazer = false;                 // true for a hazer (vs a fog machine)
    bool hasLight = true;               // smoke/hazer units may also contain a light
    double lightPowerScale = 1.0;       // brightness scale from fixture wattage
    QColor lightColor = QColor(255, 255, 255);
    double lightIntensity = 1.0;
    QColor whiteBarColor = QColor(255, 255, 255);
    double whiteBarIntensity = 0.0;     // auxiliary white bar / blinder output
    double smokeIntensity = 1.0;        // fog/haze output channel, independent of the light

    // Live values from the solver. When `live` is false the renderer falls
    // back to the static colour / orientation above.
    bool live = false;
    double liveIntensity = 1.0;         // 0..1, from dimmer / master / shutter
    QColor liveColor = QColor(255, 255, 255);
    QList<QColor> liveBeamColors;       // colour-wheel sectors (2 = split, N = rotating wheel)
    double liveColorWheelPhase = 0.0;   // turns, animates wheel rotation
    QString liveGobo;                   // gobo image path projected by the beam
    double liveGoboRotation = 0.0;      // radians
    int livePrismFaces = 1;             // 1 = no prism, >1 = beam fan
    double livePrismRotation = 0.0;     // radians
    double livePrismSpread = 0.0;       // degrees between prism beams
    double livePan = 0.0;               // degrees, from the pan channel
    double liveTilt = 0.0;              // degrees, from the tilt channel
    QVector3D liveDir;                  // world beam direction (calibrated moving heads)
    bool liveDirValid = false;
    QList<QColor> liveHeads;            // per-head colour (LED bars / matrices)
    QList<double> liveHeadIntensity;    // per-head intensity (LED bars / matrices)
};

class FixtureScene final : public QObject
{
    Q_OBJECT

public:
    using SmokeParticle = preview3d::SmokeParticle;

    FixtureScene(Doc *doc, QObject *parent = NULL);

    /** Rebuild the list from the document's fixtures (keeps 3D extras). */
    void rebuild();

    /** Discard the 3D-only extras and rebuild from the document. */
    void clear();
    /** Discard the 3D-only extras before a project load. */
    void beginLoad();

    const QList<FixtureInstance> &fixtures() const { return m_fixtures; }
    FixtureInstance *instance(quint32 id);
    FixtureInstance *instance(quint32 id, int headIndex, int linkedIndex);
    const FixtureInstance *instance(quint32 id) const;
    int indexOf(quint32 id) const;
    int indexOf(quint32 id, int headIndex, int linkedIndex) const;

    /** Move in the world (metres). x/y are written back to the Fixture Monitor. */
    void setPosition(quint32 id, const QVector3D &pos);
    void setPosition(quint32 id, int headIndex, int linkedIndex, const QVector3D &pos);
    /** Set yaw (deg, synced to the Monitor) and pitch (deg, 3D only). */
    void setOrientation(quint32 id, double yaw, double pitch);
    /** Set the 3D-only height (metres) of a fixture. */
    void setHeight(quint32 id, double height);
    void setVisible(quint32 id, bool visible);

    /** True when a fixture should get a 3D model (dimmers and LEDs). */
    static bool isRenderable(Fixture *fx);

    /** True while operate-mode live values OR Design live preview are active. */
    bool isLive() const { return m_live || m_livePreview; }
    /** True while Doc is in Operate (live tracking is always on). */
    bool isOperateLive() const { return m_live; }
    /** D2: explicit Design-mode live preview toggle, off by default. */
    bool isLivePreview() const { return m_livePreview; }
    void setLivePreview(bool on);
    /** Enable/disable operate live value tracking (called on mode changes). */
    void setLive(bool on);
    /** Source tag for the current live stream. */
    preview3d::LiveSource liveSource() const;

    /** Core descriptors and placements mirrored by this adapter. */
    const QHash<quint32, preview3d::FixtureDescriptor> &descriptors() const { return m_descriptors; }
    const preview3d::FixtureDescriptor *descriptor(quint32 id) const;
    QList<preview3d::FixturePlacement> placements() const;
    /** Mirror one core placement into MonitorProperties and the 3D extras. */
    bool applyCorePlacement(const preview3d::FixturePlacement &placement,
                            bool updateIdentity);
    preview3d::SceneLiveState liveState() const;

    /** Puffs emitted by a smoke machine (empty for other fixtures). */
    const QList<SmokeParticle> &smokeParticles(quint32 id) const;

    /** Smoothed atmospheric haze/fog levels from hazer/fogger activity. */
    double hazeLevel() const { return m_smokeSimulator.hazeLevel(); }
    double fogLevel() const { return m_smokeSimulator.fogLevel(); }

    /*********************************************************************
     * Load & Save (3D-only extras)
     *********************************************************************/
    bool saveXML(QXmlStreamWriter *doc) const;
    bool loadXML(QXmlStreamReader &root);

signals:
    /** Emitted when the placement/model changes (a user edit). */
    void changed();
    /** Emitted for live value changes (never a user edit). */
    void liveChanged();

private slots:
    void slotLiveTick();
    void slotAnimTick();
    void slotSmokeTick();

private:
    bool liveTrackingActive() const { return m_live || m_livePreview; }
    void updateLiveTrackingState();
    void readFromMonitor(FixtureInstance &fi);
    void writePosition(quint32 id, int headIndex, int linkedIndex, const QVector3D &pos);
    void writeRotation(quint32 id, int headIndex, int linkedIndex, double yaw);
    void updateModel(FixtureInstance &fi, const preview3d::FixtureDescriptor &descriptor);
    void updateLive();
    void tickSmoke(double dt);
    preview3d::FixturePlacement placementFromInstance(
            const FixtureInstance &fi,
            const preview3d::FixtureDescriptor &descriptor) const;

    Doc *m_doc;
    bool m_writing = false;
    bool m_clearing = false;
    QList<FixtureInstance> m_fixtures;
    QHash<quint32, preview3d::FixtureDescriptor> m_descriptors;
    preview3d::FixtureLightSolver m_solver;
    preview3d::SmokeSimulator m_smokeSimulator;
    preview3d::SceneLiveState m_liveStateSnapshot;
    quint64 m_liveSequence = 0;
    double m_liveTime = 0.0;

    struct Extras
    {
        double height = 0.0;
        double pitch = 0.0;
        bool visible = true;
    };
    QMap<quint32, Extras> m_extras;     // survives rebuild()

    QList<QPointer<Fixture> > m_liveFixtures;    // fixtures whose valuesChanged we watch
    QTimer *m_liveTimer;                // coalesces rapid updates
    QTimer *m_animTimer;                // drives strobe/rainbow/gobo/prism animation
    QTimer *m_smokeTimer;               // drives the smoke simulation
    QElapsedTimer m_animClock;
    bool m_live = false;                // Operate mode
    bool m_livePreview = false;         // D2 Design live preview
    bool m_animating = false;
};

#endif // FIXTURESCENE_H
