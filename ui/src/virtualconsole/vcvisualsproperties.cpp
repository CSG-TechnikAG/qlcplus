/*
  Q Light Controller Plus
  vcvisualsproperties.cpp

  Licensed under the Apache License, Version 2.0
*/

#include "vcvisualsproperties.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QTabWidget>
#include <QVBoxLayout>

#include "mmvisual.h"
#include "vcvisuals.h"
#include "visuals/screenpanel.h"
#include "visuals/visualmanager.h"

/** What a world looks like, in the words of the user. */
static QString familyText(int family)
{
    static const char *texts[MusicMode::SceneFamilyCount] = {
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Dark space"), QT_TRANSLATE_NOOP("VCVisualsProperties", "Tunnel"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Lines and solids"), QT_TRANSLATE_NOOP("VCVisualsProperties", "Grids"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Particles"), QT_TRANSLATE_NOOP("VCVisualsProperties", "Ink and smoke"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Nebula and stars"), QT_TRANSLATE_NOOP("VCVisualsProperties", "Kaleidoscope"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Fractals"), QT_TRANSLATE_NOOP("VCVisualsProperties", "Liquid chrome"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Aurora and waves"), QT_TRANSLATE_NOOP("VCVisualsProperties", "Glitches"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Level bars"), QT_TRANSLATE_NOOP("VCVisualsProperties", "Mirror of the lights"),
        QT_TRANSLATE_NOOP("VCVisualsProperties", "Big words") };
    return QCoreApplication::translate("VCVisualsProperties", texts[family]);
}

VCVisualsProperties::VCVisualsProperties(VCVisuals *widget)
    : QDialog(widget)
    , m_widget(widget)
{
    setWindowTitle(tr("Visuals properties"));
    resize(QSize(620, 600));
    QVBoxLayout *layout = new QVBoxLayout(this);
    m_tabs = new QTabWidget(this);
    layout->addWidget(m_tabs, 1);
    buildScreensPage();
    buildVisualsPage();
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &VCVisualsProperties::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &VCVisualsProperties::reject);
    layout->addWidget(buttons);
}

void VCVisualsProperties::buildScreensPage()
{
    QWidget *page = new QWidget(m_tabs);
    QVBoxLayout *layout = new QVBoxLayout(page);
    QLabel *hint = new QLabel(tr("The screens belong to the room and are saved with the project. Changes here count at once. "
                                 "In the 3D Preview you can also drag them into place."), page);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    ScreenPanel *panel = new ScreenPanel(VisualManager::instance(), page);
    panel->setPopOutVisible(false);     // this dialog would block the window; the widget has a button
    layout->addWidget(panel, 1);
    m_tabs->addTab(page, tr("Screens"));
}

void VCVisualsProperties::buildVisualsPage()
{
    const VisualOptions &o = VisualManager::instance()->scene()->options();
    QWidget *page = new QWidget(m_tabs);
    QVBoxLayout *layout = new QVBoxLayout(page);
    QFormLayout *form = new QFormLayout();
    m_name = new QLineEdit(m_widget->caption(), page);
    m_name->setObjectName("visualsName");
    form->addRow(tr("Name of the widget"), m_name);
    layout->addLayout(form);

    QGroupBox *worlds = new QGroupBox(tr("Worlds that may be shown"), page);
    QGridLayout *grid = new QGridLayout(worlds);
    QLabel *hint = new QLabel(tr("The show picks what suits the song. For now all of them are drawn as the same dark space."), worlds);
    hint->setWordWrap(true);
    grid->addWidget(hint, 0, 0, 1, 3);
    for (int f = 0; f < MusicMode::SceneFamilyCount; f++)
    {
        QCheckBox *check = new QCheckBox(familyText(f), worlds);
        check->setObjectName("family" + MusicMode::sceneFamilyName(f));
        check->setChecked(o.families & MusicMode::sceneBit(f));
        grid->addWidget(check, f / 3 + 1, f % 3);
        m_families << check;
    }
    layout->addWidget(worlds);

    auto box = [&](const char *name, const QString &text, bool on)
    {
        QCheckBox *check = new QCheckBox(text, page);
        check->setObjectName(name);
        check->setChecked(on);
        layout->addWidget(check);
        return check;
    };
    m_followBlackout = box("followBlackout", tr("The blackout of the lights darkens the screens as well"), o.followBlackout);
    m_stoppedCard = box("stoppedCard", tr("Music stopped: show the calm idle picture instead of black"), o.stoppedCard);
    m_idleCard = box("idleCard", tr("No music at all: show the calm idle picture instead of black"), o.idleCard);
    layout->addStretch(1);
    m_tabs->addTab(page, tr("Visuals"));
}

void VCVisualsProperties::accept()
{
    ScreenScene *scene = VisualManager::instance()->scene();
    // brightness and safe mode may have moved in the meantime
    VisualOptions o = scene->options();
    for (int f = 0; f < m_families.size(); f++)
        o.families = m_families.at(f)->isChecked() ? o.families | MusicMode::sceneBit(f) : o.families & ~MusicMode::sceneBit(f);
    o.followBlackout = m_followBlackout->isChecked();
    o.stoppedCard = m_stoppedCard->isChecked();
    o.idleCard = m_idleCard->isChecked();
    scene->setOptions(o);
    if (m_name->text().trimmed().isEmpty() == false)
        m_widget->setCaption(m_name->text().trimmed());
    QDialog::accept();
}
