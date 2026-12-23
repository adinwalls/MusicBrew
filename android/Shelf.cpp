#include "Shelf.hpp"
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QSet>

static QString library, unpacked;
static QMutex lock;
static QSet<QString> here;          // already seen to be complete

void Shelf::setUp(const QString& from, const QString& to) { QMutexLocker hold(&lock); library = from; unpacked = to; here.clear(); }
QString Shelf::path(const QString& what) { return unpacked + QLatin1Char('/') + what; }
bool Shelf::has(const QString& folder) { return QFile::exists(library + QLatin1Char('/') + folder); }

static bool copyFile(const QString& from, const QString& to)
{
    QFile in(from), there(to);
    if (there.exists() && there.size() == in.size()) return true;
    if (!in.open(QIODevice::ReadOnly) || !there.open(QIODevice::WriteOnly)) return false;
    const QByteArray all = in.readAll();
    if (all.size() != in.size() || there.write(all) != all.size() || !there.flush()) { there.close(); there.remove(); return false; }
    return true;
}

bool Shelf::bring(const QString& folder, QString* error)
{
    QMutexLocker hold(&lock);
    if (here.contains(folder)) return true;
    const QDir from(library + QLatin1Char('/') + folder);
    const QStringList files = from.entryList(QDir::Files);
    if (files.isEmpty()) { if (error) *error = QStringLiteral("%1 is not in this copy of MusicBrew.").arg(folder); return false; }
    const QString to = path(folder);
    bool ok = QDir().mkpath(to);
    for (const QString& name : files) ok = ok && copyFile(from.filePath(name), to + QLatin1Char('/') + name);
    if (!ok) { if (error) *error = QStringLiteral("There is not enough free space on this tablet to unpack it."); return false; }
    here.insert(folder);
    return true;
}

bool Shelf::bringSound(const QString& id, QString* error)
{
    const QString folder = QStringLiteral("instruments/") + id;
    if (!bring(folder, error)) return false;
    QFile f(path(folder) + QStringLiteral("/instrument.txt"));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
    while (!f.atEnd())
    {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if ((line.startsWith(QLatin1String("samples ")) || line.startsWith(QLatin1String("strum ")))
            && !bring(QStringLiteral("instruments/") + line.section(QLatin1Char(' '), 1).trimmed(), error)) return false;
    }
    return true;
}
