/*
  Q Light Controller Plus
  environmentimportjob.h

  Worker-thread environment import with progress and cancellation.
*/

#ifndef ENVIRONMENTIMPORTJOB_H
#define ENVIRONMENTIMPORTJOB_H

#include <QThread>
#include <atomic>

#include "environmentimporter.h"

Q_DECLARE_METATYPE(preview3d::EnvironmentImportResult)

namespace preview3d
{

class EnvironmentImportJob final : public QThread
{
    Q_OBJECT

public:
    EnvironmentImportJob(const QString &path,
                         const EnvironmentImportOptions &options = EnvironmentImportOptions(),
                         QObject *parent = nullptr);
    ~EnvironmentImportJob() override;

    void cancel();
    const EnvironmentImportResult &result() const { return m_result; }

signals:
    void progressChanged(int percent);
    void importFinished(const preview3d::EnvironmentImportResult &result);

protected:
    void run() override;

private:
    QString m_path;
    EnvironmentImportOptions m_options;
    std::atomic_bool m_cancel{false};
    EnvironmentImportResult m_result;
};

} // namespace preview3d

#endif // ENVIRONMENTIMPORTJOB_H
