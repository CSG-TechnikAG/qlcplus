/*
  Q Light Controller Plus
  vcvisualsproperties.h

  Licensed under the Apache License, Version 2.0
*/

#ifndef VCVISUALSPROPERTIES_H
#define VCVISUALSPROPERTIES_H

#include <QDialog>
#include <QMap>
#include <QList>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QTabWidget;
class VCVisuals;

/** Name of the widget, settings of the visuals (with OK) and the screens of
 *  the room (at once). */
class VCVisualsProperties final : public QDialog
{
    Q_OBJECT

public:
    explicit VCVisualsProperties(VCVisuals *widget);

    void accept() override;

private:
    void buildVisualsPage();
    void buildWorldsPage();
    void buildScreensPage();

    VCVisuals *m_widget;
    QTabWidget *m_tabs;
    QLineEdit *m_name;
    QMap<int, QCheckBox *> m_families;  //!< by MusicMode::SceneFamily
    QComboBox *m_event, *m_night;
    QLineEdit *m_logo;                  //!< full path
    QCheckBox *m_followBlackout, *m_stoppedCard, *m_idleCard;
};

#endif // VCVISUALSPROPERTIES_H
