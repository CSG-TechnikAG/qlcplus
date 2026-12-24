/*
  Q Light Controller Plus
  preview3denvironmentdialog.h

  Environment import, dimensions/alignment and collision controls for the
  3D Preview. Imports run on a worker thread and are previewed before replacing
  the active environment.
*/

#ifndef PREVIEW3DENVIRONMENTDIALOG_H
#define PREVIEW3DENVIRONMENTDIALOG_H

#include <QDialog>
#include <QSharedPointer>
#include <QString>

#include "environment/environmentasset.h"

class QCheckBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QProgressBar;
class QPushButton;

namespace preview3d
{
class EnvironmentImportJob;
struct EnvironmentImportResult;
}

class Preview3DEnvironmentDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit Preview3DEnvironmentDialog(QWidget *parent = NULL);
    ~Preview3DEnvironmentDialog() override;

    void setCurrentState(const preview3d::EnvironmentDesc &environment,
                         const QSharedPointer<const preview3d::EnvironmentAsset> &asset,
                         const QString &fallbackNotice,
                         const preview3d::RoomBounds &room,
                         const QString &projectDir);
    preview3d::EnvironmentDesc currentDescriptor() const { return m_environment; }

    /** Programmatic entry point used by the Import button and tests. */
    void importFromFile(const QString &path);
    bool isImporting() const { return m_importJob != NULL; }
    bool hasPendingImport() const { return m_hasPending; }
    QString pendingSummary() const;
    void applyPendingImport();
    void discardPendingImport();

signals:
    void environmentEdited(const preview3d::EnvironmentDesc &environment);
    void environmentApplyRequested(const preview3d::EnvironmentDesc &environment,
                                   const QByteArray &assetBytes,
                                   const QString &linkedPath,
                                   const QString &linkedHash);

private slots:
    void slotChooseImport();
    void slotImportProgress(int percent);
    void slotImportFinished(const preview3d::EnvironmentImportResult &result);
    void slotCancelImport();
    void slotFitToRoom();
    void slotResetTransform();
    void slotRemoveEnvironment();
    void slotDimensionChanged(int axis, double value);
    void slotOffsetChanged(int axis, double value);
    void slotYawChanged(double value);
    void slotCollisionChanged(bool on);
    void slotEmbedChanged(bool on);

private:
    void updateControls();
    void updateSummary();
    preview3d::EnvironmentDesc editedDescriptor() const;
    QString linkedRelativePath(const QString &sourcePath) const;
    void cleanupImportJob();

    preview3d::EnvironmentDesc m_environment;
    QSharedPointer<const preview3d::EnvironmentAsset> m_asset;
    QString m_fallbackNotice;
    preview3d::RoomBounds m_room;
    QString m_projectDir;
    bool m_updating = false;

    preview3d::EnvironmentImportJob *m_importJob = NULL;
    QString m_importPath;
    bool m_hasPending = false;
    QString m_pendingPath;
    preview3d::EnvironmentImportResult *m_pendingResult = NULL;
    bool m_pendingEmbedded = true;
    QString m_pendingHash;
    bool m_pendingCancelled = false;

    QLabel *m_currentLabel = NULL;
    QLabel *m_noticeLabel = NULL;
    QLabel *m_pendingLabel = NULL;
    QLabel *m_errorLabel = NULL;
    QGroupBox *m_editGroup = NULL;
    QGroupBox *m_pendingGroup = NULL;
    QDoubleSpinBox *m_widthSpin = NULL;
    QDoubleSpinBox *m_depthSpin = NULL;
    QDoubleSpinBox *m_heightSpin = NULL;
    QDoubleSpinBox *m_offsetXSpin = NULL;
    QDoubleSpinBox *m_offsetYSpin = NULL;
    QDoubleSpinBox *m_offsetZSpin = NULL;
    QDoubleSpinBox *m_yawSpin = NULL;
    QDoubleSpinBox *m_objScaleSpin = NULL;
    QCheckBox *m_aspectCheck = NULL;
    QCheckBox *m_collisionCheck = NULL;
    QCheckBox *m_embedCheck = NULL;
    QPushButton *m_importButton = NULL;
    QPushButton *m_fitButton = NULL;
    QPushButton *m_resetButton = NULL;
    QPushButton *m_removeButton = NULL;
    QPushButton *m_applyButton = NULL;
    QPushButton *m_discardButton = NULL;
    QPushButton *m_cancelButton = NULL;
    QProgressBar *m_progress = NULL;
};

#endif // PREVIEW3DENVIRONMENTDIALOG_H
