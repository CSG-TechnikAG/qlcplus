/*
  Q Light Controller Plus
  qlcplus-vr-host

  Isolated OpenXR/Vulkan VR host executable. Runs without Widgets and without
  linking the QLC+ engine/UI; communicates with the main app over local IPC.
*/

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QTextStream>
#include <QLocale>
#include <QTranslator>
#include <QFileInfo>

#include "host/vrhostmain.h"

int main(int argc, char **argv)
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("qlcplus-vr-host"));
    QCoreApplication::setApplicationVersion(QStringLiteral("4.21"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("QLC+ VR host"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption endpointOption(QStringLiteral("endpoint"),
                                      QStringLiteral("Local IPC endpoint name"),
                                      QStringLiteral("name"));
    QCommandLineOption tokenOption(QStringLiteral("token"),
                                   QStringLiteral("Session token from the main app"),
                                   QStringLiteral("token"));
    QCommandLineOption cacheOption(QStringLiteral("cache-dir"),
                                   QStringLiteral("Session asset cache directory"),
                                   QStringLiteral("path"));
    QCommandLineOption mockOption(QStringLiteral("mock"),
                                  QStringLiteral("Run without OpenXR/Vulkan (test/mock mode)"));
    QCommandLineOption mockFailOption(QStringLiteral("mock-fail"),
                                      QStringLiteral("Simulate failure: runtime, vulkan, hang-startup, crash, hang-render, crash-after-ready"),
                                      QStringLiteral("code"));
    QCommandLineOption mockPassthroughOption(QStringLiteral("mock-passthrough"),
                                             QStringLiteral("Simulated passthrough: none, blend, fb"),
                                             QStringLiteral("mode"),
                                             QStringLiteral("none"));
    parser.addOption(endpointOption);
    parser.addOption(tokenOption);
    parser.addOption(cacheOption);
    parser.addOption(mockOption);
    parser.addOption(mockFailOption);
    parser.addOption(mockPassthroughOption);
    parser.process(app);

    const QString endpoint = parser.value(endpointOption);
    const QString token = parser.value(tokenOption);
    if (endpoint.isEmpty() || token.isEmpty())
    {
        QTextStream(stderr) << "qlcplus-vr-host: --endpoint and --token are required\n";
        return 2;
    }

    QTranslator translator;
    QString trDir = qEnvironmentVariable("QLC_VR_TRANSLATIONS_PATH");
    if (trDir.isEmpty())
        trDir = QCoreApplication::applicationDirPath() + QStringLiteral("/translations");
    if (translator.load(QLocale(), QStringLiteral("qlcplus"), QStringLiteral("_"), trDir))
        app.installTranslator(&translator);

    preview3d::vr::HostMain host(endpoint, token, parser.value(cacheOption),
                                 parser.isSet(mockOption),
                                 parser.value(mockFailOption),
                                 parser.value(mockPassthroughOption));
    const int result = host.run();
    if (result != 0)
        return result;
    return app.exec();
}
