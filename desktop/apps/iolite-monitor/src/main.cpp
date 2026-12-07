// iolite-monitor: performance overview and task manager for iolite.
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QtQml>

#include "historygraph.h"
#include "procmodel.h"
#include "sysmon.h"

int main(int argc, char *argv[])
{
    // Iolite.Theme reads ~/.config/iolite/colors.json with XMLHttpRequest
    qputenv("QML_XHR_ALLOW_FILE_READ", "1");
    QGuiApplication app(argc, argv);
    app.setApplicationName("iolite-monitor");
    app.setApplicationDisplayName("System Monitor");
    app.setDesktopFileName("iolite-monitor");      // Wayland app_id

    SystemMonitor sys;
    ProcessModel procs;
    ProcessFilter list;
    list.setSourceModel(&procs);

    qmlRegisterType<HistoryGraph>("Iolite.Monitor", 1, 0, "HistoryGraph");
    QQmlApplicationEngine engine;
    // shared iolite QML modules; IOLITE_QML_PATH first, for development
    const QByteArray dev = qgetenv("IOLITE_QML_PATH");
    engine.addImportPath("/usr/local/share/iolite/qml");
    if (!dev.isEmpty())
        engine.addImportPath(QString::fromLocal8Bit(dev));
    engine.rootContext()->setContextProperty("System", &sys);
    engine.rootContext()->setContextProperty("Processes", &procs);
    engine.rootContext()->setContextProperty("ProcessList", &list);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    // IOLITE_MONITOR_QML=<dir with Main.qml>: run the QML from disk (development)
    const QByteArray qmlDir = qgetenv("IOLITE_MONITOR_QML");
    engine.load(qmlDir.isEmpty() ? QUrl("qrc:/iolite-monitor/qml/Main.qml")
                                 : QUrl::fromLocalFile(QString::fromLocal8Bit(qmlDir) + "/Main.qml"));
    return app.exec();
}
