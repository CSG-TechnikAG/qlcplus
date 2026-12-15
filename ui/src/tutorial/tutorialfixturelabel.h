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
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_name;
    int m_channels;
    int m_address;
    bool m_valid;
};

/** Card shown directly above the fixture label. It always names the fixture
 *  definition (brand and model) the tutorial expects, in the same layout for
 *  every lamp kind. Kept separate from TutorialFixtureLabel so the label
 *  stays focused on the values entered in the Add Fixture dialog. */
class TutorialFixtureModelLabel final : public QWidget
{
public:
    explicit TutorialFixtureModelLabel(QWidget *parent = NULL);

    void setData(const QString &brand, const QString &model);
    QString brand() const;
    QString model() const;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_brand;
    QString m_model;
};

#endif // TUTORIALFIXTURELABEL_H
