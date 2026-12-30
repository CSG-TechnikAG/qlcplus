/*
  Q Light Controller Plus
  editcontroller.h

  Validated, revisioned command transactions and scoped undo/redo for the 3D
  scene. UI/Doc adapters implement Preview3DEditBackend to mirror accepted
  commands; the controller itself only depends on the core scene model.
*/

#ifndef EDITCONTROLLER_H
#define EDITCONTROLLER_H

#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QVariantMap>

#include "scene/preview3dscene.h"

namespace preview3d
{

enum class CommandType : quint16
{
    MoveTruss = 0,
    RotateTruss,
    SetTrussProperties,
    AddTruss,
    RemoveTruss,
    LinkTrussPorts,
    UnlinkTruss,
    MoveFixture,
    SetFixture3DProperties,
    PlaceFixture,
    RemoveFixture,
    SetEnvironment,
    SetLighting,
    SetMolleton,
    AddScreen,
    RemoveScreen,
    MoveScreen,
    RotateScreen,
    SetScreenProperties,
    SetScreensEnabled
};

QString commandTypeName(CommandType type);
bool commandTypeFromName(const QString &name, CommandType &type);

struct EditCommand
{
    CommandType type = CommandType::SetLighting;
    QVariantMap params;
    quint64 transactionId = 0;
    SceneRevision baseRevision = 0;   // 0 = no stale-revision check
};

struct EditResult
{
    enum Code
    {
        Ok = 0,
        InvalidCommand,
        NotFound,
        OutOfRange,
        StaleRevision,
        OperateMode,
        Conflict,
        RejectedByBackend
    };
    bool accepted = false;
    Code code = Ok;
    QString reason;
    SceneRevision revision = 0;
};

class Preview3DEditBackend
{
public:
    virtual ~Preview3DEditBackend() {}

    virtual bool validateCommand(const EditCommand &command,
                                 const Preview3DScene &before,
                                 QString *reason)
    {
        Q_UNUSED(command);
        Q_UNUSED(before);
        Q_UNUSED(reason);
        return true;
    }

    virtual bool captureExtraState(const EditCommand &command,
                                   const Preview3DScene &before,
                                   QVariantMap &extra,
                                   QString *reason)
    {
        Q_UNUSED(command);
        Q_UNUSED(before);
        Q_UNUSED(extra);
        Q_UNUSED(reason);
        return true;
    }

    virtual bool applyCommand(const EditCommand &command,
                              const Preview3DScene &before,
                              const Preview3DScene &after,
                              QString *reason) = 0;
};

namespace CommandCodec
{
QVariantMap trussToVariant(const TrussPiece &truss);
bool trussFromVariant(const QVariantMap &map, TrussPiece &truss, QString *error = nullptr);
QVariantMap linkToVariant(const TrussLinkData &link);
bool linkFromVariant(const QVariantMap &map, TrussLinkData &link, QString *error = nullptr);
QVariantMap keyToVariant(const FixturePlacementKey &key);
bool keyFromVariant(const QVariantMap &map, FixturePlacementKey &key, QString *error = nullptr);
QVariantMap placementToVariant(const FixturePlacement &placement);
bool placementFromVariant(const QVariantMap &map, FixturePlacement &placement,
                          QString *error = nullptr);
QVariantMap environmentToVariant(const EnvironmentDesc &environment);
bool environmentFromVariant(const QVariantMap &map, EnvironmentDesc &environment,
                            QString *error = nullptr);
QVariantMap screenToVariant(const ScreenDesc &screen);
bool screenFromVariant(const QVariantMap &map, ScreenDesc &screen,
                       QString *error = nullptr);
}

class Preview3DEditController : public QObject
{
    Q_OBJECT

public:
    explicit Preview3DEditController(QObject *parent = nullptr);

    void setBackend(Preview3DEditBackend *backend);

    const Preview3DScene &scene() const { return m_scene; }
    void setScene(const Preview3DScene &scene);
    void clearHistory();

    bool isOperateMode() const { return m_operateMode; }
    void setOperateMode(bool on);

    void setUndoLimit(int limit);
    int undoLimit() const { return m_undoLimit; }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    int undoDepth() const { return m_undo.size(); }
    int redoDepth() const { return m_redo.size(); }

    EditResult apply(const EditCommand &command);
    EditResult undo();
    EditResult redo();

    EditResult beginGesture(CommandType type, const QVariantMap &initialParams = QVariantMap());
    EditResult updateGesture(const EditCommand &command);
    EditResult endGesture();
    void cancelGesture();
    bool isGestureActive() const { return m_gestureActive; }

    /** Outside changes: bump the revision and drop affected history entries. */
    void notifyExternalChange(const Preview3DScene &scene,
                              const QSet<quint32> &fixtureIds = QSet<quint32>(),
                              const QSet<int> &trussIds = QSet<int>(),
                              bool clearAll = false,
                              const QSet<int> &screenIds = QSet<int>());

    /** Exposed for tests and command validation. */
    static bool applyToScene(const EditCommand &command,
                             const Preview3DScene &before,
                             Preview3DScene &after,
                             EditCommand &inverse,
                             QString &reason);

signals:
    void sceneChanged();
    void historyChanged();
    void operateModeChanged(bool on);

private:
    struct HistoryEntry
    {
        EditCommand forward;
        EditCommand inverse;
        SceneRevision revision = 0;
    };

    EditResult applyInternal(const EditCommand &command, bool recordHistory,
                             bool incrementRevision, HistoryEntry *entryOut = nullptr);
    bool validateAndApply(const EditCommand &command, const Preview3DScene &before,
                          Preview3DScene &after, EditCommand &inverse,
                          QString &reason, EditResult::Code &code);
    static bool touchesFixture(const EditCommand &command, quint32 fixtureId);
    static bool touchesTruss(const EditCommand &command, int trussId);
    static bool touchesEnvironment(const EditCommand &command);
    static bool touchesLighting(const EditCommand &command);
    static bool touchesScreen(const EditCommand &command, int screenId);

    Preview3DScene m_scene;
    Preview3DEditBackend *m_backend = nullptr;
    QList<HistoryEntry> m_undo;
    QList<EditCommand> m_redo;
    int m_undoLimit = 100;
    bool m_operateMode = false;
    quint64 m_nextTransactionId = 1;

    bool m_gestureActive = false;
    Preview3DScene m_gestureBeforeScene;
    Preview3DScene m_gestureCurrentScene;
    EditCommand m_gestureForward;
    EditCommand m_gestureInverse;
    bool m_gestureHasUpdate = false;
};

} // namespace preview3d

Q_DECLARE_METATYPE(preview3d::EditCommand)

#endif // EDITCONTROLLER_H
