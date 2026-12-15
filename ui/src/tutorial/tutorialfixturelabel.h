/*
  Q Light Controller Plus
  tutorialfixturelabel.h

  A small "label maker" style card used by the tutorial to teach how a
  fixture is identified: name on the first row, channels and DMX address on
  the second row.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at
      http://www.apache.org/licenses/LICENSE-2.0.txt
*/

#ifndef TUTORIALFIXTURELABEL_H
#define TUTORIALFIXTURELABEL_H

#include <QWidget>
#include <QString>

class TutorialFixtureLabel final : public QWidget
{
    Q_OBJECT

public:
    explicit TutorialFixtureLabel(QWidget *parent = NULL);

    void setData(const QString &name, int channels, int address, bool valid);
    void setEmbedded(bool embedded);
    bool isEmbedded() const;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_name;
    int m_channels;
    int m_address;
    bool m_valid;
    bool m_embedded;
};

/** Header row shown directly above the fixture label. It always names the
 *  fixture definition (brand and model) in the same one-row layout for every
 *  lamp kind. Kept separate from TutorialFixtureLabel so the label stays
 *  focused on the values entered in the Add Fixture dialog. */
class TutorialFixtureModelLabel final : public QWidget
{
public:
    explicit TutorialFixtureModelLabel(QWidget *parent = NULL);

    void setData(const QString &brand, const QString &model);
    QString brand() const;
    QString model() const;
    void setEmbedded(bool embedded);
    bool isEmbedded() const;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_brand;
    QString m_model;
    bool m_embedded;
};

/** Visually connected container that stacks the brand/model row directly on
 *  top of the fixture label as one card. */
class TutorialFixtureCard final : public QWidget
{
public:
    explicit TutorialFixtureCard(QWidget *parent = NULL);

    void setModelData(const QString &brand, const QString &model);
    void setLabelData(const QString &name, int channels, int address, bool valid);
    void setShowModel(bool show);
    void setShowLabel(bool show);

    QString brand() const;
    QString model() const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    TutorialFixtureModelLabel *m_modelLabel;
    TutorialFixtureLabel *m_fixtureLabel;
    bool m_showModel;
    bool m_showLabel;
    bool m_valid;
};

#endif // TUTORIALFIXTURELABEL_H
