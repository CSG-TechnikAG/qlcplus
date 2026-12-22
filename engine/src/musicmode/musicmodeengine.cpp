/*
  Q Light Controller Plus
  musicmodeengine.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "musicmodeengine.h"
#include "doc.h"

namespace MusicMode
{

MusicModeEngine::MusicModeEngine()
    : m_rigDirty(true)
    , m_lastFrameMs(-1)
{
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

QStringList MusicModeEngine::rigSummary() const
{
    return m_rig.summary();
}

QStringList MusicModeEngine::rigWarnings() const
{
    return m_rig.warnings();
}

} // namespace MusicMode
