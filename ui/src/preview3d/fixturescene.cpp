/*
  Q Light Controller Plus
  fixturescene.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QtMath>
#include <QSize>
#include <QTimer>
#include <QSet>
#include <QQuaternion>
#include <QRandomGenerator>
#include <QFileInfo>

#include "fixturescene.h"
#include "doc.h"
#include "fixture.h"
#include "monitorproperties.h"
#include "qlcfixturedef.h"
#include "qlcfixturemode.h"
#include "qlcfixturehead.h"
#include "qlcchannel.h"
#include "qlccapability.h"
#include "qlcphysical.h"
#include "stagegeometry.h"

FixtureScene::FixtureScene(Doc *doc, QObject *parent)
    : QObject(parent)
    , m_doc(doc)
    , m_liveTimer(NULL)
    , m_animTimer(NULL)
    , m_smokeTimer(NULL)
    , m_live(false)
    , m_animating(false)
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
        // While Doc is cleared the fixture list is momentarily stale (fixtures
        // are deleted before fixtureRemoved() is emitted).
        connect(m_doc, &Doc::clearing, this, [this]() {
            m_clearing = true;
            // Drop references to fixtures that are about to be deleted.
            m_liveFixtures.clear();
            m_liveCache.clear();
            m_liveTimer->stop();
            m_animTimer->stop();
        });
        connect(m_doc, &Doc::cleared, this, [this]() { m_clearing = false; rebuild(); });
        // Live preview is only meaningful while running.
        connect(m_doc, &Doc::modeChanged, this,
                [this](Doc::Mode mode) { setLive(mode == Doc::Operate); });
        if (m_doc->monitorProperties() != NULL)
            connect(m_doc->monitorProperties(), &MonitorProperties::fixtureItemChanged,
                    this, [this](quint32) { if (!m_writing && !m_clearing) rebuild(); });

        // A Stage Geometry calibration carries the full 3D position, including
        // the height that the Fixture Monitor does not know about.
        StageGeometry *sg = StageGeometry::instance();
        if (sg != NULL)
            connect(sg, &StageGeometry::fixturePositionChanged, this,
                    [this](quint32 id, double, double, double z) {
                        m_extras[id].height = z;
                        if (!m_clearing)
                            rebuild();
                    });

        m_live = (m_doc->mode() == Doc::Operate);
        if (m_live)
            m_animClock.start();
    }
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
        // Effects are a broad bucket; only render the derby-like ones.
        return fx->name().contains("derby", Qt::CaseInsensitive)
            || (fx->fixtureDef() != NULL
                && fx->fixtureDef()->model().contains("derby", Qt::CaseInsensitive));
    default:
        return false;
    }
}

int FixtureScene::indexOf(quint32 id) const
{
    for (int i = 0; i < m_fixtures.size(); ++i)
        if (m_fixtures.at(i).id == id)
            return i;
    return -1;
}

FixtureInstance *FixtureScene::instance(quint32 id)
{
    const int i = indexOf(id);
    return (i >= 0) ? &m_fixtures[i] : NULL;
}

static bool smokeHasLightSource(Fixture *fx)
{
    if (fx == NULL)
        return false;

    QLCPhysical ph;
    if (fx->fixtureMode() != NULL)
        ph = fx->fixtureMode()->physical();
    if (ph.isEmpty() && fx->fixtureDef() != NULL)
        ph = fx->fixtureDef()->physical();
    const QString bulb = ph.bulbType().trimmed().toLower();
    if (bulb.contains(QStringLiteral("led")) || bulb.contains(QStringLiteral("laser")) ||
        bulb.contains(QStringLiteral("halogen")) || bulb.contains(QStringLiteral("discharge")))
        return true;

    for (quint32 i = 0; i < fx->channels(); ++i)
    {
        const QLCChannel *channel = fx->channel(i);
        if (channel == NULL)
            continue;
        const QString name = channel->name().toLower();
        if (channel->group() == QLCChannel::Colour ||
            channel->colour() != QLCChannel::NoColour)
            return true;
        if (name.contains(QStringLiteral("led")) ||
            name.contains(QStringLiteral("light")) ||
            name.contains(QStringLiteral("lamp")) ||
            name.contains(QStringLiteral("strobe")))
            return true;
        if (channel->group() == QLCChannel::Intensity &&
            (name.contains(QStringLiteral("dimmer")) ||
             name.contains(QStringLiteral("master"))))
            return true;
    }
    return false;
}

void FixtureScene::updateModel(FixtureInstance &fi, Fixture *fx)
{
    switch (fx->type())
    {
    case QLCFixtureDef::Dimmer:
        // A single dimmer channel drives a conventional lantern; a multi-channel
        // device is a dimmer pack.
        fi.model = (fx->channels() <= 1) ? FixtureModel::Lamp : FixtureModel::Dimmer;
        break;
    case QLCFixtureDef::LEDBarBeams:
    case QLCFixtureDef::LEDBarPixels:
        fi.model = FixtureModel::Bar;
        break;
    case QLCFixtureDef::Flower:
    case QLCFixtureDef::Effect:
        fi.model = FixtureModel::Derby;
        break;
    case QLCFixtureDef::MovingHead:
        fi.model = FixtureModel::MovingHead;
        break;
    case QLCFixtureDef::Scanner:
        fi.model = FixtureModel::Scanner;
        break;
    case QLCFixtureDef::Strobe:
        fi.model = FixtureModel::Strobe;
        break;
    case QLCFixtureDef::Laser:
        fi.model = FixtureModel::Laser;
        break;
    case QLCFixtureDef::Smoke:
    case QLCFixtureDef::Hazer:
        fi.model = FixtureModel::Smoke;
        break;
    default:
        fi.model = FixtureModel::Par;
        break;
    }

    QString smokeLabel = fx->name().toLower();
    if (fx->fixtureDef() != NULL)
        smokeLabel += QLatin1Char(' ') + fx->fixtureDef()->model().toLower();
    // Some hazer definitions are filed as generic Smoke in older fixture packs.
    fi.hazer = (fx->type() == QLCFixtureDef::Hazer) ||
               smokeLabel.contains(QStringLiteral("haze"));
    fi.hasLight = (fi.model != FixtureModel::Smoke) ? true : smokeHasLightSource(fx);
    fi.lightColor = fi.color;
    fi.lightIntensity = 1.0;
    fi.smokeIntensity = 1.0;

    QLCPhysical ph;
    // The mode's physical is authoritative for an instance (it carries the LED
    // <Layout>); fall back to the definition's global physical.
    if (fx->fixtureMode() != NULL)
        ph = fx->fixtureMode()->physical();
    if (ph.isEmpty() && fx->fixtureDef() != NULL)
        ph = fx->fixtureDef()->physical();

    // Generic dimmers carry synthetic physical data (300 mm per channel), so
    // ignore their dimensions and fall back to the type defaults below.
    const bool genericDimmer = (fx->fixtureDef() != NULL
        && fx->fixtureDef()->manufacturer() == KXMLFixtureGeneric
        && fx->fixtureDef()->model() == KXMLFixtureGeneric);
    if (genericDimmer)
        ph = QLCPhysical();

    // a strobe panel is often filed as an LED bar: its white bar between the rows tells
    fi.whiteBar = false;
    for (quint32 c = 0; c < fx->channels() && (fi.model == FixtureModel::Bar || fi.model == FixtureModel::Strobe); ++c)
        fi.whiteBar = fi.whiteBar || (fx->channel(c) != NULL
                && fx->channel(c)->name().contains(QLatin1String("white bar"), Qt::CaseInsensitive));
    if (fi.model == FixtureModel::Bar && fi.whiteBar && ph.layoutSize().height() == 2)
        fi.model = FixtureModel::Strobe;

    if (!ph.isEmpty() && ph.width() > 0 && ph.height() > 0 && ph.depth() > 0)
    {
        fi.size = QVector3D(qMax(0.05, ph.width() / 1000.0),
                            qMax(0.05, ph.depth() / 1000.0),
                            qMax(0.05, ph.height() / 1000.0));
    }
    else
    {
        // Generic fixtures have no physical data: sensible defaults per type.
        switch (fi.model)
        {
        case FixtureModel::Dimmer:
            fi.size = QVector3D(0.42, 0.20, 0.09);   // flat rack pack
            break;
        case FixtureModel::Lamp:
            fi.size = QVector3D(0.30, 0.34, 0.30);   // theatre lantern
            break;
        case FixtureModel::Bar:
            fi.size = QVector3D(1.0, 0.12, 0.12);
            break;
        case FixtureModel::Derby:
            fi.size = QVector3D(0.30, 0.30, 0.20);
            break;
        case FixtureModel::MovingHead:
            fi.size = QVector3D(0.30, 0.30, 0.45);
            break;
        case FixtureModel::Scanner:
            fi.size = QVector3D(0.38, 0.30, 0.24);
            break;
        case FixtureModel::Strobe:
            fi.size = QVector3D(0.42, 0.18, 0.20);
            break;
        case FixtureModel::Laser:
            fi.size = QVector3D(0.28, 0.18, 0.16);
            break;
        case FixtureModel::Smoke:
            fi.size = QVector3D(0.45, 0.30, 0.30);   // fog machine chassis
            break;
        default:
            fi.size = QVector3D(0.28, 0.30, 0.28);   // par can
            break;
        }
    }

    // LED bar / matrix layout: columns x rows from the physical <Layout>.
    fi.ledCols = 1;
    fi.ledRows = 1;
    if (fi.model == FixtureModel::Strobe && fx->heads() > 1)
    {
        // a strobe panel with segments, e.g. 2 rows of 6
        const QSize layout = ph.layoutSize();
        if (layout.width() * layout.height() == fx->heads())
        {
            fi.ledCols = layout.width();
            fi.ledRows = layout.height();
        }
    }
    if (fi.model == FixtureModel::Bar)
    {
        const QSize layout = ph.layoutSize();
        fi.ledCols = qMax(1, layout.width());
        fi.ledRows = qMax(1, layout.height());
        if (fi.ledCols <= 1 && fi.ledRows <= 1)
        {
            fi.ledCols = 8;     // generic bar with no layout information
            fi.ledRows = 1;
        }
    }

    double lens = 0.0;
    if (ph.lensDegreesMax() > 0.0)
        lens = ph.lensDegreesMax();
    else if (ph.lensDegreesMin() > 0.0)
        lens = ph.lensDegreesMin();
    fi.beamDeg = (lens > 1.0) ? lens : 25.0;
}

void FixtureScene::readFromMonitor(FixtureInstance &fi)
{
    MonitorProperties *mp = (m_doc != NULL) ? m_doc->monitorProperties() : NULL;
    if (mp == NULL)
        return;

    const QVector3D mm = mp->fixturePosition(fi.id, 0, 0);
    const QVector3D rot = mp->fixtureRotation(fi.id, 0, 0);

    StageGeom::Room r(0, 1, 0, 1, 0, 4);
    if (StageGeometry::instance() != NULL)
        r = StageGeometry::instance()->room();

    fi.pos.setX(mm.x() / 1000.0 + r.minX());
    fi.pos.setY(r.maxY() - mm.y() / 1000.0);
    // The Monitor's 2D view is y-down, so its yaw runs the other way.
    fi.yaw = -rot.y();

    const QColor gel = mp->fixtureGelColor(fi.id, 0, 0);
    if (gel.isValid() && gel.lightness() > 8)
        fi.color = gel;
}

void FixtureScene::writePosition(quint32 id, const QVector3D &pos)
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
    mp->setFixturePosition(id, 0, 0, QVector3D(mx, my, 0));
    m_writing = false;
}

void FixtureScene::writeRotation(quint32 id, double yaw)
{
    MonitorProperties *mp = (m_doc != NULL) ? m_doc->monitorProperties() : NULL;
    if (mp == NULL)
        return;
    m_writing = true;
    mp->setFixtureRotation(id, 0, 0, QVector3D(0, -yaw, 0));
    m_writing = false;
}

void FixtureScene::rebuild()
{
    if (m_clearing)
        return;

    QList<FixtureInstance> out;
    if (m_doc != NULL)
    {
        for (Fixture *fx : m_doc->fixtures())
        {
            if (!isRenderable(fx))
                continue;

            FixtureInstance fi;
            fi.id = fx->id();
            fi.name = fx->name();
            fi.color = (fx->type() == QLCFixtureDef::Dimmer)
                     ? QColor(235, 225, 195) : QColor(232, 232, 228);
            updateModel(fi, fx);
            readFromMonitor(fi);

            const Extras ex = m_extras.value(fi.id, Extras());
            fi.pos.setZ(ex.height);
            fi.pitch = ex.pitch;
            // "Visible" mirrors what is placed in the Fixture Monitor's 2D view.
            MonitorProperties *mp = (m_doc != NULL) ? m_doc->monitorProperties() : NULL;
            fi.visible = (mp != NULL) ? mp->containsFixture(fi.id) : true;

            out << fi;
        }
    }
    m_fixtures = out;

    // Re-arm live value tracking for the new fixture set.
    // Doc::replaceFixtures() deletes fixtures without announcing it.
    for (const QPointer<Fixture> &fx : m_liveFixtures)
    {
        if (fx.isNull() == false)
            disconnect(fx.data(), nullptr, this, nullptr);
    }
    m_liveFixtures.clear();
    m_liveCache.clear();
    if (m_doc != NULL)
    {
        for (Fixture *fx : m_doc->fixtures())
        {
            if (!isRenderable(fx))
                continue;
            connect(fx, &Fixture::valuesChanged, this,
                    [this]() { if (m_live && !m_liveTimer->isActive()) m_liveTimer->start(); });
            m_liveFixtures << fx;
            buildLiveCache(fx->id(), fx);
        }
    }

    // Smoke simulation runs while any fogger/hazer is present.
    bool hasSmoke = false;
    for (const FixtureInstance &fi : m_fixtures)
    {
        if (fi.model == FixtureModel::Smoke)
        {
            hasSmoke = true;
            break;
        }
    }
    if (hasSmoke && m_live)
    {
        if (!m_smokeTimer->isActive())
            m_smokeTimer->start();
    }
    else
    {
        m_smokeTimer->stop();
        if (!hasSmoke)
        {
            m_smoke.clear();
            m_hazeLevel = 0.0;
            m_fogLevel = 0.0;
        }
    }

    if (m_live)
        updateLive();

    emit changed();
}

void FixtureScene::clear()
{
    m_extras.clear();
    rebuild();
}

void FixtureScene::beginLoad()
{
    // A project load replaces the whole 3D state; drop any extras left over
    // from a previously open project so missing entries fall back to defaults.
    m_extras.clear();
}

void FixtureScene::buildLiveCache(quint32 id, Fixture *fx)
{
    LiveCache lc;
    if (fx == NULL)
        return;

    if (fx->heads() > 0)
    {
        const QLCFixtureHead head = fx->head(0);

        const quint32 dim = head.channelNumber(QLCChannel::Intensity, QLCChannel::MSB);
        if (dim != QLCChannel::invalid())
            lc.dimmer = int(dim);

        const quint32 pan = head.channelNumber(QLCChannel::Pan, QLCChannel::MSB);
        if (pan != QLCChannel::invalid())
        {
            lc.pan = int(pan);
            QLCFixtureMode *mode = fx->fixtureMode();
            if (mode != NULL && mode->physical().focusPanMax() != 0)
                lc.panMax = mode->physical().focusPanMax();
        }

        const quint32 tilt = head.channelNumber(QLCChannel::Tilt, QLCChannel::MSB);
        if (tilt != QLCChannel::invalid())
        {
            lc.tilt = int(tilt);
            QLCFixtureMode *mode = fx->fixtureMode();
            if (mode != NULL && mode->physical().focusTiltMax() != 0)
                lc.tiltMax = mode->physical().focusTiltMax();
        }

        lc.rgb = head.rgbChannels();
        lc.cmy = head.cmyChannels();
        lc.shutter = head.shutterChannels();
    }

    const quint32 master = fx->masterIntensityChannel();
    if (master != QLCChannel::invalid())
        lc.master = int(master);

    m_liveCache[id] = lc;
}

enum ShutterMode
{
    ShutterNone,
    ShutterOpen,
    ShutterClosed,
    ShutterStrobe
};

struct ShutterState
{
    ShutterMode mode = ShutterNone;
    double frequency = 10.0;
};

static ShutterState shutterStateFor(Fixture *fx, const QByteArray &values,
                                    const QVector<quint32> &shutters)
{
    ShutterState result;
    QLCFixtureMode *mode = (fx != NULL) ? fx->fixtureMode() : NULL;

    for (quint32 s : shutters)
    {
        if (int(s) >= values.size())
            continue;
        const uchar val = uchar(values.at(s));
        QLCChannel *ch = (mode != NULL) ? mode->channel(s) : NULL;
        if (ch == NULL)
            continue;

        double frequency = 0.0;
        ShutterMode state = ShutterNone;

        if (ch->preset() == QLCChannel::ShutterStrobeSlowFast ||
            ch->preset() == QLCChannel::ShutterStrobeFastSlow)
        {
            if (val == 0)
            {
                state = ShutterOpen;
            }
            else
            {
                const double t = val / 255.0;
                frequency = (ch->preset() == QLCChannel::ShutterStrobeSlowFast)
                        ? 1.0 + 19.0 * t : 20.0 - 19.0 * t;
                state = ShutterStrobe;
            }
        }
        else
        {
            QLCCapability *cap = ch->searchCapability(val);
            if (cap == NULL)
            {
                const QString name = ch->name().toLower();
                if (name.contains(QStringLiteral("close")))
                    state = ShutterClosed;
                else if (name.contains(QStringLiteral("open")))
                    state = ShutterOpen;
            }
            else
            {
                const double span = double(cap->max() - cap->min());
                const double t = (span > 0.0)
                        ? qBound(0.0, double(val - cap->min()) / span, 1.0) : 0.5;

                switch (cap->preset())
                {
                case QLCCapability::ShutterOpen:
                    state = ShutterOpen;
                    break;
                case QLCCapability::ShutterClose:
                    state = ShutterClosed;
                    break;
                case QLCCapability::StrobeSlowToFast:
                    frequency = 1.0 + 19.0 * t;
                    state = ShutterStrobe;
                    break;
                case QLCCapability::StrobeFastToSlow:
                    frequency = 20.0 - 19.0 * t;
                    state = ShutterStrobe;
                    break;
                case QLCCapability::StrobeFrequency:
                    frequency = cap->resource(0).toDouble();
                    if (frequency <= 0.0)
                        frequency = 10.0;
                    state = ShutterStrobe;
                    break;
                case QLCCapability::StrobeFreqRange:
                {
                    const double low = cap->resource(0).toDouble();
                    const double high = cap->resource(1).toDouble();
                    frequency = low + (high - low) * t;
                    state = ShutterStrobe;
                    break;
                }
                case QLCCapability::StrobeRandom:
                case QLCCapability::StrobeRandomSlowToFast:
                case QLCCapability::StrobeRandomFastToSlow:
                    frequency = 8.0;
                    state = ShutterStrobe;
                    break;
                case QLCCapability::PulseSlowToFast:
                case QLCCapability::PulseFastToSlow:
                case QLCCapability::PulseFrequency:
                case QLCCapability::PulseFreqRange:
                case QLCCapability::RampUpSlowToFast:
                case QLCCapability::RampUpFastToSlow:
                case QLCCapability::RampUpFrequency:
                case QLCCapability::RampUpFreqRange:
                case QLCCapability::RampDownSlowToFast:
                case QLCCapability::RampDownFastToSlow:
                case QLCCapability::RampDownFrequency:
                case QLCCapability::RampDownFreqRange:
                    // These effects still let light through continuously.
                    state = ShutterOpen;
                    break;
                default:
                {
                    const QString name = cap->name().toLower();
                    if (name.contains(QStringLiteral("close")))
                        state = ShutterClosed;
                    else if (name.contains(QStringLiteral("open")))
                        state = ShutterOpen;
                    break;
                }
                }
            }
        }

        if (state == ShutterClosed)
            return { ShutterClosed, 0.0 };
        if (state == ShutterStrobe)
        {
            result.mode = ShutterStrobe;
            result.frequency = qBound(1.0, frequency, 30.0);
        }
        else if (state == ShutterOpen && result.mode == ShutterNone)
        {
            result.mode = ShutterOpen;
        }
    }

    return result;
}

static QColor blendColors(const QColor &base, const QColor &add, double t)
{
    return QColor(int(base.red() * (1.0 - t) + add.red() * t),
                  int(base.green() * (1.0 - t) + add.green() * t),
                  int(base.blue() * (1.0 - t) + add.blue() * t));
}

static QColor applyColorFilter(const QColor &source, const QColor &filter)
{
    return QColor(source.redF() * filter.redF() * 255.0,
                  source.greenF() * filter.greenF() * 255.0,
                  source.blueF() * filter.blueF() * 255.0);
}

static double rotationRate(const QLCCapability *cap, uchar value,
                           double slowRate, double fastRate)
{
    if (cap == NULL)
        return 0.0;

    double t = 0.5;
    if (cap->max() > cap->min())
        t = qBound(0.0, double(value - cap->min()) / double(cap->max() - cap->min()), 1.0);
    const double mid = (slowRate + fastRate) * 0.5;

    switch (cap->preset())
    {
    case QLCCapability::RotationClockwise:
        return mid;
    case QLCCapability::RotationClockwiseSlowToFast:
        return slowRate + (fastRate - slowRate) * t;
    case QLCCapability::RotationClockwiseFastToSlow:
        return fastRate - (fastRate - slowRate) * t;
    case QLCCapability::RotationCounterClockwise:
        return -mid;
    case QLCCapability::RotationCounterClockwiseSlowToFast:
        return -(slowRate + (fastRate - slowRate) * t);
    case QLCCapability::RotationCounterClockwiseFastToSlow:
        return -(fastRate - (fastRate - slowRate) * t);
    default:
        break;
    }
    return 0.0;
}

static bool isOpenGobo(const QString &path)
{
    if (path.isEmpty())
        return true;
    const QString name = QFileInfo(path).fileName().toLower();
    return name == QStringLiteral("open.svg") || name == QStringLiteral("open.png");
}

struct HeadOutput
{
    QColor color = QColor(255, 255, 255);
    QList<QColor> beamColors;       // split colour wheel or rotating wheel slots
    double wheelSpeed = 0.0;        // wheel turns per second (signed, 0 = static)
    QString gobo;                   // resolved gobo image path
    double goboSpeed = 0.0;         // radians per second (signed)
    bool goboShake = false;
    int prismFaces = 1;
    double prismSpeed = 0.0;        // radians per second (signed)
    double prismSpread = 0.0;       // degrees
};

static QList<QColor> rainbowSlots()
{
    QList<QColor> colors;
    for (int i = 0; i < 6; ++i)
        colors << QColor::fromHsvF(double(i) / 6.0, 0.9, 1.0);
    return colors;
}

/**
 * Everything the 3D Preview needs to know about one head: the emitted colour
 * (including split and rotating colour wheels), the selected gobo and the
 * prism fan. Mixers, additive channels and colour wheels all combine into the
 * same result.
 */
static HeadOutput computeHeadOutput(Fixture *fx, int headIndex, const QByteArray &v,
                                    const QColor &fallback)
{
    HeadOutput out;
    if (fx == NULL || headIndex < 0 || headIndex >= fx->heads())
    {
        out.color = fallback;
        return out;
    }

    QColor color(Qt::black);
    bool foundMixer = false;

    const QVector<quint32> rgb = fx->rgbChannels(headIndex);
    if (rgb.size() == 3 && int(rgb.at(2)) < v.size())
    {
        color.setRgb(uchar(v.at(rgb.at(0))), uchar(v.at(rgb.at(1))), uchar(v.at(rgb.at(2))));
        foundMixer = true;
    }

    const QVector<quint32> cmy = fx->cmyChannels(headIndex);
    if (cmy.size() == 3 && int(cmy.at(2)) < v.size())
    {
        color.setCmyk(uchar(v.at(cmy.at(0))), uchar(v.at(cmy.at(1))), uchar(v.at(cmy.at(2))), 0);
        foundMixer = true;
    }

    struct Extra { int key; QColor col; };
    const Extra extras[] = {
        { QLCChannel::White,  QColor(Qt::white) },
        { QLCChannel::Amber,  QColor(0xFF7E00) },
        { QLCChannel::UV,     QColor(0x9400D3) },
        { QLCChannel::Lime,   QColor(0xADFF2F) },
        { QLCChannel::Indigo, QColor(0x4B0082) }
    };
    for (const Extra &e : extras)
    {
        const quint32 ch = fx->channelNumber(e.key, QLCChannel::MSB, headIndex);
        if (ch == QLCChannel::invalid() || int(ch) >= v.size())
            continue;
        const int val = uchar(v.at(ch));
        if (val > 0)
            color = blendColors(foundMixer ? color : QColor(Qt::black), e.col, val / 255.0);
        foundMixer = true;
    }

    // A colour wheel without RGB/CMY mixers starts from white and filters it.
    QColor base = foundMixer ? color : QColor(Qt::white);
    bool hasColor = foundMixer;
    bool split = false;
    QColor splitColor;
    QList<QColor> wheelSlots;       // physical slots of the rotating wheel
    double wheelSpeed = 0.0;

    const QLCFixtureHead head = fx->head(headIndex);
    QLCFixtureMode *mode = fx->fixtureMode();
    for (quint32 wheel : head.colorWheels())
    {
        if (int(wheel) >= v.size())
            continue;
        QLCChannel *ch = (mode != NULL) ? mode->channel(wheel) : NULL;
        if (ch == NULL)
            continue;
        const uchar value = uchar(v.at(wheel));
        QLCCapability *cap = ch->searchCapability(value);
        if (cap == NULL)
            continue;

        if (cap->presetType() == QLCCapability::SingleColor)
        {
            const QColor wc = cap->resource(0).value<QColor>();
            if (wc.isValid())
            {
                base = applyColorFilter(base, wc);
                hasColor = true;
            }
        }
        else if (cap->presetType() == QLCCapability::DoubleColor)
        {
            const QColor c1 = cap->resource(0).value<QColor>();
            const QColor c2 = cap->resource(1).value<QColor>();
            if (c1.isValid())
            {
                const QColor filtered1 = applyColorFilter(base, c1);
                if (c2.isValid())
                {
                    splitColor = applyColorFilter(base, c2);
                    split = true;
                }
                base = filtered1;
                hasColor = true;
            }
        }
        else
        {
            // Rotation capabilities spin the physical colour wheel. Collect
            // its discrete slots so the preview sweeps through the real wheel
            // instead of cycling arbitrary HSV hues.
            const double rate = rotationRate(cap, value, 0.15, 1.2);
            if (rate != 0.0)
            {
                wheelSpeed = rate;
                wheelSlots.clear();

                auto addSlot = [&wheelSlots](const QColor &slotColor)
                {
                    if (slotColor.isValid() == false)
                        return;
                    if (wheelSlots.isEmpty() || wheelSlots.last() != slotColor)
                        wheelSlots << slotColor;
                };
                for (QLCCapability *slot : ch->capabilities())
                {
                    if (slot->presetType() == QLCCapability::SingleColor)
                    {
                        addSlot(slot->resource(0).value<QColor>());
                    }
                    else if (slot->presetType() == QLCCapability::DoubleColor)
                    {
                        addSlot(slot->resource(0).value<QColor>());
                        addSlot(slot->resource(1).value<QColor>());
                    }
                }
            }
        }
    }

    if (wheelSpeed != 0.0)
    {
        // Filter each wheel slot through the mixer / other wheels.
        for (const QColor &slot : wheelSlots)
            out.beamColors << applyColorFilter(base, slot);
        if (out.beamColors.isEmpty())
        {
            for (const QColor &slot : rainbowSlots())
                out.beamColors << applyColorFilter(base, slot);
        }
        out.color = out.beamColors.first();
        out.wheelSpeed = wheelSpeed;
    }
    else if (split == true)
    {
        out.beamColors << base << splitColor;
        out.color = base;
    }
    else if (hasColor == true)
    {
        out.color = base;
    }
    else
    {
        out.color = fallback;
    }

    // Gobo wheels: the first non-open gobo is projected; rotation channels
    // spin it. A shake gobo oscillates around its centre.
    bool prismOn = false;
    int prismFaces = 1;
    double prismSpeed = 0.0;
    for (quint32 c = 0; c < fx->channels() && int(c) < v.size(); ++c)
    {
        const QLCChannel *ch = fx->channel(c);
        if (ch == NULL)
            continue;
        const uchar value = uchar(v.at(c));

        if (ch->group() == QLCChannel::Gobo)
        {
            QLCCapability *cap = ch->searchCapability(value);
            if (cap == NULL)
                continue;

            if (cap->preset() == QLCCapability::GoboMacro ||
                cap->preset() == QLCCapability::GoboShakeMacro)
            {
                const QString path = cap->resource(0).toString();
                if (out.gobo.isEmpty() && isOpenGobo(path) == false)
                {
                    out.gobo = path;
                    out.goboShake = (cap->preset() == QLCCapability::GoboShakeMacro);
                }
            }
            else
            {
                const double rate = rotationRate(cap, value, 0.8, 12.0);
                if (rate != 0.0)
                    out.goboSpeed = rate;
            }
        }
        else if (ch->group() == QLCChannel::Prism)
        {
            if (ch->preset() == QLCChannel::PrismRotationSlowFast ||
                ch->preset() == QLCChannel::PrismRotationFastSlow)
            {
                if (value > 0)
                {
                    prismOn = true;
                    if (prismFaces < 2)
                        prismFaces = 3;
                    const double t = value / 255.0;
                    prismSpeed = (ch->preset() == QLCChannel::PrismRotationSlowFast)
                            ? 1.2 + 8.8 * t : 10.0 - 8.8 * t;
                }
                continue;
            }

            QLCCapability *cap = ch->searchCapability(value);
            if (cap == NULL)
                continue;

            if (cap->preset() == QLCCapability::PrismEffectOn)
            {
                int faces = cap->resource(0).toInt();
                if (faces < 2)
                    faces = 3;
                prismFaces = qBound(2, faces, 8);
                prismOn = true;
            }
            else if (cap->preset() == QLCCapability::PrismEffectOff)
            {
                // Keep another prism channel's effect if one is already on.
            }
            else
            {
                const double rate = rotationRate(cap, value, 1.2, 10.0);
                if (rate != 0.0)
                {
                    prismOn = true;
                    if (prismFaces < 2)
                        prismFaces = 3;
                    prismSpeed = rate;
                }
            }
        }
    }

    if (prismOn == true && prismFaces > 1)
    {
        out.prismFaces = prismFaces;
        out.prismSpeed = prismSpeed;
        out.prismSpread = qBound(2.5, 2.0 + 0.8 * prismFaces, 8.0);
    }

    return out;
}

void FixtureScene::updateLive()
{
    const double nowSec = m_animClock.isValid() ? m_animClock.elapsed() / 1000.0 : 0.0;
    bool animate = false;

    for (FixtureInstance &fi : m_fixtures)
    {
        Fixture *fx = (m_doc != NULL) ? m_doc->fixture(fi.id) : NULL;
        if (!m_live || fx == NULL)
        {
            fi.live = false;
            fi.liveDirValid = false;
            fi.liveBeamColors.clear();
            fi.liveColorWheelPhase = 0.0;
            fi.liveGobo.clear();
            fi.liveGoboRotation = 0.0;
            fi.livePrismFaces = 1;
            fi.livePrismRotation = 0.0;
            fi.livePrismSpread = 0.0;
            fi.liveHeads.clear();
            fi.liveHeadIntensity.clear();
            continue;
        }

        const LiveCache lc = m_liveCache.value(fi.id);
        const QByteArray v = fx->channelValues();

        // Colour from the first head (per-head for bars below).
        const HeadOutput out = computeHeadOutput(fx, 0, v, fi.color);

        // Intensity from dimmer * master.
        double inten = 1.0;
        if (lc.master >= 0 && lc.master < v.size())
            inten *= uchar(v.at(lc.master)) / 255.0;
        if (lc.dimmer >= 0 && lc.dimmer < v.size())
            inten *= uchar(v.at(lc.dimmer)) / 255.0;

        // A real fixture only emits when its shutter is open. Strobe
        // capabilities gate the beam at their own frequency.
        const ShutterState shutter = shutterStateFor(fx, v, lc.shutter);
        double gate = shutter.mode == ShutterClosed ? 0.0 : 1.0;
        if (shutter.mode == ShutterClosed)
        {
            inten = 0.0;
        }
        else if (shutter.mode == ShutterStrobe)
        {
            animate = true;
            double phase = nowSec * shutter.frequency;
            phase -= qFloor(phase);
            if (phase >= 0.5)
                inten = gate = 0.0;
        }

        // Pan / tilt (absolute, centred).
        double pan = 0.0, tilt = 0.0;
        if (lc.pan >= 0 && lc.pan < v.size())
            pan = double(uchar(v.at(lc.pan))) * lc.panMax / 255.0 - lc.panMax * 0.5;
        if (lc.tilt >= 0 && lc.tilt < v.size())
            tilt = double(uchar(v.at(lc.tilt))) * lc.tiltMax / 255.0 - lc.tiltMax * 0.5;

        // World beam direction for moving heads: prefer the Stage Geometry
        // calibration (the exact mapping the Path function / aim uses), else
        // fall back to the hanging-head beam model.
        fi.liveDirValid = false;
        if (fi.model == FixtureModel::MovingHead)
        {
            bool have = false;
            double panRad = 0.0, tiltRad = 0.0;

            StageGeometry *sg = StageGeometry::instance();
            double gx, gy, gz, panK, panT, tiltK, tiltT;
            int panCh = -1, tiltCh = -1, dimCh = -1;
            if (sg != NULL
                && sg->fixtureAimData(fi.id, gx, gy, gz, panK, panT, tiltK, tiltT, panCh, tiltCh, dimCh)
                && panCh >= 0 && panCh < v.size() && tiltCh >= 0 && tiltCh < v.size())
            {
                panRad = StageGeom::AxisCalibration(panK, panT).angle(uchar(v.at(panCh)));
                tiltRad = StageGeom::AxisCalibration(tiltK, tiltT).angle(uchar(v.at(tiltCh)));
                have = true;
            }
            else if (lc.pan >= 0 && lc.pan < v.size() && lc.tilt >= 0 && lc.tilt < v.size())
            {
                panRad = qDegreesToRadians((double(uchar(v.at(lc.pan))) / 255.0 - 0.5) * lc.panMax);
                tiltRad = qDegreesToRadians((double(uchar(v.at(lc.tilt))) / 255.0 - 0.5) * lc.tiltMax);
                have = true;
            }

            if (have)
            {
                fi.liveDir = StageGeom::beamDirection(panRad, tiltRad);
                fi.liveDirValid = true;
            }
        }

        fi.live = true;
        fi.liveColor = out.color;
        fi.liveBeamColors = out.beamColors;
        if (out.wheelSpeed != 0.0)
        {
            double wheelPhase = nowSec * out.wheelSpeed;
            wheelPhase -= qFloor(wheelPhase);
            fi.liveColorWheelPhase = wheelPhase;
            animate = true;
        }
        else
        {
            fi.liveColorWheelPhase = 0.0;
        }
        fi.liveGobo = out.gobo;
        fi.liveGoboRotation = nowSec * out.goboSpeed;
        if (out.goboShake == true)
        {
            fi.liveGoboRotation += qSin(nowSec * 2.0 * M_PI * 2.2) * 0.35;
            animate = true;
        }
        if (out.goboSpeed != 0.0)
            animate = true;
        fi.livePrismFaces = out.prismFaces;
        fi.livePrismRotation = nowSec * out.prismSpeed;
        fi.livePrismSpread = out.prismSpread;
        if (out.prismSpeed != 0.0)
            animate = true;

        fi.liveIntensity = inten;
        fi.livePan = pan;
        fi.liveTilt = tilt;

        if (fi.model == FixtureModel::Smoke)
        {
            double smokeIntensity = 0.0;
            bool foundOutput = false;
            for (quint32 c = 0; c < fx->channels() && int(c) < v.size(); ++c)
            {
                const QLCChannel *ch = fx->channel(c);
                if (ch == NULL)
                    continue;
                const QString name = ch->name().toLower();
                if (name.contains(QStringLiteral("fog")) ||
                    name.contains(QStringLiteral("haze")) ||
                    name.contains(QStringLiteral("output")) ||
                    name.contains(QStringLiteral("pump")) ||
                    name.contains(QStringLiteral("volume")))
                {
                    smokeIntensity = qMax(smokeIntensity, double(uchar(v.at(c))) / 255.0);
                    foundOutput = true;
                }
            }
            fi.smokeIntensity = foundOutput ? smokeIntensity : inten;
        }

        if (fi.model == FixtureModel::Smoke && fi.hasLight)
        {
            QColor lightColor = computeHeadOutput(fx, 0, v, fi.color).color;
            double lightIntensity = 0.0;
            bool foundDimmer = false;
            for (quint32 c = 0; c < fx->channels() && int(c) < v.size(); ++c)
            {
                const QLCChannel *ch = fx->channel(c);
                if (ch == NULL || ch->group() != QLCChannel::Intensity)
                    continue;
                const QString name = ch->name().toLower();
                if (name.contains(QStringLiteral("fog")) ||
                    name.contains(QStringLiteral("haze")) ||
                    name.contains(QStringLiteral("output")) ||
                    name.contains(QStringLiteral("pump")) ||
                    name.contains(QStringLiteral("volume")) ||
                    name.contains(QStringLiteral("fan")) ||
                    name.contains(QStringLiteral("duration")) ||
                    name.contains(QStringLiteral("interval")) ||
                    name.contains(QStringLiteral("speed")))
                    continue;
                lightIntensity = qMax(lightIntensity, double(uchar(v.at(c))) / 255.0);
                foundDimmer = true;
            }
            if (foundDimmer == false)
            {
                lightIntensity = qMax(lightColor.redF(),
                                      qMax(lightColor.greenF(), lightColor.blueF()));
            }
            fi.lightColor = lightColor;
            fi.lightIntensity = lightIntensity;
            fi.liveColor = lightColor;
        }

        // Per-head colour/intensity (LED bars and matrices).
        fi.liveHeads.clear();
        fi.liveHeadIntensity.clear();
        if (fx->heads() > 1)
        {
            for (int h = 0; h < fx->heads(); ++h)
            {
                const QLCFixtureHead head = fx->head(h);
                const HeadOutput hout = computeHeadOutput(fx, h, v, out.color);
                if (hout.wheelSpeed != 0.0)
                    animate = true;
                double hi = inten;
                const quint32 hdim = head.channelNumber(QLCChannel::Intensity, QLCChannel::MSB);
                if (hdim != QLCChannel::invalid() && int(hdim) < v.size())
                    hi = uchar(v.at(hdim)) / 255.0;
                fi.liveHeads << hout.color;
                fi.liveHeadIntensity << hi;
            }
        }

        if (fi.model == FixtureModel::Strobe && fi.ledCols * fi.ledRows > 1)
        {
            // the segments have their own dimmers below the one for all of them
            QSet<quint32> own;
            for (int h = 0; h < fx->heads(); ++h)
                for (quint32 c : fx->head(h).channels())
                    own.insert(c);
            fi.liveBar = 0.0;
            for (quint32 c = 0; c < fx->channels() && int(c) < v.size(); ++c)
            {
                const QLCChannel *ch = fx->channel(c);
                if (ch == NULL || ch->group() != QLCChannel::Intensity || ch->controlByte() == QLCChannel::LSB || own.contains(c))
                    continue;
                if (ch->name().contains(QLatin1String("white bar"), Qt::CaseInsensitive))
                    fi.liveBar = qMax(fi.liveBar, uchar(v.at(c)) / 255.0);
                else
                    gate *= uchar(v.at(c)) / 255.0;
            }
            // the light in the room is the mix of all of them
            double red = fi.liveBar, green = fi.liveBar, blue = fi.liveBar;
            for (int h = 0; h < fi.liveHeads.size(); ++h)
            {
                fi.liveHeadIntensity[h] *= gate;
                const double share = fi.liveHeadIntensity.at(h) / fi.liveHeads.size();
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
        if (animate == true)
            m_animTimer->start();
        else
            m_animTimer->stop();
    }
    else if (animate == true && m_animTimer->isActive() == false)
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
    if (on)
    {
        m_animClock.start();
        m_animating = false;
    }
    else
    {
        m_animTimer->stop();
        m_liveTimer->stop();
        m_animating = false;
    }

    // Smoke only simulates while running.
    bool hasSmoke = false;
    for (const FixtureInstance &fi : m_fixtures)
    {
        if (fi.model == FixtureModel::Smoke)
        {
            hasSmoke = true;
            break;
        }
    }
    if (on && hasSmoke)
    {
        m_smokeTimer->start();
    }
    else
    {
        m_smokeTimer->stop();
        m_hazeLevel = 0.0;
        m_fogLevel = 0.0;
        if (!on)
            m_smoke.clear();
    }

    updateLive();
}

void FixtureScene::slotLiveTick()
{
    if (m_live)
        updateLive();
}

void FixtureScene::slotAnimTick()
{
    if (m_live)
        updateLive();
}

const QList<FixtureScene::SmokeParticle> &FixtureScene::smokeParticles(quint32 id) const
{
    auto it = m_smoke.constFind(id);
    if (it != m_smoke.constEnd())
        return it->particles;
    return m_noSmoke;
}

void FixtureScene::slotSmokeTick()
{
    updateSmoke(m_smokeTimer->interval() / 1000.0);
    emit liveChanged();
}

void FixtureScene::updateSmoke(double dt)
{
    if (dt <= 0.0)
        return;
    dt = qBound(0.001, dt, 0.1);

    StageGeom::Room room(0, 1, 0, 1, 0, 4);
    double stageX = 0.0, stageY = 0.0;
    if (StageGeometry::instance() != NULL)
    {
        room = StageGeometry::instance()->room();
        const StageGeom::Stage stage = StageGeometry::instance()->stage();
        stageX = stage.sx();
        stageY = stage.sy();
    }
    const double floorZ = room.minZ();
    const double ceilingZ = room.maxZ();

    auto rnd = []() { return QRandomGenerator::global()->generateDouble() - 0.5; };
    auto noise = [](double seed, double age) {
        return QVector3D(qSin(seed + age * 1.31),
                         qCos(seed * 1.73 + age * 0.87),
                         qSin(seed * 0.61 + age * 1.17) * 0.35);
    };

    double targetHaze = 0.0;
    double targetFog = 0.0;

    for (FixtureInstance &fi : m_fixtures)
    {
        if (fi.model != FixtureModel::Smoke)
            continue;

        SmokeState &st = m_smoke[fi.id];
        const bool hazer = fi.hazer;
        const double inten = fi.live ? fi.smokeIntensity : 0.0;
        if (hazer)
            targetHaze = qMax(targetHaze, inten);
        else
            targetFog = qMax(targetFog, inten);

        if (inten <= 0.005)
            st.accum = 0.0;

        const QQuaternion rot = QQuaternion::fromAxisAndAngle(QVector3D(0.0, 0.0, 1.0), fi.yaw)
                              * QQuaternion::fromAxisAndAngle(QVector3D(1.0, 0.0, 0.0), fi.pitch);
        const double sy = fi.size.y();
        const double sz = fi.size.z();
        const QVector3D nozzle = fi.pos + rot.rotatedVector(QVector3D(0.0, sy * 0.5 + sy * 0.16, sz * 0.26));
        const QVector3D dir = rot.rotatedVector(QVector3D(0.0, 1.0, 0.0));

        // Haze is a fine, nearly continuous atmospheric layer. Fog/smoke is
        // emitted in much denser billows that fall and spread across the floor.
        const double rate = (hazer ? 1.4 : 32.0) * inten;
        const int maxParticles = qMax(1, int((hazer ? 22.0 : 110.0) * inten));
        const double thrust = hazer ? (0.10 + 0.20 * inten)
                                    : (0.80 + 4.60 * inten);
        if (inten > 0.005)
        {
        st.accum += rate * dt;
        while (st.accum >= 1.0)
        {
            st.accum -= 1.0;
            if (st.particles.size() >= maxParticles)
            {
                st.accum = 0.0;
                break;
            }
            SmokeParticle p;
            p.pos = nozzle + QVector3D(rnd() * 0.045, rnd() * 0.045, rnd() * 0.045);
            p.seed = QRandomGenerator::global()->generateDouble() * 20.0;
            p.haze = hazer;
            if (hazer)
            {
                p.color = QColor(176, 186, 199);
                p.size = 0.7 + QRandomGenerator::global()->generateDouble() * 0.35;
                p.life = 10.0 + QRandomGenerator::global()->generateDouble() * 6.0;
                const double spread = 0.10;
                p.vel = dir * thrust * (0.85 + QRandomGenerator::global()->generateDouble() * 0.3)
                      + QVector3D(rnd() * spread, rnd() * spread, 0.025 + rnd() * 0.03);
            }
            else
            {
                p.color = QColor(174, 180, 187);
                p.size = 0.12 + QRandomGenerator::global()->generateDouble() * 0.09;
                p.life = 7.0 + QRandomGenerator::global()->generateDouble() * 4.0;
                const double spread = 0.72;
                p.vel = dir * thrust * (0.82 + QRandomGenerator::global()->generateDouble() * 0.36)
                      + QVector3D(rnd() * spread, rnd() * spread, -0.08 + rnd() * 0.10);
            }
            st.particles << p;
        }
        }

        for (int i = st.particles.size() - 1; i >= 0; --i)
        {
            SmokeParticle &p = st.particles[i];
            p.age += dt;
            if (p.age >= p.life)
            {
                st.particles.removeAt(i);
                continue;
            }

            const double u = qBound(0.0, p.age / p.life, 1.0);
            const QVector3D turbulent = noise(p.seed, p.age);
            if (p.haze)
            {
                p.size = 0.7 + 3.2 * (1.0 - qExp(-2.6 * u));
                p.alpha = 0.042 * qPow(1.0 - u, 0.7);
                p.vel += turbulent * (0.012 * dt);
                p.vel.setZ(p.vel.z() + 0.018 * dt);
                p.vel *= 0.997;
            }
            else
            {
                p.size = 0.14 + 1.55 * (1.0 - qExp(-2.2 * u));
                p.alpha = 0.12 * qPow(1.0 - u, 1.05);
                p.vel += turbulent * (0.72 * dt);
                p.vel.setZ(p.vel.z() - 0.12 * dt);   // cool fog settles
                p.vel *= 0.965;
            }

            p.pos += p.vel * dt;

            // Contain the puff radius, not just its centre, so billboards do
            // not leak through the room boundaries or the stage deck.
            const double margin = qMax(0.03, p.size * 0.75);
            const bool overStage = stageX > 0.0 && stageY > 0.0 &&
                                   p.pos.x() >= 0.0 && p.pos.x() <= stageX &&
                                   p.pos.y() >= 0.0 && p.pos.y() <= stageY;
            const double ground = overStage ? 0.0 : floorZ;
            if (p.pos.z() - margin < ground)
            {
                p.pos.setZ(float(ground + margin));
                if (p.vel.z() < 0.0)
                    p.vel.setZ(-p.vel.z() * 0.18);
                p.vel.setX(p.vel.x() * 0.97);
                p.vel.setY(p.vel.y() * 0.97);
            }
            if (p.pos.z() + margin > ceilingZ)
            {
                p.pos.setZ(float(ceilingZ - margin));
                if (p.vel.z() > 0.0)
                    p.vel.setZ(-p.vel.z() * 0.2);
            }
            if (p.pos.x() - margin < room.minX())
            {
                p.pos.setX(float(room.minX() + margin));
                p.vel.setX(qAbs(p.vel.x()) * 0.25);
            }
            else if (p.pos.x() + margin > room.maxX())
            {
                p.pos.setX(float(room.maxX() - margin));
                p.vel.setX(-qAbs(p.vel.x()) * 0.25);
            }
            if (p.pos.y() - margin < room.minY())
            {
                p.pos.setY(float(room.minY() + margin));
                p.vel.setY(qAbs(p.vel.y()) * 0.25);
            }
            else if (p.pos.y() + margin > room.maxY())
            {
                p.pos.setY(float(room.maxY() - margin));
                p.vel.setY(-qAbs(p.vel.y()) * 0.25);
            }
        }
    }

    // Haze lingers and fills the volume; fog is denser and more local. Smooth
    // both so switching a machine on/off does not pop the atmosphere.
    const double smooth = qMin(1.0, dt * 0.35);
    m_hazeLevel += (targetHaze - m_hazeLevel) * smooth;
    m_fogLevel += (targetFog - m_fogLevel) * smooth;

    // Drop states for fixtures that are no longer smoke machines.
    for (auto it = m_smoke.begin(); it != m_smoke.end(); )
    {
        bool exists = false;
        for (const FixtureInstance &fi : m_fixtures)
        {
            if (fi.id == it.key() && fi.model == FixtureModel::Smoke)
            {
                exists = true;
                break;
            }
        }
        if (exists)
            ++it;
        else
            it = m_smoke.erase(it);
    }
}

void FixtureScene::setPosition(quint32 id, const QVector3D &pos)
{
    FixtureInstance *fi = instance(id);
    if (fi == NULL)
        return;

    const quint32 fid = fi->id;
    fi->pos = pos;
    m_extras[id].height = pos.z();
    writePosition(fid, pos);
    emit changed();
}

void FixtureScene::setOrientation(quint32 id, double yaw, double pitch)
{
    FixtureInstance *fi = instance(id);
    if (fi == NULL)
        return;

    const quint32 fid = fi->id;
    fi->yaw = yaw;
    fi->pitch = pitch;
    m_extras[id].pitch = pitch;
    writeRotation(fid, yaw);
    emit changed();
}

void FixtureScene::setHeight(quint32 id, double height)
{
    FixtureInstance *fi = instance(id);
    if (fi == NULL)
        return;

    m_extras[id].height = height;
    fi->pos.setZ(height);
    emit changed();
}

void FixtureScene::setVisible(quint32 id, bool visible)
{    MonitorProperties *mp = (m_doc != NULL) ? m_doc->monitorProperties() : NULL;
    if (mp == NULL)
        return;

    FixtureInstance *fi = instance(id);
    if (fi == NULL)
        return;

    fi->visible = visible;

    if (visible)
    {
        // Placing it makes it appear in the Fixture Monitor's 2D view too.
        StageGeom::Room r(0, 1, 0, 1, 0, 4);
        if (StageGeometry::instance() != NULL)
            r = StageGeometry::instance()->room();
        const QVector3D p = fi->pos;
        writePosition(id, p);
        mp->setFixtureFlags(id, 0, 0, 0);
    }
    else
    {
        // Removing it from the Monitor hides it here as well.
        mp->removeFixture(id);
    }
}

bool FixtureScene::saveXML(QXmlStreamWriter *doc) const
{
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
            // id 0 is a valid fixture id, so test for the attribute.
            if (a.hasAttribute("ID"))
                m_extras[id] = ex;
        }
        root.skipCurrentElement();
    }

    rebuild();
    return true;
}
