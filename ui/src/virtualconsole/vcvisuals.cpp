/*
  Q Light Controller Plus
  vcvisuals.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "vcvisuals.h"

#include <QAction>
#include <QDebug>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QSlider>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include "flowlayout.h"
#include "theme.h"
#include "vcvisualsproperties.h"
#include "visuals/visualmanager.h"

/** The picture of the visuals, always in the shape of a screen. */
class VisualPicture final : public QWidget
{
public:
    explicit VisualPicture(QWidget *parent)
        : QWidget(parent)
    {
        setMinimumSize(96, 54);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }

    void setImage(const QImage &image)
    {
        m_image = image;
        update();
    }
    void setText(const QString &text)
    {
        if (text != m_text)
            update();
        m_text = text;
    }
    bool hasImage() const { return m_image.isNull() == false; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        QRect r(QPoint(0, 0), QSize(16, 9).scaled(size(), Qt::KeepAspectRatio));
        r.moveCenter(rect().center());
        p.fillRect(r, Qt::black);
        if (m_text.isEmpty() == false)
        {
            p.setPen(QColor(200, 200, 200));
            p.drawText(r.adjusted(6, 4, -6, -4), Qt::AlignCenter | Qt::TextWordWrap, m_text);
        }
        else if (m_image.isNull() == false)
        {
            p.drawImage(r, m_image);
        }
    }

private:
    QImage m_image;
    QString m_text;
};

VCVisuals::VCVisuals(QWidget *parent, Doc *doc)
    : VCWidget(parent, doc)
    , m_timer(new QTimer(this))
    , m_updating(false)
{
    setObjectName(VCVisuals::staticMetaObject.className());
    setType(VCWidget::VisualsWidget);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 8, 10, 8);
    layout->setSpacing(4);
    QFont bold = font(), small = font();
    bold.setBold(true);
    bold.setPixelSize(13);
    small.setPixelSize(10);
    auto line = [&](const char *name, const QFont &f)
    {
        QLabel *label = new QLabel(this);
        label->setObjectName(name);
        label->setFont(f);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        layout->addWidget(label);
        return label;
    };
    m_captionLabel = line("visualsCaption", bold);
    m_musicLabel = line("visualsMusic", small);
    m_picture = new VisualPicture(this);
    layout->addWidget(m_picture, 1);
    m_statusLabel = line("visualsStatus", small);

    // a second line when the widget is narrow, never cut off texts
    m_buttons = new QWidget(this);
    new FlowLayout(m_buttons, 0, 2, 2);
    m_screens = addButton("visualsScreens", tr("SCREENS"), tr("Fills the displays you chose for your screens. Works in Operate mode"), true);
    m_black = addButton("visualsBlack", tr("BO"), tr("All screens black. Their windows stay open and the lamps go on"), true);
    m_variation = addButton("visualsVariation", tr("VAR"), tr("Another variation of the picture with the next bar"), false);
    m_safe = addButton("visualsSafe", tr("SAFE"), tr("Safe screens: no flashes, calm camera, darker"), true);
    m_popOut = addButton("visualsPreview", tr("PREVIEW"), QString(), true);
    layout->addWidget(m_buttons);

    m_brightnessRow = new QWidget(this);
    QHBoxLayout *row = new QHBoxLayout(m_brightnessRow);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(6);
    QLabel *name = new QLabel(tr("BRIGHTNESS"), m_brightnessRow);
    name->setFont(small);
    m_brightness = new QSlider(Qt::Horizontal, m_brightnessRow);
    m_brightness->setObjectName("visualsBrightness");
    m_brightness->setRange(0, 100);
    m_brightness->setFocusPolicy(Qt::TabFocus);
    m_brightnessLabel = new QLabel(m_brightnessRow);
    m_brightnessLabel->setFont(small);
    m_brightnessLabel->setMinimumWidth(m_brightnessLabel->fontMetrics().horizontalAdvance("100 %") + 4);
    m_brightnessLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    row->addWidget(name);
    row->addWidget(m_brightness, 1);
    row->addWidget(m_brightnessLabel);
    layout->addWidget(m_brightnessRow);

    if (VisualManager *visuals = VisualManager::instance())
    {
        connect(m_screens, &QToolButton::clicked, this, [this, visuals](bool on) { visuals->control("visuals", on); slotUpdate(); });
        connect(m_black, &QToolButton::clicked, this, [this, visuals](bool on) { visuals->control("screens_blackout", on); slotUpdate(); });
        connect(m_variation, &QToolButton::clicked, this, [visuals]() { visuals->control("next_variation", QStringLiteral("big")); });
        connect(m_safe, &QToolButton::clicked, this, [this, visuals](bool on)
        {
            VisualOptions o = visuals->scene()->options();
            o.safeMode = on;
            visuals->scene()->setOptions(o);
            visuals->control("visual_safe_mode", on);       // also takes back what came through the API
            slotUpdate();
        });
        connect(m_popOut, &QToolButton::clicked, this, &VCVisuals::slotPopOut);
        connect(m_brightness, &QSlider::valueChanged, this, [this, visuals](int value)
        {
            m_brightnessLabel->setText(tr("%1 %").arg(value));
            if (m_updating)
                return;
            VisualOptions o = visuals->scene()->options();
            o.master = value / 100.0;
            visuals->scene()->setOptions(o);
            visuals->control("visual_master", o.master);
        });
        connect(visuals, &VisualManager::previewChanged, this, [this](const QImage &image)
        {
            if (isVisible())
                m_picture->setImage(image);
        });
        connect(visuals, &VisualManager::statusChanged, this, &VCVisuals::slotUpdate);
        connect(visuals->scene(), &ScreenScene::changed, this, &VCVisuals::slotUpdate);
    }
    m_timer->setInterval(200);
    connect(m_timer, &QTimer::timeout, this, &VCVisuals::slotUpdate);

    setCaption(tr("Visuals"));
    setMinimumSize(QSize(200, 190));
    resize(QSize(340, 340));
    enableWidgetUI(m_doc->mode() == Doc::Operate);
    slotUpdate();
}

VCVisuals::~VCVisuals()
{
}

QToolButton *VCVisuals::addButton(const char *name, const QString &text, const QString &tip, bool checkable)
{
    QToolButton *b = new QToolButton(m_buttons);
    b->setObjectName(name);
    b->setText(text);
    b->setToolTip(tip);
    QFont f = font();
    f.setPixelSize(9);
    f.setBold(true);
    b->setFont(f);
    b->setFixedHeight(20);
    b->setMinimumWidth(30);
    b->setCheckable(checkable);
    b->setFocusPolicy(Qt::TabFocus);
    m_buttons->layout()->addWidget(b);
    return b;
}

void VCVisuals::setCaption(const QString &text)
{
    VCWidget::setCaption(text);
    m_captionLabel->setText(text);
}

void VCVisuals::enableWidgetUI(bool enable)
{
    // the preview window is for setting up as well
    for (QWidget *w : QList<QWidget *>{ m_screens, m_black, m_variation, m_safe, m_brightnessRow })
        w->setEnabled(enable && VisualManager::instance() != NULL);
}

void VCVisuals::slotModeChanged(Doc::Mode mode)
{
    enableWidgetUI(mode == Doc::Operate);
    slotUpdate();
    VCWidget::slotModeChanged(mode);
}

void VCVisuals::slotUpdate()
{
    const VisualManager *visuals = VisualManager::instance();
    if (visuals == NULL)
        return;
    auto elide = [](QLabel *label, const QString &text)
    {
        label->setText(label->fontMetrics().elidedText(text, Qt::ElideRight, qMax(40, label->width() - 2)));
        label->setToolTip(text);
    };
    elide(m_musicLabel, visuals->musicText());
    elide(m_statusLabel, visuals->statusText());
    m_picture->setText(visuals->isSupported() ? QString() : tr("The visuals need OpenGL 3.3"));

    m_updating = true;
    m_screens->setChecked(visuals->scene()->isEnabled());
    m_black->setChecked(visuals->director().blackout());
    m_safe->setChecked(visuals->director().safeMode());
    if (m_brightness->isSliderDown() == false)
        m_brightness->setValue(qRound(100.0 * visuals->director().master()));
    m_brightnessLabel->setText(tr("%1 %").arg(m_brightness->value()));
    m_updating = false;

    bool open = false;
    const QList<ScreenSurface> &screens = visuals->scene()->screens();
    for (const ScreenSurface &s : screens)
        open = open || visuals->hasPopOut(s.id);
    m_popOut->setChecked(open);
    m_popOut->setEnabled(screens.isEmpty() == false && visuals->isSupported());
    m_popOut->setToolTip(screens.isEmpty() ? tr("Add a screen in the properties of this widget first")
                                           : tr("Shows the visuals of one screen in a window of its own. No display is filled for it"));
}

void VCVisuals::slotPopOut()
{
    VisualManager *visuals = VisualManager::instance();
    const QList<ScreenSurface> screens = visuals->scene()->screens();
    if (screens.size() == 1)
    {
        visuals->setPopOut(screens.first().id, visuals->hasPopOut(screens.first().id) == false);
    }
    else if (screens.size() > 1)
    {
        QMenu menu(this);
        for (const ScreenSurface &s : screens)
        {
            QAction *action = menu.addAction(s.name);
            action->setCheckable(true);
            action->setChecked(visuals->hasPopOut(s.id));
            action->setData(s.id);
        }
        if (const QAction *chosen = menu.exec(m_popOut->mapToGlobal(QPoint(0, m_popOut->height()))))
            visuals->setPopOut(chosen->data().toInt(), chosen->isChecked());
    }
    slotUpdate();
}

void VCVisuals::showEvent(QShowEvent *event)
{
    VCWidget::showEvent(event);
    if (VisualManager *visuals = VisualManager::instance())
        visuals->setPreviewWanted(this, true);
    m_timer->start();
}

void VCVisuals::hideEvent(QHideEvent *event)
{
    VCWidget::hideEvent(event);
    if (VisualManager *visuals = VisualManager::instance())
        visuals->setPreviewWanted(this, false);
    m_timer->stop();
}

void VCVisuals::paintEvent(QPaintEvent *event)
{
    Theme *theme = Theme::instance();
    const VisualManager *visuals = VisualManager::instance();
    const bool on = visuals != NULL && visuals->scene()->isEnabled();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const int radius = qMax(4, theme->radius());
    painter.setPen(QPen(on ? theme->accent() : theme->color(Theme::Border), on ? 1.2 : 1.0));
    painter.setBrush(theme->color(Theme::SurfaceRaised));
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    painter.end();
    VCWidget::paintEvent(event);
}

/*****************************************************************************
 * Copy, properties, load & save
 *****************************************************************************/

VCWidget *VCVisuals::createCopy(VCWidget *parent) const
{
    Q_ASSERT(parent != NULL);
    VCVisuals *copy = new VCVisuals(parent, m_doc);
    if (copy->copyFrom(this) == false)
    {
        delete copy;
        copy = NULL;
    }
    return copy;
}

void VCVisuals::editProperties()
{
    if (VisualManager::instance() == NULL)
        return;
    VCVisualsProperties dialog(this);
    if (dialog.exec() == QDialog::Accepted)
        m_doc->setModified();
}

bool VCVisuals::loadXML(QXmlStreamReader &root)
{
    if (root.name() != KXMLQLCVCVisuals)
    {
        qWarning() << Q_FUNC_INFO << "Visuals node not found";
        return false;
    }
    loadXMLCommon(root);
    while (root.readNextStartElement())
    {
        if (root.name() == KXMLQLCWindowState)
        {
            int x = 0, y = 0, w = 0, h = 0;
            bool visible = true;
            loadXMLWindowState(root, &x, &y, &w, &h, &visible);
            setGeometry(x, y, w, h);
        }
        else if (root.name() == KXMLQLCVCWidgetAppearance)
        {
            loadXMLAppearance(root);
        }
        else
        {
            qWarning() << Q_FUNC_INFO << "Unknown Visuals tag:" << root.name().toString();
            root.skipCurrentElement();
        }
    }
    return true;
}

bool VCVisuals::saveXML(QXmlStreamWriter *doc)
{
    Q_ASSERT(doc != NULL);
    doc->writeStartElement(KXMLQLCVCVisuals);
    saveXMLCommon(doc);
    saveXMLWindowState(doc);
    saveXMLAppearance(doc);
    doc->writeEndElement();
    return true;
}
