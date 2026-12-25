/*
  Q Light Controller Plus
  screenpanel.h

  Set up the screens of the visuals, next to the 3D view.

  Licensed under the Apache License, Version 2.0
*/

#ifndef SCREENPANEL_H
#define SCREENPANEL_H

#include <QScrollArea>

#include "screenscene.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class VisualManager;

class ScreenPanel final : public QWidget
{
    Q_OBJECT

public:
    explicit ScreenPanel(VisualManager *manager, QWidget *parent = NULL);
    int selectedId() const;
    void setSelectedId(int id);
    /** Not in a dialog that blocks all other windows. */
    void setPopOutVisible(bool visible);

    bool eventFilter(QObject *object, QEvent *event) override;

signals:
    void selectionChanged(int id);

private slots:
    void slotSceneChanged();
    void slotStatus();
    void slotAdd();
    void slotRemove();
    void slotFieldChanged();

private:
    void loadFields();
    void fillDisplays(const DisplayIdentity &chosen);

    VisualManager *m_manager;
    ScreenScene *m_scene;
    QCheckBox *m_enabled;
    QLabel *m_status, *m_issue;
    QListWidget *m_list;
    QPushButton *m_remove, *m_popOut;
    QWidget *m_form;
    QLineEdit *m_name;
    QComboBox *m_type, *m_role, *m_display;
    QList<DisplayIdentity> m_displays;      //!< rows of m_display after the first one
    QCheckBox *m_on;
    QDoubleSpinBox *m_x, *m_y, *m_z, *m_width, *m_height, *m_yaw, *m_pitch, *m_distance, *m_latency, *m_output;
    bool m_updating;
};

#endif // SCREENPANEL_H
