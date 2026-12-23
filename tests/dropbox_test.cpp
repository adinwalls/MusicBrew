// Drives MusicBrew's Dropbox sync from the command line, for tests/dropbox_test.sh.
//   dropbox-test <songs folder> signin <code> | choose <folder> | sync | fetch <song> | cloud | status
#include "../src/app/Dropbox.hpp"
#include <QGuiApplication>
#include <QTextStream>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName("MusicBrew"); QCoreApplication::setApplicationName("MusicBrew");
    const QStringList a = app.arguments();
    if (a.size() < 3) return 2;
    QTextStream out(stdout);
    Dropbox box(a[1]);
    QObject::connect(&box, &Dropbox::conflictKept, [&](const QString& n, const QString& c) { out << "CONFLICT " << n << " -> " << c << "\n"; });
    QObject::connect(&box, &Dropbox::songUpdated, [&](const QString& n) { out << "UPDATED-OPEN " << n << "\n"; });
    const QString cmd = a[2];
    if (cmd == "signin")
    {
        // Stand in for the browser: visit the approval page, which is where Dropbox learns the PKCE fingerprint.
        QNetworkAccessManager net; QEventLoop loop;
        QNetworkReply* r = net.get(QNetworkRequest(QUrl(box.authorizeUrl())));
        QObject::connect(r, &QNetworkReply::finished, &loop, &QEventLoop::quit); loop.exec();
        out << "APPROVAL-PAGE " << r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() << "\n";
        box.finishSignIn(a.value(3)); box.waitUntilIdle(); box.waitUntilIdle();
        out << "FOLDERS " << box.browseFolders().join(",") << "\n";      // what the person sees without pressing anything more
    }
    else if (cmd == "choose")
    {
        const QStringList parts = a.value(3).split('/', Qt::SkipEmptyParts);
        box.browse(QString()); box.waitUntilIdle();
        for (const QString& p : parts) { box.makeFolder(p); box.waitUntilIdle(); box.waitUntilIdle(); }
        box.chooseFolder(); box.waitUntilIdle(); box.waitUntilIdle();
    }
    else if (cmd == "sync") { if (a.size() > 3) box.setOpenSong(a[3], a.value(4) == "modified"); box.syncNow(); box.waitUntilIdle(); box.waitUntilIdle(); }
    else if (cmd == "export") { box.sendExport(a.value(3)); box.waitUntilIdle(); box.waitUntilIdle(); }
    else if (cmd == "fetch") { box.fetchSong(a.value(3)); box.waitUntilIdle(); }
    else if (cmd == "cloud") { box.syncNow(); box.waitUntilIdle(); box.waitUntilIdle(); out << "CLOUD " << box.cloudSongs().join(",") << "\n"; }
    out << (box.problem() ? "PROBLEM " : "STATUS ") << box.status() << " | signedIn=" << box.signedIn() << " account=" << box.account() << " folder=" << box.folder() << "\n";
    return box.problem() ? 1 : 0;
}
