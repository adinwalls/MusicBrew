// MusicBrew for Android: an instrument to play, and the updater that brings the next build.
#include "Player.hpp"
#include "Updater.hpp"

#include <QDir>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QStandardPaths>
#include <QUrl>
#if defined(Q_OS_ANDROID)
#include <QCoreApplication>
#include <QJniObject>
#endif

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("MusicBrew"));
    QCoreApplication::setApplicationName(QStringLiteral("MusicBrew"));
    QCoreApplication::setApplicationVersion(QStringLiteral(MB_VERSION));
    for (const char* f : { "RedHatDisplay-Regular.ttf", "RedHatDisplay-Bold.ttf", "ShareTechMono-Regular.ttf" })
        QFontDatabase::addApplicationFont(QStringLiteral(":/MusicBrew/fonts/") + QLatin1String(f));

#if defined(Q_OS_ANDROID)
    const QString library = QStringLiteral("assets:/instruments");
    // The screen stays on while MusicBrew is in front: a held chord should not stop because nobody touched the glass.
    QNativeInterface::QAndroidApplication::runOnAndroidMainThread([] {
        const QJniObject activity = QNativeInterface::QAndroidApplication::context();
        const QJniObject window = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
        if (window.isValid()) window.callMethod<void>("addFlags", "(I)V", 0x80);       // FLAG_KEEP_SCREEN_ON
    });
#else
    const QString library = QStringLiteral(MB_LIBRARY);
#endif
    // Samples are unpacked once per version, one sound at a time, when it is first chosen. Those of older versions go.
    QDir cache(QStandardPaths::writableLocation(QStandardPaths::CacheLocation));
    const QString mine = QStringLiteral("instruments-" MB_VERSION);
    for (const QString& old : cache.entryList({ QStringLiteral("instruments-*") }, QDir::Dirs))
        if (old != mine) QDir(cache.filePath(old)).removeRecursively();

    Player player(library, cache.filePath(mine), true);
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, &player, [&player](Qt::ApplicationState s) {
#if defined(Q_OS_ANDROID)
        if (s == Qt::ApplicationActive) player.awake(true); else if (s == Qt::ApplicationSuspended || s == Qt::ApplicationHidden) player.awake(false);
#else
        Q_UNUSED(s)
#endif
    });
    qmlRegisterSingletonInstance("MusicBrew.Backend", 1, 0, "App", &player);

    Updater updater;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("updates"), &updater);
    engine.rootContext()->setContextProperty(QStringLiteral("appVersion"), QStringLiteral(MB_VERSION));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] {
        qCritical("MusicBrew: the screen could not be loaded");
        QCoreApplication::exit(1);
    }, Qt::QueuedConnection);
    engine.addImportPath(QStringLiteral("qrc:/"));        // where our own module is
    engine.load(QUrl(QStringLiteral("qrc:/MusicBrew/Main.qml")));

    if (updater.enabled()) updater.check(true);
    return app.exec();
}
