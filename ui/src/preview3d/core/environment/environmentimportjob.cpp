/*
  Q Light Controller Plus
  environmentimportjob.cpp
*/

#include "environmentimportjob.h"

namespace preview3d
{

EnvironmentImportJob::EnvironmentImportJob(const QString &path,
                                           const EnvironmentImportOptions &options,
                                           QObject *parent)
    : QThread(parent)
    , m_path(path)
    , m_options(options)
{
    qRegisterMetaType<EnvironmentImportResult>("preview3d::EnvironmentImportResult");
}

EnvironmentImportJob::~EnvironmentImportJob()
{
    cancel();
    wait();
}

void EnvironmentImportJob::cancel()
{
    m_cancel.store(true);
}

void EnvironmentImportJob::run()
{
    m_result = EnvironmentImporter::importFile(
                m_path, m_options, &m_cancel,
                [this](int percent) { emit progressChanged(percent); });
    emit importFinished(m_result);
}

} // namespace preview3d
