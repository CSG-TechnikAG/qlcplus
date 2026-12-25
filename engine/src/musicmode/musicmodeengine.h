/*
  Q Light Controller Plus
  musicmodeengine.h

  Music Mode concept engine facade: SourceRegistry -> StateBuilder ->
  ShowDirector -> Renderer. One instance per Live Music widget.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MUSICMODEENGINE_H
#define MUSICMODEENGINE_H

#include <QJsonObject>
#include <QList>

#include "mmdirector.h"
#include "mmflash.h"
#include "mmrender.h"
#include "mmrig.h"
#include "mmsources.h"
#include "mmstate.h"

class Doc;

namespace MusicMode
{

struct VisualSnapshot;

class MusicModeEngine
{
public:
    MusicModeEngine();

    /** Fixture selection (with role/class overrides). Rebuilds the rig lazily. */
    void setFixtures(const QList<RigFixtureConfig> &configs);
    /** Positions from the 3D view / Stage Geometry (world metres). */
    void setLayout(const QList<LayoutInput> &layout, const RoomInput &room);
    void setSettings(const DirectorSettings &settings);
    DirectorSettings settings() const { return m_director.settings(); }
    /** Force a rig rebuild on the next frame (fixture definitions changed). */
    void invalidate() { m_rigDirty = true; }
    void reset();

    /** Operator control (API or UI). */
    bool control(const QString &action, const QJsonValue &value);

    /** Render one frame. `events`/`controls` are those received since the last frame. */
    DmxFrame render(Doc *doc, const SourceRegistry &registry, qint64 nowMs,
                    const QList<LiveEvent> &events, const QList<ControlCommand> &controls,
                    const LiveFeatures &localFeatures);

    const MusicalState &state() const { return m_builder.state(); }
    const ShowPlan &plan() const { return m_director.plan(); }
    const Rig &rig() const { return m_rig; }
    const ShowDirector &director() const { return m_director; }
    const Renderer &renderer() const { return m_renderer; }
    QJsonObject showStateJson() const;

    /** Large-area flashes of the lights and the screens. */
    FlashLedger &flashLedger() { return *m_ledger; }
    const FlashLedger &flashLedger() const { return *m_ledger; }
    /** The last frame as the screens see it. \a output: the show is live. */
    VisualSnapshot snapshot(bool output) const;

    /** Rig description + warnings for the setup UI. */
    QStringList rigSummary() const;
    QStringList rigWarnings() const;

private:
    QList<RigFixtureConfig> m_configs;
    QList<LayoutInput> m_layout;
    RoomInput m_room;
    bool m_rigDirty;
    Rig m_rig;
    StateBuilder m_builder;
    ShowDirector m_director;
    Renderer m_renderer;
    QSharedPointer<FlashLedger> m_ledger;
    qint64 m_lastFrameMs;
    quint32 m_serial;
};

} // namespace MusicMode

#endif // MUSICMODEENGINE_H
