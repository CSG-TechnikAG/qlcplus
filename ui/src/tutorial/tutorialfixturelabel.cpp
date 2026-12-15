/*
  Q Light Controller Plus
  tutorialfixturelabel.cpp

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at
      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#include <QPainter>
#include <QFontMetrics>
#include <QPainterPath>
#include <QVBoxLayout>

#include "tutorialfixturelabel.h"
#include "tutorialcontent.h"
#include "theme.h"

#define FIXTURE_MODEL_HEIGHT 32
#define FIXTURE_LABEL_HEIGHT 82

TutorialFixtureLabel::TutorialFixtureLabel(QWidget *parent)
    : QWidget(parent)
    , m_channels(0)
    , m_address(0)
    , m_valid(false)
    , m_embedded(false)
{
    setMinimumHeight(FIXTURE_LABEL_HEIGHT);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void TutorialFixtureLabel::setData(const QString &name, int channels, int address, bool valid)
{
    m_name = name;
    m_channels = channels;
    m_address = address;
    m_valid = valid;
    setToolTip(valid
        ? (TutorialContent::isGermanLanguage() ? QStringLiteral("Gerät erfolgreich angelegt")
                                               : QStringLiteral("Fixture added successfully"))
        : (TutorialContent::isGermanLanguage() ? QStringLiteral("Diese Werte im Dialog eintragen")
                                               : QStringLiteral("Enter these values in the dialog")));
    update();
}

void TutorialFixtureLabel::setEmbedded(bool embedded)
{
    m_embedded = embedded;
    update();
}

bool TutorialFixtureLabel::isEmbedded() const
{
    return m_embedded;
}

QSize TutorialFixtureLabel::sizeHint() const
{
    return QSize(400, FIXTURE_LABEL_HEIGHT);
}

QSize TutorialFixtureLabel::minimumSizeHint() const
{
    return QSize(250, FIXTURE_LABEL_HEIGHT);
}

void TutorialFixtureLabel::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    Theme *theme = Theme::instance();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF card = m_embedded ? QRectF(rect())
                                   : QRectF(rect().adjusted(1, 1, -1, -1));
    const QColor background = theme->color(Theme::SurfaceRaised);
    const QColor text = theme->color(Theme::Text);
    const QColor textDim = theme->color(Theme::TextDim);
    const QColor border = m_valid ? theme->color(Theme::Success) : theme->accent();
    const QColor accent = theme->accent();

    if (m_embedded == false)
    {
        QPainterPath path;
        path.addRoundedRect(card, 10, 10);
        painter.fillPath(path, background);
        painter.setPen(QPen(border, 2));
        painter.drawPath(path);

        /* Label-maker tape tab on the left */
        painter.save();
        painter.setClipPath(path);
        painter.fillRect(QRectF(card.left(), card.top(), 8, card.height()), accent);
        painter.restore();
    }

    const int left = int(card.left()) + 20;
    const int right = int(card.right()) - 16;

    QFont nameFont = font();
    nameFont.setPixelSize(18);
    nameFont.setWeight(QFont::DemiBold);
    painter.setFont(nameFont);
    painter.setPen(text);
    const QString name = QFontMetrics(nameFont).elidedText(m_name, Qt::ElideMiddle, right - left);
    painter.drawText(QRect(left, int(card.top()) + 10, right - left, 26),
                     Qt::AlignLeft | Qt::AlignVCenter, name);

    painter.setPen(QPen(theme->color(Theme::Border), 1));
    painter.drawLine(left, int(card.top()) + 46, right, int(card.top()) + 46);

    QFont infoFont = font();
    infoFont.setPixelSize(13);
    painter.setFont(infoFont);

    const QString channels = TutorialContent::isGermanLanguage()
        ? QStringLiteral("%1 Kanal%2").arg(m_channels).arg(m_channels == 1 ? "" : "e")
        : QStringLiteral("%1 channel%2").arg(m_channels).arg(m_channels == 1 ? "" : "s");
    const QString address = TutorialContent::isGermanLanguage()
        ? QStringLiteral("Adresse %1").arg(QString::number(m_address + 1).rightJustified(3, QChar('0')))
        : QStringLiteral("Address %1").arg(QString::number(m_address + 1).rightJustified(3, QChar('0')));

    painter.setPen(textDim);
    painter.drawText(QRect(left, int(card.top()) + 53, (right - left) / 2, 22),
                     Qt::AlignLeft | Qt::AlignVCenter, channels);
    painter.drawText(QRect(left + (right - left) / 2, int(card.top()) + 53, (right - left) / 2, 22),
                     Qt::AlignRight | Qt::AlignVCenter, address);

    if (m_valid == true)
    {
        painter.setPen(QPen(theme->color(Theme::Success), 2));
        painter.drawText(QRect(right - 20, int(card.top()) + 12, 20, 20),
                         Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("✓"));
    }
}

/* ------------------------------------------------------------------ */
/* Fixture definition header (brand and model, single row)            */
/* ------------------------------------------------------------------ */

TutorialFixtureModelLabel::TutorialFixtureModelLabel(QWidget *parent)
    : QWidget(parent)
    , m_embedded(false)
{
    setMinimumHeight(FIXTURE_MODEL_HEIGHT);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void TutorialFixtureModelLabel::setData(const QString &brand, const QString &model)
{
    m_brand = brand;
    m_model = model;
    update();
}

QString TutorialFixtureModelLabel::brand() const
{
    return m_brand;
}

QString TutorialFixtureModelLabel::model() const
{
    return m_model;
}

void TutorialFixtureModelLabel::setEmbedded(bool embedded)
{
    m_embedded = embedded;
    update();
}

bool TutorialFixtureModelLabel::isEmbedded() const
{
    return m_embedded;
}

QSize TutorialFixtureModelLabel::sizeHint() const
{
    return QSize(400, FIXTURE_MODEL_HEIGHT);
}

QSize TutorialFixtureModelLabel::minimumSizeHint() const
{
    return QSize(250, FIXTURE_MODEL_HEIGHT);
}

void TutorialFixtureModelLabel::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    Theme *theme = Theme::instance();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF card = m_embedded ? QRectF(rect())
                                   : QRectF(rect().adjusted(1, 1, -1, -1));
    const QColor text = theme->color(Theme::Text);
    const QColor textDim = theme->color(Theme::TextDim);

    if (m_embedded == false)
    {
        QPainterPath path;
        path.addRoundedRect(card, 10, 10);
        painter.fillPath(path, theme->color(Theme::SurfaceRaised));
        painter.setPen(QPen(theme->accent(), 2));
        painter.drawPath(path);
        painter.save();
        painter.setClipPath(path);
        painter.fillRect(QRectF(card.left(), card.top(), 8, card.height()), theme->accent());
        painter.restore();
    }

    const bool german = TutorialContent::isGermanLanguage();
    const int left = m_embedded ? 25 : int(card.left()) + 20;
    const int right = m_embedded ? width() - 24 : int(card.right()) - 16;

    QFont captionFont = font();
    captionFont.setPixelSize(11);
    QFont valueFont = font();
    valueFont.setPixelSize(13);
    valueFont.setWeight(QFont::DemiBold);
    const QFontMetrics captionMetrics(captionFont);
    const QFontMetrics valueMetrics(valueFont);

    const QString brandCaption = german ? QStringLiteral("Marke:") : QStringLiteral("Brand:");
    const QString modelCaption = german ? QStringLiteral("Modell:") : QStringLiteral("Model:");
    const QString separator = QStringLiteral("  ·  ");

    painter.setFont(captionFont);
    painter.setPen(textDim);
    painter.drawText(QRectF(left, 0, right - left, height()),
                     Qt::AlignLeft | Qt::AlignVCenter, brandCaption);

    int x = left + captionMetrics.horizontalAdvance(brandCaption) + 4;
    painter.setFont(valueFont);
    painter.setPen(text);
    const int brandAvailable = qMax(0, right - x - 20);
    const QString brand = valueMetrics.elidedText(m_brand, Qt::ElideRight, brandAvailable);
    painter.drawText(QRectF(x, 0, brandAvailable, height()),
                     Qt::AlignLeft | Qt::AlignVCenter, brand);
    x += valueMetrics.horizontalAdvance(brand);

    const int separatorWidth = captionMetrics.horizontalAdvance(separator);
    if (x + separatorWidth + 40 <= right)
    {
        painter.setFont(captionFont);
        painter.setPen(textDim);
        painter.drawText(QRectF(x, 0, separatorWidth, height()),
                         Qt::AlignHCenter | Qt::AlignVCenter, separator.trimmed());
        x += separatorWidth;

        painter.drawText(QRectF(x, 0, right - x, height()),
                         Qt::AlignLeft | Qt::AlignVCenter, modelCaption);
        x += captionMetrics.horizontalAdvance(modelCaption) + 4;

        painter.setFont(valueFont);
        painter.setPen(text);
        const int modelAvailable = qMax(0, right - x);
        const QString model = valueMetrics.elidedText(m_model, Qt::ElideRight, modelAvailable);
        painter.drawText(QRectF(x, 0, modelAvailable, height()),
                         Qt::AlignLeft | Qt::AlignVCenter, model);
    }
}

/* ------------------------------------------------------------------ */
/* Connected fixture card                                             */
/* ------------------------------------------------------------------ */

TutorialFixtureCard::TutorialFixtureCard(QWidget *parent)
    : QWidget(parent)
    , m_modelLabel(NULL)
    , m_fixtureLabel(NULL)
    , m_showModel(false)
    , m_showLabel(false)
    , m_valid(false)
{
    m_modelLabel = new TutorialFixtureModelLabel(this);
    m_modelLabel->setEmbedded(true);
    m_modelLabel->setFixedHeight(FIXTURE_MODEL_HEIGHT);
    m_modelLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_modelLabel->hide();

    m_fixtureLabel = new TutorialFixtureLabel(this);
    m_fixtureLabel->setEmbedded(true);
    m_fixtureLabel->setFixedHeight(FIXTURE_LABEL_HEIGHT);
    m_fixtureLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_fixtureLabel->hide();

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(1, 1, 1, 1);
    layout->setSpacing(0);
    layout->addWidget(m_modelLabel);
    layout->addWidget(m_fixtureLabel);

    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void TutorialFixtureCard::setModelData(const QString &brand, const QString &model)
{
    m_modelLabel->setData(brand, model);
}

void TutorialFixtureCard::setLabelData(const QString &name, int channels, int address, bool valid)
{
    m_valid = valid;
    m_fixtureLabel->setData(name, channels, address, valid);
    update();
}

void TutorialFixtureCard::setShowModel(bool show)
{
    m_showModel = show;
    m_modelLabel->setVisible(show);
    updateGeometry();
    update();
}

void TutorialFixtureCard::setShowLabel(bool show)
{
    m_showLabel = show;
    m_fixtureLabel->setVisible(show);
    updateGeometry();
    update();
}

QString TutorialFixtureCard::brand() const
{
    return m_modelLabel->brand();
}

QString TutorialFixtureCard::model() const
{
    return m_modelLabel->model();
}

QSize TutorialFixtureCard::sizeHint() const
{
    const int height = 2
        + (m_showModel ? FIXTURE_MODEL_HEIGHT : 0)
        + (m_showLabel ? FIXTURE_LABEL_HEIGHT : 0);
    return QSize(400, height);
}

QSize TutorialFixtureCard::minimumSizeHint() const
{
    const int height = 2
        + (m_showModel ? FIXTURE_MODEL_HEIGHT : 0)
        + (m_showLabel ? FIXTURE_LABEL_HEIGHT : 0);
    return QSize(250, height);
}

void TutorialFixtureCard::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    Theme *theme = Theme::instance();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QColor background = theme->color(Theme::SurfaceRaised);
    const QColor accent = theme->accent();
    const QColor border = m_valid ? theme->color(Theme::Success) : accent;

    const qreal labelTop = m_showModel ? 1.0 + FIXTURE_MODEL_HEIGHT : 1.0;
    const QRectF labelCard(1.0, labelTop, width() - 2.0, FIXTURE_LABEL_HEIGHT);

    if (m_showModel && m_showLabel)
    {
        /* Brand/model tab sits above the label's top border, attached to it
         * like an extension. The label itself keeps its full rounded border. */
        const QRectF tabRect(13.0, 1.0, width() - 26.0, FIXTURE_MODEL_HEIGHT);
        const qreal radius = 8.0;

        QPainterPath tabShape;
        tabShape.moveTo(tabRect.left(), tabRect.bottom());
        tabShape.lineTo(tabRect.left(), tabRect.top() + radius);
        tabShape.quadTo(tabRect.left(), tabRect.top(),
                        tabRect.left() + radius, tabRect.top());
        tabShape.lineTo(tabRect.right() - radius, tabRect.top());
        tabShape.quadTo(tabRect.right(), tabRect.top(),
                        tabRect.right(), tabRect.top() + radius);
        tabShape.lineTo(tabRect.right(), tabRect.bottom());
        tabShape.closeSubpath();
        painter.fillPath(tabShape, background);

        painter.save();
        painter.setClipPath(tabShape);
        painter.fillRect(QRectF(tabRect.left(), tabRect.top(), 4.0, tabRect.height()), accent);
        painter.restore();

        QPainterPath labelPath;
        labelPath.addRoundedRect(labelCard, 10, 10);
        painter.fillPath(labelPath, background);
        painter.setPen(QPen(border, 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(labelPath);

        painter.save();
        painter.setClipPath(labelPath);
        painter.fillRect(QRectF(labelCard.left(), labelCard.top(), 8.0, labelCard.height()), accent);
        painter.restore();

        QPainterPath tabBorder;
        tabBorder.moveTo(tabRect.left(), tabRect.bottom());
        tabBorder.lineTo(tabRect.left(), tabRect.top() + radius);
        tabBorder.quadTo(tabRect.left(), tabRect.top(),
                         tabRect.left() + radius, tabRect.top());
        tabBorder.lineTo(tabRect.right() - radius, tabRect.top());
        tabBorder.quadTo(tabRect.right(), tabRect.top(),
                         tabRect.right(), tabRect.top() + radius);
        tabBorder.lineTo(tabRect.right(), tabRect.bottom());
        painter.setPen(QPen(border, 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(tabBorder);
        return;
    }

    QPainterPath path;
    if (m_showModel)
    {
        const QRectF modelCard = QRectF(rect()).adjusted(1, 1, -1, -1);
        path.addRoundedRect(modelCard, 10, 10);
        painter.fillPath(path, background);
        painter.setPen(QPen(border, 2));
        painter.drawPath(path);
        painter.save();
        painter.setClipPath(path);
        painter.fillRect(QRectF(modelCard.left(), modelCard.top(), 8.0, modelCard.height()), accent);
        painter.restore();
    }
    else if (m_showLabel)
    {
        const QRectF card = QRectF(rect()).adjusted(1, 1, -1, -1);
        path.addRoundedRect(card, 10, 10);
        painter.fillPath(path, background);
        painter.setPen(QPen(border, 2));
        painter.drawPath(path);
        painter.save();
        painter.setClipPath(path);
        painter.fillRect(QRectF(card.left(), card.top(), 8.0, card.height()), accent);
        painter.restore();
    }
}
