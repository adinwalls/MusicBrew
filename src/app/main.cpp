// MusicBrew - application entry point.
//   musicbrew [audio files...] [--demo] [--demo-stems] [--no-audio] [--theme dark|light] [--touch] [--play] [--screenshot file.png] [--quit-after ms]
#include "AppController.hpp"
#include "Updater.hpp"
#include <QProcess>
#include <QCommandLineParser>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>

int main(int argc, char** argv)
{
#if QT_VERSION < QT_VERSION_CHECK(6, 5, 0)
    // Qt 6.4 (Pop!_OS 24.04) opens an empty, flickering window on COSMIC's Wayland display. Through X11 it draws
    // properly, so that is tried first with this Qt; Wayland stays as the fallback. QT_QPA_PLATFORM still overrides.
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "xcb;wayland");
#endif
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName("MusicBrew");
    QCoreApplication::setApplicationName("MusicBrew");
    QGuiApplication::setDesktopFileName("musicbrew");

    QCommandLineParser cli;
    cli.addHelpOption();
    cli.addOptions({ { "no-audio", "Start without opening the audio output." },
                     { "theme", "Start in this theme: dark or light.", "name" },
                     { "touch", "Start in the touch profile." },
                     { "demo", "Load the demo: a Drummer track playing Big Rusty Drums." },
                     { "demo-stems", "Load four recorded drum stems as audio tracks." },
                     { "demo-keys", "Load four bars of piano, bass and pad." },
                     { "play", "Start playing straight away." },
                     { "record", "Start a take after this many milliseconds, and stop it one second before quitting (for tests).", "ms" },
                     { "save-to", "Save the song to this folder just before quitting (for tests).", "folder" },
                     { "export-stems", "Export every track to this folder just before quitting (for tests).", "folder" },
                     { "export", "Export the mix to this WAV file just before quitting (for tests).", "file" },
                     { "export-usual", "Export the mix and every track the way the Export buttons do (Music, and a copy in Dropbox) just before quitting (for tests)." },
                     { "screenshot", "Save the window to this PNG file (after --quit-after, or 600 ms) and quit.", "file" },
                     { "show", "Open a window for a screenshot: songs, settings, about, chord, chords or ready.", "what" },
                     { "quit-after", "Quit after this many milliseconds (for tests).", "ms" } });
    cli.addPositionalArgument("files", "A song (a .musicbrew folder) to open, or audio files to add as tracks.", "[files...]");
    cli.process(app);

    for (const char* f : { "RedHatDisplay-Regular.ttf", "RedHatDisplay-Bold.ttf", "ShareTechMono-Regular.ttf" })
        QFontDatabase::addApplicationFont(QStringLiteral(":/MusicBrew/fonts/") + QLatin1String(f));

    AppController controller(!cli.isSet("no-audio"));
    if (cli.isSet("theme")) controller.setDark(cli.value("theme") != "light");
    if (cli.isSet("touch")) controller.setTouch(true);
    qmlRegisterSingletonInstance("MusicBrew.Backend", 1, 0, "App", &controller);

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/MusicBrew/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;

    // Work that autosave kept from a session that did not close properly comes back, unless something else was asked for.
    if (cli.positionalArguments().isEmpty() && !cli.isSet("demo") && !cli.isSet("demo-stems") && !cli.isSet("demo-keys")) controller.recover();
    if (cli.isSet("demo")) controller.loadDemo();
    if (cli.isSet("demo-stems")) controller.loadStemsDemo();
    if (cli.isSet("demo-keys")) controller.loadKeysDemo();
    QList<QUrl> files;
    for (const QString& f : cli.positionalArguments())
    {
        if (QFileInfo(f).isDir()) controller.openSong(QFileInfo(f).absoluteFilePath());
        else files.append(QUrl::fromLocalFile(QFileInfo(f).absoluteFilePath()));
    }
    if (!files.isEmpty()) controller.addAudioFiles(files);
    if (cli.isSet("play")) { controller.finishLoading(); controller.setPlaying(true); }
    if (cli.isSet("record"))
    {
        QTimer::singleShot(cli.value("record").toInt(), &app, [&controller] { controller.record(); });
        QTimer::singleShot(std::max(0, cli.value("quit-after").toInt() - 1000), &app, [&controller] { controller.setPlaying(false); });
    }
    if (cli.isSet("show")) QTimer::singleShot(500, engine.rootObjects().first(), [&] { QMetaObject::invokeMethod(engine.rootObjects().first(), "show", Q_ARG(QVariant, cli.value("show"))); });
    const QString saveTo = cli.value("save-to"), exportTo = cli.value("export"), stemsTo = cli.value("export-stems");
    const bool exportUsual = cli.isSet("export-usual");
    if (cli.isSet("screenshot") || cli.isSet("quit-after"))
    {
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        const QString file = cli.value("screenshot");
        const int ms = cli.isSet("quit-after") ? cli.value("quit-after").toInt() : 600;
        QTimer::singleShot(ms, &app, [window, file, saveTo, exportTo, stemsTo, exportUsual, &app, &controller] {
            controller.finishLoading();
            bool ok = file.isEmpty() || (window != nullptr && window->grabWindow().save(file));
            if (!saveTo.isEmpty()) ok = controller.saveTo(saveTo) && ok;
            if (!stemsTo.isEmpty()) { ok = controller.exportStemsNow(stemsTo) && ok; qInfo().noquote() << controller.message(); }
            if (!exportTo.isEmpty()) { ok = controller.exportNow(exportTo) && ok; qInfo().noquote() << controller.message(); }
            if (exportUsual)
                for (bool stems : { false, true }) { ok = controller.exportToUsualPlaces(stems) && ok; qInfo().noquote() << controller.message(); }
            qInfo().noquote() << controller.audioStatus();
            app.exit(ok ? 0 : 2);
        });
    }
    // A newer version is looked for once, quietly: nothing is said unless there is one.
    if (controller.updater->possible() && controller.updater->enabled() && (!cli.isSet("quit-after") || qEnvironmentVariableIsSet("MB_UPDATE_URL"))) controller.updater->check(true);
    const int result = app.exec();
    if (controller.updater->restartAsked) QProcess::startDetached(QCoreApplication::applicationFilePath(), {});   // the new version, after an update
    return result;
}
