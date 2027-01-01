// MusicBrew for Android: the studio of the Pop!_OS app (src/), and an instrument to play with ten fingers.
//   On a computer, for testing: musicbrew [song folder or .zip] [--size 1280x800] [--no-audio] [--demo] [--play-screen] [--play]
//                               [--mixer] [--screenshot file.png] [--quit-after ms]
#include "../src/app/Fonts.hpp"
#include "../src/app/AppController.hpp"
#include "Player.hpp"
#include "Shelf.hpp"
#include "Updater.hpp"

#include <QCommandLineParser>
#include <QDir>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QGlyphRun>
#include <QTextLayout>
#include <QStandardPaths>
#include <QUrl>
#if defined(Q_OS_ANDROID)
#include <QCoreApplication>
#include <QJniObject>
#endif

// The studio is laid out for a window of at least 1280 by 760. Smaller tablets get everything a little smaller instead of cut off.
static double fitTo(double width, double height) { return std::min({ 1.0, std::max(width, height) / 1280.0, std::min(width, height) / 760.0 }); }

int main(int argc, char* argv[])
{
#if defined(Q_OS_ANDROID)
    {
        const QJniObject system = QJniObject::callStaticObjectMethod("android/content/res/Resources", "getSystem", "()Landroid/content/res/Resources;");
        const QJniObject metrics = system.callObjectMethod("getDisplayMetrics", "()Landroid/util/DisplayMetrics;");
        const double dense = metrics.getField<jfloat>("density"), w = metrics.getField<jint>("widthPixels") / dense, h = metrics.getField<jint>("heightPixels") / dense;
        if (dense > 0.0 && w > 0.0) qputenv("QT_SCALE_FACTOR", QByteArray::number(std::max(0.5, fitTo(w, h)), 'f', 3));
        qInfo("MusicBrew: screen %.0f x %.0f, scaled by %s", w, h, qgetenv("QT_SCALE_FACTOR").constData());
    }
#endif
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("MusicBrew"));
    QCoreApplication::setApplicationName(QStringLiteral("MusicBrew"));
    QCoreApplication::setApplicationVersion(QStringLiteral(MB_VERSION));
    QCommandLineParser cli;
    cli.addPositionalArgument("song", "A song to open.");
    cli.addOptions({ { "size", "", "size", "1280x800" }, { "no-audio", "" }, { "demo", "" }, { "play-screen", "" }, { "play", "" }, { "mixer", "" }, { "take", "start recording" }, { "show", "songs, settings or about", "what" }, { "screenshot", "", "file" }, { "tracks-to", "Export every track to this folder before quitting.", "folder" }, { "mix-to", "Export the mix to this file before quitting.", "file" }, { "quit-after", "", "ms" } });
    cli.parse(app.arguments());
    loadFonts();

#if defined(Q_OS_ANDROID)
    const QString library = QStringLiteral("assets:");
    // The screen stays on while MusicBrew is in front: a song or a held chord should not stop because nobody touched the glass.
    QNativeInterface::QAndroidApplication::runOnAndroidMainThread([] {
        const QJniObject activity = QNativeInterface::QAndroidApplication::context();
        const QJniObject window = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
        if (window.isValid()) window.callMethod<void>("addFlags", "(I)V", 0x80);       // FLAG_KEEP_SCREEN_ON
    });
#else
    const QString library = QStringLiteral(MB_LIBRARY);
#endif
    // Sounds are unpacked once per version, when they are first wanted. Those of older versions go.
    QDir cache(QStandardPaths::writableLocation(QStandardPaths::CacheLocation));
    const QString mine = QStringLiteral("sounds-" MB_VERSION);
    for (const QString& old : cache.entryList({ QStringLiteral("instruments-*"), QStringLiteral("sounds-*") }, QDir::Dirs))
        if (old != mine) QDir(cache.filePath(old)).removeRecursively();
    Shelf::setUp(library, cache.filePath(mine));

    AppController controller(!cli.isSet("no-audio"));
    Player player(true);
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, &player, [&](Qt::ApplicationState s) {
#if defined(Q_OS_ANDROID)
        if (s == Qt::ApplicationActive) controller.awake(true);
        else if (s == Qt::ApplicationSuspended || s == Qt::ApplicationHidden) { player.letGo(); controller.awake(false); }
#else
        Q_UNUSED(s)
#endif
    });
    QObject::connect(&player, &Player::loaded, &controller, &AppController::keepSound);
    QObject::connect(&player, &Player::key, &controller, [&](int note, int velocity) { controller.noteIn(note, velocity); });
    // A MIDI keyboard plays the selected track; while the big keyboard is open it is played through that, which answers sooner
    // and has the arpeggiator and Hold. Queued: it comes from a thread of its own.
    QObject::connect(&controller, &AppController::midiPlayed, &player, [&](int note, int velocity) {
        if (note > 127) player.pedal(velocity > 0); else if (velocity > 0) player.press(note, velocity / 127.0); else player.release(note);
    }, Qt::QueuedConnection);
    QObject::connect(&controller, &AppController::tick, &player, [&] {
        player.setToSong(controller.takingNotes() || player.viaSong());
        // Little is made ahead while there is a keyboard to answer to.
        TabletAudio::setKeysInSong(controller.takingNotes() || player.viaSong() || controller.keyboardPlaying());
    });
    qmlRegisterSingletonInstance("MusicBrew.Backend", 1, 0, "App", &controller);
    qmlRegisterSingletonInstance("MusicBrew.Backend", 1, 0, "Player", &player);

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] {
        qCritical("MusicBrew: the screen could not be loaded");
        QCoreApplication::exit(1);
    }, Qt::QueuedConnection);
    engine.addImportPath(QStringLiteral("qrc:/"));        // where our own module is
    engine.load(QUrl(QStringLiteral("qrc:/MusicBrew/Main.qml")));
    auto* window = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow*>(engine.rootObjects().first());

    const QStringList files = cli.positionalArguments();
#if !defined(Q_OS_ANDROID)
    if (window) { const QStringList wh = cli.value("size").split('x'); window->resize(wh.value(0).toInt(), wh.value(1).toInt()); }
#endif
    if (cli.isSet("take")) QTimer::singleShot(800, &controller, [&] { if (cli.isSet("play-screen")) { if (!controller.instrumentShown()) controller.addInstrument("felt"); controller.record(); } else { controller.addAudioTrack(); controller.record(); } });
    if (window && cli.isSet("mixer")) window->setProperty("mixer", true);
    if (!files.isEmpty()) { if (QFile::exists(files.first() + "/project.json")) controller.openSong(files.first()); else controller.bringSong(QUrl::fromLocalFile(files.first())); }
    else if (cli.isSet("demo")) controller.tryDemo();
    else controller.recover();
    // .github/scripts/launch_check.sh asks the app itself to open, play and export the demo song on a simulated tablet.
#if defined(Q_OS_ANDROID)
    const QJniObject here = QNativeInterface::QAndroidApplication::context();
    const bool check = here.callObjectMethod("getIntent", "()Landroid/content/Intent;")
                           .callMethod<jboolean>("getBooleanExtra", "(Ljava/lang/String;Z)Z", QJniObject::fromString("check").object<jstring>(), false);
#else
    const bool check = qEnvironmentVariableIsSet("MB_CHECK");
#endif
    if (check || qEnvironmentVariableIsSet("MB_SIGNS"))      // is every sign the screens use really drawn, and not as a block?
    {
        QString missing;
        for (const char* family : { "Red Hat Display", "Share Tech Mono" })
            for (const uint c : QStringLiteral("◄►▴▾▸✕✎↳📁♯♭−½…·").toUcs4())
            {
                QFont font(QString::fromLatin1(family)); font.setPixelSize(20);
                QTextLayout line(QString::fromUcs4(reinterpret_cast<const char32_t*>(&c), 1), font);
                line.beginLayout(); line.createLine(); line.endLayout();
                bool drawn = false;
                for (const QGlyphRun& run : line.glyphRuns()) for (quint32 g : run.glyphIndexes()) drawn = g != 0;
                if (!drawn) missing += QStringLiteral(" U+%1").arg(c, 4, 16, QLatin1Char('0'));
            }
        qInfo("MusicBrew: screen signs %s", missing.isEmpty() ? "all drawn" : qPrintable("missing:" + missing));
    }
    if (check && controller.songs().isEmpty()) QTimer::singleShot(4000, &controller, [&] { controller.checkUp(); });
    if (window && cli.isSet("show")) QTimer::singleShot(500, window, [&] { QMetaObject::invokeMethod(window, "show", Q_ARG(QVariant, cli.value("show"))); });
    if (window && cli.isSet("play-screen")) QTimer::singleShot(400, window, [&] { controller.finishLoading(); if (!controller.instrumentShown()) controller.addInstrument("piano"); window->setProperty("playOpen", true); });
    if (cli.isSet("play")) { controller.finishLoading(); controller.setPlaying(true); }
    if (cli.isSet("quit-after") || cli.isSet("screenshot"))
        QTimer::singleShot(cli.isSet("quit-after") ? cli.value("quit-after").toInt() : 1500, &app, [&] {
            controller.finishLoading();
            for (int i = 0; i < 20; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            if (cli.isSet("mix-to")) controller.exportNow(cli.value("mix-to"));
            if (cli.isSet("tracks-to")) controller.exportStemsNow(cli.value("tracks-to"));
            const bool ok = !cli.isSet("screenshot") || (window && window->grabWindow().save(cli.value("screenshot")));
            qInfo().noquote() << controller.message();
            app.exit(ok ? 0 : 2);
        });

#if defined(Q_OS_ANDROID)
    QTimer::singleShot(0, &app, [] { QJniObject::callStaticMethod<void>("org/musicbrew/app/MusicBrewApplication", "nowRunning"); });
#endif
    if (controller.updater->enabled() && !cli.isSet("quit-after")) controller.updater->check(true);
    return app.exec();
}
