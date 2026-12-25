/*
  Q Light Controller Plus
  preview3dedit_test.cpp
*/

#include <QtTest>
#include <QColor>
#include <QRandomGenerator>

#include "preview3dedit_test.h"
#include "commands/editcontroller.h"
#include "protocol/snapshotcodec.h"

using namespace preview3d;

namespace
{

EditCommand makeCommand(CommandType type, const QVariantMap &params = QVariantMap())
{
    EditCommand c;
    c.type = type;
    c.params = params;
    return c;
}

QVariantMap trussMap(int id, const QVector3D &pos = QVector3D(0, 0, 3))
{
    TrussPiece t;
    t.id = id;
    t.pos = pos;
    return CommandCodec::trussToVariant(t);
}

FixturePlacement makePlacement(quint32 id, bool placed, const QVector3D &pos = QVector3D(1, 1, 2))
{
    FixturePlacement p;
    p.key.fixtureId = id;
    p.placed = placed;
    p.visible = placed;
    p.pos = pos;
    p.size = QVector3D(0.3f, 0.3f, 0.3f);
    p.gelColor = QColor(255, 255, 255);
    return p;
}

QByteArray comparableSnapshot(const Preview3DScene &scene)
{
    Preview3DScene copy = scene;
    copy.revision = 0;
    return SceneSnapshotCodec::encode(copy);
}

class MockBackend : public Preview3DEditBackend
{
public:
    QList<EditCommand> applied;
    bool captureExtras = true;
    bool failApply = false;

    bool captureExtraState(const EditCommand &command, const Preview3DScene &before,
                           QVariantMap &extra, QString *reason) override
    {
        Q_UNUSED(reason);
        if (captureExtras && command.type == CommandType::RemoveFixture)
        {
            FixturePlacementKey key;
            if (CommandCodec::keyFromVariant(command.params.value("key").toMap(), key))
                extra["monitorState"] = QStringLiteral("saved-%1").arg(key.fixtureId);
        }
        Q_UNUSED(before);
        return true;
    }

    bool applyCommand(const EditCommand &command, const Preview3DScene &before,
                      const Preview3DScene &after, QString *reason) override
    {
        Q_UNUSED(before);
        Q_UNUSED(after);
        if (failApply)
        {
            if (reason) *reason = "mock rejected";
            return false;
        }
        applied << command;
        return true;
    }
};

} // namespace

void Preview3DEdit_Test::trussCommandsAndUndoRedo()
{
    Preview3DEditController c;
    Preview3DScene initial = c.scene();
    const QByteArray original = comparableSnapshot(initial);

    EditResult r = c.apply(makeCommand(CommandType::AddTruss,
        QVariantMap{{"truss", trussMap(1, QVector3D(0, 0, 3))}}));
    QVERIFY2(r.accepted, qPrintable(r.reason));
    QCOMPARE(c.scene().trusses.size(), 1);
    QCOMPARE(r.revision, SceneRevision(1));

    r = c.apply(makeCommand(CommandType::AddTruss,
        QVariantMap{{"truss", trussMap(2, QVector3D(4, 0, 3))}}));
    QVERIFY(r.accepted);

    r = c.apply(makeCommand(CommandType::MoveTruss,
        QVariantMap{{"id", 1}, {"delta", QVector3D(1, 0, 0)}}));
    QVERIFY2(r.accepted, qPrintable(r.reason));
    QCOMPARE(c.scene().trusses.at(0).pos, QVector3D(1, 0, 3));

    r = c.apply(makeCommand(CommandType::RotateTruss,
        QVariantMap{{"id", 1}, {"yawDeg", 90.0}}));
    QVERIFY2(r.accepted, qPrintable(r.reason));

    r = c.apply(makeCommand(CommandType::SetTrussProperties,
        QVariantMap{{"id", 1}, {"properties", QVariantMap{{"length", 6.0}, {"visible", false}}}}));
    QVERIFY2(r.accepted, qPrintable(r.reason));
    QCOMPARE(c.scene().trusses.at(0).length, 6.0);
    QCOMPARE(c.scene().trusses.at(0).visible, false);

    // Link truss 1 port 0 to truss 2 port 1; truss 2 moves into place.
    r = c.apply(makeCommand(CommandType::LinkTrussPorts,
        QVariantMap{{"a", 1}, {"aPort", 0}, {"b", 2}, {"bPort", 1}}));
    QVERIFY2(r.accepted, qPrintable(r.reason));
    QCOMPARE(c.scene().links.size(), 1);

    // Moving the linked truss moves the whole group.
    const QVector3D before2 = c.scene().trusses.at(1).pos;
    r = c.apply(makeCommand(CommandType::MoveTruss,
        QVariantMap{{"id", 1}, {"delta", QVector3D(0, 2, 0)}}));
    QVERIFY(r.accepted);
    QCOMPARE(c.scene().trusses.at(1).pos, before2 + QVector3D(0, 2, 0));

    r = c.apply(makeCommand(CommandType::UnlinkTruss, QVariantMap{{"id", 1}}));
    QVERIFY(r.accepted);
    QCOMPARE(c.scene().links.size(), 0);

    QVariantList transformList;
    transformList << QVariantMap{{"id", 1},
                                 {"pos", QVector3D(3, 3, 3)},
                                 {"rot", QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), 45.0)}};
    r = c.apply(makeCommand(CommandType::MoveTruss,
                            QVariantMap{{"transforms", transformList}}));
    QVERIFY(r.accepted);

    // Invalid commands do not change the scene.
    const QByteArray beforeInvalid = comparableSnapshot(c.scene());
    r = c.apply(makeCommand(CommandType::MoveTruss,
        QVariantMap{{"id", 999}, {"delta", QVector3D(1, 0, 0)}}));
    QVERIFY(!r.accepted);
    r = c.apply(makeCommand(CommandType::SetTrussProperties,
        QVariantMap{{"id", 1}, {"properties", QVariantMap{{"length", -1.0}}}}));
    QVERIFY(!r.accepted);
    r = c.apply(makeCommand(CommandType::LinkTrussPorts,
        QVariantMap{{"a", 1}, {"aPort", 10}, {"b", 2}, {"bPort", 0}}));
    QVERIFY(!r.accepted);
    QCOMPARE(comparableSnapshot(c.scene()), beforeInvalid);

    // RemoveTruss + undo restores the truss and its links.
    r = c.apply(makeCommand(CommandType::LinkTrussPorts,
        QVariantMap{{"a", 1}, {"aPort", 0}, {"b", 2}, {"bPort", 1}}));
    QVERIFY(r.accepted);
    r = c.apply(makeCommand(CommandType::RemoveTruss, QVariantMap{{"id", 2}}));
    QVERIFY(r.accepted);
    QCOMPARE(c.scene().trusses.size(), 1);
    QCOMPARE(c.scene().links.size(), 0);
    r = c.undo();
    QVERIFY2(r.accepted, qPrintable(r.reason));
    QCOMPARE(c.scene().trusses.size(), 2);
    QCOMPARE(c.scene().links.size(), 1);
    r = c.redo();
    QVERIFY(r.accepted);
    QCOMPARE(c.scene().trusses.size(), 1);

    // Undo everything back to the original empty scene.
    while (c.canUndo())
    {
        r = c.undo();
        QVERIFY2(r.accepted, qPrintable(r.reason));
    }
    QCOMPARE(comparableSnapshot(c.scene()), original);
    QVERIFY(c.canRedo());
}

void Preview3DEdit_Test::fixtureCommandsAndMonitorCapture()
{
    MockBackend backend;
    Preview3DEditController c;
    c.setBackend(&backend);
    QList<FixturePlacement> placements;
    placements << makePlacement(1, true) << makePlacement(2, false);
    // Ensure fixture 2 is placed only via PlaceFixture from an unplaced entry.
    Preview3DScene seed = c.scene();
    seed.placements = placements;
    c.setScene(seed);

    QVariantMap placement2 = CommandCodec::placementToVariant(makePlacement(2, true));
    EditResult r = c.apply(makeCommand(CommandType::PlaceFixture,
        QVariantMap{{"placement", placement2}}));
    QVERIFY2(r.accepted, qPrintable(r.reason));
    QCOMPARE(c.scene().placements.size(), 2);
    QVERIFY(c.scene().placements.at(1).placed);

    // Placing an already placed fixture is rejected.
    r = c.apply(makeCommand(CommandType::PlaceFixture,
        QVariantMap{{"placement", placement2}}));
    QVERIFY(!r.accepted);

    r = c.apply(makeCommand(CommandType::MoveFixture,
        QVariantMap{{"key", CommandCodec::keyToVariant(FixturePlacementKey{2, 0, 0})},
                    {"pos", QVector3D(3, 4, 5)}}));
    QVERIFY(r.accepted);
    QCOMPARE(c.scene().placements.at(1).pos, QVector3D(3, 4, 5));

    r = c.apply(makeCommand(CommandType::SetFixture3DProperties,
        QVariantMap{{"key", CommandCodec::keyToVariant(FixturePlacementKey{2, 0, 0})},
                    {"properties", QVariantMap{{"yaw", 45.0}, {"pitch", -10.0},
                                               {"visible", false},
                                               {"name", "Renamed"},
                                               {"gelColor", QColor(255, 0, 0)}}}}));
    QVERIFY2(r.accepted, qPrintable(r.reason));
    QCOMPARE(c.scene().placements.at(1).yaw, 45.0);
    QCOMPARE(c.scene().placements.at(1).visible, false);
    QCOMPARE(c.scene().placements.at(1).name, QString("Renamed"));
    QCOMPARE(c.scene().placements.at(1).gelColor, QColor(255, 0, 0));

    // RemoveFixture captures complete monitor state in the inverse command.
    backend.applied.clear();
    r = c.apply(makeCommand(CommandType::RemoveFixture,
        QVariantMap{{"key", CommandCodec::keyToVariant(FixturePlacementKey{2, 0, 0})}}));
    QVERIFY(r.accepted);
    QVERIFY(!c.scene().placements.at(1).placed);
    r = c.undo();
    QVERIFY2(r.accepted, qPrintable(r.reason));
    QVERIFY(c.scene().placements.at(1).placed);
    QCOMPARE(c.scene().placements.at(1).pos, QVector3D(3, 4, 5));
    QVERIFY(!backend.applied.isEmpty());
    const EditCommand undoAppl = backend.applied.last();
    QCOMPARE(undoAppl.type, CommandType::PlaceFixture);
    QVERIFY(undoAppl.params.value("extra").toMap().contains("monitorState"));
    r = c.redo();
    QVERIFY(r.accepted);
    QVERIFY(!c.scene().placements.at(1).placed);
    r = c.undo();   // undo RemoveFixture -> PlaceFixture
    QVERIFY(r.accepted);
    QVERIFY(c.scene().placements.at(1).placed);
    r = c.undo();   // undo SetFixture3DProperties
    QVERIFY(r.accepted);
    QCOMPARE(c.scene().placements.at(1).yaw, 0.0);
    QVERIFY(c.scene().placements.at(1).placed);
    r = c.undo();   // undo MoveFixture
    QVERIFY(r.accepted);
    QCOMPARE(c.scene().placements.at(1).pos, QVector3D(1, 1, 2));
    r = c.undo();   // undo PlaceFixture
    QVERIFY(r.accepted);
    QVERIFY(!c.scene().placements.at(1).placed);
}

void Preview3DEdit_Test::operateModeRejectsEdits()
{
    Preview3DEditController c;
    EditResult r = c.apply(makeCommand(CommandType::AddTruss,
        QVariantMap{{"truss", trussMap(1)}}));
    QVERIFY(r.accepted);
    c.setOperateMode(true);
    QVERIFY(c.isOperateMode());

    r = c.apply(makeCommand(CommandType::MoveTruss,
        QVariantMap{{"id", 1}, {"delta", QVector3D(1, 0, 0)}}));
    QCOMPARE(r.code, EditResult::OperateMode);
    QVERIFY(!r.accepted);
    r = c.undo();
    QCOMPARE(r.code, EditResult::OperateMode);
    r = c.redo();
    QCOMPARE(r.code, EditResult::OperateMode);
    QCOMPARE(c.scene().trusses.at(0).pos, QVector3D(0, 0, 3));

    c.setOperateMode(false);
    r = c.undo();
    QVERIFY(r.accepted);
    QCOMPARE(c.scene().trusses.size(), 0);
}

void Preview3DEdit_Test::staleRevisionAndOutsideChanges()
{
    Preview3DEditController c;
    EditCommand cmd = makeCommand(CommandType::AddTruss,
        QVariantMap{{"truss", trussMap(1)}});
    cmd.baseRevision = 99;
    EditResult r = c.apply(cmd);
    QCOMPARE(r.code, EditResult::StaleRevision);
    QCOMPARE(c.scene().trusses.size(), 0);

    r = c.apply(makeCommand(CommandType::AddTruss,
        QVariantMap{{"truss", trussMap(1)}}));
    QVERIFY(r.accepted);
    const QVariantMap key = CommandCodec::keyToVariant(FixturePlacementKey{1, 0, 0});
    Preview3DScene withFixture = c.scene();
    withFixture.placements << makePlacement(1, true);
    c.notifyExternalChange(withFixture, QSet<quint32>{1}, QSet<int>(), false);
    QCOMPARE(c.undoDepth(), 1); // truss command touches truss 1 only

    r = c.apply(makeCommand(CommandType::SetFixture3DProperties,
        QVariantMap{{"key", key}, {"properties", QVariantMap{{"yaw", 10.0}}}}));
    QVERIFY(r.accepted);
    QCOMPARE(c.undoDepth(), 2);

    Preview3DScene changed = c.scene();
    changed.placements[0].pos = QVector3D(9, 9, 9);
    c.notifyExternalChange(changed, QSet<quint32>{1}, QSet<int>(), false);
    QCOMPARE(c.undoDepth(), 1); // fixture edit touching fixture 1 dropped
    QCOMPARE(c.scene().revision, SceneRevision(4));

    c.notifyExternalChange(changed, QSet<quint32>(), QSet<int>(), true);
    QCOMPARE(c.undoDepth(), 0);
    QCOMPARE(c.redoDepth(), 0);
}

void Preview3DEdit_Test::gesturesAreOneUndoEntry()
{
    Preview3DEditController c;
    QVERIFY(c.apply(makeCommand(CommandType::AddTruss,
        QVariantMap{{"truss", trussMap(1, QVector3D(0, 0, 3))}})).accepted);
    QCOMPARE(c.undoDepth(), 1);

    EditResult r = c.beginGesture(CommandType::MoveTruss);
    QVERIFY(r.accepted);
    r = c.updateGesture(makeCommand(CommandType::MoveTruss,
        QVariantMap{{"id", 1}, {"pos", QVector3D(1, 0, 3)}}));
    QVERIFY(r.accepted);
    r = c.updateGesture(makeCommand(CommandType::MoveTruss,
        QVariantMap{{"id", 1}, {"pos", QVector3D(2, 0, 3)}}));
    QVERIFY(r.accepted);
    QVERIFY(c.isGestureActive());
    QCOMPARE(c.scene().trusses.at(0).pos, QVector3D(2, 0, 3));
    QCOMPARE(c.undoDepth(), 1);
    r = c.endGesture();
    QVERIFY(r.accepted);
    QVERIFY(!c.isGestureActive());
    QCOMPARE(c.undoDepth(), 2);

    r = c.undo();
    QVERIFY(r.accepted);
    QCOMPARE(c.scene().trusses.at(0).pos, QVector3D(0, 0, 3));
    r = c.redo();
    QVERIFY(r.accepted);
    QCOMPARE(c.scene().trusses.at(0).pos, QVector3D(2, 0, 3));

    // Cancel restores the pre-gesture state without history.
    QVERIFY(c.beginGesture(CommandType::MoveTruss).accepted);
    QVERIFY(c.updateGesture(makeCommand(CommandType::MoveTruss,
        QVariantMap{{"id", 1}, {"pos", QVector3D(8, 0, 3)}})).accepted);
    c.cancelGesture();
    QCOMPARE(c.scene().trusses.at(0).pos, QVector3D(2, 0, 3));
    QCOMPARE(c.undoDepth(), 2);
}

void Preview3DEdit_Test::randomCommandsUndoRedo()
{
    Preview3DEditController c;
    c.setUndoLimit(5000);
    Preview3DScene seed = c.scene();
    TrussPiece t1, t2;
    t1.id = 1;
    t2.id = 2;
    seed.trusses << t1 << t2;
    seed.placements << makePlacement(1, true) << makePlacement(2, true)
                    << makePlacement(3, false) << makePlacement(4, false);
    for (TrussPiece &t : seed.trusses)
    {
        t.type = TrussType::Box;
        t.profile = TrussType::Box;
        t.length = 4.0;
        t.width = 0.3;
        t.height = 0.3;
        t.bayLength = 0.5;
    }
    seed.trusses[0].id = 1;
    seed.trusses[0].pos = QVector3D(-2, 0, 3);
    seed.trusses[1].id = 2;
    seed.trusses[1].pos = QVector3D(3, 0, 3);
    seed.environment.dimensions = QVector3D(8, 6, 3);
    c.setScene(seed);
    c.clearHistory();

    const QByteArray original = comparableSnapshot(c.scene());
    QRandomGenerator rng(0x5EED1234u);
    int accepted = 0;
    for (int i = 0; i < 1000; ++i)
    {
        const Preview3DScene &s = c.scene();
        EditCommand cmd;
        switch (rng.bounded(13))
        {
        case 0: // AddTruss
        {
            int nextId = 1;
            for (const TrussPiece &t : s.trusses)
                nextId = qMax(nextId, t.id + 1);
            TrussPiece t;
            t.id = nextId;
            t.type = TrussType(rng.bounded(int(TrussType::Cross6) + 1));
            t.profile = TrussType(rng.bounded(3));
            t.length = 1.0 + rng.bounded(6.0);
            t.width = 0.2 + rng.bounded(0.3);
            t.height = 0.2 + rng.bounded(0.3);
            t.bayLength = 0.25 + rng.bounded(0.5);
            t.pos = QVector3D(float(rng.bounded(10.0) - 5.0),
                              float(rng.bounded(10.0) - 5.0), 2.0f + float(rng.bounded(3.0)));
            t.rot = QQuaternion::fromAxisAndAngle(QVector3D(0, 0, 1), float(rng.bounded(360.0)));
            cmd = makeCommand(CommandType::AddTruss,
                              QVariantMap{{"truss", CommandCodec::trussToVariant(t)}});
            break;
        }
        case 1: // MoveTruss
            if (s.trusses.isEmpty()) continue;
            cmd = makeCommand(CommandType::MoveTruss,
                QVariantMap{{"id", s.trusses.at(rng.bounded(s.trusses.size())).id},
                            {"delta", QVector3D(float(rng.bounded(2.0) - 1.0),
                                                float(rng.bounded(2.0) - 1.0), 0.0f)}});
            break;
        case 2: // RotateTruss
            if (s.trusses.isEmpty()) continue;
            cmd = makeCommand(CommandType::RotateTruss,
                QVariantMap{{"id", s.trusses.at(rng.bounded(s.trusses.size())).id},
                            {"yawDeg", double(rng.bounded(360))}});
            break;
        case 3: // SetTrussProperties
            if (s.trusses.isEmpty()) continue;
            cmd = makeCommand(CommandType::SetTrussProperties,
                QVariantMap{{"id", s.trusses.at(rng.bounded(s.trusses.size())).id},
                            {"properties", QVariantMap{{"length", 1.0 + rng.bounded(5.0)},
                                                       {"visible", bool(rng.bounded(2))},
                                                       {"color", QColor(rng.bounded(255),
                                                                        rng.bounded(255),
                                                                        rng.bounded(255))}}}});
            break;
        case 4: // RemoveTruss
            if (s.trusses.isEmpty()) continue;
            cmd = makeCommand(CommandType::RemoveTruss,
                QVariantMap{{"id", s.trusses.at(rng.bounded(s.trusses.size())).id}});
            break;
        case 5: // LinkTrussPorts
        {
            if (s.trusses.size() < 2) continue;
            const TrussPiece &a = s.trusses.at(rng.bounded(s.trusses.size()));
            const TrussPiece &b = s.trusses.at(rng.bounded(s.trusses.size()));
            cmd = makeCommand(CommandType::LinkTrussPorts,
                QVariantMap{{"a", a.id}, {"aPort", rng.bounded(2)},
                            {"b", b.id}, {"bPort", rng.bounded(2)}});
            break;
        }
        case 6: // UnlinkTruss
            if (s.trusses.isEmpty() || s.links.isEmpty()) continue;
            cmd = makeCommand(CommandType::UnlinkTruss,
                QVariantMap{{"id", s.links.at(rng.bounded(s.links.size())).a}});
            break;
        case 7: // MoveFixture
        {
            QList<int> placed;
            for (int i = 0; i < s.placements.size(); ++i)
                if (s.placements.at(i).placed) placed << i;
            if (placed.isEmpty()) continue;
            const FixturePlacement &p = s.placements.at(placed.at(rng.bounded(placed.size())));
            cmd = makeCommand(CommandType::MoveFixture,
                QVariantMap{{"key", CommandCodec::keyToVariant(p.key)},
                            {"pos", QVector3D(float(rng.bounded(8.0) - 4.0),
                                              float(rng.bounded(8.0) - 4.0),
                                              float(rng.bounded(4.0)))}});
            break;
        }
        case 8: // SetFixture3DProperties
        {
            QList<int> placed;
            for (int i = 0; i < s.placements.size(); ++i)
                if (s.placements.at(i).placed) placed << i;
            if (placed.isEmpty()) continue;
            const FixturePlacement &p = s.placements.at(placed.at(rng.bounded(placed.size())));
            cmd = makeCommand(CommandType::SetFixture3DProperties,
                QVariantMap{{"key", CommandCodec::keyToVariant(p.key)},
                            {"properties", QVariantMap{
                                {"yaw", double(rng.bounded(360) - 180)},
                                {"pitch", double(rng.bounded(180) - 90)},
                                {"visible", bool(rng.bounded(2))}}}});
            break;
        }
        case 9: // PlaceFixture
        {
            QList<int> unplaced;
            for (int i = 0; i < s.placements.size(); ++i)
                if (!s.placements.at(i).placed) unplaced << i;
            if (unplaced.isEmpty()) continue;
            FixturePlacement p = s.placements.at(unplaced.at(rng.bounded(unplaced.size())));
            p.placed = true;
            p.visible = true;
            p.pos = QVector3D(float(rng.bounded(6.0) - 3.0),
                              float(rng.bounded(6.0) - 3.0), float(rng.bounded(3.0)));
            if (!CommandCodec::placementFromVariant(CommandCodec::placementToVariant(p), p))
                continue;
            cmd = makeCommand(CommandType::PlaceFixture,
                QVariantMap{{"placement", CommandCodec::placementToVariant(p)}});
            break;
        }
        case 10: // RemoveFixture
        {
            QList<int> placed;
            for (int i = 0; i < s.placements.size(); ++i)
                if (s.placements.at(i).placed) placed << i;
            if (placed.isEmpty()) continue;
            const FixturePlacement &p = s.placements.at(placed.at(rng.bounded(placed.size())));
            cmd = makeCommand(CommandType::RemoveFixture,
                QVariantMap{{"key", CommandCodec::keyToVariant(p.key)}});
            break;
        }
        case 11: // SetLighting
            cmd = makeCommand(CommandType::SetLighting,
                QVariantMap{{"ambientLevel", double(rng.bounded(101)) / 100.0}});
            break;
        case 12: // SetEnvironment
        {
            EnvironmentDesc e;
            e.mode = (rng.bounded(2) == 0) ? EnvironmentMode::Cuboid : EnvironmentMode::Imported;
            e.dimensions = QVector3D(float(4 + rng.bounded(10)),
                                     float(4 + rng.bounded(10)),
                                     float(2 + rng.bounded(5)));
            e.offset = QVector3D(float(rng.bounded(2) - 1),
                                 float(rng.bounded(2) - 1), 0.0f);
            e.yaw = double(rng.bounded(360) - 180);
            cmd = makeCommand(CommandType::SetEnvironment,
                QVariantMap{{"environment", CommandCodec::environmentToVariant(e)}});
            break;
        }
        }
        EditResult r = c.apply(cmd);
        if (r.accepted)
            ++accepted;
    }
    QVERIFY2(accepted >= 700, qPrintable(QString("only %1 accepted").arg(accepted)));
    QCOMPARE(c.undoDepth(), qMin(accepted, 5000));
    const QByteArray finalSnapshot = comparableSnapshot(c.scene());

    int undone = 0;
    while (c.canUndo())
    {
        EditResult r = c.undo();
        QVERIFY2(r.accepted, qPrintable(r.reason));
        ++undone;
    }
    QCOMPARE(undone, accepted);
    QCOMPARE(comparableSnapshot(c.scene()), original);

    int redone = 0;
    while (c.canRedo())
    {
        EditResult r = c.redo();
        QVERIFY2(r.accepted, qPrintable(r.reason));
        ++redone;
    }
    QCOMPARE(redone, accepted);
    QCOMPARE(comparableSnapshot(c.scene()), finalSnapshot);
}

void Preview3DEdit_Test::molletonCommandsUndoRedo()
{
    Preview3DEditController c;
    const QByteArray original = comparableSnapshot(c.scene());
    EditResult r = c.apply(makeCommand(CommandType::SetMolleton,
        QVariantMap{{"side", 0}, {"enabled", true}}));
    QVERIFY2(r.accepted, qPrintable(r.reason));
    QCOMPARE(c.scene().molletonSides, quint8(1));
    r = c.apply(makeCommand(CommandType::SetMolleton,
        QVariantMap{{"side", 3}, {"enabled", true}}));
    QVERIFY(r.accepted);
    QCOMPARE(c.scene().molletonSides, quint8(9));
    r = c.apply(makeCommand(CommandType::SetMolleton,
        QVariantMap{{"side", 0}, {"enabled", false}}));
    QVERIFY(r.accepted);
    QCOMPARE(c.scene().molletonSides, quint8(8));
    r = c.apply(makeCommand(CommandType::SetMolleton,
        QVariantMap{{"side", 9}, {"enabled", true}}));
    QVERIFY(!r.accepted);
    r = c.apply(makeCommand(CommandType::SetMolleton,
        QVariantMap{{"enabled", true}}));
    QVERIFY(!r.accepted);

    QVERIFY(c.undo().accepted);
    QCOMPARE(c.scene().molletonSides, quint8(9));
    QVERIFY(c.undo().accepted);
    QCOMPARE(c.scene().molletonSides, quint8(1));
    QVERIFY(c.undo().accepted);
    QCOMPARE(c.scene().molletonSides, quint8(0));
    QCOMPARE(comparableSnapshot(c.scene()), original);
    QVERIFY(c.redo().accepted);
    QCOMPARE(c.scene().molletonSides, quint8(1));
    QVERIFY(c.redo().accepted);
    QCOMPARE(c.scene().molletonSides, quint8(9));
    QVERIFY(c.redo().accepted);
    QCOMPARE(c.scene().molletonSides, quint8(8));

    c.setOperateMode(true);
    r = c.apply(makeCommand(CommandType::SetMolleton,
        QVariantMap{{"side", 0}, {"enabled", true}}));
    QCOMPARE(r.code, EditResult::OperateMode);
    QVERIFY(!c.undo().accepted);
}

QTEST_MAIN(Preview3DEdit_Test)
