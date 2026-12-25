/*
  Q Light Controller Plus
  visualwindow.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "visualwindow.h"

#include <QExposeEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QVariantAnimation>

#include <cmath>

#include "preview3d/preview3dopenglrenderer.h"

VisualWindow::VisualWindow(const DisplayIdentity &display)
    : m_display(display)
    , m_preview(false)
    , m_exposed(false)
    , m_width(0)
    , m_height(0)
    , m_refresh(60.0)
{
    setSurfaceType(QSurface::OpenGLSurface);
    QSurfaceFormat format = Preview3DOpenGLRenderer::surfaceFormat();
    format.setDepthBufferSize(0);
    format.setStencilBufferSize(0);
    setFormat(format);
    setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
    setCursor(Qt::BlankCursor);
    setTitle(QStringLiteral("QLC+ Visuals"));
}

void VisualWindow::openOn(QScreen *screen)
{
    setScreen(screen);
    setGeometry(screen->geometry());
    show();
    update();
}

void VisualWindow::openPreview(const QSize &size, QWindow *owner)
{
    m_preview = true;
    setFlags(Qt::Window);
    unsetCursor();
    setMinimumSize(QSize(160, 90));
    setTransientParent(owner);
    resize(size);
    if (owner != NULL)
    {
        setScreen(owner->screen());
        const QRect room = owner->screen()->availableGeometry();
        // the corner where it covers the least
        setPosition(room.right() - size.width() - 24, room.bottom() - size.height() - 24);
    }
    show();
    update();
}

void VisualWindow::openAt(const QRect &geometry)
{
    setGeometry(geometry);
    show();
    update();
}

void VisualWindow::update()
{
    const double ratio = devicePixelRatio();
    m_width = int(std::lround(width() * ratio));
    m_height = int(std::lround(height() * ratio));
    m_refresh = screen() != NULL && screen()->refreshRate() > 1.0 ? screen()->refreshRate() : 60.0;
}

void VisualWindow::exposeEvent(QExposeEvent *event)
{
    Q_UNUSED(event)
    update();
    m_exposed = isExposed();
}

void VisualWindow::mouseDoubleClickEvent(QMouseEvent *event)
{
    event->accept();
    if (m_preview == false)
        emit closeWanted();
}

/** Qt 5 has no closeEvent() for windows: this way works with all of them. */
bool VisualWindow::event(QEvent *event)
{
    if (event->type() != QEvent::Close)
        return QWindow::event(event);
    // Qt would destroy the surface while the render thread draws into it
    event->ignore();
    emit closeWanted();
    return true;
}

void VisualWindow::resizeEvent(QResizeEvent *event)
{
    Q_UNUSED(event)
    update();
}

/*****************************************************************************
 * Cover
 *****************************************************************************/

VisualCover::VisualCover()
    : QWidget(NULL, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus)
    , m_animation(new QVariantAnimation(this))
    , m_progress(0.0)
{
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setCursor(Qt::BlankCursor);
    m_animation->setStartValue(0.0);
    m_animation->setKeyValueAt(0.2, 1.0);
    m_animation->setEndValue(2.0);
    m_animation->setDuration(1000);
    connect(m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value)
    {
        m_progress = value.toDouble();
        setWindowOpacity(qMin(1.0, m_progress));
        update();
    });
}

void VisualCover::cover(const QRect &geometry)
{
    if (isVisible())
        return;
    m_progress = 0.0;
    setGeometry(geometry);
    setWindowOpacity(0.0);
    show();
    raise();
    m_animation->start();
}

void VisualCover::uncover()
{
    m_animation->stop();
    m_progress = 0.0;
    hide();
}

void VisualCover::mouseDoubleClickEvent(QMouseEvent *event)
{
    event->accept();
    emit closeWanted();
}

void VisualCover::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter p(this);
    const double light = qBound(0.0, m_progress - 1.0, 1.0);
    QLinearGradient gradient(0, 0, 0, height());
    gradient.setColorAt(0.0, QColor(int(4 * light), int(5 * light), int(10 * light)));
    gradient.setColorAt(1.0, QColor(int(14 * light), int(20 * light), int(44 * light)));
    p.fillRect(rect(), gradient);
}
