/*
  Q Light Controller Plus
  tutorialoverlay.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at
      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QRegion>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QToolButton>
#include <QMenu>
#include <QAction>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QVariantAnimation>
#include <QTimer>
#include <QEvent>
#include <QApplication>
#include <QStyle>
#include <QDebug>
#include <QMouseEvent>

#include "tutorialoverlay.h"
#include "tutorialfixturelabel.h"
#include "tutorialcontent.h"
#include "theme.h"

#define OVERLAY_MARGIN 18
#define PANEL_WIDTH 500
#define PANEL_GAP 16
#define ARROW_MARGIN 30

/* ------------------------------------------------------------------ */
/* Dim widget                                                         */
/* ------------------------------------------------------------------ */

TutorialDimWidget::TutorialDimWidget(QWidget *parent)
    : QWidget(parent)
    , m_opacity(0.68)
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setFocusPolicy(Qt::NoFocus);
}

void TutorialDimWidget::setTargetRects(const QList<QRect> &rects)
{
    if (m_targetRects == rects)
        return;
    m_targetRects = rects;
    update();
}

void TutorialDimWidget::setDimOpacity(qreal opacity)
{
    m_opacity = qBound(0.0, opacity, 1.0);
    update();
}

void TutorialDimWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const int alpha = int(m_opacity * 255.0);
    const QColor dim(0, 0, 0, alpha);
    const QRect full = rect();

    QList<QRect> holes;
    for (const QRect &rect : m_targetRects)
    {
        if (rect.isValid() == false || rect.isEmpty() == true)
            continue;
        holes << rect.adjusted(-3, -3, 3, 3);
    }

    if (holes.isEmpty() == true)
    {
        painter.fillRect(full, dim);
        return;
    }

    /* Subtract every highlighted area from the dimmed region so all target
     * widgets stay fully visible and usable. */
    QRegion dimRegion(full);
    for (const QRect &hole : holes)
        dimRegion -= QRegion(hole);

    painter.setClipRegion(dimRegion);
    painter.fillRect(full, dim);
    painter.setClipping(false);

    /* Accent halo and border around every hole. */
    const QColor accent = Theme::instance()->accent();
    const int radius = 8;
    for (const QRect &hole : holes)
    {
        QPen glow(QColor(accent.red(), accent.green(), accent.blue(), 55));
        glow.setWidth(8);
        painter.setPen(glow);
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(hole.adjusted(-4, -4, 4, 4), radius + 4, radius + 4);

        QPen border(accent);
        border.setWidth(2);
        painter.setPen(border);
        painter.drawRoundedRect(hole, radius, radius);
    }
}

/* ------------------------------------------------------------------ */
/* Panel                                                              */
/* ------------------------------------------------------------------ */

TutorialPanel::TutorialPanel(QWidget *parent)
    : QFrame(parent)
    , m_arrowSide(NoArrow)
    , m_arrowOffset(0)
    , m_dragging(false)
    , m_chapterLabel(NULL)
    , m_stepLabel(NULL)
    , m_title(NULL)
    , m_body(NULL)
    , m_fixtureCard(NULL)
    , m_status(NULL)
    , m_progressLabel(NULL)
    , m_progress(NULL)
    , m_actionButton(NULL)
    , m_backButton(NULL)
    , m_nextButton(NULL)
    , m_menuButton(NULL)
    , m_menu(NULL)
    , m_skipAction(NULL)
    , m_pauseAction(NULL)
    , m_closeButton(NULL)
{
    setObjectName("tutorialPanel");
    setAttribute(Qt::WA_StyledBackground, true);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Minimum);
    setFixedWidth(PANEL_WIDTH);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 16, 20, 16);
    layout->setSpacing(8);

    QHBoxLayout *header = new QHBoxLayout();
    header->setSpacing(8);
    m_chapterLabel = new QLabel(this);
    m_chapterLabel->setObjectName("tutorialChapterBadge");
    m_chapterLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_chapterLabel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    header->addWidget(m_chapterLabel);
    header->addStretch(1);
    m_stepLabel = new QLabel(this);
    m_stepLabel->setObjectName("tutorialStepLabel");
    m_stepLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    header->addWidget(m_stepLabel);

    m_menuButton = new QToolButton(this);
    m_menuButton->setObjectName("tutorialMenuButton");
    m_menuButton->setText(QStringLiteral("⋯"));
    m_menuButton->setAutoRaise(true);
    m_menuButton->setPopupMode(QToolButton::InstantPopup);
    m_menuButton->setCursor(Qt::PointingHandCursor);
    m_menu = new QMenu(m_menuButton);
    m_skipAction = m_menu->addAction(QString());
    connect(m_skipAction, &QAction::triggered, this, &TutorialPanel::skipRequested);
    m_pauseAction = m_menu->addAction(QString());
    connect(m_pauseAction, &QAction::triggered, this, &TutorialPanel::closeRequested);
    m_menuButton->setMenu(m_menu);
    header->addWidget(m_menuButton);

    m_closeButton = new QPushButton(QStringLiteral("✕"), this);
    m_closeButton->setObjectName("tutorialCloseButton");
    m_closeButton->setFixedSize(26, 26);
    m_closeButton->setFlat(true);
    m_closeButton->setCursor(Qt::PointingHandCursor);
    connect(m_closeButton, &QPushButton::clicked, this, &TutorialPanel::closeRequested);
    header->addWidget(m_closeButton);
    layout->addLayout(header);

    m_title = new QLabel(this);
    m_title->setObjectName("tutorialTitle");
    m_title->setWordWrap(true);
    m_title->setTextFormat(Qt::PlainText);
    m_title->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    layout->addWidget(m_title);

    m_body = new QLabel(this);
    m_body->setObjectName("tutorialBody");
    m_body->setWordWrap(true);
    m_body->setTextFormat(Qt::RichText);
    m_body->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    layout->addWidget(m_body);

    m_fixtureCard = new TutorialFixtureCard(this);
    m_fixtureCard->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_fixtureCard->hide();
    layout->addWidget(m_fixtureCard);

    m_status = new QLabel(this);
    m_status->setObjectName("tutorialStatus");
    m_status->setWordWrap(true);
    m_status->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    layout->addWidget(m_status);

    QHBoxLayout *progressRow = new QHBoxLayout();
    progressRow->setSpacing(8);
    m_progress = new QProgressBar(this);
    m_progress->setObjectName("tutorialProgress");
    m_progress->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_progress->setTextVisible(false);
    m_progress->setFixedHeight(10);
    progressRow->addWidget(m_progress, 1);
    m_progressLabel = new QLabel(this);
    m_progressLabel->setObjectName("tutorialProgressLabel");
    m_progressLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    progressRow->addWidget(m_progressLabel);
    layout->addLayout(progressRow);

    m_actionButton = new QPushButton(this);
    m_actionButton->setObjectName("tutorialActionButton");
    m_actionButton->setCursor(Qt::PointingHandCursor);
    m_actionButton->setMinimumHeight(36);
    connect(m_actionButton, &QPushButton::clicked, this, &TutorialPanel::actionRequested);
    layout->addWidget(m_actionButton);

    QHBoxLayout *buttonRow = new QHBoxLayout();
    buttonRow->setSpacing(8);
    buttonRow->addStretch(1);

    m_backButton = new QPushButton(this);
    m_backButton->setObjectName("tutorialBackButton");
    m_backButton->setCursor(Qt::PointingHandCursor);
    connect(m_backButton, &QPushButton::clicked, this, &TutorialPanel::backRequested);
    buttonRow->addWidget(m_backButton);

    m_nextButton = new QPushButton(this);
    m_nextButton->setObjectName("tutorialNextButton");
    m_nextButton->setProperty("uiRole", "primary");
    m_nextButton->setCursor(Qt::PointingHandCursor);
    connect(m_nextButton, &QPushButton::clicked, this, &TutorialPanel::nextRequested);
    buttonRow->addWidget(m_nextButton);
    layout->addLayout(buttonRow);

    connect(Theme::instance(), &Theme::changed, this, &TutorialPanel::applyTheme);
    applyTheme();
}

void TutorialPanel::setData(const TutorialOverlayData &data)
{
    m_data = data;
    updateTexts();
}

const TutorialOverlayData &TutorialPanel::data() const
{
    return m_data;
}

void TutorialPanel::setArrow(ArrowSide side, int offset)
{
    m_arrowSide = side;
    m_arrowOffset = offset;

    QMargins margins(20, 16, 20, 16);
    if (side == ArrowLeft)
        margins.setLeft(ARROW_MARGIN);
    else if (side == ArrowRight)
        margins.setRight(ARROW_MARGIN);
    else if (side == ArrowTop)
        margins.setTop(ARROW_MARGIN);
    else if (side == ArrowBottom)
        margins.setBottom(ARROW_MARGIN);

    if (layout() != NULL)
        layout()->setContentsMargins(margins);
    update();
}

QString TutorialPanel::ui(const QString &en, const QString &de) const
{
    return TutorialContent::isGermanLanguage() ? de : en;
}

void TutorialPanel::updateTexts()
{
    m_chapterLabel->setText(m_data.chapterTitle);
    if (m_data.stepCount > 0)
        m_stepLabel->setText(ui(QString("%1 / %2").arg(m_data.stepNumber).arg(m_data.stepCount),
                               QString("%1 / %2").arg(m_data.stepNumber).arg(m_data.stepCount)));
    else
        m_stepLabel->clear();

    m_title->setText(m_data.stepTitle);
    m_body->setText(m_data.stepBody);

    const bool showFixtureCard = m_data.showFixtureModel || m_data.showFixtureLabel;
    m_fixtureCard->setVisible(showFixtureCard);
    if (showFixtureCard == true)
    {
        if (m_data.showFixtureModel == true)
            m_fixtureCard->setModelData(m_data.fixtureBrand, m_data.fixtureModel);
        if (m_data.showFixtureLabel == true)
        {
            m_fixtureCard->setLabelData(m_data.fixtureLabelName, m_data.fixtureLabelChannels,
                                        m_data.fixtureLabelAddress, m_data.fixtureLabelValid);
        }
        m_fixtureCard->setShowModel(m_data.showFixtureModel);
        m_fixtureCard->setShowLabel(m_data.showFixtureLabel);
    }

    m_status->setText(m_data.status);
    m_status->setVisible(m_data.status.isEmpty() == false);

    m_progress->setRange(0, qMax(1, m_data.stepCount));
    m_progress->setValue(qBound(0, m_data.stepNumber, qMax(1, m_data.stepCount)));
    m_progressLabel->setText(QString("%1%").arg(m_data.stepCount > 0
        ? (m_data.stepNumber * 100) / m_data.stepCount : 0));
    m_progressLabel->setVisible(m_data.stepCount > 0);

    m_actionButton->setText(m_data.actionText);
    m_actionButton->setVisible(m_data.showAction && m_data.actionText.isEmpty() == false);
    m_actionButton->setEnabled(m_data.showAction);

    m_backButton->setText(ui(QStringLiteral("Back"), QStringLiteral("Zurück")));
    m_backButton->setEnabled(m_data.canGoBack);

    m_skipAction->setText(ui(QStringLiteral("Skip this step"), QStringLiteral("Diesen Schritt überspringen")));
    m_skipAction->setVisible(m_data.skippable && m_data.completion == false);
    m_skipAction->setEnabled(m_data.skippable && m_data.completion == false);
    m_pauseAction->setText(ui(QStringLiteral("Pause tutorial"), QStringLiteral("Tutorial pausieren")));
    m_menuButton->setToolTip(ui(QStringLiteral("More tutorial options"), QStringLiteral("Weitere Tutorial-Optionen")));

    if (m_data.completion == true)
        m_nextButton->setText(ui(QStringLiteral("Finish"), QStringLiteral("Fertig")));
    else
        m_nextButton->setText(ui(QStringLiteral("Next"), QStringLiteral("Weiter")));
    m_nextButton->setEnabled(m_data.canGoNext);
    m_nextButton->setVisible(m_data.completion == true || m_data.showAction == false);
    m_closeButton->setToolTip(ui(QStringLiteral("Pause tutorial"), QStringLiteral("Tutorial pausieren")));
    setCursor(m_data.movable ? Qt::OpenHandCursor : Qt::ArrowCursor);
    setToolTip(m_data.movable
        ? ui(QStringLiteral("Drag the tutorial panel to move it out of your way"),
             QStringLiteral("Ziehe das Tutorial-Fenster an eine freie Stelle"))
        : QString());

    const bool complete = m_data.waiting == false && m_data.canGoNext == true
                          && m_data.stepNumber > 0 && m_data.informational == false;
    if (m_data.status.isEmpty() == true)
        m_status->setVisible(false);
    else if (complete == true || m_data.completion == true)
        m_status->setStyleSheet(QString("color: %1; font-weight: 500;")
                                .arg(Theme::instance()->color(Theme::Success).name()));
    else
        m_status->setStyleSheet(QString("color: %1;")
                                .arg(Theme::instance()->color(Theme::Accent).name()));

    adjustSize();
}

void TutorialPanel::applyTheme()
{
    /* Global stylesheet covers the card; the labels that need a dynamic
     * colour get one here. */
    updateTexts();
}

static QPoint globalMouse(const QMouseEvent *event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return event->globalPosition().toPoint();
#else
    return event->globalPos();
#endif
}

void TutorialPanel::mousePressEvent(QMouseEvent *event)
{
    if (m_data.movable == true && event->button() == Qt::LeftButton)
    {
        m_dragging = true;
        m_dragOffsetGlobal = globalMouse(event) - frameGeometry().topLeft();
        setProperty("userMoved", true);
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QFrame::mousePressEvent(event);
}

void TutorialPanel::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging == true)
    {
        const QPoint target = globalMouse(event) - m_dragOffsetGlobal;
        QWidget *host = parentWidget();
        if (host != NULL)
        {
            const QRect bounds = host->rect();
            const QPoint clamped(qBound(bounds.left(), target.x(), qMax(bounds.left(), bounds.right() - width())),
                                 qBound(bounds.top(), target.y(), qMax(bounds.top(), bounds.bottom() - height())));
            move(clamped);
        }
        else
            move(target);
        event->accept();
        return;
    }
    QFrame::mouseMoveEvent(event);
}

void TutorialPanel::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_dragging == true)
    {
        m_dragging = false;
        setCursor(m_data.movable ? Qt::OpenHandCursor : Qt::ArrowCursor);
        event->accept();
        return;
    }
    QFrame::mouseReleaseEvent(event);
}

void TutorialPanel::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);

    if (m_arrowSide == NoArrow)
        return;

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QColor surface = Theme::instance()->color(Theme::SurfaceRaised);
    const QColor accent = Theme::instance()->accent();
    const int half = 12;
    const int len = ARROW_MARGIN - 4;
    int offset = m_arrowOffset;
    QPolygonF triangle;

    switch (m_arrowSide)
    {
    case ArrowLeft:
        offset = qBound(half + 8, offset, height() - half - 8);
        triangle << QPointF(len, offset - half)
                 << QPointF(0, offset)
                 << QPointF(len, offset + half);
        break;
    case ArrowRight:
        offset = qBound(half + 8, offset, height() - half - 8);
        triangle << QPointF(width() - len, offset - half)
                 << QPointF(width(), offset)
                 << QPointF(width() - len, offset + half);
        break;
    case ArrowTop:
        offset = qBound(half + 8, offset, width() - half - 8);
        triangle << QPointF(offset - half, len)
                 << QPointF(offset, 0)
                 << QPointF(offset + half, len);
        break;
    case ArrowBottom:
        offset = qBound(half + 8, offset, width() - half - 8);
        triangle << QPointF(offset - half, height() - len)
                 << QPointF(offset, height())
                 << QPointF(offset + half, height() - len);
        break;
    default:
        return;
    }

    painter.setBrush(surface);
    painter.setPen(QPen(accent, 2));
    painter.drawPolygon(triangle);
}

/* ------------------------------------------------------------------ */
/* Overlay controller                                                 */
/* ------------------------------------------------------------------ */

TutorialOverlay::TutorialOverlay(QWidget *parent)
    : QWidget(parent)
    , m_dim(NULL)
    , m_panel(NULL)
    , m_timer(NULL)
    , m_visible(false)
{
    /* The controller itself stays hidden. The dimmer and the panel are
     * siblings above the application, so the dimmer can be click-through
     * while the panel keeps receiving input. */
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setGeometry(0, 0, 0, 0);

    m_dim = new TutorialDimWidget(parent);
    m_dim->hide();

    m_panel = new TutorialPanel(parent);
    m_panel->hide();

    connect(m_panel, &TutorialPanel::nextRequested, this, &TutorialOverlay::nextRequested);
    connect(m_panel, &TutorialPanel::backRequested, this, &TutorialOverlay::backRequested);
    connect(m_panel, &TutorialPanel::skipRequested, this, &TutorialOverlay::skipRequested);
    connect(m_panel, &TutorialPanel::actionRequested, this, &TutorialOverlay::actionRequested);
    connect(m_panel, &TutorialPanel::closeRequested, this, &TutorialOverlay::closeRequested);

    m_timer = new QTimer(this);
    m_timer->setInterval(120);
    connect(m_timer, &QTimer::timeout, this, &TutorialOverlay::slotTick);

    if (parent != NULL)
    {
        parent->installEventFilter(this);
        m_appWidget = parent;
    }

    connect(Theme::instance(), &Theme::changed, this, &TutorialOverlay::slotThemeChanged);
}

TutorialOverlay::~TutorialOverlay()
{
    if (m_dim != NULL)
        delete m_dim;
    if (m_panel != NULL)
        delete m_panel;
}

bool TutorialOverlay::isOverlayVisible() const
{
    return m_visible;
}

void TutorialOverlay::showForStep(const TutorialOverlayData &data, const QList<QWidget *> &targets)
{
    m_targets.clear();
    for (QWidget *target : targets)
    {
        if (target != NULL)
            m_targets << target;
    }

    if (m_appWidget != NULL)
    {
        m_dim->setGeometry(m_appWidget->rect());
        m_dim->show();
        m_dim->raise();
    }

    m_dim->setDimOpacity(data.gentleDim ? 0.0 : 0.68);

    m_panel->setProperty("userMoved", false);
    m_panel->setData(data);
    m_panel->show();
    m_panel->raise();

    m_visible = true;
    updateLayout();
    animatePanelIn();
    m_timer->start();
}

void TutorialOverlay::refreshTarget(const QList<QWidget *> &targets)
{
    m_targets.clear();
    for (QWidget *target : targets)
    {
        if (target != NULL)
            m_targets << target;
    }
    if (m_visible == true)
        updateLayout();
}

void TutorialOverlay::updateStepData(const TutorialOverlayData &data, const QList<QWidget *> &targets)
{
    m_targets.clear();
    for (QWidget *target : targets)
    {
        if (target != NULL)
            m_targets << target;
    }

    if (m_dim != NULL)
        m_dim->setDimOpacity(data.gentleDim ? 0.0 : 0.68);
    if (m_panel != NULL)
        m_panel->setData(data);
    if (m_visible == true)
        updateLayout();
}

void TutorialOverlay::hideOverlay()
{
    m_visible = false;
    m_timer->stop();
    if (m_dim != NULL)
        m_dim->hide();
    if (m_panel != NULL)
        m_panel->hide();
}

void TutorialOverlay::slotTick()
{
    if (m_visible == true)
        updateLayout();
}

void TutorialOverlay::slotThemeChanged()
{
    applyTheme();
}

bool TutorialOverlay::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_appWidget && event->type() == QEvent::Resize)
    {
        if (m_dim != NULL && m_appWidget != NULL)
            m_dim->setGeometry(m_appWidget->rect());
        if (m_visible == true)
            updateLayout();
    }
    return QWidget::eventFilter(watched, event);
}

void TutorialOverlay::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_visible == true)
        updateLayout();
}

QRect TutorialOverlay::targetGeometry(QWidget *target) const
{
    if (target == NULL || m_appWidget == NULL || target->isVisible() == false)
        return QRect();

    if (target->window() != m_appWidget->window())
        return QRect();

    const QPoint topLeft = target->mapTo(m_appWidget, QPoint(0, 0));
    QRect rect(topLeft, target->size());
    if (rect.width() < 4 || rect.height() < 4)
        return QRect();
    return rect.intersected(m_appWidget->rect());
}

QList<QRect> TutorialOverlay::targetGeometries() const
{
    QList<QRect> rects;
    for (const QPointer<QWidget> &target : m_targets)
    {
        const QRect rect = targetGeometry(target.data());
        if (rect.isValid() && rect.isEmpty() == false)
            rects << rect;
    }
    return rects;
}

void TutorialOverlay::updateLayout()
{
    if (m_appWidget == NULL || m_panel == NULL || m_dim == NULL)
        return;

    const QRect appRect = m_appWidget->rect();
    m_dim->setGeometry(appRect);

    const QList<QRect> targetRects = targetGeometries();
    QRect targetRect;
    for (const QRect &rect : targetRects)
        targetRect = targetRect.united(rect);

    /* Keep the target pointers even when their geometry is not available yet
     * (e.g. the page is still being laid out). The 120 ms tick retries the
     * lookup, so the spotlight appears as soon as the widgets are on screen. */
    m_dim->setTargetRects(targetRects);

    m_panel->ensurePolished();
    m_panel->adjustSize();
    const int panelHeight = qMin(m_panel->sizeHint().height(), appRect.height() - 2 * OVERLAY_MARGIN);
    m_panel->resize(PANEL_WIDTH, panelHeight);

    const bool movedByUser = m_panel->property("userMoved").toBool();
    if (m_panel->data().freePlacement == true && movedByUser == false)
    {
        m_panel->setArrow(TutorialPanel::NoArrow, 0);
        m_panel->move(appRect.width() - m_panel->width() - 24,
                      appRect.height() - panelHeight - 24);
        return;
    }

    if (movedByUser == true)
        return;

    if (targetRect.isValid() == false)
    {
        m_panel->setArrow(TutorialPanel::NoArrow, 0);
        m_panel->move((appRect.width() - m_panel->width()) / 2,
                      (appRect.height() - m_panel->height()) / 2);
        return;
    }

    const int rightSpace = appRect.right() - targetRect.right() - PANEL_GAP;
    const int leftSpace = targetRect.left() - appRect.left() - PANEL_GAP;
    const int bottomSpace = appRect.bottom() - targetRect.bottom() - PANEL_GAP;
    const int topSpace = targetRect.top() - appRect.top() - PANEL_GAP;

    int x = 0;
    int y = 0;
    TutorialPanel::ArrowSide side = TutorialPanel::NoArrow;
    int arrowOffset = 0;

    if (rightSpace >= m_panel->width() || leftSpace >= m_panel->width())
    {
        if (rightSpace >= leftSpace && rightSpace >= m_panel->width())
        {
            x = targetRect.right() + PANEL_GAP;
            side = TutorialPanel::ArrowLeft;
            arrowOffset = targetRect.center().y() - targetRect.top();
        }
        else
        {
            x = targetRect.left() - PANEL_GAP - m_panel->width();
            side = TutorialPanel::ArrowRight;
            arrowOffset = targetRect.center().y() - targetRect.top();
        }
        y = targetRect.center().y() - panelHeight / 2;
        y = qBound(OVERLAY_MARGIN, y, qMax(OVERLAY_MARGIN, appRect.height() - panelHeight - OVERLAY_MARGIN));
        if (side == TutorialPanel::ArrowLeft)
            arrowOffset = targetRect.center().y() - y;
        else
            arrowOffset = targetRect.center().y() - y;
    }
    else
    {
        if (bottomSpace >= topSpace && bottomSpace >= panelHeight)
        {
            y = targetRect.bottom() + PANEL_GAP;
            side = TutorialPanel::ArrowTop;
            arrowOffset = targetRect.center().x() - targetRect.left();
        }
        else
        {
            y = targetRect.top() - PANEL_GAP - panelHeight;
            side = TutorialPanel::ArrowBottom;
            arrowOffset = targetRect.center().x() - targetRect.left();
        }
        x = targetRect.center().x() - m_panel->width() / 2;
        x = qBound(OVERLAY_MARGIN, x, qMax(OVERLAY_MARGIN, appRect.width() - m_panel->width() - OVERLAY_MARGIN));
        arrowOffset = targetRect.center().x() - x;
    }

    /* Fall back to the centre when the panel would still cover the target. */
    if (x < 0 || y < 0 || x + m_panel->width() > appRect.width()
        || y + panelHeight > appRect.height())
    {
        m_panel->setArrow(TutorialPanel::NoArrow, 0);
        m_panel->move((appRect.width() - m_panel->width()) / 2,
                      (appRect.height() - m_panel->height()) / 2);
        return;
    }

    m_panel->setArrow(side, arrowOffset);
    m_panel->move(x, y);
}

void TutorialOverlay::animatePanelIn()
{
    if (m_panel == NULL)
        return;

    m_panel->setGraphicsEffect(NULL);
    QGraphicsOpacityEffect *effect = new QGraphicsOpacityEffect(m_panel);
    effect->setOpacity(0.0);
    m_panel->setGraphicsEffect(effect);

    QPropertyAnimation *anim = new QPropertyAnimation(effect, "opacity", m_panel);
    anim->setDuration(180);
    anim->setStartValue(0.0);
    anim->setEndValue(1.0);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(anim, &QPropertyAnimation::finished, m_panel, [this, effect]()
    {
        if (m_panel != NULL && m_panel->graphicsEffect() == effect)
            m_panel->setGraphicsEffect(NULL);
    });
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}

void TutorialOverlay::applyTheme()
{
    if (m_panel != NULL)
        m_panel->update();
    if (m_dim != NULL)
        m_dim->update();
}
