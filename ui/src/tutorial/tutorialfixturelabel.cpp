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

#include "tutorialfixturelabel.h"
#include "tutorialcontent.h"
#include "theme.h"

TutorialFixtureLabel::TutorialFixtureLabel(QWidget *parent)
    : QWidget(parent)
    , m_channels(0)
    , m_address(0)
    , m_valid(false)
{
    setMinimumHeight(82);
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

QSize TutorialFixtureLabel::sizeHint() const
{
    return QSize(400, 82);
}

QSize TutorialFixtureLabel::minimumSizeHint() const
{
    return QSize(250, 82);
}

void TutorialFixtureLabel::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    Theme *theme = Theme::instance();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF card = rect().adjusted(1, 1, -1, -1);
    const QColor background = theme->color(Theme::SurfaceRaised);
    const QColor text = theme->color(Theme::Text);
    const QColor textDim = theme->color(Theme::TextDim);
    const QColor border = m_valid ? theme->color(Theme::Success) : theme->accent();
    const QColor accent = theme->accent();

    QPainterPath path;
    path.addRoundedRect(card, 10, 10);
    painter.fillPath(path, background);
    painter.setPen(QPen(border, m_valid ? 2 : 2));
    painter.drawPath(path);

    /* Label-maker tape tab on the left */
    painter.save();
    painter.setClipPath(path);
    painter.fillRect(QRectF(card.left(), card.top(), 8, card.height()), accent);
    painter.restore();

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
/* Fixture definition header (brand and model)                        */
/* ------------------------------------------------------------------ */

TutorialFixtureModelLabel::TutorialFixtureModelLabel(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(54);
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

QSize TutorialFixtureModelLabel::sizeHint() const
{
    return QSize(400, 54);
}

QSize TutorialFixtureModelLabel::minimumSizeHint() const
{
    return QSize(250, 54);
}

void TutorialFixtureModelLabel::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    Theme *theme = Theme::instance();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF card = rect().adjusted(1, 1, -1, -1);
    const QColor background = theme->color(Theme::Surface);
    const QColor border = theme->color(Theme::Border);
    const QColor accent = theme->accent();
    const QColor text = theme->color(Theme::Text);
    const QColor textDim = theme->color(Theme::TextDim);

    QPainterPath path;
    path.addRoundedRect(card, 8, 8);
    painter.fillPath(path, background);
    painter.setPen(QPen(border, 1));
    painter.drawPath(path);

    /* Small accent tab matching the fixture label below. */
    painter.save();
    painter.setClipPath(path);
    painter.fillRect(QRectF(card.left(), card.top(), 4, card.height()), accent);
    painter.restore();

    const bool german = TutorialContent::isGermanLanguage();
    const int left = int(card.left()) + 14;
    const int right = int(card.right()) - 12;
    const int labelWidth = 54;

    QFont captionFont = font();
    captionFont.setPixelSize(11);
    painter.setFont(captionFont);

    QFont valueFont = font();
    valueFont.setPixelSize(13);
    valueFont.setWeight(QFont::DemiBold);

    const int rowHeight = 20;
    const int top = int(card.top()) + 6;

    const QString brandCaption = german ? QStringLiteral("Marke") : QStringLiteral("Brand");
    const QString modelCaption = german ? QStringLiteral("Modell") : QStringLiteral("Model");

    painter.setPen(textDim);
    painter.drawText(QRect(left, top, labelWidth, rowHeight),
                     Qt::AlignLeft | Qt::AlignVCenter, brandCaption);
    painter.drawText(QRect(left, top + rowHeight, labelWidth, rowHeight),
                     Qt::AlignLeft | Qt::AlignVCenter, modelCaption);

    painter.setFont(valueFont);
    painter.setPen(text);
    const QFontMetrics metrics(valueFont);
    const QString brand = metrics.elidedText(m_brand, Qt::ElideRight,
                                             right - (left + labelWidth));
    const QString model = metrics.elidedText(m_model, Qt::ElideRight,
                                             right - (left + labelWidth));
    painter.drawText(QRect(left + labelWidth, top, right - (left + labelWidth), rowHeight),
                     Qt::AlignLeft | Qt::AlignVCenter, brand);
    painter.drawText(QRect(left + labelWidth, top + rowHeight,
                           right - (left + labelWidth), rowHeight),
                     Qt::AlignLeft | Qt::AlignVCenter, model);
}
