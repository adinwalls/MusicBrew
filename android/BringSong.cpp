#include "BringSong.hpp"
#include "../vendor/miniz/miniz.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <functional>

static const QString kSong = QStringLiteral(".musicbrew");
static constexpr qint64 kMost = 8ll << 30;          // unpacked; more than that is not a song

// What a song folder holds (AppController::saveTo): nothing else is taken from a .zip or folder.
static bool belongs(const QString& inside)
{
    if (inside == QLatin1String("project.json") || inside == QLatin1String("version-names.json")) return true;
    const QStringList p = inside.split(QLatin1Char('/'));
    return p.size() == 2 && (p[0] == QLatin1String("Audio") || (p[0] == QLatin1String("Versions") && p[1].endsWith(QLatin1String(".json"))))
        && !p[1].isEmpty() && !p[1].startsWith(QLatin1Char('.')) && !p[1].contains(QLatin1Char('\\'));
}

static bool isSong(const QByteArray& json) { return QJsonDocument::fromJson(json).object().value(QStringLiteral("format")).toString() == QLatin1String("MusicBrew song"); }

// Writes each song to a hidden folder first, and gives it its name once it is whole.
struct Source
{
    QStringList files;                                                  // paths with '/', relative to the .zip or folder
    std::function<QByteArray(const QString&)> read;                     // small files
    std::function<bool(const QString& file, const QString& to)> copy;
};

static QStringList take(const Source& src, const QString& fallback, const QString& songsFolder, QString& error)
{
    QMap<QString, QStringList> songs;                                   // "Folder/My song.musicbrew/" -> what is in it
    for (const QString& f : src.files)
        if (f == QLatin1String("project.json") || f.endsWith(QLatin1String("/project.json"))) songs[f.left(f.size() - 12)];
    for (const QString& f : src.files)
        for (auto it = songs.begin(); it != songs.end(); ++it)
            if (f.startsWith(it.key()) && belongs(f.mid(it.key().size()))) it.value() << f;
    QStringList names;
    QDir().mkpath(songsFolder);
    for (auto it = songs.begin(); it != songs.end(); ++it)
    {
        if (!isSong(src.read(it.key() + QStringLiteral("project.json")))) continue;
        QString name = it.key().isEmpty() ? fallback : it.key().chopped(1).section(QLatin1Char('/'), -1);
        while (name.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive)) name.chop(4);
        if (name.endsWith(kSong)) name.chop(kSong.size());
        name.remove(QRegularExpression(QStringLiteral("[/\\\\:*?\"<>|\\x00-\\x1f]"))); name = name.trimmed().left(80);
        while (name.startsWith(QLatin1Char('.'))) name.remove(0, 1);
        if (name.isEmpty()) name = QStringLiteral("Song");
        QTemporaryDir part(songsFolder + QStringLiteral("/.arriving-XXXXXX"));
        bool ok = part.isValid() && QDir(part.path()).mkpath(QStringLiteral("Audio"));
        for (const QString& f : it.value())
        {
            const QString to = part.filePath(f.mid(it.key().size()));
            ok = ok && QDir().mkpath(QFileInfo(to).path()) && src.copy(f, to);
        }
        if (!ok) { error = QStringLiteral("“%1” could not be copied. Is there enough free space on this tablet?").arg(name); continue; }
        QString as = name;
        for (int n = 2; QFileInfo::exists(songsFolder + QLatin1Char('/') + as + kSong); ++n) as = name + QStringLiteral(" %1").arg(n);
        if (!QDir().rename(part.path(), songsFolder + QLatin1Char('/') + as + kSong)) { error = QStringLiteral("“%1” could not be put with your songs.").arg(name); continue; }
        part.setAutoRemove(false);
        names << as;
    }
    if (songs.isEmpty() || (names.isEmpty() && error.isEmpty())) error = QStringLiteral("There is no MusicBrew song in there.");
    return names;
}

static bool copyOut(QFile& in, const QString& to)
{
    QFile out(to);
    if (!in.isOpen() && !in.open(QIODevice::ReadOnly)) return false;
    if (!out.open(QIODevice::WriteOnly)) return false;
    QByteArray b(1 << 20, Qt::Uninitialized);
    for (qint64 n; (n = in.read(b.data(), b.size())) != 0;) if (n < 0 || out.write(b.constData(), n) != n) return false;
    return out.flush();
}

static QStringList fromZip(const QString& from, const QString& songsFolder, QString& error)
{
    // Android's address may lead to something that is still in the cloud: a copy of our own can be read in any order.
    QTemporaryDir temp;
    const QString zip = temp.filePath(QStringLiteral("song.zip"));
    QFile in(from);
    if (!copyOut(in, zip)) { error = QStringLiteral("The file could not be read."); return {}; }
    in.close();
    mz_zip_archive z {};
    if (!mz_zip_reader_init_file(&z, QFile::encodeName(zip).constData(), 0)) { error = QStringLiteral("That is not a .zip of a song. Compress the song's folder on your computer and choose that."); return {}; }
    Source src;
    QMap<QString, mz_uint> at;
    qint64 total = 0;
    for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&z); ++i)
    {
        mz_zip_archive_file_stat s;
        if (!mz_zip_reader_file_stat(&z, i, &s) || s.m_is_directory || !s.m_is_supported) continue;
        const QString name = QString::fromUtf8(s.m_filename);
        if (name.startsWith(QLatin1String("__MACOSX/"))) continue;
        total += (qint64) s.m_uncomp_size;
        src.files << name; at[name] = i;
    }
    QStringList got;
    if (total > kMost) error = QStringLiteral("That file is too large to be a song.");
    else
    {
        src.read = [&](const QString& f) { size_t n = 0; void* p = mz_zip_reader_extract_to_heap(&z, at.value(f), &n, 0); QByteArray b = p ? QByteArray((const char*) p, (qsizetype) n) : QByteArray(); mz_free(p); return b; };
        src.copy = [&](const QString& f, const QString& to) { return mz_zip_reader_extract_to_file(&z, at.value(f), QFile::encodeName(to).constData(), 0) != 0; };
        got = take(src, QFileInfo(from).fileName(), songsFolder, error);
    }
    mz_zip_reader_end(&z);
    return got;
}

static QStringList fromFolder(const QString& from, const QString& songsFolder, QString& error)
{
    // Android's folders are addresses, not paths, so what is inside is found step by step rather than by joining names.
    QMap<QString, QString> where;
    std::function<void(const QString&, const QString&, int)> look = [&](const QString& dir, const QString& as, int depth) {
        for (const QFileInfo& f : QDir(dir).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot))
        {
            if (where.size() > 20000) return;
            if (f.isDir()) { if (depth < 5) look(f.filePath(), as + f.fileName() + QLatin1Char('/'), depth + 1); }
            else where[as + f.fileName()] = f.filePath();
        }
    };
    look(from, QString(), 0);
    Source src;
    src.files = where.keys();
    src.read = [&](const QString& f) { QFile in(where.value(f)); return in.open(QIODevice::ReadOnly) ? in.readAll() : QByteArray(); };
    src.copy = [&](const QString& f, const QString& to) { QFile in(where.value(f)); return copyOut(in, to); };
    return take(src, QFileInfo(from).fileName(), songsFolder, error);
}

QStringList bringSongs(const QString& from, const QString& songsFolder, QString& error)
{
    return QFileInfo(from).isDir() ? fromFolder(from, songsFolder, error) : fromZip(from, songsFolder, error);
}
