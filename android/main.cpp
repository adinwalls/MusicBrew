// MusicBrew for Android, Milestone 0: one screen that shows the version and offers newer ones.
#include "Updater.hpp"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QUrl>

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("MusicBrew"));
    QCoreApplication::setApplicationName(QStringLiteral("MusicBrew"));
    QCoreApplication::setApplicationVersion(QStringLiteral(MB_VERSION));

    Updater updater;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("updates"), &updater);
    engine.rootContext()->setContextProperty(QStringLiteral("appVersion"), QStringLiteral(MB_VERSION));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] {
        qCritical("MusicBrew: the screen could not be loaded");
        QCoreApplication::exit(1);
    }, Qt::QueuedConnection);
    engine.load(QUrl(QStringLiteral("qrc:/MusicBrewAndroid/Main.qml")));

    if (updater.enabled()) updater.check(true);
    return app.exec();
}
