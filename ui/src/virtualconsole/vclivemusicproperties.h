/*
  Q Light Controller Plus
  vclivemusicproperties.h

  Configuration dialog for the Live Music virtual console widget.

  Licensed under the Apache License, Version 2.0
*/

#ifndef VCLIVEMUSICPROPERTIES_H
#define VCLIVEMUSICPROPERTIES_H

#include <QColor>
#include <QDialog>
#include <QHash>
#include <QList>
#include <QPair>

#include "vclivemusicpreset.h"

class VCLiveMusic;
class InputSelectionWidget;
class QTreeWidgetItem;
class QTreeWidget;
class QListWidget;
class QTabWidget;
class QLineEdit;
class QComboBox;
class QCheckBox;
class QSlider;
class QLabel;
class QPushButton;
class QSpinBox;
class QDoubleSpinBox;
class Doc;

/** @addtogroup ui_vc_props
 * @{
 */

class VCLiveMusicProperties final : public QDialog
{
    Q_OBJECT

public:
    VCLiveMusicProperties(VCLiveMusic *widget, Doc *doc);
    ~VCLiveMusicProperties();

    void accept() override;

private slots:
    void slotPresetSelected(int row);
    void slotAddPreset();
    void slotDuplicatePreset();
    void slotRemovePreset();
    void slotNameEdited(const QString &text);
    void slotGeneralChanged();
    void slotPrimaryColorClicked();
    void slotSecondaryColorClicked();
    void slotPrimaryClearClicked();
    void slotSecondaryClearClicked();
    void slotFixtureItemChanged(QTreeWidgetItem *item, int column);
    void slotFixtureSelectionChanged();
    void slotGroupItemChanged(QTreeWidgetItem *item, int column);
    void slotFixtureControlsChanged();
    void slotSelectShowChannels();
    void slotSelectAllChannels();
    void slotClearChannels();
    void slotConceptChanged();

private:
    void buildUi();
    void loadPresets();
    void updatePresetList();
    void loadPresetEditor();
    void savePresetEditor();
    void fillFixtureTree();
    void saveFixtureTree();
    void updateFixtureControls();
    /** Whole stage by function, channel groups and fixture groups of the project. */
    void fillGroupTree();
    /** Ticks of the groups follow the ticks of the channels. */
    void updateGroupTree();
    /** The fixture an item of the tree belongs to. */
    static QTreeWidgetItem *fixtureItemOf(QTreeWidgetItem *item);
    static QList<QTreeWidgetItem *> channelItems(QTreeWidgetItem *fixtureItem);
    /** The channels a line of the group tree stands for. */
    QList<QTreeWidgetItem *> groupMembers(const QTreeWidgetItem *group) const;
    void setChannels(QTreeWidgetItem *fixtureItem, const QSet<quint32> &channels);
    LiveMusic::FixtureConfig *selectedFixtureConfig();
    quint8 nextPresetId() const;
    VCLiveMusicPreset *currentPreset() const;
    VCLiveMusicPreset *defaultPreset();
    static QString channelRole(const LiveMusic::ChannelInfo &info);
    void updateColorButtons();
    /** A scrolling tab page: nothing gets squeezed when the window is small. */
    QWidget *addPage(const QString &title);
    void buildPresetList(QWidget *parent);
    void buildShowPage();
    void buildEffectsPage();
    void buildFixturePage();
    void buildRoomPage();
    void buildMusicPage();
    void buildInputPage();
    void buildVisualsPage();
    void buildScreensPage();
    /** Show or hide a whole row (field and label) of a form. */
    static void showRow(QWidget *field, bool visible);
    void loadConcept(const VCLiveMusicPreset *preset);
    void saveConcept(VCLiveMusicPreset *preset);

private:
    VCLiveMusic *m_widget;
    Doc *m_doc;
    QList<VCLiveMusicPreset *> m_presets;
    int m_currentIndex;
    bool m_updating;

    QListWidget *m_presetList;
    QList<QWidget *> m_presetWidgets;   //!< pages and fields that need a preset
    QWidget *m_conceptBox;              //!< settings of the Music Mode engine
    QWidget *m_classicBox;              //!< settings of the Classic engine
    QWidget *m_roomPage;
    QLabel *m_roomNote;
    QWidget *m_flashRow;
    QCheckBox *m_showControlsCheck;
    QWidget *m_visualsPage;
    QLabel *m_visualsNote;              //!< classic engine: no visuals
    QList<QCheckBox *> m_familyChecks;  //!< by MusicMode::SceneFamily
    QSlider *m_visualMasterSlider;
    QLabel *m_visualMasterLabel;
    QCheckBox *m_visualSafeCheck;
    QCheckBox *m_visualFollowCheck;
    QCheckBox *m_visualIdleCheck;
    QCheckBox *m_visualStoppedCheck;
    QCheckBox *m_visualPreviewCheck;
    QLineEdit *m_nameEdit;
    QTabWidget *m_tabs;
    QComboBox *m_styleCombo;
    QComboBox *m_colorModeCombo;
    QComboBox *m_movementCombo;
    QComboBox *m_changeBarsCombo;
    QSlider *m_energySlider;
    QSlider *m_intensitySlider;
    QSlider *m_movementRangeSlider;
    QLabel *m_energyLabel;
    QLabel *m_intensityLabel;
    QLabel *m_movementRangeLabel;
    QCheckBox *m_allowColor;
    QCheckBox *m_allowMovement;
    QCheckBox *m_allowStrobe;
    QCheckBox *m_allowGobo;
    QCheckBox *m_allowPrism;
    QCheckBox *m_allowBeam;
    QCheckBox *m_allowSmoke;
    QPushButton *m_primaryButton;
    QPushButton *m_secondaryButton;

    QTreeWidget *m_fixtureTree;
    QTreeWidget *m_groupTree;
    bool m_savePending;
    /** Channels a function was locked for, to give back exactly these. */
    QHash<int, QSet<QPair<quint32, quint32> > > m_lockedByFunction;
    QSpinBox *m_fixtureIntensity;
    QSpinBox *m_fixtureMovement;
    QCheckBox *m_invertPan;
    QCheckBox *m_invertTilt;
    QDoubleSpinBox *m_maxStrobeSpin;
    QDoubleSpinBox *m_maxFogSpin;

    // Music Mode concept engine
    QComboBox *m_engineCombo;
    QComboBox *m_venueCombo;
    QComboBox *m_genreCombo;
    QComboBox *m_paletteCombo;
    QCheckBox *m_harmonicCheck;
    QCheckBox *m_atmosphereCheck;
    QCheckBox *m_fogCheck;
    QCheckBox *m_localAudioCheck;
    QCheckBox *m_varietyCheck;
    QCheckBox *m_fullBlackoutCheck;
    QCheckBox *m_expertFlashCheck;
    QDoubleSpinBox *m_expertFlashSpin;
    QCheckBox *m_riserLimitCheck;
    QSpinBox *m_energyBiasSpin;
    QCheckBox *m_customDjCheck;
    QDoubleSpinBox *m_djXSpin;
    QDoubleSpinBox *m_djYSpin;
    QComboBox *m_audienceCombo;
    QDoubleSpinBox *m_eyeLowSpin;
    QDoubleSpinBox *m_eyeHighSpin;
    QComboBox *m_fixtureRoleCombo;
    QComboBox *m_fixtureClassCombo;
    QCheckBox *m_serverEnabled;
    QLineEdit *m_serverBind;
    QSpinBox *m_serverPort;
    QLineEdit *m_serverToken;
    QLabel *m_serverStatus;

    InputSelectionWidget *m_enableInput;
    InputSelectionWidget *m_presetInput;
};

/** @} */

#endif // VCLIVEMUSICPROPERTIES_H
