/*
  Q Light Controller Plus
  musicmodeengine.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "musicmodeengine.h"
#include "mmvisual.h"

#include <QHash>
#include "doc.h"

namespace MusicMode
{

MusicModeEngine::MusicModeEngine()
    : m_rigDirty(true)
    , m_ledger(new FlashLedger())
    , m_lastFrameMs(-1)
    , m_serial(0)
{
    m_renderer.setLedger(m_ledger);
}

void MusicModeEngine::setFixtures(const QList<RigFixtureConfig> &configs)
{
    m_configs = configs;
    m_rigDirty = true;
}

void MusicModeEngine::setLayout(const QList<LayoutInput> &layout, const RoomInput &room)
{
    m_layout = layout;
    m_room = room;
    m_rigDirty = true;
}

void MusicModeEngine::setSettings(const DirectorSettings &settings)
{
    m_director.setSettings(settings);
}

void MusicModeEngine::reset()
{
    m_builder.reset();
    m_director.reset();
    m_renderer.reset();
    m_ledger->clear();
    m_lastFrameMs = -1;
}

bool MusicModeEngine::control(const QString &action, const QJsonValue &value)
{
    return m_director.applyControl(action, value, &m_builder);
}

DmxFrame MusicModeEngine::render(Doc *doc, const SourceRegistry &registry, qint64 nowMs,
                                 const QList<LiveEvent> &events, const QList<ControlCommand> &controls,
                                 const LiveFeatures &localFeatures)
{
    // the rig points to the fixtures of the document: some operations replace
    // them all without telling anybody
    for (const RigFixture &rf : m_rig.fixtures())
    {
        if (doc == NULL || doc->fixture(rf.id) != rf.fixture)
            m_rigDirty = true;
    }
    if (m_rigDirty)
    {
        m_rig.build(doc, m_configs, m_layout, m_room);
        m_renderer.reset();
        m_rigDirty = false;
    }
    // stall recovery (19.5): after a long gap drop all running accents/strobes
    if (m_lastFrameMs >= 0 && nowMs - m_lastFrameMs > 2000)
        m_renderer.reset();
    m_lastFrameMs = nowMs;

    for (const ControlCommand &c : controls)
        m_director.applyControl(c.action, c.value, &m_builder);

    const MusicalState &s = m_builder.update(registry, nowMs, events, localFeatures);
    const ShowPlan &p = m_director.update(s, m_rig);
    m_serial++;
    return m_renderer.render(p, s, m_rig);
}

QJsonObject MusicModeEngine::showStateJson() const
{
    QJsonObject o = m_director.showStateJson(m_builder.state());
    o.insert("layoutLevel", m_rig.layoutLevel());
    o.insert("fixtures", m_rig.count());
    o.insert("suppressedFlashes", m_renderer.suppressedFlashes());
    return o;
}

VisualSnapshot MusicModeEngine::snapshot(bool output) const
{
    const DirectorSettings settings = m_director.settings();
    VisualSnapshot v;
    v.serial = m_serial;
    v.output = output;
    v.state = m_builder.state();
    v.plan = m_director.plan();
    v.live = m_builder.live();
    v.fixtures = m_renderer.outputs();
    v.genre = effectiveGenre(settings, v.state, v.plan.moment, &v.genreConfidence);
    v.venue = settings.venue;
    v.variety = settings.variety;
    v.layoutLevel = m_rig.layoutLevel();
    v.lights = m_rig.count();
    v.headLight = m_renderer.headLight();
    v.holdLook = m_director.holdLook() || m_director.autoMode() == false;
    v.freeze = m_director.movementFreeze();
    v.djSpot = m_director.djSpot();
    v.strobeHeld = m_director.strobeHeld();
    v.blinderHeld = m_director.blinderHeld();
    for (int c = 0; c < CtlCount; c++)
        v.controls[c] = m_director.control(c);
    v.flashes = m_ledger->recent();
    v.haze = settings.atmosphereAvailable && m_rig.hasRole(RoleAtmos);
    // the lamps in the room, as seen from the audience
    const Vec3 lo = m_rig.roomMin(), hi = m_rig.roomMax();
    auto place = [](double x, double a, double b) { return b - a > 0.01 ? clamp01((x - a) / (b - a)) : 0.5; };
    v.djX = place(m_rig.djPoint().x, lo.x, hi.x);
    QHash<quint32, const RigFixture *> byId;
    for (const RigFixture &rf : m_rig.fixtures())
        byId.insert(rf.id, &rf);
    for (const FixtureOutput &fo : v.fixtures)
    {
        const RigFixture *rf = byId.value(fo.fixtureId);
        if (rf == NULL || v.rays.size() >= 32)
            continue;
        LightRay ray;
        ray.x = 0.5 + 0.5 * qBound(-1.0, rf->emitter.xn, 1.0);
        ray.y = 1.0 - clamp01(rf->emitter.yn);      // the rig counts towards the audience, the screens into the room
        ray.z = clamp01(rf->emitter.zn);
        ray.beam = rf->isMover;
        if (rf->isMover && fo.pan >= 0.0 && fo.tilt >= 0.0)
        {
            const Vec3 d = Renderer::beamDirection(*rf, fo.pan, fo.tilt, m_rig);
            ray.dx = d.x;
            ray.dy = -d.y;
            ray.dz = d.z;
        }
        ray.r = fo.color.redF();
        ray.g = fo.color.greenF();
        ray.b = fo.color.blueF();
        ray.level = clamp01(qMax(fo.intensity, fo.whiteBar));
        v.rays << ray;
    }
    return v;
}

QStringList MusicModeEngine::rigSummary() const
{
    return m_rig.summary();
}

QStringList MusicModeEngine::rigWarnings() const
{
    return m_rig.warnings();
}

} // namespace MusicMode
