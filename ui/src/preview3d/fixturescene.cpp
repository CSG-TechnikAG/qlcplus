/*
  Q Light Controller Plus
  fixturescene.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QtMath>
#include <QTimer>
#include <QQuaternion>

#include "fixturescene.h"
#include "fixturedescriptoradapter.h"
#include "doc.h"
#include "fixture.h"
#include "monitorproperties.h"
#include "qlcfixturedef.h"
#include "qlcfixturemode.h"
#include "qlcfixturehead.h"
#include "qlcchannel.h"
#include "qlcphysical.h"
#include "stagegeometry.h"

static_assert(int(FixtureModel::Dimmer) == int(preview3d::FixtureVisualType::Dimmer) &&
              int(FixtureModel::MovingHead) == int(preview3d::FixtureVisualType::MovingHead) &&
              int(FixtureModel::Smoke) == int(preview3d::FixtureVisualType::Smoke),
              "FixtureModel and core FixtureVisualType must stay aligned");

namespace
{

QColor srgbFromLinear(const QVector3D &c)
{
    auto conv = [](float v) {
        v = qBound(0.0f, v, 1.0f);
        const float s = (v <= 0.0031308f) ? (12.92f * v)
                                          : (1.055f * qPow(v, 1.0f / 2.4f) - 0.055f);
        return qBound(0.0f, s, 1.0f);
    };
    return QColor::fromRgbF(conv(c.x()), conv(c.y()), conv(c.z()));
}

} // namespace

FixtureScene::FixtureScene(Doc *doc, QObject *parent)
    : QObject(parent)
    , m_doc(doc)
    , m_liveTimer(NULL)
    , m_animTimer(NULL)
    , m_smokeTimer(NULL)
{
    m_liveTimer = new QTimer(this);
    m_liveTimer->setSingleShot(true);
    m_liveTimer->setInterval(30);   // coalesce bursts to ~30 fps
    connect(m_liveTimer, &QTimer::timeout, this, &FixtureScene::slotLiveTick);

    m_animTimer = new QTimer(this);
    m_animTimer->setInterval(20);   // 50 Hz: smooth strobe/rainbow/rotation
    connect(m_animTimer, &QTimer::timeout, this, &FixtureScene::slotAnimTick);

    m_smokeTimer = new QTimer(this);
    m_smokeTimer->setInterval(33);  // ~30 Hz smoke simulation
    connect(m_smokeTimer, &QTimer::timeout, this, &FixtureScene::slotSmokeTick);

    if (m_doc != NULL)
    {
        connect(m_doc, &Doc::fixtureAdded, this, &FixtureScene::rebuild);
        connect(m_doc, &Doc::fixtureRemoved, this, &FixtureScene::rebuild);
        connect(m_doc, &Doc::fixtureChanged, this, &FixtureScene::rebuild);
        connect(m_doc, &Doc::clearing, this, [this]() {
            m_clearing = true;
            m_liveFixtures.clear();
            m_liveTimer->stop();
            m_animTimer->stop();
        });
        connect(m_doc, &Doc::cleared, this, [this]() { m_clearing = false; rebuild(); });
        connect(m_doc, &Doc::modeChanged, this,
                [this](Doc::Mode mode) { setLive(mode == Doc::Operate); });
        if (m_doc->monitorProperties() != NULL)
            connect(m_doc->monitorProperties(), &MonitorProperties::fixtureItemChanged,
                    this, [this](quint32) { if (!m_writing && !m_clearing) rebuild(); });

        StageGeometry *sg = StageGeometry::instance();
        if (sg != NULL)
            connect(sg, &StageGeometry::fixturePositionChanged, this,
                    [this](quint32 id, double, double, double z) {
                        m_extras[id].height = z;
                        if (!m_clearing)
                            rebuild();
                    });
    }

    m_live = (m_doc != NULL && m_doc->mode() == Doc::Operate);
    if (m_live)
        m_animClock.start();
    rebuild();
}

bool FixtureScene::isRenderable(Fixture *fx)
{
    if (fx == NULL)
        return false;

    switch (fx->type())
    {
    case QLCFixtureDef::Dimmer:
    case QLCFixtureDef::ColorChanger:
    case QLCFixtureDef::LEDBarBeams:
    case QLCFixtureDef::LEDBarPixels:
    case QLCFixtureDef::Strobe:
    case QLCFixtureDef::Flower:
    case QLCFixtureDef::MovingHead:
    case QLCFixtureDef::Scanner:
    case QLCFixtureDef::Laser:
    case QLCFixtureDef::Smoke:
    case QLCFixtureDef::Hazer:
        return true;
    case QLCFixtureDef::Effect:
        return fx->name().contains("derby", Qt::CaseInsensitive)
            || (fx->fixtureDef() != NULL
                && fx->fixtureDef()->model().contains("derby", Qt::CaseInsensitive));
    default:
        return false;
    }
}

int FixtureScene::indexOf(quint32 id) const
{
    // Prefer the base placement (head 0, linked 0) when present.
    for (int i = 0; i < m_fixtures.size(); ++i)
        if (m_fixtures.at(i).id == id && m_fixtures.at(i).headIndex == 0 &&
            m_fixtures.at(i).linkedIndex == 0)
            return i;
    for (int i = 0; i < m_fixtures.size(); ++i)
        if (m_fixtures.at(i).id == id)
            return i;
    return -1;
}

int FixtureScene::indexOf(quint32 id, int headIndex, int linkedIndex) const
{
    for (int i = 0; i < m_fixtures.size(); ++i)
    {
        const FixtureInstance &fi = m_fixtures.at(i);
        if (fi.id == id && fi.headIndex == headIndex && fi.linkedIndex == linkedIndex)
            return i;
    }
    return -1;
}

FixtureInstance *FixtureScene::instance(quint32 id)
{
    const int i = indexOf(id);
    return (i >= 0) ? &m_fixtures[i] : NULL;
}

const FixtureInstance *FixtureScene::instance(quint32 id) const
{
    const int i = indexOf(id);
    return (i >= 0) ? &m_fixtures.at(i) : NULL;
}

FixtureInstance *FixtureScene::instance(quint32 id, int headIndex, int linkedIndex)
{
    const int i = indexOf(id, headIndex, linkedIndex);
    return (i >= 0) ? &m_fixtures[i] : NULL;
}

const preview3d::FixtureDescriptor *FixtureScene::descriptor(quint32 id) const
{
    auto it = m_descriptors.constFind(id);
    return (it != m_descriptors.constEnd()) ? &it.value() : NULL;
}

preview3d::LiveSource FixtureScene::liveSource() const
{
    if (m_live)
        return preview3d::LiveSource::Operate;
    if (m_livePreview)
        return preview3d::LiveSource::DesignLivePreview;
    return preview3d::LiveSource::None;
}

void FixtureScene::updateModel(FixtureInstance &fi,
                               const preview3d::FixtureDescriptor &descriptor)
{
    fi.model = static_cast<FixtureModel>(int(descriptor.visualType));
    fi.size = descriptor.size;
    double lens = descriptor.lensMaxDeg;
    if (!(lens > 0.0))
        lens = descriptor.lensMinDeg;
    fi.beamDeg = (lens > 1.0) ? lens : 25.0;
    fi.ledCols = qMax(1, descriptor.ledCols);
    fi.ledRows = qMax(1, descriptor.ledRows);
    fi.hasWhiteBar = preview3d::fixtureHasWhiteBar(descriptor);
    fi.lightPowerScale = preview3d::fixturePowerScale(descriptor);
    fi.hazer = descriptor.isHazer;
    fi.hasLight = descriptor.hasLight;
    fi.lightColor = fi.color;
    fi.lightIntensity = 1.0;
    fi.smokeIntensity = 1.0;
}

void FixtureScene::readFromMonitor(FixtureInstance &fi)
{
    MonitorProperties *mp = (m_doc != NULL) ? m_doc->monitorProperties() : NULL;
    if (mp == NULL)
        return;

    const QVector3D mm = mp->fixturePosition(fi.id, fi.headIndex, fi.linkedIndex);
    const QVector3D rot = mp->fixtureRotation(fi.id, fi.headIndex, fi.linkedIndex);

    StageGeom::Room r(0, 1, 0, 1, 0, 4);
    if (StageGeometry::instance() != NULL)
        r = StageGeometry::instance()->room();

    fi.pos.setX(mm.x() / 1000.0 + r.minX());
    fi.pos.setY(r.maxY() - mm.y() / 1000.0);
    fi.yaw = -rot.y();

    const QColor gel = mp->fixtureGelColor(fi.id, fi.headIndex, fi.linkedIndex);
    if (gel.isValid() && gel.lightness() > 8)
        fi.color = gel;

    const QString itemName = mp->fixtureName(fi.id, fi.headIndex, fi.linkedIndex);
    if (itemName.isEmpty() == false)
        fi.name = itemName;
}

void FixtureScene::writePosition(quint32 id, int headIndex, int linkedIndex,
                                 const QVector3D &pos)
{
    MonitorProperties *mp = (m_doc != NULL) ? m_doc->monitorProperties() : NULL;
    if (mp == NULL)
        return;
    m_writing = true;

    StageGeom::Room r(0, 1, 0, 1, 0, 4);
    if (StageGeometry::instance() != NULL)
        r = StageGeometry::instance()->room();

    const double mx = (pos.x() - r.minX()) * 1000.0;
    const double my = (r.maxY() - pos.y()) * 1000.0;
    mp->setFixturePosition(id, quint16(headIndex), quint16(linkedIndex),
                           QVector3D(mx, my, 0));
    m_writing = false;
}

void FixtureScene::writeRotation(quint32 id, int headIndex, int linkedIndex, double yaw)
{
    MonitorProperties *mp = (m_doc != NULL) ? m_doc->monitorProperties() : NULL;
    if (mp == NULL)
        return;
    m_writing = true;
    mp->setFixtureRotation(id, quint16(headIndex), quint16(linkedIndex),
                           QVector3D(0, -yaw, 0));
    m_writing = false;
}

preview3d::FixturePlacement FixtureScene::placementFromInstance(
        const FixtureInstance &fi,
        const preview3d::FixtureDescriptor &descriptor) const
{
    preview3d::FixturePlacement p;
    p.key.fixtureId = fi.id;
    p.key.headIndex = fi.headIndex;
    p.key.linkedIndex = fi.linkedIndex;
    p.name = fi.name;
    p.typeName = descriptor.typeName;
    p.modelName = descriptor.model;
    p.pos = fi.pos;
    p.yaw = fi.yaw;
    p.pitch = fi.pitch;
    p.placed = fi.placed;
    p.visible = fi.visible;
    p.gelColor = fi.color;
    p.size = fi.size;
    p.beamDeg = fi.beamDeg;
    p.visualType = static_cast<preview3d::FixtureVisualType>(int(fi.model));
    p.ledCols = fi.ledCols;
    p.ledRows = fi.ledRows;
    p.hazer = fi.hazer;
    p.hasLight = fi.hasLight;
    p.smokeIntensity = fi.smokeIntensity;
    p.calibration = descriptor.calibration;
    return p;
}

QList<preview3d::FixturePlacement> FixtureScene::placements() const
{
    QList<preview3d::FixturePlacement> out;
    for (const FixtureInstance &fi : m_fixtures)
    {
        auto it = m_descriptors.constFind(fi.id);
        if (it == m_descriptors.constEnd())
            continue;
        out << placementFromInstance(fi, it.value());
    }
    return out;
}

preview3d::SceneLiveState FixtureScene::liveState() const
{
    return m_liveStateSnapshot;
}

void FixtureScene::rebuild()
{
    if (m_clearing)
        return;

    QList<FixtureInstance> out;
    m_descriptors.clear();
    MonitorProperties *mp = (m_doc != NULL) ? m_doc->monitorProperties() : NULL;

    if (m_doc != NULL)
    {
        for (Fixture *fx : m_doc->fixtures())
        {
            if (!isRenderable(fx))
                continue;

            const bool placed = (mp != NULL) ? mp->containsFixture(fx->id()) : true;
            const quint32 flags = (placed && mp != NULL) ? mp->fixtureFlags(fx->id(), 0, 0) : 0;
            preview3d::FixtureDescriptor desc =
                    FixtureDescriptorAdapter::build(fx, flags);
            m_descriptors.insert(fx->id(), desc);

            const Extras ex = m_extras.value(fx->id(), Extras());

            auto makeInstance = [&](int headIndex, int linkedIndex, const QString &itemName)
            {
                FixtureInstance fi;
                fi.id = fx->id();
                fi.headIndex = headIndex;
                fi.linkedIndex = linkedIndex;
                fi.name = itemName.isEmpty() ? fx->name() : itemName;
                fi.color = (fx->type() == QLCFixtureDef::Dimmer)
                         ? QColor(235, 225, 195) : QColor(232, 232, 228);
                updateModel(fi, desc);
                readFromMonitor(fi);
                fi.pos.setZ(float(ex.height));
                fi.pitch = ex.pitch;
                fi.placed = placed;
                fi.visible = placed && ex.visible;
                return fi;
            };

            if (placed && mp != NULL)
            {
                const QList<quint32> subItems = mp->fixtureIDList(fx->id());
                for (quint32 subID : subItems)
                {
                    const int headIndex = (subID == 0) ? 0 : int(mp->fixtureHeadIndex(subID));
                    const int linkedIndex = (subID == 0) ? 0 : int(mp->fixtureLinkedIndex(subID));
                    out << makeInstance(headIndex, linkedIndex, QString());
                }
            }
            else
            {
                FixtureInstance fi = makeInstance(0, 0, QString());
                if (mp != NULL)
                    fi.visible = false;
                out << fi;
            }
        }
    }
    m_fixtures = out;

    // Re-arm live value tracking for the new fixture set.
    for (const QPointer<Fixture> &fx : m_liveFixtures)
    {
        if (fx.isNull() == false)
            disconnect(fx.data(), nullptr, this, nullptr);
    }
    m_liveFixtures.clear();
    if (m_doc != NULL)
    {
        for (Fixture *fx : m_doc->fixtures())
        {
            if (!isRenderable(fx))
                continue;
            connect(fx, &Fixture::valuesChanged, this,
                    [this]() { if (liveTrackingActive() && !m_liveTimer->isActive())
                                   m_liveTimer->start(); });
            m_liveFixtures << fx;
        }
    }

    // Smoke simulation runs while any fogger/hazer is present and live tracking is active.
    bool hasSmoke = false;
    for (const FixtureInstance &fi : m_fixtures)
    {
        if (fi.model == FixtureModel::Smoke)
        {
            hasSmoke = true;
            break;
        }
    }
    if (hasSmoke && liveTrackingActive())
    {
        if (!m_smokeTimer->isActive())
            m_smokeTimer->start();
    }
    else
    {
        m_smokeTimer->stop();
        if (!hasSmoke)
            m_smokeSimulator.clear();
    }

    if (liveTrackingActive())
        updateLive();
    else
        m_solver.reset();

    emit changed();
}

void FixtureScene::clear()
{
    m_extras.clear();
    rebuild();
}

void FixtureScene::beginLoad()
{
    m_extras.clear();
}

void FixtureScene::updateLiveTrackingState()
{
    const bool active = liveTrackingActive();
    if (active)
    {
        if (!m_animClock.isValid())
            m_animClock.start();
    }
    else
    {
        m_animClock.invalidate();
        m_animTimer->stop();
        m_liveTimer->stop();
        m_animating = false;
        m_smokeSimulator.clear();
    }

    bool hasSmoke = false;
    for (const FixtureInstance &fi : m_fixtures)
    {
        if (fi.model == FixtureModel::Smoke)
        {
            hasSmoke = true;
            break;
        }
    }
    if (active && hasSmoke)
        m_smokeTimer->start();
    else
        m_smokeTimer->stop();

    updateLive();
}

void FixtureScene::updateLive()
{
    const bool active = liveTrackingActive();
    const preview3d::LiveSource source = active ? liveSource() : preview3d::LiveSource::None;
    const double nowSec = m_animClock.isValid() ? m_animClock.elapsed() / 1000.0 : 0.0;
    bool animate = false;

    m_liveStateSnapshot = preview3d::SceneLiveState();
    m_liveStateSnapshot.sequence = ++m_liveSequence;
    m_liveStateSnapshot.source = source;
    m_liveStateSnapshot.timeSeconds = nowSec;

    for (FixtureInstance &fi : m_fixtures)
    {
        auto resetLive = [&fi]() {
            fi.live = false;
            fi.liveIntensity = 0.0;
            fi.liveColor = fi.color;
            fi.liveBeamColors.clear();
            fi.liveColorWheelPhase = 0.0;
            fi.liveGobo.clear();
            fi.liveGoboRotation = 0.0;
            fi.livePrismFaces = 1;
            fi.livePrismRotation = 0.0;
            fi.livePrismSpread = 0.0;
            fi.livePan = 0.0;
            fi.liveTilt = 0.0;
            fi.liveDirValid = false;
            fi.liveHeads.clear();
            fi.liveHeadIntensity.clear();
            fi.smokeIntensity = 1.0;
            fi.lightIntensity = 1.0;
            fi.lightColor = fi.color;
            fi.whiteBarColor = QColor(255, 255, 255);
            fi.whiteBarIntensity = 0.0;
        };

        Fixture *fx = (m_doc != NULL) ? m_doc->fixture(fi.id) : NULL;
        auto descIt = m_descriptors.constFind(fi.id);
        if (!active || fx == NULL || descIt == m_descriptors.constEnd())
        {
            resetLive();
            continue;
        }

        const preview3d::FixtureDescriptor &desc = descIt.value();
        preview3d::FixtureLiveState live;
        live.values = fx->channelValues();
        live.sequence = m_liveSequence;
        live.timestampSeconds = nowSec;
        live.source = source;
        if (!m_liveStateSnapshot.fixtures.contains(fi.id))
            m_liveStateSnapshot.fixtures.insert(fi.id, live);

        // hidden fixtures and ones without a place have live values, too: the renderers skip them
        preview3d::FixturePlacement placement = placementFromInstance(fi, desc);
        placement.visible = true;
        const QList<preview3d::LightEmitter> emitters =
                m_solver.solve(desc, placement, live, nowSec);

        resetLive();
        fi.live = true;
        if (desc.isSmoke)
        {
            fi.smokeIntensity = preview3d::SmokeSimulator::smokeOutputFor(desc, live);
            fi.lightIntensity = 0.0;
        }

        const preview3d::LightEmitter *base = nullptr;
        for (const preview3d::LightEmitter &em : emitters)
        {
            if (em.headIndex == 0 && em.prismFaceIndex == 0)
            {
                base = &em;
                break;
            }
        }
        if (base == nullptr && !emitters.isEmpty())
            base = &emitters.first();

        if (base != nullptr)
        {
            const QColor color = srgbFromLinear(base->linearColor);
            fi.liveColor = color;
            fi.liveIntensity = qBound(0.0, base->intensity, 1.0);
            if (base->wheelColors.size() > 1)
            {
                for (const QVector3D &wc : base->wheelColors)
                    fi.liveBeamColors << srgbFromLinear(wc);
            }
            fi.liveColorWheelPhase = base->wheelPhase;
            fi.liveGobo = base->goboPath;
            fi.liveGoboRotation = base->goboRotationRad;
            fi.livePrismFaces = base->prismFaces;
            fi.livePrismRotation = base->prismRotationRad;
            fi.livePrismSpread = base->prismSpreadDeg;
            if (desc.visualType == preview3d::FixtureVisualType::MovingHead ||
                desc.visualType == preview3d::FixtureVisualType::Scanner)
            {
                fi.liveDir = base->forward;
                fi.liveDirValid = true;
            }
            if (desc.isSmoke)
            {
                fi.lightColor = color;
                fi.lightIntensity = qBound(0.0, base->intensity, 1.0);
            }
        }
        else if (desc.isSmoke)
        {
            fi.liveIntensity = 0.0;
            fi.lightIntensity = 0.0;
        }

        // with a white bar also a single head: the first emitter can be the bar
        if (desc.headCount > 1 || fi.hasWhiteBar)
        {
            for (int h = 0; h < desc.headCount; ++h)
            {
                const preview3d::LightEmitter *headBase = nullptr;
                for (const preview3d::LightEmitter &em : emitters)
                {
                    if (em.headIndex == h && em.prismFaceIndex == 0)
                    {
                        headBase = &em;
                        break;
                    }
                }
                if (headBase == nullptr)
                {
                    for (const preview3d::LightEmitter &em : emitters)
                    {
                        if (em.headIndex == h)
                        {
                            headBase = &em;
                            break;
                        }
                    }
                }
                if (headBase != nullptr)
                {
                    fi.liveHeads << srgbFromLinear(headBase->linearColor);
                    fi.liveHeadIntensity << qBound(0.0, headBase->intensity, 1.0);
                }
                else
                {
                    fi.liveHeads << fi.color;
                    fi.liveHeadIntensity << 0.0;
                }
            }
        }

        for (const preview3d::LightEmitter &em : emitters)
        {
            if (em.headIndex < 0)
            {
                fi.whiteBarColor = srgbFromLinear(em.linearColor);
                fi.whiteBarIntensity = qBound(0.0, em.intensity, 1.0);
            }
            if (em.animated)
                animate = true;
        }

        if (fi.model == FixtureModel::Strobe && fi.liveHeads.isEmpty() == false)
        {
            // the beam of a strobe panel is the mix of its segments and its white bar
            const double part = fi.ledCols * fi.ledRows > 1 ? 1.0 / fi.liveHeads.size() : 1.0;
            double red = fi.whiteBarColor.redF() * fi.whiteBarIntensity;
            double green = fi.whiteBarColor.greenF() * fi.whiteBarIntensity;
            double blue = fi.whiteBarColor.blueF() * fi.whiteBarIntensity;
            for (int h = 0; h < fi.liveHeads.size(); ++h)
            {
                const double share = fi.liveHeadIntensity.at(h) * part;
                red += fi.liveHeads.at(h).redF() * share;
                green += fi.liveHeads.at(h).greenF() * share;
                blue += fi.liveHeads.at(h).blueF() * share;
            }
            const double top = qMax(red, qMax(green, blue));
            fi.liveIntensity = qMin(1.0, top);
            if (top > 0.001)
                fi.liveColor = QColor::fromRgbF(red / top, green / top, blue / top);
        }
    }

    if (animate != m_animating)
    {
        m_animating = animate;
        if (animate)
            m_animTimer->start();
        else
            m_animTimer->stop();
    }
    else if (animate && !m_animTimer->isActive())
    {
        m_animTimer->start();
    }

    emit liveChanged();
}

void FixtureScene::setLive(bool on)
{
    if (m_live == on)
        return;
    m_live = on;
    updateLiveTrackingState();
}

void FixtureScene::setLivePreview(bool on)
{
    if (m_livePreview == on)
        return;
    m_livePreview = on;
    updateLiveTrackingState();
}

void FixtureScene::slotLiveTick()
{
    if (liveTrackingActive())
        updateLive();
}

void FixtureScene::slotAnimTick()
{
    if (liveTrackingActive())
        updateLive();
}

const QList<FixtureScene::SmokeParticle> &FixtureScene::smokeParticles(quint32 id) const
{
    return m_smokeSimulator.particles(id);
}

void FixtureScene::slotSmokeTick()
{
    tickSmoke(m_smokeTimer->interval() / 1000.0);
    emit liveChanged();
}

void FixtureScene::tickSmoke(double dt)
{
    if (dt <= 0.0)
        return;
    dt = qBound(0.001, dt, 0.1);

    preview3d::RoomBounds bounds;
    if (StageGeometry::instance() != NULL)
    {
        const StageGeom::Room room = StageGeometry::instance()->room();
        const StageGeom::Stage stage = StageGeometry::instance()->stage();
        bounds.minX = room.minX();
        bounds.maxX = room.maxX();
        bounds.minY = room.minY();
        bounds.maxY = room.maxY();
        bounds.minZ = room.minZ();
        bounds.maxZ = room.maxZ();
        bounds.stageX = stage.sx();
        bounds.stageY = stage.sy();
    }
    m_smokeSimulator.setBounds(bounds);

    const bool active = liveTrackingActive();
    const preview3d::LiveSource source = active ? liveSource() : preview3d::LiveSource::None;
    QList<quint32> ids;
    for (const FixtureInstance &fi : m_fixtures)
    {
        if (fi.model != FixtureModel::Smoke)
            continue;
        const preview3d::FixtureDescriptor *desc = descriptor(fi.id);
        if (desc == nullptr)
            continue;
        Fixture *fx = (m_doc != NULL) ? m_doc->fixture(fi.id) : NULL;
        preview3d::FixtureLiveState live;
        if (fx != NULL)
        {
            live.values = fx->channelValues();
            live.source = source;
        }
        const double smokeOut = (active && fx != NULL)
                ? preview3d::SmokeSimulator::smokeOutputFor(*desc, live) : 0.0;
        const preview3d::FixturePlacement placement = placementFromInstance(fi, *desc);
        m_smokeSimulator.setEmission(fi.id, desc->isHazer, smokeOut, placement, *desc);
        ids << fi.id;
    }
    m_smokeSimulator.retainFixtures(ids);
    m_smokeSimulator.advance(dt);
}

void FixtureScene::setPosition(quint32 id, const QVector3D &pos)
{
    const int idx = indexOf(id);
    if (idx < 0)
        return;
    setPosition(id, m_fixtures.at(idx).headIndex, m_fixtures.at(idx).linkedIndex, pos);
}

void FixtureScene::setPosition(quint32 id, int headIndex, int linkedIndex,
                               const QVector3D &pos)
{
    FixtureInstance *fi = instance(id, headIndex, linkedIndex);
    if (fi == NULL)
        return;

    fi->pos = pos;
    m_extras[id].height = pos.z();
    writePosition(id, headIndex, linkedIndex, pos);
    emit changed();
}

void FixtureScene::setOrientation(quint32 id, double yaw, double pitch)
{
    const int idx = indexOf(id);
    if (idx < 0)
        return;
    FixtureInstance &fi = m_fixtures[idx];
    fi.yaw = yaw;
    fi.pitch = pitch;
    m_extras[id].pitch = pitch;
    writeRotation(id, fi.headIndex, fi.linkedIndex, yaw);
    emit changed();
}

void FixtureScene::setHeight(quint32 id, double height)
{
    const int idx = indexOf(id);
    if (idx < 0)
        return;
    for (FixtureInstance &fi : m_fixtures)
    {
        if (fi.id == id)
            fi.pos.setZ(float(height));
    }
    m_extras[id].height = height;
    emit changed();
}

void FixtureScene::setVisible(quint32 id, bool visible)
{
    const int idx = indexOf(id);
    if (idx < 0)
        return;

    MonitorProperties *mp = (m_doc != NULL) ? m_doc->monitorProperties() : NULL;

    // Visibility is a 3D view flag. Hiding keeps every Fixture Monitor item
    // (gel, name, flags, linked copies) intact; only an explicit remove action
    // deletes monitor data.
    m_extras[id].visible = visible;
    for (FixtureInstance &fi : m_fixtures)
    {
        if (fi.id == id)
            fi.visible = visible;
    }
    if (visible)
    {
        for (FixtureInstance &fi : m_fixtures)
            if (fi.id == id)
                fi.placed = true;
    }

    if (visible && mp != NULL && !mp->containsFixture(id))
    {
        // Showing an unplaced fixture places it in the Fixture Monitor too.
        writePosition(id, 0, 0, m_fixtures[idx].pos);
        mp->setFixtureFlags(id, 0, 0, 0);
    }

    emit changed();
}

bool FixtureScene::applyCorePlacement(const preview3d::FixturePlacement &placement,
                                       bool updateIdentity)
{
    MonitorProperties *mp = (m_doc != NULL) ? m_doc->monitorProperties() : NULL;
    if (mp == NULL)
        return false;
    const quint32 id = placement.key.fixtureId;
    const int head = placement.key.headIndex;
    const int linked = placement.key.linkedIndex;

    m_writing = true;
    if (placement.placed)
    {
        const bool newItem = !mp->containsItem(id, quint16(head), quint16(linked));
        StageGeom::Room r(0, 1, 0, 1, 0, 4);
        if (StageGeometry::instance() != NULL)
            r = StageGeometry::instance()->room();
        const double mx = (placement.pos.x() - r.minX()) * 1000.0;
        const double my = (r.maxY() - placement.pos.y()) * 1000.0;
        mp->setFixturePosition(id, quint16(head), quint16(linked),
                               QVector3D(mx, my, 0));
        mp->setFixtureRotation(id, quint16(head), quint16(linked),
                               QVector3D(0, -placement.yaw, 0));
        if (newItem || updateIdentity)
            mp->setFixtureFlags(id, quint16(head), quint16(linked), 0);
        if (!placement.name.isEmpty() && (newItem || updateIdentity))
            mp->setFixtureName(id, quint16(head), quint16(linked), placement.name);
        if (placement.gelColor.isValid() && (newItem || updateIdentity))
            mp->setFixtureGelColor(id, quint16(head), quint16(linked), placement.gelColor);
        m_extras[id].height = placement.pos.z();
        m_extras[id].pitch = placement.pitch;
        m_extras[id].visible = placement.visible;
    }
    else
    {
        if (head == 0 && linked == 0)
            mp->removeFixture(id);
        else if (mp->containsFixture(id))
            mp->removeFixture(id, quint16(head), quint16(linked));
        m_extras[id].visible = false;
    }
    m_writing = false;

    rebuild();
    return true;
}

bool FixtureScene::saveXML(QXmlStreamWriter *doc) const
{
    if (doc == NULL)
        return false;
    if (m_extras.isEmpty())
        return true;

    doc->writeStartElement(KXMLQLCPreview3DFixtures);
    for (auto it = m_extras.constBegin(); it != m_extras.constEnd(); ++it)
    {
        doc->writeStartElement(KXMLQLCPreview3DFixture);
        doc->writeAttribute("ID", QString::number(it.key()));
        doc->writeAttribute("Height", QString::number(it.value().height, 'g', 8));
        doc->writeAttribute("Pitch", QString::number(it.value().pitch, 'g', 8));
        doc->writeAttribute("Visible", it.value().visible ? "true" : "false");
        doc->writeEndElement();
    }
    doc->writeEndElement(); // Fixtures
    return true;
}

bool FixtureScene::loadXML(QXmlStreamReader &root)
{
    if (root.name() != KXMLQLCPreview3DFixtures)
    {
        root.skipCurrentElement();
        return false;
    }

    while (root.readNextStartElement())
    {
        if (root.name() == KXMLQLCPreview3DFixture)
        {
            const QXmlStreamAttributes a = root.attributes();
            const quint32 id = a.value("ID").toUInt();
            Extras ex;
            ex.height = a.hasAttribute("Height") ? a.value("Height").toDouble() : 0.0;
            ex.pitch = a.hasAttribute("Pitch") ? a.value("Pitch").toDouble() : 0.0;
            ex.visible = (a.value("Visible") != "false");
            if (a.hasAttribute("ID"))
                m_extras[id] = ex;
        }
        root.skipCurrentElement();
    }

    rebuild();
    return true;
}
