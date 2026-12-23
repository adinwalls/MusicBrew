// MusicBrew - stems from Suno, brought in with as little fuss as possible (see SunoInbox.hpp).
#include "SunoInbox.hpp"
#include "../engine/Suno.hpp"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QRegularExpression>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <algorithm>
#include <cstdlib>
#include <sys/xattr.h>

namespace
{
const QStringList kAudio = { "wav", "wave", "flac", "ogg", "oga", "mp3", "aif", "aiff" };
const QStringList kPartial = { "crdownload", "part", "partial", "download", "tmp" };

QStringList baseNames(const QStringList& paths)
{
    QStringList out;
    for (const QString& p : paths) out << QFileInfo(p).completeBaseName();
    return out;
}
std::vector<std::string> stdNames(const QStringList& names)
{
    std::vector<std::string> out;
    for (const QString& n : names) out.push_back(n.toStdString());
    return out;
}
// "Over Again (Stems)" or "over-again-stems" -> "Over Again"
QString zipTitle(const QString& zip)
{
    QString t = QFileInfo(zip).completeBaseName();
    t.replace(QLatin1Char('_'), QLatin1Char(' '));
    t.remove(QRegularExpression(QStringLiteral(R"([\s\-\(\[]*stems?[\)\]]*\s*$)"), QRegularExpression::CaseInsensitiveOption));
    return t.trimmed().isEmpty() ? QStringLiteral("Suno song") : t.trimmed();
}
QString xattrOf(const QString& path, const char* name)
{
    char buf[4096];
    const QByteArray p = QFile::encodeName(path);
    const ssize_t n = getxattr(p.constData(), name, buf, sizeof buf - 1);
    return n > 0 ? QString::fromUtf8(buf, (int) n) : QString();
}
}

SunoInbox::SunoInbox(QObject* parent) : QObject(parent)
{
    QSettings s;
    dir = s.value("suno/folder", QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).toString();
#if defined(MB_TABLET)
    watchOn = false;            // Android does not let an app look through Downloads
#else
    watchOn = s.value("suno/watch", true).toBool();
#endif
    settle.setSingleShot(true);
    settle.setInterval(1500);
    connect(&settle, &QTimer::timeout, this, &SunoInbox::scan);
    connect(&watcher, &QFileSystemWatcher::directoryChanged, this, [this] { settle.start(); });
    connect(&unzipper, &QProcess::finished, this, [this](int code, QProcess::ExitStatus how) {
        QStringList found;
        if (how == QProcess::NormalExit && code == 0)
        {
            QDirIterator it(unpackingTo, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext())
            {
                const QString f = it.next();
                if (f.contains(QLatin1String("/__MACOSX/")) || QFileInfo(f).fileName().startsWith(QLatin1Char('.'))) continue;
                if (isAudio(f)) found << f;
            }
            found.sort(Qt::CaseInsensitive);
        }
        if (found.isEmpty())
        {
            zips.clear();
            showFailed(how == QProcess::NormalExit && code == 0 ? QStringLiteral("There was no audio in the zip.")
                                                               : QStringLiteral("Could not unpack the zip: %1").arg(QString::fromLocal8Bit(unzipper.readAllStandardError()).trimmed().left(160)));
            return;
        }
        const QString named = QString::fromStdString(musicbrew::suno::songTitle(stdNames(baseNames(found))));
        if (named != QLatin1String("Suno song")) songTitle = named;
        unpacked += found;
        unpackNext();
    });
    connect(&unzipper, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) { zips.clear(); showFailed(QStringLiteral("Could not unpack the zip: the unpacking program would not start.")); }
    });
    setWatching(watchOn);
}

QString SunoInbox::folderShown() const
{
    const QString home = QDir::homePath();
    return dir.startsWith(home) ? QStringLiteral("~") + dir.mid(home.size()) : dir;
}

bool SunoInbox::setFolder(const QString& path)
{
    if (path.isEmpty() || !QFileInfo(path).isDir()) return false;
    dir = QDir(path).absolutePath();
    QSettings().setValue("suno/folder", dir);
    setWatching(watchOn);
    return true;
}

// Watching starts from what is in the folder now: only downloads that arrive later are offered.
void SunoInbox::setWatching(bool on)
{
    watchOn = on;
    QSettings().setValue("suno/watch", on);
    if (!watcher.directories().isEmpty()) watcher.removePaths(watcher.directories());
    known.clear(); sizes.clear();
    if (on && QFileInfo(dir).isDir())
    {
        for (const QFileInfo& f : QDir(dir).entryInfoList(QDir::Files | QDir::NoDotAndDotDot)) known.insert(f.absoluteFilePath());
        watcher.addPath(dir);
    }
    emit changed();
}

bool SunoInbox::isAudio(const QString& path) { return kAudio.contains(QFileInfo(path).suffix().toLower()); }
bool SunoInbox::isZip(const QString& path) { return QFileInfo(path).suffix().compare(QLatin1String("zip"), Qt::CaseInsensitive) == 0; }

// Chrome (and Chromium) record the address a file was downloaded from, and the page that led to it, with the file.
QString SunoInbox::originOf(const QString& path)
{
    const QString origin = xattrOf(path, "user.xdg.origin.url");
    return origin.isEmpty() ? xattrOf(path, "user.xdg.referrer.url") : origin;
}

bool SunoInbox::fromSuno(const QString& path)
{
    return musicbrew::suno::fromSuno(xattrOf(path, "user.xdg.origin.url").toStdString())
        || musicbrew::suno::fromSuno(xattrOf(path, "user.xdg.referrer.url").toStdString());
}

bool SunoInbox::looksLikeSuno(const QStringList& paths)
{
    QStringList audio;
    for (const QString& p : paths) { if (fromSuno(p)) return true; if (isAudio(p)) audio << p; }
    return musicbrew::suno::looksLikeStems(stdNames(baseNames(audio)));
}

void SunoInbox::set(const QString& state, const QString& detail)
{
    st = state; info = detail;
    emit changed();
}

void SunoInbox::scan()
{
    if (!watchOn) return;
    QStringList fresh;
    bool arriving = false;
    for (const QFileInfo& f : QDir(dir).entryInfoList(QDir::Files | QDir::NoDotAndDotDot))
    {
        const QString path = f.absoluteFilePath();
        if (known.contains(path)) continue;
        if (kPartial.contains(f.suffix().toLower())) { arriving = true; continue; }      // a download still under way
        if (!isAudio(path) && !isZip(path)) { known.insert(path); continue; }
        if (QFileInfo::exists(path + QStringLiteral(".crdownload"))) { arriving = true; continue; }
        const qint64 size = f.size();
        if (size <= 0 || sizes.value(path, -1) != size) { sizes[path] = size; arriving = true; continue; }   // finished only once its size holds still
        sizes.remove(path);
        known.insert(path);
        fresh << path;
    }
    if (arriving) settle.start();
    if (fresh.isEmpty()) return;
    // A Suno download is known by the address Chrome kept with it; without one, by names in Suno's stem form.
    QStringList suno;
    for (const QString& p : fresh) if (fromSuno(p)) suno << p;
    if (suno.isEmpty())
    {
        QStringList audio;
        for (const QString& p : fresh) if (isAudio(p)) audio << p;
        QStringList names = baseNames(audio) + baseNames(waitingAudio());
        if (musicbrew::suno::looksLikeStems(stdNames(names))) suno = audio;
        else for (const QString& p : audio) if (musicbrew::suno::readName(QFileInfo(p).completeBaseName().toStdString()).known && st == QLatin1String("found")) suno << p;   // the next stem of a set already offered
    }
    if (!suno.isEmpty()) offer(suno);
}

void SunoInbox::offer(const QStringList& paths)
{
    if (st == QLatin1String("unpacking")) { QTimer::singleShot(2000, this, [this, paths] { offer(paths); }); return; }
    if (st != QLatin1String("found")) waiting.clear();
    for (const QString& p : paths) if (!waiting.contains(p)) waiting << p;
    describe();
    set(QStringLiteral("found"), info);
}

QStringList SunoInbox::waitingAudio() const
{
    QStringList out;
    for (const QString& p : waiting) if (isAudio(p)) out << p;
    return out;
}

void SunoInbox::describe()
{
    const QStringList audio = waitingAudio();
    QStringList zipList;
    for (const QString& p : waiting) if (isZip(p)) zipList << p;
    songTitle = QString::fromStdString(musicbrew::suno::songTitle(stdNames(baseNames(audio))));
    if (!zipList.isEmpty() && (audio.isEmpty() || songTitle == QLatin1String("Suno song"))) songTitle = zipTitle(zipList.first());
    std::vector<musicbrew::suno::Stem> stems;
    for (const QString& p : audio) stems.push_back(musicbrew::suno::readName(QFileInfo(p).completeBaseName().toStdString(), songTitle.toStdString()));
    std::stable_sort(stems.begin(), stems.end(), [](const auto& a, const auto& b) { return a.order < b.order; });
    partList.clear();
    const bool onlyMix = std::all_of(stems.begin(), stems.end(), [](const auto& s) { return s.fullMix; });
    for (const auto& s : stems) if (!s.fullMix || onlyMix) partList << QString::fromStdString(s.label);
    qint64 bytes = 0;
    for (const QString& p : waiting) bytes += QFileInfo(p).size();
    const QString size = QStringLiteral("%1 MB").arg(std::max<qint64>(1, bytes / 1000000));
    if (!zipList.isEmpty() && audio.isEmpty()) info = QStringLiteral("Stems zip from Suno · %1").arg(size);
    else if (partList.size() == 1 && onlyMix) info = QStringLiteral("The whole song, as one track · %1").arg(size);
    else info = QStringLiteral("%1 stem%2 · %3").arg(partList.size()).arg(partList.size() == 1 ? QString() : QStringLiteral("s"), size);
}

void SunoInbox::add()
{
    if (waiting.isEmpty() || st == QLatin1String("unpacking")) return;
    zips.clear(); unpacked.clear();
    for (const QString& p : waiting) (isZip(p) ? zips : unpacked) << p;
    waiting.clear();
    if (zips.isEmpty()) { emit addWanted(unpacked, songTitle); return; }
    unpackNext();
}

void SunoInbox::unpackNext()
{
    if (zips.isEmpty())
    {
        if (unpacked.isEmpty()) showFailed(QStringLiteral("There was no audio to add."));
        else emit addWanted(unpacked, songTitle);
        return;
    }
    const QString zip = zips.takeFirst();
    set(QStringLiteral("unpacking"), QStringLiteral("Unpacking %1…").arg(QFileInfo(zip).fileName()));
    // Into a new folder beside the zip, named after it (as a file manager would), so the stems stay where they
    // were downloaded; somewhere of MusicBrew's own if that folder cannot be written.
    auto freshFolder = [](const QDir& in, const QString& name) {
        QString path = in.filePath(name);
        for (int n = 2; QFileInfo::exists(path); ++n) path = in.filePath(QStringLiteral("%1 %2").arg(name).arg(n));
        return QDir().mkpath(path) ? path : QString();
    };
    const QString name = QFileInfo(zip).completeBaseName();
    unpackingTo = freshFolder(QFileInfo(zip).dir(), name);
    if (unpackingTo.isEmpty()) unpackingTo = freshFolder(QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/Suno")), name);
    if (unpackingTo.isEmpty()) { zips.clear(); showFailed(QStringLiteral("Could not make a folder to unpack the zip into.")); return; }
    // Python's zipfile is on every Pop!_OS and never writes outside the folder it is given; unzip if it is missing.
    const QString python = QStandardPaths::findExecutable(QStringLiteral("python3"));
    const QString unzip = QStandardPaths::findExecutable(QStringLiteral("unzip"));
    if (!python.isEmpty()) unzipper.start(python, { QStringLiteral("-I"), QStringLiteral("-m"), QStringLiteral("zipfile"), QStringLiteral("-e"), zip, unpackingTo });
    else if (!unzip.isEmpty()) unzipper.start(unzip, { QStringLiteral("-q"), QStringLiteral("-o"), zip, QStringLiteral("-d"), unpackingTo });
    else { zips.clear(); showFailed(QStringLiteral("Could not unpack the zip: open it in the file manager and drop the stems on MusicBrew.")); }
}

bool SunoInbox::take(const QStringList& paths)
{
    bool zip = false;
    for (const QString& p : paths) zip = zip || isZip(p);
    bool suno = zip;
    QStringList audio;
    for (const QString& p : paths) { suno = suno || fromSuno(p); if (isAudio(p)) audio << p; }
    // Without Chrome's note of where they came from, only names in the zip's own form ("5 Drums") count: someone's
    // own "vocals.wav" and "drums.wav" go in as ordinary files.
    suno = suno || musicbrew::suno::inZipForm(stdNames(baseNames(audio)));
    if (!suno) return false;
    if (st == QLatin1String("unpacking")) return true;
    waiting.clear();
    for (const QString& p : paths) if (isAudio(p) || isZip(p)) waiting << p;
    describe();
    add();
    return true;
}

void SunoInbox::look()
{
    if (st == QLatin1String("found") || st == QLatin1String("unpacking")) return;
    // The newest Suno download of the last day: a zip on its own, or the stems that came down with the newest one.
    QFileInfoList recent;
    const QDateTime since = QDateTime::currentDateTime().addDays(-1);
    for (const QFileInfo& f : QDir(dir).entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Time))
    {
        if (f.lastModified() < since) break;
        const QString p = f.absoluteFilePath();
        if (!isAudio(p) && !isZip(p)) continue;
        const auto stem = musicbrew::suno::readName(f.completeBaseName().toStdString());
        if (fromSuno(p) || (isAudio(p) && stem.known) || (isZip(p) && f.completeBaseName().contains(QLatin1String("stem"), Qt::CaseInsensitive))) recent << f;
    }
    if (recent.isEmpty())
    {
        set(QStringLiteral("help"), watchOn ? QStringLiteral("Watching %1 for Suno downloads.").arg(folderShown()) : QStringLiteral("Not watching for Suno downloads."));
        return;
    }
    QStringList pick;
    if (isZip(recent.first().absoluteFilePath())) pick << recent.first().absoluteFilePath();
    else
        for (const QFileInfo& f : recent)
            if (isAudio(f.absoluteFilePath()) && std::abs(f.lastModified().secsTo(recent.first().lastModified())) <= 600) pick << f.absoluteFilePath();
    offer(pick);
}

void SunoInbox::dismiss()
{
    waiting.clear();
    set(QString());
}

void SunoInbox::showAdded(const QString& title, const QStringList& parts, const QString& detail, double start)
{
    songTitle = title; partList = parts; startBeat = start;
    set(QStringLiteral("added"), detail);
}

void SunoInbox::showFailed(const QString& why) { set(QStringLiteral("failed"), why); }
