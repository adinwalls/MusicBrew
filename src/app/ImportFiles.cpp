// MusicBrew - bringing audio and MIDI files into the song: the Import button, files dropped on the window, and files
// named on the command line. Reading happens on a thread of its own, so the screen never stops; the tracks are added when all is read.
#include "AppController.hpp"
#include "ConvertAudio.hpp"
#include "SunoInbox.hpp"
#if !defined(MB_TABLET)
#include "FileChooser.hpp"
#endif
#include "../engine/MidiFile.hpp"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QStandardPaths>
#include <QTimer>
#include <functional>

struct AppController::Imported
{
    struct File { QString path, title; bool midi = false, drums = false, suno = false; double tempo = 0.0; std::shared_ptr<const musicbrew::AudioClip> clip; };
    std::vector<File> files;
    std::vector<std::pair<QString, QString>> failed;                                       // its name, and why
    std::map<QString, std::shared_ptr<const musicbrew::Instrument>> sounds;                // what the MIDI files play
};

static bool isMidiFile(const QString& path)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == QLatin1String("mid") || ext == QLatin1String("midi") || ext == QLatin1String("smf") || ext == QLatin1String("kar")) return true;
    QFile f(path);                       // Android's file chooser does not always give a file its ending
    return f.open(QIODevice::ReadOnly) && f.read(4) == "MThd";
}

// Copies and conversions wait here until the song is saved, which puts them inside the song.
static QString importsFolder() { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/imports"); }

// The song they were for has long been saved or thrown away; a song that is waiting to be recovered may still need them.
void AppController::tidyImports()
{
    if (QFile::exists(autosaveFolder() + QStringLiteral("/project.json"))) return;
    const QDateTime old = QDateTime::currentDateTime().addDays(-7);
    for (const QFileInfo& f : QDir(importsFolder()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (f.lastModified() < old) QDir(f.filePath()).removeRecursively();
}

static QString freshPlace()
{
    static std::atomic<int> n { 0 };
    const QString dir = importsFolder() + QStringLiteral("/%1-%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(++n);
    return QDir().mkpath(dir) ? dir : QString();
}

#if defined(MB_TABLET)
// Android hands over a link into another app, not a file: it is copied out while MusicBrew may still read it.
static QString bringOver(const QString& link, QString& name, QString& error)
{
    name = QFileInfo(link).fileName();
    name.remove(QLatin1Char('/')); name.remove(QChar(0));
    while (name.startsWith(QLatin1Char('.'))) name.remove(0, 1);
    if (name.isEmpty()) name = QStringLiteral("Imported");
    if (name.size() > 120) name = name.left(100) + name.right(8);
    QFile in(link);
    if (!in.open(QIODevice::ReadOnly)) { error = QStringLiteral("it could not be opened. If it is in the cloud, check the internet connection"); return {}; }
    const QString dir = freshPlace(), to = dir + QLatin1Char('/') + name;
    QFile out(to);
    bool ok = !dir.isEmpty() && out.open(QIODevice::WriteOnly);
    QByteArray b(1 << 20, Qt::Uninitialized);
    qint64 all = 0;
    for (qint64 n; ok && (n = in.read(b.data(), b.size())) != 0; all += n)
    {
        if (n < 0) { error = QStringLiteral("it stopped arriving part of the way"); ok = false; }
        else if (all + n > (4ll << 30)) { error = QStringLiteral("it is too large"); ok = false; }
        else ok = out.write(b.constData(), n) == n;
    }
    ok = ok && out.flush();
    out.close();
    if (ok) return to;
    if (error.isEmpty()) error = QStringLiteral("it could not be copied. Is there enough free space on this tablet?");
    if (!dir.isEmpty()) QDir(dir).removeRecursively();
    return {};
}
#endif

void AppController::addAudioFiles(const QList<QUrl>& given)
{
    if (given.isEmpty()) return;
    if (taking || exporting) { say(QStringLiteral("Stop recording or exporting first, then import again.")); return; }
    if (loading) { say(QStringLiteral("Wait until this has finished loading, then import again.")); return; }
    QStringList from;
    for (const QUrl& u : given)
    {
        if (u.isLocalFile()) from << u.toLocalFile();
#if defined(MB_TABLET)
        else from << QString::fromUtf8(u.toEncoded());
#endif
    }
    if (from.isEmpty()) { say(QStringLiteral("Only files on this computer can be imported.")); return; }
    // A Suno zip is unpacked first, and comes back here as stems.
    if (!tablet() && std::any_of(from.begin(), from.end(), SunoInbox::isZip) && inbox->take(from)) return;

    loading = true; emit busyChanged();
    say(from.size() == 1 ? QStringLiteral("Importing…") : QStringLiteral("Importing %1 files…").arg(from.size()));
    if (loader.joinable()) loader.join();
    loader = std::thread([this, from, rate = engine.sampleRate()] {
        auto got = std::make_shared<Imported>();
        std::vector<Imported::File> files((size_t) from.size());
        std::vector<QString> why((size_t) from.size());
        std::mutex guard;
        std::atomic<int> next { 0 }, done { 0 };
        auto work = [&] {
            for (int i; (i = next.fetch_add(1)) < from.size(); )
            {
                auto& f = files[(size_t) i];
                QString& error = why[(size_t) i];
                QString path = from[i];
                f.title = QFileInfo(path).fileName();
#if defined(MB_TABLET)
                path = bringOver(path, f.title, error);
#endif
                if (error.isEmpty() && SunoInbox::isZip(path)) error = QStringLiteral("it is a .zip. Unpack it first, then import what is in it. A MusicBrew song in a .zip opens from Songs");
                if (error.isEmpty() && QFileInfo(path).isDir()) error = QStringLiteral("it is a folder");
                if (error.isEmpty() && isMidiFile(path))
                {
                    f.midi = true;
                    musicbrew::MidiSong midi; std::string bad;
                    if (!musicbrew::readMidiFile(path.toStdString(), midi, bad)) error = QString::fromStdString(bad);
                    f.suno = error.isEmpty() && musicbrew::fromSuno(midi); f.tempo = midi.tempo;
                    if (error.isEmpty()) for (const auto& part : midi.parts)      // read here rather than while the screen waits
                    {
                        f.drums = f.drums || part.drums();
                        const QString id = QLatin1String(part.sound());
                        { std::lock_guard<std::mutex> hold(guard); if (got->sounds.count(id)) continue; got->sounds[id] = nullptr; }
                        auto sound = readSound(id, rate, bad);
                        std::lock_guard<std::mutex> hold(guard);
                        got->sounds[id] = sound;
                    }
                }
                else if (error.isEmpty())
                {
                    std::string bad;
                    f.clip = musicbrew::AudioClip::load(path.toStdString(), rate, bad);
                    if (!f.clip && bad.find("30 minutes") == std::string::npos)
                    {   // M4A and other kinds MusicBrew does not read itself: made into a WAV, so the song opens everywhere
                        const QString dir = freshPlace(), wav = dir + QLatin1Char('/') + QFileInfo(path).completeBaseName() + QStringLiteral(".wav");
                        if (dir.isEmpty()) error = QStringLiteral("there is no room to convert it");
                        else if (convertToWav(path, wav, error)) { bad.clear(); f.clip = musicbrew::AudioClip::load(wav.toStdString(), rate, bad); path = wav; }
                        if (!f.clip && !dir.isEmpty()) QDir(dir).removeRecursively();
                    }
                    if (!f.clip && error.isEmpty()) error = QString::fromStdString(bad);
                }
                f.path = path;
                const int n = ++done;
                if (from.size() > 1) QMetaObject::invokeMethod(this, [this, n, all = from.size()] { if (loading) say(QStringLiteral("Importing… %1 of %2").arg(n).arg(all)); }, Qt::QueuedConnection);
            }
        };
        std::vector<std::thread> more;        // two on a tablet: each needs room for a whole file, several times over
        for (unsigned w = 1; w < std::min<unsigned>({ tablet() ? 2u : 6u, std::max(1u, std::thread::hardware_concurrency()), (unsigned) from.size() }); ++w) more.emplace_back(work);
        work();
        for (auto& w : more) w.join();
        for (size_t i = 0; i < files.size(); ++i)
            if (why[i].isEmpty()) got->files.push_back(std::move(files[i]));
            else got->failed.push_back({ files[i].title, why[i] });
        QMetaObject::invokeMethod(this, [this, got] {
            loading = false; emit busyChanged();
            addImported(got);
        }, Qt::QueuedConnection);
    });
}

void AppController::addImported(const std::shared_ptr<Imported>& got)
{
    if (taking || exporting) { QTimer::singleShot(500, this, [this, got] { addImported(got); }); return; }      // the take first
    if (library && !kits.count(QStringLiteral("big-rusty")) && std::any_of(got->files.begin(), got->files.end(), [](const auto& f) { return f.drums; }))
    {   // drums need their kit, which takes a few seconds the first time
        for (auto& f : got->files) f.drums = false;      // (asked for once)
        withKits({ QStringLiteral("big-rusty") }, [this, got] { addImported(got); });
        return;
    }
    QString note;
    for (const auto& [title, why] : got->failed)
        note += QStringLiteral(" Could not import “%1”: %2").arg(title, why) + (why.endsWith(QLatin1Char('.')) || why.endsWith(QLatin1Char('?')) ? QString() : QStringLiteral("."));

    for (const auto& [id, sound] : got->sounds) if (sound && !instruments.count(id)) instruments[id] = sound;
    const int had = (int) session.tracks.size();
    QStringList said, audio;
    QString keys;
    importOfferTracks.clear();
    std::vector<const Imported::File*> clips;
    for (const auto& f : got->files)
        if (f.midi) { if (!f.suno) { importMidi(f.path); said << msg; keys += importKeyNote; } }
        else { clips.push_back(&f); audio << f.path; }

    // Stems from Suno go in as one song: named, coloured together and tempo-matched.
    if (!clips.empty())
    {
        readAlready.clear();
        for (const auto* f : clips) readAlready[f->path] = f->clip;
        const bool suno = inbox->take(audio);
        readAlready.clear();
        if (suno) { said << msg; clips.clear(); }
    }
    if (!clips.empty())
    {
        const int room = 32 - (int) session.tracks.size(), left = std::max(0, (int) clips.size() - std::max(0, room));
        if (room > 0)
        {
            remember();
            const int firstNew = (int) session.tracks.size();
            for (const auto* f : clips) if (session.tracks.size() < 32) addClip(f->clip, "audio", 0.0, 0);
            const int added = (int) session.tracks.size() - firstNew;
            sessionChanged();
            setSelectedTrack(firstNew);
            said << (added == 1 ? QStringLiteral("Added “%1” as an audio track. Ctrl+Z takes it out again.").arg(QString::fromStdString(session.tracks.back().name))
                                : QStringLiteral("Added %1 audio tracks. Ctrl+Z takes them out again.").arg(added));
            // The first long file in an empty song sets the song's tempo and grid.
            // Suno's MIDI beside it knows the tempo; otherwise it is listened for.
            double told = 0.0;
            for (const auto& f : got->files) if (f.suno && f.tempo > 0.0) told = f.tempo;
            if (firstNew == 0 && told > 0.0)
            {
                session.tempo = std::clamp(std::round(told * 100.0) / 100.0, 40.0, 240.0); session.gridOffset = 0.0;
                emit tempoChanged(); sessionChanged();
                findSongKey(0);
            }
            else if (firstNew == 0 && clips[0]->clip->frames() > (long) (30.0 * engine.sampleRate())) { matchTempo(0); said << msg; }
        }
        if (left > 0) said << QStringLiteral("%1 file%2 did not fit: a song holds 32 tracks.").arg(left).arg(left == 1 ? QString() : QStringLiteral("s"));
    }
    for (const auto& f : got->files) if (f.midi && f.suno) { importMidi(f.path); said << msg; keys += importKeyNote; }      // after the audio it belongs under
    if (said.size() > 1 && got->files.size() > 1 && std::any_of(got->files.begin(), got->files.end(), [](const auto& f) { return f.midi; }))      // one line rather than one for every file
        said = QStringList { QStringLiteral("Added %1 tracks. Ctrl+Z takes them out again, one step at a time.").arg((int) session.tracks.size() - had) + keys };
    say((said.join(QLatin1Char(' ')) + note).trimmed());
    if (!importOfferTracks.empty()) { importOfferSaid = msg; emit messageChanged(); }
}

// ---------------- the Import button on a computer ----------------

#if defined(MB_TABLET)
void AppController::importFiles() {}          // SongPicker.qml opens Android's own file chooser instead
#else
void AppController::importFiles()
{
    if (taking || exporting) { say(QStringLiteral("Stop recording or exporting first, then import again.")); return; }
    if (!chooser)
    {
        chooser = new FileChooser(this);
        connect(chooser, &FileChooser::chosen, this, &AppController::addAudioFiles);
        connect(chooser, &FileChooser::missing, this, &AppController::listImportFiles);
    }
    chooser->open(QStringLiteral("Import audio or MIDI files"));
}
#endif

// Without the system's file chooser: the audio and MIDI files in the usual places, looked through a few folders deep, newest first.
void AppController::listImportFiles()
{
    struct Found { QString path; QDateTime when; QString where; };
    std::vector<Found> found;
    const QString home = QDir::homePath();
    const QStandardPaths::StandardLocation places[] = { QStandardPaths::DownloadLocation, QStandardPaths::MusicLocation, QStandardPaths::DesktopLocation, QStandardPaths::DocumentsLocation };
    const QStringList kinds { "wav", "wave", "flac", "ogg", "oga", "opus", "mp3", "aif", "aiff", "m4a", "aac", "mid", "midi", "smf", "kar" };
    QStringList seen;
    for (auto place : places)
    {
        const QString root = QStandardPaths::writableLocation(place);
        if (root.isEmpty() || root == home || seen.contains(root) || !QDir(root).exists()) continue;
        seen << root;
        std::function<void(const QString&, int)> look = [&](const QString& dir, int depth) {
            const QFileInfoList entries = QDir(dir).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable, QDir::Name);
            for (const QFileInfo& f : entries)
            {
                if (found.size() >= 500) return;
                if (f.isDir()) { if (depth < 3 && !f.fileName().startsWith(QLatin1Char('.')) && !f.fileName().endsWith(QLatin1String(".musicbrew"))) look(f.filePath(), depth + 1); }
                else if (kinds.contains(f.suffix().toLower())) found.push_back({ f.filePath(), f.lastModified(), QDir(home).relativeFilePath(f.path()) });
            }
        };
        look(root, 0);
    }
    std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.when > b.when; });
    QVariantList list;
    for (const auto& f : found)
        list.append(QVariantMap { { "uri", f.path }, { "name", QFileInfo(f.path).fileName() }, { "maker", f.where + QStringLiteral(" · ") + QLocale().toString(f.when.date(), QLocale::ShortFormat) } });
    sheet = { { "mode", QStringLiteral("choose") }, { "target", 3 }, { "list", list }, { "title", QStringLiteral("Import an audio or MIDI file") }, { "hint", QStringLiteral("Type to find a file") },
              { "empty", QStringLiteral("No audio or MIDI files were found in Downloads, Music, Desktop or Documents. You can also drag files onto the window from the Files app.") } };
    emit pluginsChanged();
}
