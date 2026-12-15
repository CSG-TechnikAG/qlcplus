/*
  Q Light Controller Plus
  tutorialoverlay.h

  The dimmed, animated tutorial overlay: a spotlight around the widget being
  explained and an information panel with Back/Next/Skip controls.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at
      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef TUTORIALOVERLAY_H
#define TUTORIALOVERLAY_H

#include <QWidget>
#include <QPointer>
#include <QList>
#include <QRect>
#include <QString>
#include <QFrame>

class QLabel;
class QProgressBar;
class QPushButton;
class QToolButton;
class QMenu;
class QAction;
class QVBoxLayout;
class TutorialFixtureLabel;
class TutorialFixtureModelLabel;
class QMouseEvent;

struct TutorialOverlayData
{
    QString chapterTitle;
    QString stepTitle;
    QString stepBody;
    QString status;
    QString actionText;
    int stepNumber = 0;
    int stepCount = 0;
    bool canGoBack = false;
    bool canGoNext = false;
    bool skippable = false;
    bool completion = false;
    bool waiting = false;
    bool showAction = false;
    bool informational = false;
    bool gentleDim = false;
    bool freePlacement = false;
    bool movable = false;

    bool showFixtureLabel = false;
    bool fixtureLabelValid = false;
    QString fixtureLabelName;
    int fixtureLabelChannels = 0;
    int fixtureLabelAddress = 0;    // zero-based DMX address

    bool showFixtureModel = false;
    QString fixtureBrand;
    QString fixtureModel;
};

/** Full-window dimmer with holes around the highlighted widgets. */
class TutorialDimWidget final : public QWidget
{
    Q_OBJECT

public:
    explicit TutorialDimWidget(QWidget *parent);
    void setTargetRects(const QList<QRect> &rects);
    void setDimOpacity(qreal opacity);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QList<QRect> m_targetRects;
    qreal m_opacity;
};

/** The information card. */
class TutorialPanel final : public QFrame
{
    Q_OBJECT

public:
    enum ArrowSide { NoArrow = 0, ArrowLeft, ArrowRight, ArrowTop, ArrowBottom };

    explicit TutorialPanel(QWidget *parent);
    void setData(const TutorialOverlayData &data);
    const TutorialOverlayData &data() const;
    void setArrow(ArrowSide side, int offset);

signals:
    void nextRequested();
    void backRequested();
    void skipRequested();
    void actionRequested();
    void closeRequested();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    void updateTexts();
    void applyTheme();
    QString ui(const QString &en, const QString &de) const;

    TutorialOverlayData m_data;
    ArrowSide m_arrowSide;
    int m_arrowOffset;
    bool m_dragging;
    QPoint m_dragOffsetGlobal;

    QLabel *m_chapterLabel;
    QLabel *m_stepLabel;
    QLabel *m_title;
    QLabel *m_body;
    TutorialFixtureModelLabel *m_fixtureModelLabel;
    TutorialFixtureLabel *m_fixtureLabel;
    QLabel *m_status;
    QLabel *m_progressLabel;
    QProgressBar *m_progress;
    QPushButton *m_actionButton;
    QPushButton *m_backButton;
    QPushButton *m_nextButton;
    QToolButton *m_menuButton;
    QMenu *m_menu;
    QAction *m_skipAction;
    QAction *m_pauseAction;
    QPushButton *m_closeButton;
};

class TutorialOverlay final : public QWidget
{
    Q_OBJECT

public:
    explicit TutorialOverlay(QWidget *parent);
    ~TutorialOverlay();

    void showForStep(const TutorialOverlayData &data, const QList<QWidget *> &targets);
    void updateStepData(const TutorialOverlayData &data, const QList<QWidget *> &targets);
    void hideOverlay();
    void refreshTarget(const QList<QWidget *> &targets);
    bool isOverlayVisible() const;

signals:
    void nextRequested();
    void backRequested();
    void skipRequested();
    void actionRequested();
    void closeRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private slots:
    void slotTick();
    void slotThemeChanged();

private:
    void updateLayout();
    void animatePanelIn();
    void applyTheme();
    QRect targetGeometry(QWidget *target) const;
    QList<QRect> targetGeometries() const;

    TutorialDimWidget *m_dim;
    TutorialPanel *m_panel;
    QList<QPointer<QWidget>> m_targets;
    QPointer<QWidget> m_appWidget;
    class QTimer *m_timer;
    bool m_visible;
};

#endif // TUTORIALOVERLAY_H
