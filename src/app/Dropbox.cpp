#include <utility>
// MusicBrew - Dropbox sync (see Dropbox.hpp).
#include "Dropbox.hpp"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <map>

namespace
{
// Where Dropbox lives. The tests point these at a stand-in server.
QString apiBase() { const QByteArray v = qgetenv("MB_DROPBOX_API"); return v.isEmpty() ? QStringLiteral("https://api.dropboxapi.com") : QString::fromUtf8(v); }
QString contentBase() { const QByteArray v = qgetenv("MB_DROPBOX_CONTENT"); return v.isEmpty() ? QStringLiteral("https://content.dropboxapi.com") : QString::fromUtf8(v); }
QString webBase() { const QByteArray v = qgetenv("MB_DROPBOX_WEB"); return v.isEmpty() ? QStringLiteral("https://www.dropbox.com") : QString::fromUtf8(v); }

QString loginFile() { return QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)).filePath(QStringLiteral("dropbox-login.json")); }
// Exports still to be sent: {path here: path under Exports}. Kept in a file, so one made without Wi-Fi goes up later.
QString exportsFile() { return QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)).filePath(QStringLiteral("dropbox-exports.json")); }
QJsonObject exportsDue() { QFile f(exportsFile()); return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject(); }
void keepExportsDue(const QJsonObject& o)
{
    if (o.isEmpty()) { QFile::remove(exportsFile()); return; }
    QDir().mkpath(QFileInfo(exportsFile()).absolutePath());
    QSaveFile f(exportsFile());
    if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(o).toJson(QJsonDocument::Compact)); f.commit(); }
}
QString stateFile() { return QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)).filePath(QStringLiteral("dropbox-sync.json")); }

// Dropbox's own fingerprint of a file: SHA-256 of each 4 MB block, then SHA-256 of those joined together.
QString contentHash(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QByteArray all;
    while (!f.atEnd()) all += QCryptographicHash::hash(f.read(4 * 1024 * 1024), QCryptographicHash::Sha256);
    return QString::fromLatin1(QCryptographicHash::hash(all, QCryptographicHash::Sha256).toHex());
}

// JSON that is safe inside an HTTP header: everything outside plain ASCII written as \uXXXX.
QByteArray headerJson(const QJsonObject& o)
{
    const QString text = QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
    QByteArray out;
    for (const QChar ch : text)
        if (ch.unicode() < 0x7f) out += (char) ch.unicode();
        else out += QStringLiteral("\\u%1").arg((uint) ch.unicode(), 4, 16, QLatin1Char('0')).toLatin1();
    return out;
}

struct RemoteFile { QString path, hash; qint64 size = 0; };
} // namespace

// One worker's connection to Dropbox. Calls block (on the worker thread) until the answer is in.
struct Dropbox::Client
{
    Dropbox& owner;
    QNetworkAccessManager net;
    QString key, refresh, access;
    QString lastError;

    struct Answer { int status = 0; QByteArray body; QJsonObject json() const { return QJsonDocument::fromJson(body).object(); } bool ok() const { return status >= 200 && status < 300; } };

    // Waits on this worker thread without blocking the interface.
    static void pause(int ms) { QEventLoop loop; QTimer::singleShot(ms, &loop, &QEventLoop::quit); loop.exec(); }

    // Whether a failed answer is worth asking again: the connection dropped or stalled, Dropbox is busy, or it asked us to slow down.
    static bool worthRetrying(int status) { return status == 0 || status == 429 || status >= 500; }

    // A request, asked again up to twice when the connection drops or Dropbox is briefly unavailable.
    // A tablet on Wi-Fi loses a request now and then; one lost request should not stop a whole sync.
    Answer send(QNetworkRequest request, const QByteArray& body)
    {
        Answer a;
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            if (attempt > 0) pause(attempt * 3000);
            a = sendOnce(request, body);
            if (!worthRetrying(a.status)) break;
        }
        return a;
    }

    // `out` set: the answer's body is written to it as it arrives (a download) instead of being held in memory.
    Answer sendOnce(QNetworkRequest request, const QByteArray& body, QIODevice* out = nullptr)
    {
        request.setTransferTimeout(120000);       // gives up only after two minutes with nothing arriving
        QNetworkReply* reply = net.post(request, body);
        QEventLoop loop;
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        bool writeFailed = false;
        if (out) QObject::connect(reply, &QNetworkReply::readyRead, &loop, [&] {
            if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() / 100 != 2) return;    // an error's text is read below
            const QByteArray got = reply->readAll();
            if (out->write(got) != got.size()) { writeFailed = true; reply->abort(); }
        });
        loop.exec();
        Answer a;
        a.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray rest = reply->readAll();
        if (out && a.ok()) { if (out->write(rest) != rest.size()) writeFailed = true; }
        else a.body = rest;
        if (a.ok() && reply->error() != QNetworkReply::NoError) a.status = 0;    // cut off part of the way
        if (writeFailed) { a.status = -1; lastError = QStringLiteral("The tablet could not save what Dropbox sent (is it full?)."); }
        else if (a.status == 0) lastError = reply->error() == QNetworkReply::OperationCanceledError
            ? QStringLiteral("Dropbox stopped answering for two minutes. Check the Wi-Fi and press Sync now.")
            : QStringLiteral("Could not reach Dropbox (%1).").arg(reply->errorString());
        else if (!a.ok()) explain(a);
        reply->deleteLater();
        return a;
    }

    // A fresh access token from the long-lived one kept on this computer.
    bool renew()
    {
        if (refresh.isEmpty()) { lastError = QStringLiteral("Not signed in to Dropbox."); return false; }
        QNetworkRequest request(QUrl(apiBase() + QStringLiteral("/oauth2/token")));
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
        QUrlQuery form;
        form.addQueryItem("grant_type", "refresh_token"); form.addQueryItem("refresh_token", refresh); form.addQueryItem("client_id", key);
        const Answer a = send(request, form.toString(QUrl::FullyEncoded).toUtf8());
        if (!a.ok()) { if (a.status == 400 || a.status == 401) lastError = QStringLiteral("Dropbox no longer accepts this sign-in. Sign in again in Settings."); return false; }
        access = a.json().value("access_token").toString();
        return !access.isEmpty();
    }

    template <typename Make> Answer withToken(Make make)       // retries once if the access token has run out
    {
        if (access.isEmpty() && !renew()) return {};
        Answer a = make();
        if (a.status == 401 && renew()) a = make();
        return a;
    }

    Answer rpc(const QString& path, const QByteArray& json)
    {
        return withToken([&] {
            QNetworkRequest request(QUrl(apiBase() + path));
            request.setRawHeader("Authorization", "Bearer " + access.toUtf8());
            request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
            return send(request, json);
        });
    }
    Answer rpc(const QString& path, const QJsonObject& args) { return rpc(path, QJsonDocument(args).toJson(QJsonDocument::Compact)); }

    Answer content(const QString& path, const QJsonObject& args, const QByteArray& body)
    {
        return withToken([&] {
            QNetworkRequest request(QUrl(contentBase() + path));
            request.setRawHeader("Authorization", "Bearer " + access.toUtf8());
            request.setRawHeader("Dropbox-API-Arg", headerJson(args));
            request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/octet-stream"));
            return send(request, body);
        });
    }

    // Every file under a Dropbox folder, by lower-case path relative to it. False if the folder cannot be read.
    bool list(const QString& folder, bool recursive, std::map<QString, RemoteFile>& files, QStringList* folders = nullptr)
    {
        Answer a = rpc(QStringLiteral("/2/files/list_folder"), QJsonObject { { "path", folder == QLatin1String("/") ? QString() : folder }, { "recursive", recursive } });
        const int prefix = (folder == QLatin1String("/") ? 0 : folder.size()) + 1;
        while (true)
        {
            if (!a.ok()) return false;
            const QJsonObject o = a.json();
            for (const auto& v : o.value("entries").toArray())
            {
                const QJsonObject e = v.toObject();
                const QString display = e.value("path_display").toString();
                if (e.value(".tag").toString() == QLatin1String("folder")) { if (folders) folders->append(e.value("name").toString()); continue; }
                if (e.value(".tag").toString() != QLatin1String("file")) continue;
                RemoteFile f; f.path = display; f.hash = e.value("content_hash").toString(); f.size = (qint64) e.value("size").toDouble();
                files[display.mid(prefix).toLower()] = f;
            }
            if (!o.value("has_more").toBool()) return true;
            a = rpc(QStringLiteral("/2/files/list_folder/continue"), QJsonObject { { "cursor", o.value("cursor").toString() } });
        }
    }

    bool upload(const QString& localPath, const QString& remotePath)
    {
        QFile f(localPath);
        if (!f.open(QIODevice::ReadOnly)) { lastError = QStringLiteral("Could not read %1.").arg(localPath); return false; }
        const QJsonObject commit { { "path", remotePath }, { "mode", "overwrite" }, { "mute", true } };
        const qint64 chunk = 32ll * 1024 * 1024;
        if (f.size() <= chunk) return content(QStringLiteral("/2/files/upload"), commit, f.readAll()).ok();
        // A large file goes up in pieces.
        Answer a = content(QStringLiteral("/2/files/upload_session/start"), QJsonObject { { "close", false } }, f.read(chunk));
        if (!a.ok()) return false;
        const QString session = a.json().value("session_id").toString();
        qint64 sent = chunk;
        while (f.size() - sent > chunk)
        {
            a = content(QStringLiteral("/2/files/upload_session/append_v2"), QJsonObject { { "cursor", QJsonObject { { "session_id", session }, { "offset", (double) sent } } }, { "close", false } }, f.read(chunk));
            if (!a.ok()) return false;
            sent += chunk;
        }
        return content(QStringLiteral("/2/files/upload_session/finish"), QJsonObject { { "cursor", QJsonObject { { "session_id", session }, { "offset", (double) sent } } }, { "commit", commit } }, f.readAll()).ok();
    }

    // Written to storage as it arrives, so a long recording never has to fit in memory, and swapped in only when complete.
    bool download(const QString& remotePath, const QString& localPath)
    {
        QDir().mkpath(QFileInfo(localPath).absolutePath());
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            if (attempt > 0) pause(attempt * 3000);
            QSaveFile out(localPath);
            if (!out.open(QIODevice::WriteOnly)) { lastError = QStringLiteral("Could not write %1.").arg(localPath); return false; }
            const Answer a = withToken([&] {
                out.seek(0); out.resize(0);
                QNetworkRequest request(QUrl(contentBase() + QStringLiteral("/2/files/download")));
                request.setRawHeader("Authorization", "Bearer " + access.toUtf8());
                request.setRawHeader("Dropbox-API-Arg", headerJson(QJsonObject { { "path", remotePath } }));
                request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/octet-stream"));   // as for the other content calls
                return sendOnce(request, QByteArray(), &out);
            });
            if (a.ok()) { if (out.commit()) return true; lastError = QStringLiteral("Could not write %1.").arg(localPath); return false; }
            out.cancelWriting();
            if (!worthRetrying(a.status)) { if (a.status > 0) explain(a); return false; }
        }
        return false;
    }

    // The message for a refused request, from Dropbox's own answer.
    void explain(const Answer& a)
    {
        const QString summary = a.json().value("error_summary").toString(a.json().value("error_description").toString(QString::fromUtf8(a.body.left(200))));
        lastError = a.status == 429 ? QStringLiteral("Dropbox asked us to slow down. Try again in a minute.")
                  : summary.contains(QLatin1String("insufficient_space")) ? QStringLiteral("Your Dropbox is full.")
                  : QStringLiteral("Dropbox said: %1").arg(summary);
    }

    // Every file of every song in a Dropbox folder, by lower-case path relative to it. Only the song folders
    // (<name>.musicbrew) are looked inside, so a folder that holds much else, even the whole Dropbox, stays quick.
    bool listSongs(const QString& folder, std::map<QString, RemoteFile>& files)
    {
        std::map<QString, RemoteFile> loose;
        QStringList folders;
        if (!list(folder, false, loose, &folders)) return false;
        const QString base = folder == QLatin1String("/") ? QString() : folder;
        for (const QString& name : folders)
        {
            if (!name.endsWith(QLatin1String(".musicbrew"), Qt::CaseInsensitive)) continue;
            std::map<QString, RemoteFile> inside;
            if (!list(base + QLatin1Char('/') + name, true, inside)) return false;
            for (auto& [rel, f] : inside) files[name.toLower() + QLatin1Char('/') + rel] = f;
        }
        return true;
    }
};

Dropbox::Dropbox(const QString& songsFolder, QObject* parent) : QObject(parent), songsDir(songsFolder)
{
    QFile f(loginFile());
    if (f.open(QIODevice::ReadOnly))
    {
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        refreshToken = o.value("refresh_token").toString();
        accountName = o.value("account").toString();
        hasFolder = o.contains("folder");
        remoteFolder = o.value("folder").toString();
    }
    statusText = !available() ? QString() : !signedIn() ? QStringLiteral("Not signed in.") : !hasFolder ? QStringLiteral("Choose a folder to sync with.") : QStringLiteral("Signed in.");
}

Dropbox::~Dropbox() { if (worker.joinable()) worker.join(); }

QString Dropbox::appKey() const
{
#ifdef MB_DROPBOX_APP_KEY
    if (QLatin1String(MB_DROPBOX_APP_KEY).size() > 0) return QLatin1String(MB_DROPBOX_APP_KEY);
#endif
    const QByteArray env = qgetenv("MB_DROPBOX_APP_KEY");
    return env.isEmpty() ? QSettings().value("dropbox/appKey").toString() : QString::fromLatin1(env);
}
bool Dropbox::keyBuiltIn() const
{
#ifdef MB_DROPBOX_APP_KEY
    return QLatin1String(MB_DROPBOX_APP_KEY).size() > 0;
#else
    return false;
#endif
}
void Dropbox::setAppKey(const QString& key)
{
    if (keyBuiltIn()) return;
    QSettings().setValue("dropbox/appKey", key.trimmed());
    if (statusText.isEmpty() && available()) statusText = QStringLiteral("Not signed in.");
    emit changed();
}

void Dropbox::saveLogin() const
{
    QDir().mkpath(QFileInfo(loginFile()).absolutePath());
    if (refreshToken.isEmpty()) { QFile::remove(loginFile()); return; }
    QJsonObject o { { "refresh_token", refreshToken }, { "account", accountName } };
    if (hasFolder) o["folder"] = remoteFolder;
    QSaveFile f(loginFile());
    if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(o).toJson()); f.commit(); }
    QFile::setPermissions(loginFile(), QFile::ReadOwner | QFile::WriteOwner);       // this computer's user only
}

void Dropbox::say(const QString& text, bool error)
{
    // Called from the worker: hand it to the interface's thread.
    QMetaObject::invokeMethod(this, [this, text, error] { statusText = text; isProblem = error; emit changed(); }, Qt::QueuedConnection);
}

// Runs one piece of network work on the worker thread. Only one runs at a time.
void Dropbox::run(std::function<void(Client&)> job)
{
    if (working.exchange(true)) { waiting = std::move(job); return; }      // its turn comes when this one ends; only the latest waits
    if (worker.joinable()) worker.join();
    emit changed();
    QString key, refresh, access;
    { std::lock_guard<std::mutex> lock(guard); key = appKey(); refresh = refreshToken; access = accessToken; }
    worker = std::thread([this, job, key, refresh, access] {
        {
            Client c { *this, QNetworkAccessManager(), key, refresh, access, {} };
            job(c);
            const QString got = c.access;
            QMetaObject::invokeMethod(this, [this, got] { std::lock_guard<std::mutex> lock(guard); if (!got.isEmpty()) accessToken = got; }, Qt::QueuedConnection);
        }
        QMetaObject::invokeMethod(this, [this] {
            working.store(false);
            emit changed();
            if (auto next = std::exchange(waiting, nullptr)) { run(std::move(next)); return; }      // a sync that is due follows it
            if (again.exchange(false)) syncNow();
        }, Qt::QueuedConnection);
    });
}

void Dropbox::waitUntilIdle()
{
    do { while (working.load()) { QCoreApplication::processEvents(QEventLoop::AllEvents, 20); std::this_thread::sleep_for(std::chrono::milliseconds(5)); } QCoreApplication::processEvents(); } while (working.load());
    if (worker.joinable()) worker.join();
}

// ---------------- signing in ----------------

QString Dropbox::authorizeUrl()
{
    // PKCE: a random secret made here, of which Dropbox is first shown only a fingerprint.
    static const char letters[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._~";
    verifier.clear();
    for (int i = 0; i < 64; ++i) verifier += QLatin1Char(letters[QRandomGenerator::system()->bounded((int) sizeof letters - 1)]);
    const QByteArray challenge = QCryptographicHash::hash(verifier.toLatin1(), QCryptographicHash::Sha256).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    QUrl url(webBase() + QStringLiteral("/oauth2/authorize"));
    QUrlQuery q;
    q.addQueryItem("client_id", appKey()); q.addQueryItem("response_type", "code"); q.addQueryItem("code_challenge", QString::fromLatin1(challenge));
    q.addQueryItem("code_challenge_method", "S256"); q.addQueryItem("token_access_type", "offline");
    url.setQuery(q);
    return url.toString();
}

void Dropbox::beginSignIn()
{
    if (!available()) return;
    const QString url = authorizeUrl();
    statusText = QDesktopServices::openUrl(QUrl(url)) ? QStringLiteral("Approve MusicBrew in the browser, then paste the code Dropbox shows you.")
                                                      : QStringLiteral("Open this address in a browser, approve, then paste the code: %1").arg(url);
    isProblem = false;
    emit changed();
}

void Dropbox::finishSignIn(const QString& codeIn)
{
    const QString code = codeIn.trimmed(), secret = verifier;
    if (code.isEmpty() || secret.isEmpty()) { statusText = QStringLiteral("Press Sign in first, then paste the code from Dropbox."); isProblem = true; emit changed(); return; }
    say(QStringLiteral("Signing in…"));
    run([this, code, secret](Client& c) {
        QNetworkRequest request(QUrl(apiBase() + QStringLiteral("/oauth2/token")));
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
        QUrlQuery form;
        form.addQueryItem("grant_type", "authorization_code"); form.addQueryItem("code", code); form.addQueryItem("code_verifier", secret); form.addQueryItem("client_id", c.key);
        const Client::Answer a = c.send(request, form.toString(QUrl::FullyEncoded).toUtf8());
        const QString refresh = a.json().value("refresh_token").toString();
        if (!a.ok() || refresh.isEmpty()) { say(a.status == 400 ? QStringLiteral("Dropbox did not accept that code. Press Sign in and try again; a code only works once.") : c.lastError, true); return; }
        c.refresh = refresh; c.access = a.json().value("access_token").toString();
        const Client::Answer who = c.rpc(QStringLiteral("/2/users/get_current_account"), QByteArray("null"));
        const QString name = who.json().value("name").toObject().value("display_name").toString(who.json().value("email").toString(QStringLiteral("your Dropbox")));
        QMetaObject::invokeMethod(this, [this, refresh, name] {
            { std::lock_guard<std::mutex> lock(guard); refreshToken = refresh; }
            accountName = name; verifier.clear(); hasFolder = false; remoteFolder.clear();
            saveLogin();
            statusText = QStringLiteral("Signed in. Choose a folder to sync with."); isProblem = false;
            emit changed();
            browse(QString());
        }, Qt::QueuedConnection);
    });
}

void Dropbox::signOut()
{
    if (working.load()) { statusText = QStringLiteral("Dropbox is busy. Try again in a moment."); emit changed(); return; }
    { std::lock_guard<std::mutex> lock(guard); refreshToken.clear(); accessToken.clear(); }
    accountName.clear(); hasFolder = false; remoteFolder.clear(); onlyInDropbox.clear(); isBrowsing = false;
    saveLogin();
    QFile::remove(stateFile()); QFile::remove(exportsFile());
    statusText = QStringLiteral("Signed out. Your songs stay on this computer and in Dropbox."); isProblem = false;
    emit changed(); emit browsed(); emit songsChanged();
}

// ---------------- choosing the folder ----------------

void Dropbox::browse(const QString& pathIn)
{
    if (!signedIn()) return;
    const QString path = pathIn == QLatin1String("/") ? QString() : pathIn;
    isBrowsing = true; lookingAt = path; lookingAtFolders.clear(); emit browsed();
    run([this, path](Client& c) {
        std::map<QString, RemoteFile> files; QStringList folders;
        if (!c.list(path.isEmpty() ? QStringLiteral("/") : path, false, files, &folders)) { say(c.lastError, true); return; }
        folders.erase(std::remove_if(folders.begin(), folders.end(), [](const QString& f) { return f.endsWith(QLatin1String(".musicbrew"), Qt::CaseInsensitive); }), folders.end());   // songs are not places to put songs
        folders.sort(Qt::CaseInsensitive);
        QMetaObject::invokeMethod(this, [this, path, folders] { lookingAt = path; lookingAtFolders = folders; emit browsed(); }, Qt::QueuedConnection);
    });
}
void Dropbox::browseUp() { const int cut = lookingAt.lastIndexOf(QLatin1Char('/')); browse(cut <= 0 ? QString() : lookingAt.left(cut)); }
void Dropbox::stopBrowsing() { isBrowsing = false; emit browsed(); }

void Dropbox::makeFolder(const QString& nameIn)
{
    QString name = nameIn.trimmed();
    name.remove(QLatin1Char('/')); name.remove(QLatin1Char('\\'));
    if (name.isEmpty() || !signedIn()) return;
    const QString path = lookingAt + QLatin1Char('/') + name;
    run([this, path](Client& c) {
        const Client::Answer a = c.rpc(QStringLiteral("/2/files/create_folder_v2"), QJsonObject { { "path", path }, { "autorename", false } });
        if (!a.ok() && !(a.status == 409 && a.json().value("error_summary").toString().contains(QLatin1String("conflict")))) { say(c.lastError, true); return; }
        QMetaObject::invokeMethod(this, [this, path] { again.store(false); QMetaObject::invokeMethod(this, [this, path] { browse(path); }, Qt::QueuedConnection); }, Qt::QueuedConnection);
    });
}

void Dropbox::chooseFolder()
{
    if (!signedIn() || !isBrowsing) return;
    remoteFolder = lookingAt.isEmpty() ? QStringLiteral("/") : lookingAt;
    hasFolder = true; isBrowsing = false;
    saveLogin();
    QFile::remove(stateFile());            // a different folder: nothing is known about what is in step
    emit changed(); emit browsed();
    syncNow();
}

// ---------------- keeping songs in step ----------------

void Dropbox::syncNow()
{
    if (!signedIn() || !hasFolder) return;
    if (working.load()) { again.store(true); return; }     // one is running: go round again when it ends
    run([this](Client& c) { syncPass(c); });
}

namespace
{
struct LocalHashes       // fingerprints of local files, remembered while their size and time stay the same
{
    QJsonObject cache;
    QString of(const QString& path)
    {
        const QFileInfo info(path);
        if (!info.exists()) return {};
        const QString stamp = QStringLiteral("%1:%2").arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
        const QJsonObject had = cache.value(path).toObject();
        if (had.value("stamp").toString() == stamp) return had.value("hash").toString();
        const QString hash = contentHash(path);
        cache[path] = QJsonObject { { "stamp", stamp }, { "hash", hash } };
        return hash;
    }
};

QStringList filesUnder(const QString& dir)
{
    QStringList out;
    QDirIterator it(dir, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) { it.next(); out << QDir(dir).relativeFilePath(it.filePath()); }
    return out;
}
} // namespace

void Dropbox::sendExport(const QString& path)
{
    const QFileInfo info(path);
    if (!signedIn() || !hasFolder || !info.exists()) return;
    {
        std::lock_guard<std::mutex> lock(guard);
        QJsonObject due = exportsDue();
        if (info.isDir()) for (const QString& rel : filesUnder(path)) due[QDir(path).filePath(rel)] = info.fileName() + QLatin1Char('/') + rel;
        else due[info.filePath()] = info.fileName();
        keepExportsDue(due);
    }
    syncNow();
}

bool Dropbox::sendExports(Client& c, const QString& base, int& sent)
{
    QJsonObject due;
    { std::lock_guard<std::mutex> lock(guard); due = exportsDue(); }
    bool ok = true;
    for (auto it = due.begin(); it != due.end(); ++it)
    {
        if (QFile::exists(it.key()))
        {
            say(QStringLiteral("Uploading export · %1").arg(QFileInfo(it.key()).fileName()));
            if (!c.upload(it.key(), base + QStringLiteral("/Exports/") + it.value().toString())) { ok = false; continue; }
            ++sent;
        }
        std::lock_guard<std::mutex> lock(guard);       // sent, or deleted here before it could be
        QJsonObject left = exportsDue(); left.remove(it.key()); keepExportsDue(left);
    }
    return ok;
}

void Dropbox::syncPass(Client& c)
{
    QString folder, open; bool openChanged;
    { std::lock_guard<std::mutex> lock(guard); folder = remoteFolder; open = openSong; openChanged = openModified; }
    const QString base = folder == QLatin1String("/") ? QString() : folder;
    say(QStringLiteral("Checking Dropbox…"));

    std::map<QString, RemoteFile> remote;
    if (!c.listSongs(folder, remote)) { say(c.lastError.contains(QLatin1String("not_found")) ? QStringLiteral("The Dropbox folder “%1” is gone. Choose a folder again.").arg(folder) : c.lastError, true); return; }

    QJsonObject state;
    { QFile f(stateFile()); if (f.open(QIODevice::ReadOnly)) state = QJsonDocument::fromJson(f.readAll()).object(); }
    QJsonObject bases = state.value("songs").toObject();          // each song's project file as it was when last in step
    LocalHashes hashes { state.value("files").toObject() };
    auto saveState = [&] {
        QDir().mkpath(QFileInfo(stateFile()).absolutePath());
        QSaveFile f(stateFile());
        if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(QJsonObject { { "songs", bases }, { "files", hashes.cache } }).toJson(QJsonDocument::Compact)); f.commit(); }
    };

    // The songs on each side, by lower-case folder name (Dropbox does not tell capitals apart).
    const QString suffix = QStringLiteral(".musicbrew"), project = QStringLiteral("/project.json");
    std::map<QString, QString> localSongs, remoteSongs;           // key -> the name as written
    for (const QFileInfo& d : QDir(songsDir).entryInfoList({ QStringLiteral("*.musicbrew") }, QDir::Dirs | QDir::NoDotAndDotDot))
        if (QFile::exists(d.filePath() + project)) localSongs[d.fileName().toLower()] = d.fileName();
    for (const auto& [rel, f] : remote)
        if (rel.endsWith(suffix + project) && rel.count(QLatin1Char('/')) == 1)
            remoteSongs[rel.left(rel.size() - project.size())] = f.path.section(QLatin1Char('/'), -2, -2);

    int sent = 0, fetched = 0, kept = 0;
    bool failed = false;
    const bool exportsSent = sendExports(c, base, sent);
    const QString exportsError = c.lastError;
    auto remotePath = [&](const QString& song, const QString& rel) { return base + QLatin1Char('/') + song + QLatin1Char('/') + rel; };
    // Sends every file of a local song that Dropbox does not already hold.
    auto push = [&](const QString& song) {
        const QString dir = QDir(songsDir).filePath(song);
        for (const QString& rel : filesUnder(dir))
        {
            const QString local = dir + QLatin1Char('/') + rel;
            const auto it = remote.find((song + QLatin1Char('/') + rel).toLower());
            if (it != remote.end() && it->second.hash == hashes.of(local)) continue;
            say(QStringLiteral("Uploading %1 · %2").arg(song.chopped(suffix.size()), QFileInfo(rel).fileName()));
            if (!c.upload(local, remotePath(song, rel))) return false;
            ++sent;
        }
        return true;
    };
    // Brings every file of a Dropbox song that differs from what is here into `intoDir`.
    auto pull = [&](const QString& key, const QString& intoDir) {
        for (const auto& [rel, f] : remote)
        {
            if (!rel.startsWith(key + QLatin1Char('/'))) continue;
            const QString inside = f.path.mid(f.path.indexOf(QLatin1Char('/'), base.size() + 1) + 1);     // the path inside the song, as written
            const QString local = intoDir + QLatin1Char('/') + inside;
            if (hashes.of(local) == f.hash) continue;
            say(QStringLiteral("Downloading %1 · %2").arg(QFileInfo(intoDir).completeBaseName(), QFileInfo(inside).fileName()));
            if (!c.download(f.path, local)) return false;
            ++fetched;
        }
        return true;
    };

    QStringList cloudOnly;
    std::map<QString, QString> all(localSongs);
    for (const auto& r : remoteSongs) all.insert(r);
    for (const auto& [key, written] : all)
    {
        if (failed) break;
        const bool here = localSongs.count(key), there = remoteSongs.count(key);
        const QString song = here ? localSongs[key] : written, dir = QDir(songsDir).filePath(song);
        const QString mine = here ? hashes.of(dir + project) : QString(), theirs = there ? remote[key + project].hash : QString(), was = bases.value(key).toString();
        const bool isOpen = song.chopped(suffix.size()).compare(open, Qt::CaseInsensitive) == 0;
        if (!there) { if (push(song)) bases[key] = mine; else failed = true; }
        else if (!here) cloudOnly << remoteSongs[key].chopped(suffix.size());       // listed in the song menu; fetched when opened
        else if (mine == theirs) { if (push(song) && pull(key, dir)) bases[key] = mine; else failed = true; }   // the same song: make sure every audio file is on both sides
        else if (mine == was)    // changed in Dropbox only
        {
            if (isOpen && openChanged) continue;                                    // it is being edited here: decided when it is saved
            if (!pull(key, dir)) { failed = true; continue; }
            bases[key] = theirs;
            if (isOpen) QMetaObject::invokeMethod(this, [this, n = song.chopped(suffix.size())] { emit songUpdated(n); }, Qt::QueuedConnection);
        }
        else if (theirs == was) { if (push(song)) bases[key] = mine; else failed = true; }   // changed here only
        else                      // changed in both places: keep both
        {
            const QString name = song.chopped(suffix.size());
            QString copyName = QStringLiteral("%1 (from Dropbox %2)").arg(name, QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm")));
            for (int n = 2; QFile::exists(QDir(songsDir).filePath(copyName + suffix)); ++n) copyName = QStringLiteral("%1 (from Dropbox %2) %3").arg(name, QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm"))).arg(n);
            const QString part = QDir(songsDir).filePath(copyName + suffix + QStringLiteral(".part"));
            QDir(part).removeRecursively();
            if (!pull(key, part) || !QDir().rename(part, QDir(songsDir).filePath(copyName + suffix))) { QDir(part).removeRecursively(); failed = true; continue; }
            if (!push(song)) { failed = true; continue; }
            bases[key] = mine;
            ++kept;
            again.store(true);                                                      // the copy is a new song here: it goes up on the next round
            QMetaObject::invokeMethod(this, [this, name, copyName] { emit conflictKept(name, copyName); }, Qt::QueuedConnection);
        }
        saveState();
    }
    saveState();
    cloudOnly.sort(Qt::CaseInsensitive);
    QMetaObject::invokeMethod(this, [this, cloudOnly] { onlyInDropbox = cloudOnly; emit songsChanged(); }, Qt::QueuedConnection);
    if (failed || !exportsSent) { say(failed ? c.lastError : QStringLiteral("An export could not be sent yet: %1").arg(exportsError), true); return; }
    QString text = QStringLiteral("In step with Dropbox · %1").arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm")));
    if (sent) text += QStringLiteral(" · %1 file%2 uploaded").arg(sent).arg(sent == 1 ? "" : "s");
    if (fetched) text += QStringLiteral(" · %1 downloaded").arg(fetched);
    if (kept) text += QStringLiteral(" · %1 song%2 had changed in both places: both kept").arg(kept).arg(kept == 1 ? "" : "s");
    if (!cloudOnly.isEmpty()) text += QStringLiteral(" · %1 more in Dropbox").arg(cloudOnly.size());
    say(text);
}

// Downloads a song that is only in Dropbox. It appears here whole or not at all.
void Dropbox::fetchSong(const QString& name)
{
    if (!signedIn() || !hasFolder) { emit songFetched(name, false); return; }
    if (working.load()) { statusText = QStringLiteral("Dropbox is busy. Try again in a moment."); emit changed(); emit songFetched(name, false); return; }
    run([this, name](Client& c) {
        QString folder; { std::lock_guard<std::mutex> lock(guard); folder = remoteFolder; }
        const QString base = folder == QLatin1String("/") ? QString() : folder, song = name + QStringLiteral(".musicbrew");
        std::map<QString, RemoteFile> files;
        bool ok = c.list(base + QLatin1Char('/') + song, true, files) && files.count(QStringLiteral("project.json"));
        const QString part = QDir(songsDir).filePath(song + QStringLiteral(".part")), final = QDir(songsDir).filePath(song);
        QDir(part).removeRecursively();
        int n = 0;
        for (auto it = files.begin(); ok && it != files.end(); ++it)
        {
            say(QStringLiteral("Downloading %1 · file %2 of %3").arg(name).arg(++n).arg(files.size()));
            const QString inside = it->second.path.mid(it->second.path.indexOf(QLatin1Char('/'), base.size() + 1) + 1);
            ok = c.download(it->second.path, part + QLatin1Char('/') + inside);
        }
        ok = ok && !QFile::exists(final) && QDir().rename(part, final);
        if (!ok) QDir(part).removeRecursively();
        if (ok)
        {
            QJsonObject state; { QFile f(stateFile()); if (f.open(QIODevice::ReadOnly)) state = QJsonDocument::fromJson(f.readAll()).object(); }
            QJsonObject bases = state.value("songs").toObject();
            bases[song.toLower()] = files[QStringLiteral("project.json")].hash;
            state["songs"] = bases;
            QSaveFile f(stateFile()); if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(state).toJson(QJsonDocument::Compact)); f.commit(); }
        }
        say(ok ? QStringLiteral("Downloaded “%1” from Dropbox.").arg(name) : (c.lastError.isEmpty() ? QStringLiteral("Could not download “%1”.").arg(name) : c.lastError), !ok);
        QMetaObject::invokeMethod(this, [this, name, ok] {
            if (ok) { onlyInDropbox.removeAll(name); emit songsChanged(); }
            emit songFetched(name, ok);
        }, Qt::QueuedConnection);
    });
}
