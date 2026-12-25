/*
  Q Light Controller Plus
  preview3denvironmentdialog.cpp
*/

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

#include "preview3denvironmentdialog.h"
#include "environment/environmentimportjob.h"
#include "environment/environmentimporter.h"
#include "environment/environmentasset.h"

using namespace preview3d;

Preview3DEnvironmentDialog::Preview3DEnvironmentDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("3D Environment"));
    setModal(false);
    setMinimumWidth(560);

    QVBoxLayout *layout = new QVBoxLayout(this);

    QGroupBox *currentGroup = new QGroupBox(tr("Environment"), this);
    QVBoxLayout *currentLayout = new QVBoxLayout(currentGroup);
    m_currentLabel = new QLabel(currentGroup);
    m_currentLabel->setWordWrap(true);
    currentLayout->addWidget(m_currentLabel);
    m_noticeLabel = new QLabel(currentGroup);
    m_noticeLabel->setWordWrap(true);
    m_noticeLabel->setStyleSheet(QStringLiteral("color: #c47a20;"));
    currentLayout->addWidget(m_noticeLabel);

    QHBoxLayout *actions = new QHBoxLayout();
    m_importButton = new QPushButton(tr("Import model..."), currentGroup);
    connect(m_importButton, &QPushButton::clicked, this, &Preview3DEnvironmentDialog::slotChooseImport);
    actions->addWidget(m_importButton);
    m_fitButton = new QPushButton(tr("Fit to room"), currentGroup);
    connect(m_fitButton, &QPushButton::clicked, this, &Preview3DEnvironmentDialog::slotFitToRoom);
    actions->addWidget(m_fitButton);
    m_resetButton = new QPushButton(tr("Reset transform"), currentGroup);
    connect(m_resetButton, &QPushButton::clicked, this, &Preview3DEnvironmentDialog::slotResetTransform);
    actions->addWidget(m_resetButton);
    m_removeButton = new QPushButton(tr("Remove"), currentGroup);
    connect(m_removeButton, &QPushButton::clicked, this, &Preview3DEnvironmentDialog::slotRemoveEnvironment);
    actions->addWidget(m_removeButton);
    actions->addStretch(1);
    currentLayout->addLayout(actions);
    layout->addWidget(currentGroup);

    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 100);
    m_progress->setVisible(false);
    m_cancelButton = new QPushButton(tr("Cancel import"), this);
    m_cancelButton->setVisible(false);
    connect(m_cancelButton, &QPushButton::clicked, this, &Preview3DEnvironmentDialog::slotCancelImport);
    QHBoxLayout *progressLayout = new QHBoxLayout();
    progressLayout->addWidget(m_progress, 1);
    progressLayout->addWidget(m_cancelButton);
    layout->addLayout(progressLayout);

    m_errorLabel = new QLabel(this);
    m_errorLabel->setWordWrap(true);
    m_errorLabel->setStyleSheet(QStringLiteral("color: #d05050;"));
    m_errorLabel->setVisible(false);
    layout->addWidget(m_errorLabel);

    m_pendingGroup = new QGroupBox(tr("Import preview"), this);
    QVBoxLayout *pendingLayout = new QVBoxLayout(m_pendingGroup);
    m_pendingLabel = new QLabel(m_pendingGroup);
    m_pendingLabel->setWordWrap(true);
    m_pendingLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    pendingLayout->addWidget(m_pendingLabel);
    m_embedCheck = new QCheckBox(tr("Embed in project (recommended)"), m_pendingGroup);
    m_embedCheck->setObjectName("preview3dEnvEmbed");
    m_embedCheck->setChecked(true);
    connect(m_embedCheck, &QCheckBox::toggled,
            this, &Preview3DEnvironmentDialog::slotEmbedChanged);
    pendingLayout->addWidget(m_embedCheck);
    QHBoxLayout *pendingButtons = new QHBoxLayout();
    m_applyButton = new QPushButton(tr("Replace environment"), m_pendingGroup);
    connect(m_applyButton, &QPushButton::clicked, this, &Preview3DEnvironmentDialog::applyPendingImport);
    pendingButtons->addWidget(m_applyButton);
    m_discardButton = new QPushButton(tr("Discard"), m_pendingGroup);
    connect(m_discardButton, &QPushButton::clicked, this, &Preview3DEnvironmentDialog::discardPendingImport);
    pendingButtons->addWidget(m_discardButton);
    pendingButtons->addStretch(1);
    pendingLayout->addLayout(pendingButtons);
    m_pendingGroup->setVisible(false);
    layout->addWidget(m_pendingGroup);

    m_editGroup = new QGroupBox(tr("Dimensions and alignment"), this);
    QFormLayout *form = new QFormLayout(m_editGroup);
    QHBoxLayout *dimLayout = new QHBoxLayout();
    auto makeSpin = [this](double minV, double maxV, double step, const QString &suffix) {
        QDoubleSpinBox *spin = new QDoubleSpinBox(this);
        spin->setRange(minV, maxV);
        spin->setDecimals(2);
        spin->setSingleStep(step);
        spin->setSuffix(suffix);
        return spin;
    };
    m_widthSpin = makeSpin(0.01, 500.0, 0.1, tr(" m"));
    m_depthSpin = makeSpin(0.01, 500.0, 0.1, tr(" m"));
    m_heightSpin = makeSpin(0.01, 500.0, 0.1, tr(" m"));
    m_widthSpin->setObjectName("preview3dEnvWidth");
    m_depthSpin->setObjectName("preview3dEnvDepth");
    m_heightSpin->setObjectName("preview3dEnvHeight");
    dimLayout->addWidget(new QLabel(tr("W"), this));
    dimLayout->addWidget(m_widthSpin);
    dimLayout->addWidget(new QLabel(tr("D"), this));
    dimLayout->addWidget(m_depthSpin);
    dimLayout->addWidget(new QLabel(tr("H"), this));
    dimLayout->addWidget(m_heightSpin);
    form->addRow(tr("Size"), dimLayout);
    connect(m_widthSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double v) { slotDimensionChanged(0, v); });
    connect(m_depthSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double v) { slotDimensionChanged(1, v); });
    connect(m_heightSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double v) { slotDimensionChanged(2, v); });

    m_aspectCheck = new QCheckBox(tr("Lock aspect ratio"), m_editGroup);
    m_aspectCheck->setObjectName("preview3dEnvAspect");
    m_aspectCheck->setChecked(true);
    form->addRow(QString(), m_aspectCheck);

    QHBoxLayout *offsetLayout = new QHBoxLayout();
    m_offsetXSpin = makeSpin(-250.0, 250.0, 0.1, tr(" m"));
    m_offsetYSpin = makeSpin(-250.0, 250.0, 0.1, tr(" m"));
    m_offsetZSpin = makeSpin(-50.0, 100.0, 0.1, tr(" m"));
    offsetLayout->addWidget(new QLabel(tr("X"), this));
    offsetLayout->addWidget(m_offsetXSpin);
    offsetLayout->addWidget(new QLabel(tr("Y"), this));
    offsetLayout->addWidget(m_offsetYSpin);
    offsetLayout->addWidget(new QLabel(tr("Z"), this));
    offsetLayout->addWidget(m_offsetZSpin);
    form->addRow(tr("Offset"), offsetLayout);
    connect(m_offsetXSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double v) { slotOffsetChanged(0, v); });
    connect(m_offsetYSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double v) { slotOffsetChanged(1, v); });
    connect(m_offsetZSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double v) { slotOffsetChanged(2, v); });

    m_yawSpin = makeSpin(-360.0, 360.0, 1.0, QStringLiteral(" \u00b0"));
    form->addRow(tr("Yaw"), m_yawSpin);
    connect(m_yawSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &Preview3DEnvironmentDialog::slotYawChanged);

    m_collisionCheck = new QCheckBox(tr("Environment blocks light beams"), m_editGroup);
    m_collisionCheck->setObjectName("preview3dEnvCollision");
    m_collisionCheck->setChecked(true);
    form->addRow(QString(), m_collisionCheck);
    connect(m_collisionCheck, &QCheckBox::toggled,
            this, &Preview3DEnvironmentDialog::slotCollisionChanged);

    m_objScaleSpin = makeSpin(0.001, 1000.0, 0.1, QString());
    m_objScaleSpin->setValue(1.0);
    m_objScaleSpin->setToolTip(tr("Source unit scale for OBJ files (glTF is always metres)"));
    form->addRow(tr("OBJ unit scale"), m_objScaleSpin);
    layout->addWidget(m_editGroup);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::hide);
    layout->addWidget(buttons);

    updateControls();
    updateSummary();
}

Preview3DEnvironmentDialog::~Preview3DEnvironmentDialog()
{
    if (m_importJob != NULL)
    {
        m_importJob->cancel();
        m_importJob->wait();
        delete m_importJob;
        m_importJob = NULL;
    }
    delete m_pendingResult;
    m_pendingResult = NULL;
}

void Preview3DEnvironmentDialog::setCurrentState(
        const EnvironmentDesc &environment,
        const QSharedPointer<const EnvironmentAsset> &asset,
        const QString &fallbackNotice,
        const RoomBounds &room,
        const QString &projectDir)
{
    m_environment = environment;
    m_asset = asset;
    m_fallbackNotice = fallbackNotice;
    m_room = room;
    m_projectDir = projectDir;

    if (m_hasPending && !m_pendingHash.isEmpty() &&
        m_environment.mode == EnvironmentMode::Imported &&
        m_environment.sourceHash == m_pendingHash &&
        m_environment.name == QFileInfo(m_pendingPath).fileName())
    {
        m_hasPending = false;
        delete m_pendingResult;
        m_pendingResult = NULL;
        m_pendingGroup->setVisible(false);
    }
    updateControls();
    updateSummary();
}

void Preview3DEnvironmentDialog::updateControls()
{
    m_updating = true;
    const bool imported = (m_environment.mode == EnvironmentMode::Imported);
    if (m_editGroup != NULL)
        m_editGroup->setEnabled(imported);
    if (m_fitButton != NULL)
        m_fitButton->setEnabled(imported);
    if (m_resetButton != NULL)
        m_resetButton->setEnabled(imported);
    if (m_removeButton != NULL)
        m_removeButton->setEnabled(imported);
    if (m_widthSpin != NULL)
        m_widthSpin->setValue(qBound(0.01, double(m_environment.dimensions.x()), 500.0));
    if (m_depthSpin != NULL)
        m_depthSpin->setValue(qBound(0.01, double(m_environment.dimensions.y()), 500.0));
    if (m_heightSpin != NULL)
        m_heightSpin->setValue(qBound(0.01, double(m_environment.dimensions.z()), 500.0));
    if (m_offsetXSpin != NULL)
        m_offsetXSpin->setValue(qBound(-250.0, double(m_environment.offset.x()), 250.0));
    if (m_offsetYSpin != NULL)
        m_offsetYSpin->setValue(qBound(-250.0, double(m_environment.offset.y()), 250.0));
    if (m_offsetZSpin != NULL)
        m_offsetZSpin->setValue(qBound(-50.0, double(m_environment.offset.z()), 100.0));
    if (m_yawSpin != NULL)
        m_yawSpin->setValue(qBound(-360.0, m_environment.yaw, 360.0));
    if (m_collisionCheck != NULL)
        m_collisionCheck->setChecked(m_environment.collision);
    m_updating = false;
}

void Preview3DEnvironmentDialog::updateSummary()
{
    if (m_currentLabel == NULL)
        return;
    if (m_environment.mode != EnvironmentMode::Imported)
    {
        m_currentLabel->setText(tr("Room cuboid from Stage Geometry (%1 x %2 x %3 m).")
                                .arg(m_room.width(), 0, 'f', 2)
                                .arg(m_room.depth(), 0, 'f', 2)
                                .arg(m_room.height(), 0, 'f', 2));
    }
    else
    {
        QString text = tr("%1  -  %2 x %3 x %4 m")
                .arg(m_environment.name.isEmpty() ? tr("Imported model") : m_environment.name)
                .arg(double(m_environment.dimensions.x()), 0, 'f', 2)
                .arg(double(m_environment.dimensions.y()), 0, 'f', 2)
                .arg(double(m_environment.dimensions.z()), 0, 'f', 2);
        if (m_asset != NULL && m_asset->isValid())
        {
            text += tr("\n%1 triangles, %2 materials, %3 textures, %4 KB")
                    .arg(m_asset->triangleCount())
                    .arg(m_asset->materialCount())
                    .arg(m_asset->textureCount())
                    .arg(m_asset->bytes.size() / 1024);
            if (!m_asset->warnings().isEmpty())
                text += tr("\nWarnings: %1").arg(m_asset->warnings().join(QStringLiteral("; ")));
            const QVector3D src = m_asset->model.sourceBoundsMax - m_asset->model.sourceBoundsMin;
            text += tr("\nSource bounds: %1 x %2 x %3 m")
                    .arg(double(src.x()), 0, 'f', 2)
                    .arg(double(src.y()), 0, 'f', 2)
                    .arg(double(src.z()), 0, 'f', 2);
        }
        text += m_environment.embedded ? tr("\nSource: embedded in project")
                                       : tr("\nSource: linked file %1").arg(m_environment.linkedPath);
        m_currentLabel->setText(text);
    }
    if (m_noticeLabel != NULL)
    {
        m_noticeLabel->setText(m_fallbackNotice);
        m_noticeLabel->setVisible(!m_fallbackNotice.isEmpty());
    }
}

void Preview3DEnvironmentDialog::slotChooseImport()
{
    const QString path = QFileDialog::getOpenFileName(
                this, tr("Import 3D Environment Model"), QString(),
                tr("3D models (*.glb *.gltf *.obj);;All files (*)"));
    if (!path.isEmpty())
        importFromFile(path);
}

void Preview3DEnvironmentDialog::importFromFile(const QString &path)
{
    if (m_importJob != NULL)
        return;
    if (path.isEmpty() || !QFileInfo::exists(path))
    {
        m_errorLabel->setText(tr("Model file not found: %1").arg(path));
        m_errorLabel->setVisible(true);
        return;
    }
    m_errorLabel->setVisible(false);
    m_importPath = path;

    EnvironmentImportOptions options;
    options.objUnitScale = (m_objScaleSpin != NULL) ? m_objScaleSpin->value() : 1.0;
    if (m_room.width() > 0.01 && m_room.depth() > 0.01 && m_room.height() > 0.01)
    {
        options.targetDimensions = QVector3D(float(m_room.width()),
                                             float(m_room.depth()),
                                             float(m_room.height()));
        options.uniformScale = (m_aspectCheck == NULL) || m_aspectCheck->isChecked();
    }

    m_importJob = new EnvironmentImportJob(path, options, this);
    m_pendingCancelled = false;
    connect(m_importJob, &EnvironmentImportJob::progressChanged,
            this, &Preview3DEnvironmentDialog::slotImportProgress);
    connect(m_importJob, &EnvironmentImportJob::importFinished,
            this, &Preview3DEnvironmentDialog::slotImportFinished);
    m_progress->setValue(0);
    m_progress->setVisible(true);
    m_cancelButton->setEnabled(true);
    m_cancelButton->setVisible(true);
    m_importButton->setEnabled(false);
    m_importJob->start();
}

void Preview3DEnvironmentDialog::slotImportProgress(int percent)
{
    m_progress->setValue(qBound(0, percent, 100));
}

void Preview3DEnvironmentDialog::slotImportFinished(const EnvironmentImportResult &result)
{
    EnvironmentImportJob *job = qobject_cast<EnvironmentImportJob *>(sender());
    if (job == NULL)
        job = m_importJob;
    if (job != NULL)
    {
        job->wait();
        if (job == m_importJob)
            m_importJob = NULL;
        job->deleteLater();
    }
    m_progress->setVisible(false);
    m_cancelButton->setVisible(false);
    m_importButton->setEnabled(true);

    if (m_pendingCancelled || result.error.code == EnvironmentImportError::Code::Cancelled)
    {
        m_errorLabel->setText(tr("Environment import cancelled."));
        m_errorLabel->setVisible(true);
        return;
    }
    if (!result.ok)
    {
        m_errorLabel->setText(tr("Environment import failed: %1").arg(result.error.message));
        m_errorLabel->setVisible(true);
        return;
    }
    m_errorLabel->setVisible(false);
    delete m_pendingResult;
    m_pendingResult = new EnvironmentImportResult(result);
    m_pendingPath = m_importPath;
    m_pendingHash = result.hash;
    m_pendingEmbedded = true;
    m_hasPending = true;
    m_embedCheck->setChecked(true);
    m_pendingLabel->setText(pendingSummary());
    m_pendingGroup->setVisible(true);
}

void Preview3DEnvironmentDialog::cleanupImportJob()
{
    if (m_importJob != NULL)
    {
        m_importJob->cancel();
        m_importJob->wait();
        m_importJob->deleteLater();
        m_importJob = NULL;
    }
}

void Preview3DEnvironmentDialog::slotCancelImport()
{
    m_pendingCancelled = true;
    m_cancelButton->setEnabled(false);
    if (m_importJob != NULL)
        m_importJob->cancel();
}

QString Preview3DEnvironmentDialog::pendingSummary() const
{
    if (!m_hasPending || m_pendingResult == NULL)
        return QString();
    const EnvironmentImportResult &r = *m_pendingResult;
    const QVector3D src = r.model.sourceBoundsMax - r.model.sourceBoundsMin;
    const QVector3D dst = r.model.normalizedBoundsMax - r.model.normalizedBoundsMin;
    QString text = tr("%1\nSource bounds: %2 x %3 x %4 m\nResulting bounds: %5 x %6 x %7 m")
            .arg(m_pendingPath)
            .arg(double(src.x()), 0, 'f', 2).arg(double(src.y()), 0, 'f', 2)
            .arg(double(src.z()), 0, 'f', 2)
            .arg(double(dst.x()), 0, 'f', 2).arg(double(dst.y()), 0, 'f', 2)
            .arg(double(dst.z()), 0, 'f', 2);
    text += tr("\n%1 triangles, %2 materials, %3 textures, asset %4 KB")
            .arg(r.model.triangleCount())
            .arg(r.model.materials.size())
            .arg([&r]() {
                int count = 0;
                for (const ImportedMaterial &m : r.model.materials)
                    if (!m.textureData.isEmpty()) ++count;
                return count;
            }())
            .arg(r.asset.size() / 1024);
    if (!r.warnings.isEmpty())
        text += tr("\nWarnings: %1").arg(r.warnings.join(QStringLiteral("; ")));
    if (!m_pendingEmbedded)
        text += tr("\nLinked file: %1 (project references the source file)").arg(m_pendingPath);
    return text;
}

void Preview3DEnvironmentDialog::slotEmbedChanged(bool on)
{
    if (m_updating || !m_hasPending)
        return;
    m_pendingEmbedded = on;
    m_pendingLabel->setText(pendingSummary());
}

QString Preview3DEnvironmentDialog::linkedRelativePath(const QString &sourcePath) const
{
    const QFileInfo info(sourcePath);
    if (info.isAbsolute() && !m_projectDir.isEmpty())
    {
        QDir dir(m_projectDir);
        const QString rel = dir.relativeFilePath(info.absoluteFilePath());
        if (!rel.startsWith(QStringLiteral("..")))
            return rel;
    }
    return info.absoluteFilePath();
}

void Preview3DEnvironmentDialog::applyPendingImport()
{
    if (!m_hasPending || m_pendingResult == NULL)
        return;
    const EnvironmentImportResult &r = *m_pendingResult;
    const QVector3D extent = r.model.normalizedBoundsMax - r.model.normalizedBoundsMin;
    EnvironmentDesc desc;
    desc.mode = EnvironmentMode::Imported;
    desc.name = r.sourceName;
    desc.sourceHash = r.hash;
    desc.embedded = m_pendingEmbedded;
    desc.collision = true;
    desc.dimensions = QVector3D(qMax(0.01f, extent.x()),
                                qMax(0.01f, extent.y()),
                                qMax(0.01f, extent.z()));
    desc.offset = QVector3D();
    desc.yaw = 0.0;
    if (m_pendingEmbedded)
    {
        emit environmentApplyRequested(desc, r.asset, QString(), QString());
    }
    else
    {
        const QString path = linkedRelativePath(m_pendingPath);
        const QString linkedHash = EnvironmentAsset::fileHash(m_pendingPath);
        if (linkedHash.isEmpty())
        {
            m_errorLabel->setText(tr("Cannot read the linked source file: %1").arg(m_pendingPath));
            m_errorLabel->setVisible(true);
            return;
        }
        desc.linkedPath = path;
        desc.linkedHash = linkedHash;
        emit environmentApplyRequested(desc, r.asset, path, linkedHash);
    }
}

void Preview3DEnvironmentDialog::discardPendingImport()
{
    m_pendingCancelled = true;
    cleanupImportJob();
    m_hasPending = false;
    delete m_pendingResult;
    m_pendingResult = NULL;
    m_pendingGroup->setVisible(false);
    m_progress->setVisible(false);
    m_cancelButton->setVisible(false);
    m_importButton->setEnabled(true);
}

EnvironmentDesc Preview3DEnvironmentDialog::editedDescriptor() const
{
    return m_environment;
}

void Preview3DEnvironmentDialog::slotDimensionChanged(int axis, double value)
{
    if (m_updating || m_environment.mode != EnvironmentMode::Imported)
        return;
    const QVector3D old = m_environment.dimensions;
    QVector3D dims = old;
    dims[axis] = float(value);
    if (m_aspectCheck != NULL && m_aspectCheck->isChecked() && axis < 3)
    {
        const float oldValue = old[axis];
        const float newValue = float(value);
        if (oldValue > 1e-4f && newValue > 1e-4f)
        {
            const float ratio = newValue / oldValue;
            for (int i = 0; i < 3; ++i)
                if (i != axis && old[i] > 1e-4f)
                    dims[i] = qMax(0.01f, old[i] * ratio);
            m_updating = true;
            if (axis != 0 && m_widthSpin != NULL) m_widthSpin->setValue(dims.x());
            if (axis != 1 && m_depthSpin != NULL) m_depthSpin->setValue(dims.y());
            if (axis != 2 && m_heightSpin != NULL) m_heightSpin->setValue(dims.z());
            m_updating = false;
        }
    }
    m_environment.dimensions = dims;
    emit environmentEdited(m_environment);
}

void Preview3DEnvironmentDialog::slotOffsetChanged(int axis, double value)
{
    if (m_updating || m_environment.mode != EnvironmentMode::Imported)
        return;
    m_environment.offset[axis] = float(value);
    emit environmentEdited(m_environment);
}

void Preview3DEnvironmentDialog::slotYawChanged(double value)
{
    if (m_updating || m_environment.mode != EnvironmentMode::Imported)
        return;
    m_environment.yaw = value;
    emit environmentEdited(m_environment);
}

void Preview3DEnvironmentDialog::slotCollisionChanged(bool on)
{
    if (m_updating || m_environment.mode != EnvironmentMode::Imported)
        return;
    m_environment.collision = on;
    emit environmentEdited(m_environment);
}

void Preview3DEnvironmentDialog::slotFitToRoom()
{
    if (m_environment.mode != EnvironmentMode::Imported)
        return;
    EnvironmentDesc d = m_environment;
    const double rw = m_room.width(), rd = m_room.depth(), rh = m_room.height();
    if (rw <= 0.01 || rd <= 0.01 || rh <= 0.01)
        return;
    if (m_aspectCheck != NULL && m_aspectCheck->isChecked() &&
        d.dimensions.x() > 0.01f && d.dimensions.y() > 0.01f && d.dimensions.z() > 0.01f)
    {
        const double ratio = qMin(rw / d.dimensions.x(),
                                  qMin(rd / d.dimensions.y(), rh / d.dimensions.z()));
        d.dimensions *= float(ratio);
    }
    else
    {
        d.dimensions = QVector3D(float(rw), float(rd), float(rh));
    }
    d.offset = QVector3D();
    m_environment = d;
    updateControls();
    emit environmentEdited(m_environment);
}

void Preview3DEnvironmentDialog::slotResetTransform()
{
    if (m_environment.mode != EnvironmentMode::Imported)
        return;
    EnvironmentDesc d = m_environment;
    if (m_asset != NULL && m_asset->isValid())
    {
        const QVector3D extent = m_asset->model.normalizedBoundsMax -
                                 m_asset->model.normalizedBoundsMin;
        if (extent.x() > 1e-4f && extent.y() > 1e-4f && extent.z() > 1e-4f)
            d.dimensions = extent;
    }
    d.offset = QVector3D();
    d.yaw = 0.0;
    m_environment = d;
    updateControls();
    emit environmentEdited(m_environment);
}

void Preview3DEnvironmentDialog::slotRemoveEnvironment()
{
    EnvironmentDesc d;
    d.mode = EnvironmentMode::Cuboid;
    m_environment = d;
    updateControls();
    emit environmentEdited(d);
}

