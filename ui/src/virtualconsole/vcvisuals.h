/*
  Q Light Controller Plus
  vcvisuals.h

  Controls the Music Mode visuals: screens on and off, black, brightness, and
  a picture of what they show. The visuals follow the music of the playlist;
  this widget neither needs nor changes the light show.

  The screens and the settings belong to the workspace, so several widgets
  all control the same visuals.

  Licensed under the Apache License, Version 2.0
*/

#ifndef VCVISUALS_H
#define VCVISUALS_H

#include "vcwidget.h"

class QLabel;
class QSlider;
class QTimer;
class QToolButton;
class VisualPicture;

/** @addtogroup ui_vc_widgets
 * @{
 */

#define KXMLQLCVCVisuals QStringLiteral("MusicVisuals")

class VCVisuals final : public VCWidget
{
    Q_OBJECT
    Q_DISABLE_COPY(VCVisuals)

public:
    VCVisuals(QWidget *parent, Doc *doc);
    ~VCVisuals();

    void enableWidgetUI(bool enable) override;
    VCWidget *createCopy(VCWidget *parent) const override;
    void editProperties() override;
    void setCaption(const QString &text) override;
    void updateFeedback() override {}

    bool loadXML(QXmlStreamReader &root) override;
    bool saveXML(QXmlStreamWriter *doc) override;

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

protected slots:
    void slotModeChanged(Doc::Mode mode) override;

private slots:
    void slotUpdate();
    /** Preview window of a screen; with several screens a menu asks for which one. */
    void slotPopOut();

private:
    QToolButton *addButton(const char *name, const QString &text, const QString &tip, bool checkable);

    QLabel *m_captionLabel, *m_musicLabel, *m_statusLabel, *m_brightnessLabel;
    VisualPicture *m_picture;
    QWidget *m_buttons, *m_brightnessRow;
    QToolButton *m_screens, *m_black, *m_variation, *m_safe, *m_popOut;
    QSlider *m_brightness;
    QTimer *m_timer;
    bool m_updating;
};

/** @} */

#endif // VCVISUALS_H
