/*
  Q Light Controller Plus
  tutorial3dpanel.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at
      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QFrame>
#include <QShowEvent>
#include <QCloseEvent>
#include <QCoreApplication>

#include "tutorial3dpanel.h"
#include "tutorialcontent.h"
#include "preview3dview.h"
#include "preview3drenderbackend.h"
#include "fixturescene.h"
#include "trussscene.h"
#include "truss.h"
#include "preview3d.h"
#include "stagegeometry.h"
#include "doc.h"
#include "appicons.h"
#include "theme.h"

Tutorial3DPanel::Tutorial3DPanel(QWidget *parent, Doc *doc)
    : QWidget(parent)
    , m_doc(doc)
    , m_view(NULL)
    , m_fixtureScene(NULL)
    , m_trussScene(NULL)
    , m_renderBackend(NULL)
    , m_renderBackendTried(false)
    , m_ownFixtureScene(false)
    , m_ownTrussScene(false)
    , m_icon(NULL)
    , m_title(NULL)
    , m_hint(NULL)
    , m_fitButton(NULL)
    , m_resetButton(NULL)
    , m_cameraExplored(false)
    , m_firstShow(true)
    , m_ignoreViewChange(false)
{
    setObjectName("tutorial3DPanel");
    setAttribute(Qt::WA_StyledBackground, true);
    setWindowFlags(Qt::Window | Qt::CustomizeWindowHint | Qt::WindowTitleHint);
    setWindowTitle(tr("Tutorial 3D view"));
    resize(760, 500);

    /* The tutorial uses its own fixture scene so its camera and fixture
     * placement are independent from the regular 3D Preview. Trusses are
     * shared. Like the regular view, it follows the Doc mode: live output is
     * shown in Operate mode, while Design mode uses the static beam preview. */
    Preview3D *preview3d = Preview3D::instance();
    if (preview3d != NULL)
        m_trussScene = preview3d->trussScene();

    m_fixtureScene = new FixtureScene(doc, this);
    m_ownFixtureScene = true;

    if (m_trussScene == NULL)
    {
        m_trussScene = new TrussScene(this);
        m_ownTrussScene = true;
    }

    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    /* Top bar: title, hint, Fit and Reset ----------------------------- */
    QFrame *titleBar = new QFrame(this);
    titleBar->setObjectName("tutorial3DTitleBar");
    titleBar->setFixedHeight(48);
    QHBoxLayout *titleLayout = new QHBoxLayout(titleBar);
    titleLayout->setContentsMargins(14, 6, 8, 6);
    titleLayout->setSpacing(10);

    m_icon = new QLabel(titleBar);
    titleLayout->addWidget(m_icon);

    m_title = new QLabel(titleBar);
    m_title->setObjectName("tutorial3DTitle");
    titleLayout->addWidget(m_title);

    m_hint = new QLabel(titleBar);
    m_hint->setObjectName("tutorial3DHint");
    titleLayout->addWidget(m_hint, 1);

    m_fitButton = new QPushButton(titleBar);
    m_fitButton->setObjectName("tutorial3DButton");
    m_fitButton->setCursor(Qt::PointingHandCursor);
    connect(m_fitButton, &QPushButton::clicked, this, &Tutorial3DPanel::slotFit);
    titleLayout->addWidget(m_fitButton);

    m_resetButton = new QPushButton(titleBar);
    m_resetButton->setObjectName("tutorial3DReset");
    m_resetButton->setCursor(Qt::PointingHandCursor);
    connect(m_resetButton, &QPushButton::clicked, this, &Tutorial3DPanel::slotReset);
    titleLayout->addWidget(m_resetButton);

    outer->addWidget(titleBar);

    /* 3D viewport only ----------------------------------------------- */
    QVBoxLayout *content = new QVBoxLayout();
    content->setContentsMargins(10, 10, 10, 10);

    m_view = new Preview3DView(this);
    m_view->setTrussScene(m_trussScene);
    m_view->setFixtureScene(m_fixtureScene);
    m_view->setBeamPreview(true);
    m_view->setGridVisible(true);
    connect(m_view, &Preview3DView::viewChanged, this, [this]()
    {
        if (m_ignoreViewChange == true)
            return;
        if (m_cameraExplored == false)
        {
            m_cameraExplored = true;
            emit cameraMoved();
        }
    });
    content->addWidget(m_view, 1);
    outer->addLayout(content, 1);

    if (m_fixtureScene != NULL)
        connect(m_fixtureScene, &FixtureScene::changed, this, &Tutorial3DPanel::slotSceneChanged);
    if (m_trussScene != NULL)
        connect(m_trussScene, &TrussScene::changed, this, &Tutorial3DPanel::slotSceneChanged);

    if (StageGeometry::instance() != NULL)
    {
        connect(StageGeometry::instance(), &StageGeometry::stageChanged,
                this, &Tutorial3DPanel::slotSceneChanged);
        connect(StageGeometry::instance(), &StageGeometry::fixturesChanged,
                this, &Tutorial3DPanel::slotSceneChanged);
    }

    applyTheme();
    connect(Theme::instance(), &Theme::changed, this, &Tutorial3DPanel::applyTheme);
    refreshScene();
}

Tutorial3DPanel::~Tutorial3DPanel()
{
    if (m_view != NULL)
        m_view->setRenderBackend(NULL);
    if (m_renderBackend != NULL)
    {
        m_renderBackend->shutdown();
        delete m_renderBackend;
        m_renderBackend = NULL;
    }
}

void Tutorial3DPanel::ensureRenderBackend()
{
    if (m_renderBackendTried == true)
        return;
    m_renderBackendTried = true;

    const Preview3DRenderSettings settings = Preview3DRenderBackendFactory::loadSettings();
    Preview3DRenderer actual = Preview3DRenderer::Software;
    QString reason;
    Preview3DRenderBackend *backend =
            Preview3DRenderBackendFactory::createBackend(settings, &actual, &reason);

    if (backend != NULL && actual == Preview3DRenderer::Gpu)
    {
        QString error;
        if (backend->initialize(&error) == true)
        {
            m_renderBackend = backend;
            m_view->setRenderBackend(backend);
        }
    }

    if (m_renderBackend == NULL && backend != NULL)
    {
        backend->shutdown();
        delete backend;
    }

    m_view->setRenderSettings(settings);
}

QWidget *Tutorial3DPanel::viewWidget() const
{
    return m_view;
}

FixtureScene *Tutorial3DPanel::fixtureScene() const
{
    return m_fixtureScene;
}

void Tutorial3DPanel::setCameraExplored(bool explored)
{
    m_cameraExplored = explored;
}

bool Tutorial3DPanel::cameraExplored() const
{
    return m_cameraExplored;
}

void Tutorial3DPanel::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    ensureRenderBackend();
    refreshScene();
    if (m_firstShow == true)
    {
        m_firstShow = false;
        m_ignoreViewChange = true;
        m_view->fitToRoom();
        m_ignoreViewChange = false;
    }
}

void Tutorial3DPanel::closeEvent(QCloseEvent *event)
{
    /* The tutorial window must stay available while the lesson is running.
     * The manager hides it when the chapter is paused or finished. When the
     * main application window is already closing, let the popout close too
     * instead of keeping the process alive. */
    QWidget *host = parentWidget();
    if (host == NULL || host->isVisible() == false
        || QCoreApplication::closingDown() == true)
    {
        event->accept();
        return;
    }
    event->ignore();
}

void Tutorial3DPanel::slotSceneChanged()
{
    refreshScene();
}

void Tutorial3DPanel::slotFit()
{
    m_view->fitToRoom();
}

void Tutorial3DPanel::slotReset()
{
    m_view->resetView();
}

void Tutorial3DPanel::refreshScene()
{
    if (m_view == NULL)
        return;

    m_ignoreViewChange = true;
    StageGeom::Room room(0, 1, 0, 1, 0, 4);
    double stageX = 4.0;
    double stageY = 3.0;
    if (StageGeometry::instance() != NULL)
    {
        room = StageGeometry::instance()->room();
        stageX = StageGeometry::instance()->stageWidth();
        stageY = StageGeometry::instance()->stageDepth();
    }

    m_view->setScene(room.minX(), room.maxX(), room.minY(), room.maxY(),
                     room.minZ(), room.maxZ(), stageX, stageY);
    m_ignoreViewChange = false;
}

void Tutorial3DPanel::applyTheme()
{
    const bool german = TutorialContent::isGermanLanguage();
    m_title->setText(german ? QStringLiteral("3D-Ansicht deiner Bühne")
                            : QStringLiteral("3D view of your stage"));
    m_hint->setText(german
        ? QStringLiteral("Ziehen: drehen · Rad: zoomen")
        : QStringLiteral("Drag: orbit · Wheel: zoom"));
    m_fitButton->setText(german ? QStringLiteral("Einpassen") : QStringLiteral("Fit"));
    m_resetButton->setText(german ? QStringLiteral("Zurücksetzen") : QStringLiteral("Reset"));
    m_icon->setPixmap(AppIcons::pixmap("preview-3d", 24,
                                       Theme::instance()->color(Theme::Accent)));

    /* The 3D window is a separate top-level window and may be polished
     * before the application stylesheet reaches it. Style the two top-bar
     * buttons explicitly so their initial state is correct as well. */
    Theme *theme = Theme::instance();
    const QString buttonStyle = QString(
        "QPushButton {"
        " background-color: %1;"
        " border: 1px solid %2;"
        " border-radius: %3px;"
        " color: %4;"
        " padding: 5px 12px;"
        " min-height: 24px;"
        "}"
        "QPushButton:hover {"
        " border-color: %5;"
        " color: %5;"
        "}"
        "QPushButton:pressed {"
        " background-color: %6;"
        "}")
        .arg(theme->color(Theme::SurfaceRaised).name(),
             theme->color(Theme::Border).name())
        .arg(theme->radius())
        .arg(theme->color(Theme::Text).name(),
             theme->accent().name(),
             theme->color(Theme::SurfaceHover).name());
    m_fitButton->setStyleSheet(buttonStyle);
    m_resetButton->setStyleSheet(buttonStyle);
}
