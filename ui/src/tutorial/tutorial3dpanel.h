/*
  Q Light Controller Plus
  tutorial3dpanel.h

  Floating tutorial 3D window. It reuses the 3D Preview renderer and shows
  only the stage view plus a compact top bar with Fit/Reset. The window cannot
  be closed while the tutorial is running; the manager hides it when needed.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at
      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef TUTORIAL3DPANEL_H
#define TUTORIAL3DPANEL_H

#include <QWidget>

class Preview3DView;
class FixtureScene;
class TrussScene;
class Preview3DRenderBackend;
class QLabel;
class QPushButton;
class Doc;

class Tutorial3DPanel final : public QWidget
{
    Q_OBJECT

public:
    explicit Tutorial3DPanel(QWidget *parent, Doc *doc);
    ~Tutorial3DPanel() override;

    /** Mark whether the user has moved the 3D camera. */
    void setCameraExplored(bool explored);
    bool cameraExplored() const;

    /** The embedded 3D viewport. */
    QWidget *viewWidget() const;
    /** The tutorial's own fixture scene. */
    FixtureScene *fixtureScene() const;

signals:
    void cameraMoved();

protected:
    void showEvent(QShowEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private slots:
    void slotSceneChanged();
    void slotFit();
    void slotReset();

private:
    void refreshScene();
    void applyTheme();
    void ensureRenderBackend();

    Doc *m_doc;
    Preview3DView *m_view;
    FixtureScene *m_fixtureScene;
    TrussScene *m_trussScene;
    Preview3DRenderBackend *m_renderBackend;
    bool m_renderBackendTried;
    bool m_ownFixtureScene;
    bool m_ownTrussScene;

    QLabel *m_icon;
    QLabel *m_title;
    QLabel *m_hint;
    QPushButton *m_fitButton;
    QPushButton *m_resetButton;
    bool m_cameraExplored;
    bool m_firstShow;
    bool m_ignoreViewChange;
};

#endif // TUTORIAL3DPANEL_H
