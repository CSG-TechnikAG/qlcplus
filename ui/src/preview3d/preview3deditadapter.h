/*
  Q Light Controller Plus
  preview3deditadapter.h

  UI binding for the core Preview3DEditController: routes desktop 3D edits
  through validated command transactions and mirrors accepted state into the
  truss/fixture models, Fixture Monitor and 3D extras.
*/

#ifndef PREVIEW3DEDITADAPTER_H
#define PREVIEW3DEDITADAPTER_H

#include <QObject>
#include <QString>
#include <QVariantMap>
#include <QVector3D>

#include "commands/editcontroller.h"

class Doc;
class Truss;
class TrussScene;
class FixtureScene;
class ScreenScene;

class Preview3DCommands final : public QObject, public preview3d::Preview3DEditBackend
{
    Q_OBJECT

public:
    Preview3DCommands(Doc *doc, TrussScene *trussScene, FixtureScene *fixtureScene,
                      QObject *parent = NULL);
    Preview3DCommands(Doc *doc, TrussScene *trussScene, FixtureScene *fixtureScene,
                      ScreenScene *screenScene, QObject *parent = NULL);

    preview3d::Preview3DEditController *controller() { return &m_controller; }
    const preview3d::Preview3DEditController *controller() const { return &m_controller; }
    bool isApplying() const { return m_applying > 0; }

    void setScreenScene(ScreenScene *screenScene);
    void setScreenPicture(const QImage &picture);
    void rebuildSceneFromUi(bool clearHistory);
    void notifyExternalFromUi(bool clearAll = false, bool fixturesChanged = false);
    void updateOperateMode();
    void loadSceneExtensions(const preview3d::LightingSettings &lighting,
                             const preview3d::EnvironmentDesc &environment,
                             quint8 molletonSides = 0);
    preview3d::LightingSettings lightingSettings() const { return m_controller.scene().lighting; }
    preview3d::EnvironmentDesc environmentDesc() const { return m_controller.scene().environment; }
    quint8 molletonSides() const { return m_controller.scene().molletonSides; }

    int addTruss(const Truss &t);
    bool replaceTruss(const Truss &t);
    bool removeTruss(int id);
    bool unlinkTruss(int id);
    bool linkTrusses(int aId, int aPort, int bId, int bPort);
    bool placeTrussOnFloor(int id, double floorZ);
    bool setTrussProperties(int id, const QVariantMap &properties);

    bool beginTrussDrag(int id);
    bool dragTruss(int id, const QVector3D &delta);
    bool endTrussDrag();
    void cancelTrussDrag();

    bool setFixtureFields(quint32 id, double x, double y, double z,
                          double yaw, double pitch, bool visible);
    bool moveFixture(quint32 id, const QVector3D &pos);
    bool beginFixtureDrag(quint32 id);
    bool dragFixture(quint32 id, const QVector3D &pos);
    bool endFixtureDrag();
    void cancelFixtureDrag();
    bool placeFixture(quint32 id, const QVector3D &pos, double yaw, double pitch);
    bool removeFixture(quint32 id);

    int addScreen(const preview3d::ScreenDesc &screen);
    bool moveScreen(int id, const QVector3D &pos);
    bool rotateScreen(int id, double yawDeg);
    bool setScreenProperties(int id, const QVariantMap &properties);
    bool setScreensEnabled(bool enabled);
    bool removeScreen(int id);

    bool setAmbientLevel(double level);
    bool setEnvironment(const preview3d::EnvironmentDesc &environment);
    bool setMolleton(int side, bool enabled);

    bool undo();
    bool redo();
    QString lastError() const { return m_lastError; }

    // Preview3DEditBackend
    bool captureExtraState(const preview3d::EditCommand &command,
                           const preview3d::Preview3DScene &before,
                           QVariantMap &extra, QString *reason) override;
    bool applyCommand(const preview3d::EditCommand &command,
                      const preview3d::Preview3DScene &before,
                      const preview3d::Preview3DScene &after,
                      QString *reason) override;

signals:
    void historyStateChanged();
    void environmentOrLightingChanged();

private:
    preview3d::Preview3DScene sceneFromUi() const;
    bool applyResult(const preview3d::EditResult &result);
    void markModified();

    Doc *m_doc;
    TrussScene *m_trussScene;
    FixtureScene *m_fixtureScene;
    ScreenScene *m_screenScene = NULL;
    preview3d::Preview3DEditController m_controller;
    int m_applying = 0;
    QString m_lastError;

    int m_dragTrussId = 0;
    QVector3D m_dragTrussStartPos;
    QVector3D m_dragTrussDelta;

    quint32 m_dragFixtureId = 0;
    bool m_draggingFixture = false;
};

#endif // PREVIEW3DEDITADAPTER_H
