// MusicBrew - updating itself (see Updater.hpp).
#include "Updater.hpp"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#if defined(Q_OS_ANDROID)
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>
#endif

#ifndef MB_VERSION
#define MB_VERSION "0.0.0"
#endif

// For tests: MB_UPDATE_URL is asked in place of GitHub, MB_UPDATE_VERSION and MB_UPDATE_SYSTEM stand in for this
// copy's version and the system's, and MB_UPDATE_INSTALLER is run (with the package's path) in place of the install.
static QString env(const char* name) { return QString::fromLocal8Bit(qgetenv(name)); }
static QString thisVersion() { const QString v = env("MB_UPDATE_VERSION"); return v.isEmpty() ? QStringLiteral(MB_VERSION) : v; }

Updater::Updater(QObject* parent) : QObject(parent)
{
#if !defined(Q_OS_ANDROID)
    connect(&installer, &QProcess::finished, this, [this](int code, QProcess::ExitStatus how) {
        if (how == QProcess::NormalExit && code == 0) set(QStringLiteral("done"), QStringLiteral("MusicBrew %1 is installed. Restart MusicBrew to use it.").arg(newest));
        else if (code == 126 || code == 127) set(QStringLiteral("available"), QStringLiteral("The update was not installed: the password prompt was closed. MusicBrew %1 is still available.").arg(newest));
        else set(QStringLiteral("failed"), QStringLiteral("The update could not be installed (the installer stopped with error %1). Nothing was changed.").arg(code));
    });
    connect(&installer, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) set(QStringLiteral("failed"), QStringLiteral("The update could not be installed: this system has no password prompt for it (pkexec). Nothing was changed."));
    });
#endif
}

bool Updater::enabled() const { return QSettings().value("updates/check", true).toBool(); }
void Updater::setEnabled(bool on) { QSettings().setValue("updates/check", on); emit changed(); }

// Only a copy that came from a package can replace itself with a package.
bool Updater::possible() const
{
#if defined(Q_OS_ANDROID)
    return true;     // every Android copy was installed from an .apk
#else
    return !env("MB_UPDATE_URL").isEmpty() || QCoreApplication::applicationFilePath().startsWith(QLatin1String("/usr/bin/"));
#endif
}

bool Updater::newer(const QString& a, const QString& b)
{
    const QStringList x = a.split('.'), y = b.split('.');
    for (int i = 0; i < std::max(x.size(), y.size()); ++i)
    {
        const int p = i < x.size() ? x[i].toInt() : 0, q = i < y.size() ? y[i].toInt() : 0;
        if (p != q) return p > q;
    }
    return false;
}

QString Updater::systemVersion()
{
    if (!env("MB_UPDATE_SYSTEM").isEmpty()) return env("MB_UPDATE_SYSTEM");
    QFile f(QStringLiteral("/etc/os-release"));
    if (!f.open(QIODevice::ReadOnly)) return {};
    const auto m = QRegularExpression(QStringLiteral("^VERSION_ID=\"?([0-9.]+)\"?\\s*$"), QRegularExpression::MultilineOption).match(QString::fromUtf8(f.readAll()));
    return m.hasMatch() ? m.captured(1) : QString();
}

void Updater::set(const QString& state, const QString& message) { st = state; msg = message; emit changed(); }

void Updater::later() { if (st != QLatin1String("downloading") && st != QLatin1String("installing")) set({}); }

void Updater::check(bool quietly)
{
    if (st == QLatin1String("checking") || st == QLatin1String("downloading") || st == QLatin1String("installing") || st == QLatin1String("done")) return;
    if (!possible()) { if (!quietly) set(QStringLiteral("none"), QStringLiteral("This copy of MusicBrew was not installed from a package, so it cannot update itself.")); return; }
    if (!quietly) set(QStringLiteral("checking"), QStringLiteral("Looking for a newer version…"));
    const QString url = env("MB_UPDATE_URL");
#if defined(Q_OS_ANDROID)
    // Android test builds are published as pre-releases (tag android-v0.0.1), which releases/latest leaves out,
    // so Android reads the recent releases and takes the newest one that carries an .apk.
    const QString fromGitHub = QStringLiteral("https://api.github.com/repos/adinwalls/MusicBrew/releases?per_page=30");
#else
    const QString fromGitHub = QStringLiteral("https://api.github.com/repos/adinwalls/MusicBrew/releases/latest");
#endif
    QNetworkRequest request(QUrl(url.isEmpty() ? fromGitHub : url));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("MusicBrew"));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setTransferTimeout(15000);
    QNetworkReply* reply = net.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, quietly] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) { if (!quietly) set(QStringLiteral("failed"), QStringLiteral("Could not look for a newer version (no connection to GitHub).")); else set({}); return; }
#if defined(Q_OS_ANDROID)
        // The newest release with an .apk named for its version: musicbrew_0.0.2_android-arm64.apk.
        QJsonObject release;
        QString version;
        for (const auto& r : QJsonDocument::fromJson(reply->readAll()).array())
        {
            const QJsonObject candidate = r.toObject();
            if (candidate.value("draft").toBool()) continue;
            QString v = candidate.value("tag_name").toString();
            if (v.startsWith(QLatin1String("android-"))) v.remove(0, 8);
            if (v.startsWith('v')) v.remove(0, 1);
            bool hasApk = false;
            for (const auto& a : candidate.value("assets").toArray())
                if (a.toObject().value("name").toString() == QStringLiteral("musicbrew_%1_android-arm64.apk").arg(v)) hasApk = true;
            if (hasApk && (version.isEmpty() || newer(v, version))) { version = v; release = candidate; }
        }
#else
        const QJsonObject release = QJsonDocument::fromJson(reply->readAll()).object();
        QString version = release.value("tag_name").toString();
        if (version.startsWith('v')) version.remove(0, 1);
#endif
        if (!QRegularExpression(QStringLiteral("^[0-9]+(\\.[0-9]+){1,3}$")).match(version).hasMatch() || !newer(version, thisVersion()))
        { set(quietly ? QString() : QStringLiteral("none"), quietly ? QString() : QStringLiteral("MusicBrew %1 is the newest version.").arg(thisVersion())); return; }
#if defined(Q_OS_ANDROID)
        const QString system = QStringLiteral("Android"), wanted = QStringLiteral("musicbrew_%1_android-arm64.apk").arg(version);
#else
        const QString system = systemVersion(), wanted = QStringLiteral("musicbrew_%1_pop-os-%2_amd64.deb").arg(version, system);
#endif
        for (const auto& a : release.value("assets").toArray())
        {
            const QJsonObject asset = a.toObject();
            if (asset.value("name").toString() != wanted) continue;
            package = QUrl(asset.value("browser_download_url").toString());
            size = (qint64) asset.value("size").toDouble();
            sha256 = asset.value("digest").toString().startsWith(QLatin1String("sha256:")) ? asset.value("digest").toString().mid(7) : QString();
            newest = version;
            set(QStringLiteral("available"), QStringLiteral("MusicBrew %1 is available (this is %2).").arg(version, thisVersion()));
            return;
        }
        set(quietly ? QString() : QStringLiteral("none"), quietly ? QString() : QStringLiteral("MusicBrew %1 is out, but it has no package for this system (%2).").arg(version, system.isEmpty() ? QStringLiteral("version not known") : system));
    });
}

void Updater::install()
{
    if (st != QLatin1String("available") || !package.isValid()) return;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(dir);
#if defined(Q_OS_ANDROID)
    const QString file = dir + QStringLiteral("/musicbrew-update.apk");
#else
    const QString file = dir + QStringLiteral("/musicbrew-update.deb");
#endif
    QFile::remove(file);
    done = 0.0;
    set(QStringLiteral("downloading"), QStringLiteral("Downloading MusicBrew %1…").arg(newest));
    QNetworkRequest request(package);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("MusicBrew"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply* reply = net.get(request);
    auto* out = new QFile(file, reply);
    if (!out->open(QIODevice::WriteOnly)) { reply->abort(); reply->deleteLater(); set(QStringLiteral("failed"), QStringLiteral("The update could not be saved to %1.").arg(file)); return; }
    connect(reply, &QNetworkReply::readyRead, this, [reply, out] { out->write(reply->readAll()); });
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 got, qint64 total) {
        const double p = total > 0 ? (double) got / (double) total : size > 0 ? (double) got / (double) size : 0.0;
        if (p - done >= 0.01 || p >= 1.0) { done = p; emit changed(); }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, out, file] {
        out->write(reply->readAll()); out->close();
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) { QFile::remove(file); set(QStringLiteral("available"), QStringLiteral("The download stopped part of the way. MusicBrew %1 is still available: try again.").arg(newest)); return; }
        // Arrived whole and unchanged? The size always, and the fingerprint GitHub gives for the file where it gives one.
        QFile got(file);
        bool whole = got.open(QIODevice::ReadOnly) && (size <= 0 || got.size() == size);
        if (whole && !sha256.isEmpty())
        {
            QCryptographicHash hash(QCryptographicHash::Sha256);
            hash.addData(&got);
            whole = QString::fromLatin1(hash.result().toHex()).compare(sha256, Qt::CaseInsensitive) == 0;
        }
        got.close();
        if (!whole) { QFile::remove(file); set(QStringLiteral("available"), QStringLiteral("The download did not arrive whole, so it was not installed. Try again.")); return; }
        run(file);
    });
}

#if defined(Q_OS_ANDROID)
// Android's own installer takes the .apk and asks the person to confirm. It only accepts one signed with the same
// key as this copy. The first time, Android asks to allow MusicBrew to install apps: Settings opens for that.
void Updater::run(const QString& file)
{
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    const jint result = QJniObject::callStaticMethod<jint>("org/musicbrew/app/UpdateInstaller", "install",
        "(Landroid/content/Context;Ljava/lang/String;)I", context.object(), QJniObject::fromString(file).object<jstring>());
    // Left as available, so Update works again if the person closes Android's window without installing.
    if (result == 0) set(QStringLiteral("available"), QStringLiteral("Confirm the update to MusicBrew %1 in Android's window. MusicBrew closes while it installs.").arg(newest));
    else if (result == 1) set(QStringLiteral("available"), QStringLiteral("Allow MusicBrew to install apps in the settings that opened, then come back and press Update again."));
    else set(QStringLiteral("failed"), QStringLiteral("Android could not start the update (error %1). Nothing was changed.").arg(result));
}
#else
// The system's own prompt asks for the password, and apt installs the package with whatever else it needs.
void Updater::run(const QString& file)
{
    set(QStringLiteral("installing"), QStringLiteral("Installing MusicBrew %1: type your password in the window that opens.").arg(newest));
    const QString test = env("MB_UPDATE_INSTALLER");
    if (!test.isEmpty()) installer.start(test, { file });
    else installer.start(QStringLiteral("pkexec"), { QStringLiteral("apt-get"), QStringLiteral("install"), QStringLiteral("-y"), file });
}
#endif
