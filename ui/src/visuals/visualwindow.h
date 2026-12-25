/*
  Q Light Controller Plus
  visualwindow.h

  The picture on a physical display: one frameless window per display that the
  render thread draws into, and a plain cover for the case that it does not.

  Licensed under the Apache License, Version 2.0
*/

#ifndef VISUALWINDOW_H
#define VISUALWINDOW_H

#include <QWidget>
#include <QWindow>
#include <atomic>

#include "screenscene.h"

class QScreen;
class QVariantAnimation;

/** Lives on the UI thread; the render thread only reads the atomic values. */
class VisualWindow final : public QWindow
{
    Q_OBJECT

public:
    explicit VisualWindow(const DisplayIdentity &display);

    /** Fill a display. */
    void openOn(QScreen *screen);
    /** An ordinary window with a frame that shows one screen to the operator.
     *  It belongs to \a owner and closes with it. */
    void openPreview(const QSize &size, QWindow *owner);
    /** For tests: a small window that does not take the focus. */
    void openAt(const QRect &geometry);
    const DisplayIdentity &display() const { return m_display; }

    // render thread
    bool ready() const { return m_exposed.load(); }
    QSize pixels() const { return QSize(m_width.load(), m_height.load()); }
    double refreshRate() const { return m_refresh.load(); }

signals:
    /** Double click: the way out when it covers the only display. A preview
     *  has the usual button for it. */
    void closeWanted();

protected:
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void exposeEvent(QExposeEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void update();

    DisplayIdentity m_display;
    bool m_preview;
    std::atomic<bool> m_exposed;
    std::atomic<int> m_width, m_height;
    std::atomic<double> m_refresh;
};

/** Drawn without the GPU: fades to black, then shows a dark gradient. It goes
 *  over a display whose pictures have stopped, so that no bright one is left. */
class VisualCover final : public QWidget
{
    Q_OBJECT

public:
    VisualCover();
    void cover(const QRect &geometry);
    void uncover();
    /** 0 = clear, 1 = black, 2 = the gradient. */
    double progress() const { return m_progress; }

signals:
    void closeWanted();

protected:
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    QVariantAnimation *m_animation;
    double m_progress;
};

#endif // VISUALWINDOW_H
