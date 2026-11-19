// MusicBrew - the bridge between the QML interface and the engine.
#include "AppController.hpp"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QFileInfo>
#include <QSettings>
#include <algorithm>
#include <cmath>
#include <map>
#include <thread>

AppController::AppController(bool startAudio, QObject* parent) : QObject(parent)
{
    QSettings s;
    isDark = s.value("theme/dark", true).toBool();
    isTouch = s.value("input/touch", false).toBool();
    session.tempo = s.value("transport/tempo", 120.0).toDouble();
    engine.setMetronome(s.value("transport/metronome", true).toBool());
    engine.setVolume(0.8f);   // master at unity: levels are set on the tracks (there is no master control for now)
    engine.prepare(48000.0);
    {
        std::string error;
        library = musicbrew::DrummerLibrary::load(QDir(QStringLiteral(MB_DRUMMER_DIR)).filePath("rock.txt").toStdString(), error);
        if (!library) say(QStringLiteral("The Drummer could not load its grooves: %1").arg(QString::fromStdString(error)));
    }
    sessionChanged();
    dirty = false;
    if (startAudio) output.start(48000, 256);

    // The interface polls the engine about 30 times a second; the audio thread never calls into Qt.
    connect(&timer, &QTimer::timeout, this, [this] {
        for (int c = 0; c < 2; ++c)
            level[c] = std::max((double) engine.takePeak(c), level[c] * 0.82);   // fast rise, smooth fall
        levels.clear();
        for (size_t i = 0; i < session.tracks.size(); ++i)
        {
            trackLevel[i] = std::max((double) session.tracks[i].shared->takePeak(), trackLevel[i] * 0.82);
            levels.append(trackLevel[i]);
        }
        kitLevelList.clear();
        if (selected >= 0 && selected < (int) session.tracks.size() && session.tracks[(size_t) selected].drums)
            for (int b = 0; b < musicbrew::kBuses; ++b)
            {
                kitLevel[b] = std::max((double) session.tracks[(size_t) selected].drums->takePeak(b), kitLevel[b] * 0.82);
                kitLevelList.append(kitLevel[b]);
            }
        engine.collectGarbage();   // free snapshots the audio thread has finished with
        emit tick();
    });
    timer.start(33);
}

AppController::~AppController()
{
    if (loader.joinable()) loader.join();
    output.stop();
}

void AppController::setPlaying(bool p)
{
    if (p == engine.isPlaying()) return;
    engine.setPlaying(p);
    emit playingChanged();
}

void AppController::setRecordArmed(bool a)
{
    if (a == armed) return;
    armed = a;
    emit recordArmedChanged();
}

void AppController::setTempo(double bpm)
{
    bpm = std::clamp(std::round(bpm), 40.0, 240.0);
    if (bpm == session.tempo) return;
    session.tempo = bpm;
    QSettings().setValue("transport/tempo", bpm);
    sessionChanged();
    emit tempoChanged();
}

void AppController::setMetronome(bool on)
{
    if (on == engine.getMetronome()) return;
    engine.setMetronome(on);
    markChanged();
    QSettings().setValue("transport/metronome", on);
    emit metronomeChanged();
}

void AppController::say(const QString& text) { msg = text; emit messageChanged(); }

void AppController::sessionChanged()
{
    markChanged();
    engine.publish(session.makeSnapshot(engine.sampleRate()));
    trackLevel.resize(session.tracks.size(), 0.0);
    const double spb = engine.sampleRate() * 60.0 / session.tempo;
    trackList.clear();
    for (const auto& t : session.tracks)
    {
        QVariantList regions;
        for (const auto& r : t.regions)
        {
            const double lengthBeats = std::min((double) r.clip->frames() / spb, musicbrew::Engine::kLoopBeats - r.startBeat);
            if (lengthBeats <= 0.0) continue;
            // Only the part of the clip that fits before the end of the cycle is drawn (and played).
            const long shown = std::min<long>(r.clip->frames(), (long) (lengthBeats * spb));
            const int n = std::clamp((int) (lengthBeats * 15.0 / 3.0), 8, 400);   // about one peak per 3 pixels
            QVariantList peaks;
            for (int i = 0; i < n; ++i)
            {
                const long a = shown * i / n, b = std::max(a + 1, shown * (i + 1) / n);
                float pk = 0.0f;
                for (long k = a; k < b; ++k) pk = std::max(pk, std::max(std::fabs(r.clip->left[(size_t) k]), std::fabs(r.clip->right[(size_t) k])));
                peaks.append(pk);
            }
            regions.append(QVariantMap { { "startBeat", r.startBeat }, { "lengthBeats", lengthBeats }, { "name", QString::fromStdString(r.clip->name) }, { "peaks", peaks } });
        }
        QVariantList kit;
        for (const auto& r : t.drumRegions)
        {
            if (!r.pattern) continue;
            const double lengthBeats = std::min(r.lengthBeats, musicbrew::Engine::kLoopBeats - r.startBeat);
            if (lengthBeats <= 0.0) continue;
            QVariantList hits;   // flat: beat, kit channel, velocity, ...
            for (double offset = 0.0; offset < lengthBeats; offset += std::max(1.0, r.pattern->lengthBeats))
                for (const auto& h : r.pattern->hits)
                    if (h.beat < r.pattern->lengthBeats && offset + h.beat < lengthBeats) { hits.append(offset + h.beat); hits.append(musicbrew::busOf(h.piece)); hits.append((double) h.velocity); }
            regions.append(QVariantMap { { "startBeat", r.startBeat }, { "lengthBeats", lengthBeats }, { "name", QString::fromStdString(r.pattern->name) }, { "hits", hits } });
        }
        if (t.drums)
            for (int b = 0; b < musicbrew::kBuses; ++b)
                kit.append(QVariantMap { { "name", b == musicbrew::BusPercussion ? percussionOf(t) : QString::fromLatin1(musicbrew::busName(b)) }, { "volume", (double) t.drums->gain[b].load() }, { "mute", t.drums->mute[b].load() } });
        trackList.append(QVariantMap { { "name", QString::fromStdString(t.name) }, { "kind", QString::fromStdString(t.kind) },
                                       { "volume", (double) t.shared->gain.load() }, { "mute", t.shared->mute.load() },
                                       { "solo", t.shared->solo.load() }, { "regions", regions },
                                       { "kitName", t.kit ? QString::fromStdString(t.kit->name) : QString() }, { "kit", kit } });
    }
    if (selected >= (int) session.tracks.size()) { selected = (int) session.tracks.size() - 1; emit selectedTrackChanged(); emit drummerChanged(); }
    emit tracksChanged();
}

bool AppController::addFile(const QString& path, const QString& kind, double startBeat, int repeatEveryBeats)
{
    std::string error;
    auto clip = musicbrew::AudioClip::load(path.toStdString(), engine.sampleRate(), error);
    if (!clip)
    {
        say(QStringLiteral("Could not load %1: %2").arg(QFileInfo(path).fileName(), QString::fromStdString(error)));
        return false;
    }
    musicbrew::Track t;
    t.name = clip->name;
    t.kind = kind.toStdString();
    if (repeatEveryBeats > 0)
        for (double b = startBeat; b < musicbrew::Engine::kLoopBeats; b += repeatEveryBeats) t.regions.push_back({ clip, b });
    else
        t.regions.push_back({ clip, startBeat });
    session.tracks.push_back(std::move(t));
    return true;
}

void AppController::addAudioFiles(const QList<QUrl>& files)
{
    int added = 0;
    for (const QUrl& u : files)
        if (u.isLocalFile() && session.tracks.size() < 32 && addFile(u.toLocalFile(), "audio", 0.0, 0)) ++added;
    if (added > 0) { say(added == 1 ? QStringLiteral("Added 1 track.") : QStringLiteral("Added %1 tracks.").arg(added)); sessionChanged(); }
}

void AppController::setSelectedTrack(int index)
{
    index = std::clamp(index, -1, (int) session.tracks.size() - 1);
    if (index == selected) return;
    selected = index;
    emit selectedTrackChanged();
    emit drummerChanged();
}

void AppController::loadDemo() { addDrummer(-1); }

void AppController::addDrummer(int drummerIndex)
{
    if (loading || !library) return;
    if (drummerIndex < 0)   // Dex: steady, and the first one the landing page shows playing
    {
        drummerIndex = 0;
        for (size_t i = 0; i < library->drummers.size(); ++i) if (library->drummers[i].name == "Dex") drummerIndex = (int) i;
    }
    auto create = [this, drummerIndex] {
        const auto list = library->groovesOf(drummerIndex, mood.toStdString());
        const auto all = library->groovesOf(drummerIndex, {});
        if (all.empty()) return;
        musicbrew::Track t;
        t.name = "Drummer"; t.kind = "drums";
        t.kit = kit; t.drums = std::make_shared<musicbrew::DrumShared>();
        t.groove = list.empty() ? all.front() : list.front();
        if (mood.isEmpty())   // start on the drummer's take of the most used mood, if they have one
            for (int g : all) if (library->grooves[(size_t) g].mood == library->moods.front()) { t.groove = g; break; }
        t.loudness = 0.5; t.complexity = 0.5;
        const bool first = std::none_of(session.tracks.begin(), session.tracks.end(), [](const musicbrew::Track& x) { return x.groove >= 0; });
        session.tracks.push_back(std::move(t));
        if (first && session.tracks.size() == 1)   // the drummer keeps time now; the song's tempo stays the song's
        {
            engine.setMetronome(false);
            emit metronomeChanged();
        }
        perform(session.tracks.back());
        setSelectedTrack((int) session.tracks.size() - 1);
        emit drummerChanged();
        say(QStringLiteral("%1 is on drums. Drag the pad to change how loud and how busy they play.").arg(QString::fromStdString(library->drummers[(size_t) drummerIndex].name)));
    };
    withKit(create);
}

void AppController::withKit(std::function<void()> then)
{
    if (kit) { then(); return; }
    if (loading) return;
    loading = true; emit busyChanged();
    say(QStringLiteral("Loading Big Rusty Drums…"));
    const QDir kits(QStringLiteral(MB_KITS_DIR));
    const std::vector<std::string> kitDirs { kits.filePath("big-rusty").toStdString(), kits.filePath("percussion").toStdString() };
    const double rate = engine.sampleRate();
    if (loader.joinable()) loader.join();
    // Decoding the kit takes a few seconds, so it happens off the interface thread.
    loader = std::thread([this, kitDirs, rate, then] {
        std::string error;
        auto k = musicbrew::DrumKit::load(kitDirs, rate, error);
        QMetaObject::invokeMethod(this, [this, k, error, then] {
            loading = false; emit busyChanged();
            if (!k) { say(QStringLiteral("Could not load the drum kit: %1").arg(QString::fromStdString(error))); return; }
            kit = k;
            then();
        }, Qt::QueuedConnection);
    });
}

// ---------------- songs ----------------

void AppController::markChanged() { if (!dirty) { dirty = true; emit songChanged(); } }
void AppController::setClean(const QString& songName) { name = songName; dirty = false; emit songChanged(); }

QString AppController::songsFolder() const
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::MusicLocation)).filePath(QStringLiteral("MusicBrew"));
}

QVariantList AppController::songs() const
{
    QVariantList out;
    const QDir dir(songsFolder());
    for (const QFileInfo& f : dir.entryInfoList({ QStringLiteral("*.musicbrew") }, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time))
    {
        const QFileInfo project(QDir(f.filePath()).filePath(QStringLiteral("project.json")));
        if (!project.exists()) continue;
        out.append(QVariantMap { { "name", f.completeBaseName() }, { "path", f.filePath() },
                                 { "when", project.lastModified().toString(QStringLiteral("d MMM yyyy, hh:mm")) } });
    }
    return out;
}

static QString cleanName(QString n)
{
    n = n.trimmed();
    for (QChar c : QStringLiteral("/\\:*?\"<>|")) n.remove(c);
    while (n.startsWith('.')) n.remove(0, 1);
    return n.left(80);
}

bool AppController::songExists(const QString& n) const
{
    return QDir(songsFolder()).exists(cleanName(n) + QStringLiteral(".musicbrew"));
}

void AppController::newSong()
{
    session.tracks.clear();
    session.tempo = 120.0;
    selected = -1;
    engine.setPlaying(false); engine.rewind();
    emit playingChanged(); emit tempoChanged(); emit selectedTrackChanged();
    sessionChanged();
    emit drummerChanged();
    setClean(QString());
    say(QStringLiteral("New song."));
}

bool AppController::saveSong(const QString& asName)
{
    const QString n = cleanName(asName.isEmpty() ? name : asName);
    if (n.isEmpty()) { say(QStringLiteral("Give the song a name to save it.")); return false; }
    if (!saveTo(QDir(songsFolder()).filePath(n + QStringLiteral(".musicbrew")))) return false;
    setClean(n);
    emit songsChanged();
    say(QStringLiteral("Saved “%1”.").arg(n));
    return true;
}

// A song is a folder: project.json, plus Audio/ holding a copy of every audio file it uses, so the
// song still opens after the originals are moved or deleted.
bool AppController::saveTo(const QString& folder)
{
    QDir dir(folder);
    if (!dir.mkpath(QStringLiteral("Audio"))) { say(QStringLiteral("Could not create %1").arg(folder)); return false; }
    const QString audioDir = dir.filePath(QStringLiteral("Audio"));
    std::map<std::string, QString> stored;     // source path -> file name inside Audio/
    auto store = [&](const std::string& source) -> QString {
        if (auto it = stored.find(source); it != stored.end()) return it->second;
        const QFileInfo src(QString::fromStdString(source));
        QString file = src.fileName();
        if (src.absolutePath() != QFileInfo(audioDir).absoluteFilePath())      // not already inside this song
        {
            for (int n = 2; ; ++n)
            {
                bool taken = false;
                for (const auto& [other, used] : stored) taken = taken || used == file;
                const QFileInfo there(QDir(audioDir).filePath(file));
                // the same name on disk is fine if it is the same file from an earlier save
                if (!taken && (!there.exists() || there.size() == src.size())) break;
                file = src.completeBaseName() + QStringLiteral(" %1.").arg(n) + src.suffix();
            }
            const QString target = QDir(audioDir).filePath(file);
            if (!QFile::exists(target) && !QFile::copy(src.filePath(), target)) return QString();
        }
        stored[source] = file;
        return file;
    };

    QJsonArray tracks;
    for (const auto& t : session.tracks)
    {
        QJsonObject o { { "name", QString::fromStdString(t.name) }, { "kind", QString::fromStdString(t.kind) },
                        { "volume", (double) t.shared->gain.load() }, { "mute", t.shared->mute.load() }, { "solo", t.shared->solo.load() } };
        QJsonArray regions;
        for (const auto& r : t.regions)
        {
            if (r.clip->path.empty()) continue;
            const QString file = store(r.clip->path);
            if (file.isEmpty()) { say(QStringLiteral("Could not copy %1 into the song.").arg(QString::fromStdString(r.clip->path))); return false; }
            regions.append(QJsonObject { { "file", file }, { "startBeat", r.startBeat } });
        }
        if (!regions.isEmpty()) o["regions"] = regions;
        if (t.groove >= 0 && library && t.drums)
        {
            QJsonArray kitLevels, kitMutes;
            for (int b = 0; b < musicbrew::kBuses; ++b) { kitLevels.append((double) t.drums->gain[b].load()); kitMutes.append(t.drums->mute[b].load()); }
            o["drummer"] = QJsonObject { { "style", QString::fromStdString(library->style) },
                                         { "groove", QString::fromStdString(library->grooves[(size_t) t.groove].id) },
                                         { "loudness", t.loudness }, { "complexity", t.complexity }, { "percussion", t.percussion },
                                         { "fills", t.style.fills }, { "swing", t.style.swing }, { "time", t.style.time },
                                         { "kitLevels", kitLevels }, { "kitMutes", kitMutes } };
        }
        tracks.append(o);
    }
    const QJsonObject root { { "format", "MusicBrew song" }, { "version", 1 }, { "tempo", session.tempo },
                             { "metronome", engine.getMetronome() }, { "selectedTrack", selected }, { "tracks", tracks } };
    QSaveFile out(dir.filePath(QStringLiteral("project.json")));    // written whole or not at all
    if (!out.open(QIODevice::WriteOnly) || out.write(QJsonDocument(root).toJson()) < 0 || !out.commit())
    {
        say(QStringLiteral("Could not write the song: %1").arg(out.errorString()));
        return false;
    }
    return true;
}

void AppController::openSong(const QString& path)
{
    if (loading) return;
    const QDir dir(path);
    QFile in(dir.filePath(QStringLiteral("project.json")));
    QJsonParseError parse {};
    const QJsonDocument doc = in.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.readAll(), &parse) : QJsonDocument();
    const QJsonObject root = doc.object();
    if (root.value("format").toString() != QLatin1String("MusicBrew song"))
    {
        say(QStringLiteral("%1 is not a MusicBrew song%2").arg(QFileInfo(path).fileName(), parse.error ? QStringLiteral(" (%1).").arg(parse.errorString()) : QStringLiteral(".")));
        return;
    }
    if (root.value("version").toInt() > 1) { say(QStringLiteral("This song was made with a newer MusicBrew.")); return; }
    const QJsonArray tracks = root.value("tracks").toArray();
    bool needsKit = false;
    for (const auto& v : tracks) needsKit = needsKit || v.toObject().contains("drummer");

    auto build = [this, root, tracks, dir, path] {
        std::vector<musicbrew::Track> made;
        std::map<QString, std::shared_ptr<const musicbrew::AudioClip>> clips;
        QStringList problems;
        for (const auto& v : tracks)
        {
            const QJsonObject o = v.toObject();
            musicbrew::Track t;
            t.name = o.value("name").toString().toStdString();
            t.kind = o.value("kind").toString("audio").toStdString();
            t.shared->gain.store((float) std::clamp(o.value("volume").toDouble(0.8), 0.0, 1.0));
            t.shared->mute.store(o.value("mute").toBool()); t.shared->solo.store(o.value("solo").toBool());
            for (const auto& rv : o.value("regions").toArray())
            {
                const QJsonObject r = rv.toObject();
                const QString file = QFileInfo(r.value("file").toString()).fileName();   // never outside the song's Audio folder
                if (!clips.count(file))
                {
                    std::string error;
                    clips[file] = musicbrew::AudioClip::load(dir.filePath(QStringLiteral("Audio/") + file).toStdString(), engine.sampleRate(), error);
                    if (!clips[file]) problems << QStringLiteral("%1 (%2)").arg(file, QString::fromStdString(error));
                }
                if (clips[file]) t.regions.push_back({ clips[file], std::max(0.0, r.value("startBeat").toDouble()) });
            }
            if (o.contains("drummer"))
            {
                const QJsonObject d = o.value("drummer").toObject();
                const std::string id = d.value("groove").toString().toStdString();
                for (size_t g = 0; library && g < library->grooves.size(); ++g) if (library->grooves[g].id == id) t.groove = (int) g;
                if (t.groove < 0 || !kit) { problems << QStringLiteral("the groove of “%1”").arg(QString::fromStdString(t.name)); continue; }
                t.kit = kit; t.drums = std::make_shared<musicbrew::DrumShared>();
                t.loudness = std::clamp(d.value("loudness").toDouble(0.5), 0.0, 1.0);
                t.complexity = std::clamp(d.value("complexity").toDouble(0.5), 0.0, 1.0);
                t.percussion = d.value("percussion").toBool();
                t.style.fills = std::clamp(d.value("fills").toDouble(0.5), 0.0, 1.0);
                t.style.swing = std::clamp(d.value("swing").toDouble(0.0), 0.0, 1.0);
                t.style.time = std::clamp(d.value("time").toInt(0), -1, 1);
                const QJsonArray levels = d.value("kitLevels").toArray(), mutes = d.value("kitMutes").toArray();
                for (int b = 0; b < musicbrew::kBuses; ++b)
                {
                    if (b < levels.size()) t.drums->gain[b].store((float) std::clamp(levels[b].toDouble(0.8), 0.0, 1.0));
                    if (b < mutes.size()) t.drums->mute[b].store(mutes[b].toBool());
                }
                t.drumRegions = { { library->perform(t.groove, t.loudness, t.complexity, (int) (musicbrew::Engine::kLoopBeats / 4), t.percussion, t.style), 0.0, musicbrew::Engine::kLoopBeats } };
            }
            made.push_back(std::move(t));
        }
        engine.setPlaying(false); engine.rewind();
        session.tracks = std::move(made);
        session.tempo = std::clamp(std::round(root.value("tempo").toDouble(120.0)), 40.0, 240.0);
        engine.setMetronome(root.value("metronome").toBool(true));
        selected = -1;
        emit playingChanged(); emit tempoChanged(); emit metronomeChanged();
        sessionChanged();
        setSelectedTrack(std::clamp(root.value("selectedTrack").toInt(-1), -1, (int) session.tracks.size() - 1));
        emit selectedTrackChanged(); emit drummerChanged();
        const QFileInfo info(path);
        // A song in the songs folder keeps its name; one opened from elsewhere is saved as a new song.
        setClean(QFileInfo(info.absolutePath()) == QFileInfo(songsFolder()) ? info.completeBaseName() : QString());
        if (name.isEmpty() && !session.tracks.empty()) markChanged();
        say(problems.isEmpty() ? QStringLiteral("Opened “%1”.").arg(info.completeBaseName())
                               : QStringLiteral("Opened “%1”, but could not load: %2.").arg(info.completeBaseName(), problems.join(QStringLiteral(", "))));
    };
    if (needsKit) withKit(build); else build();
}

musicbrew::Track* AppController::drummerTrack()
{
    if (!library || selected < 0 || selected >= (int) session.tracks.size()) return nullptr;
    auto& t = session.tracks[(size_t) selected];
    return t.groove >= 0 ? &t : nullptr;
}
const musicbrew::Track* AppController::drummerTrack() const { return const_cast<AppController*>(this)->drummerTrack(); }

void AppController::perform(musicbrew::Track& t)
{
    if (!library || t.groove < 0) return;
    t.drumRegions = { { library->perform(t.groove, t.loudness, t.complexity, (int) (musicbrew::Engine::kLoopBeats / 4), t.percussion, t.style), 0.0, musicbrew::Engine::kLoopBeats } };
    sessionChanged();
}

int AppController::drummer() const { auto* t = drummerTrack(); return t ? library->grooves[(size_t) t->groove].drummer : -1; }

QVariantList AppController::drummers() const
{
    QVariantList out;
    if (!library) return out;
    for (size_t i = 0; i < library->drummers.size(); ++i)
    {
        const auto& d = library->drummers[i];
        out.append(QVariantMap { { "name", QString::fromStdString(d.name) }, { "about", QString::fromStdString(d.about) },
                                 { "count", (int) library->groovesOf((int) i, mood.toStdString()).size() } });
    }
    return out;
}

QStringList AppController::moods() const
{
    QStringList out;
    if (library) for (const auto& m : library->moods) out.append(QString::fromStdString(m));
    return out;
}

QVariantList AppController::moodList() const
{
    QVariantList out;
    if (!library) return out;
    const int d = drummer();
    auto count = [&](const std::string& m) { return d < 0 ? 0 : (int) library->groovesOf(d, m).size(); };
    out.append(QVariantMap { { "name", QString() }, { "count", count({}) } });
    for (const auto& m : library->moods) out.append(QVariantMap { { "name", QString::fromStdString(m) }, { "count", count(m) } });
    return out;
}

void AppController::setMoodFilter(const QString& m)
{
    if (m == mood) return;
    mood = m;
    emit drummerChanged();
}

QVariantList AppController::grooves() const
{
    QVariantList out;
    const int d = drummer();
    if (d < 0) return out;
    // Grooves are named after Adin's moods; repeats of a name are numbered.
    std::map<std::string, int> seen, total;
    for (int g : library->groovesOf(d, {})) ++total[library->grooves[(size_t) g].mood];
    for (int g : library->groovesOf(d, {}))
    {
        const auto& gr = library->grooves[(size_t) g];
        const int n = ++seen[gr.mood];
        if (!mood.isEmpty() && QString::fromStdString(gr.mood) != mood) continue;
        QString title = gr.mood.empty() ? QStringLiteral("Groove") : QString::fromStdString(gr.mood);
        if (total[gr.mood] > 1) title += QStringLiteral(" %1").arg(n);
        out.append(QVariantMap { { "index", g }, { "title", title }, { "bpm", std::round(gr.bpm) } });
    }
    return out;
}


void AppController::pickDrummer(int index)
{
    auto* t = drummerTrack();
    if (!t || index < 0 || index >= (int) library->drummers.size()) return;
    auto list = library->groovesOf(index, mood.toStdString());
    if (list.empty()) list = library->groovesOf(index, {});
    if (list.empty()) return;
    // Keep the same mood if this drummer has it.
    const std::string current = library->grooves[(size_t) t->groove].mood;
    int pick = list.front();
    for (int g : list) if (library->grooves[(size_t) g].mood == current) { pick = g; break; }
    t->groove = pick;
    perform(*t);
    emit drummerChanged();
    say(QStringLiteral("%1 is on drums: %2.").arg(QString::fromStdString(library->drummers[(size_t) index].name), QString::fromStdString(library->drummers[(size_t) index].about).toLower()));
}

void AppController::pickGroove(int index)
{
    auto* t = drummerTrack();
    if (!t || index < 0 || index >= (int) library->grooves.size() || index == t->groove) return;
    t->groove = index;
    perform(*t);
    emit drummerChanged();
}

void AppController::setDrumPad(double loudness, double complexity)
{
    auto* t = drummerTrack();
    if (!t) return;
    loudness = std::clamp(loudness, 0.0, 1.0); complexity = std::clamp(complexity, 0.0, 1.0);
    if (loudness == t->loudness && complexity == t->complexity) return;
    t->loudness = loudness; t->complexity = complexity;
    perform(*t);
    emit drummerChanged();
}

void AppController::setDrumPercussion(bool on)
{
    auto* t = drummerTrack();
    if (!t || t->percussion == on) return;
    t->percussion = on;
    perform(*t);
    emit drummerChanged();
}

QString AppController::percussionOf(const musicbrew::Track& t) const
{
    if (!library || t.groove < 0) return QStringLiteral("Percussion");
    QString p = QString::fromStdString(library->drummers[(size_t) library->grooves[(size_t) t.groove].drummer].percussion);
    return p.isEmpty() ? QStringLiteral("Percussion") : p.left(1).toUpper() + p.mid(1);
}

QString AppController::percussionName() const { auto* t = drummerTrack(); return t ? percussionOf(*t) : QString(); }

void AppController::setDrumFills(double v)
{
    auto* t = drummerTrack();
    v = std::clamp(v, 0.0, 1.0);
    if (!t || v == t->style.fills) return;
    t->style.fills = v; perform(*t); emit drummerChanged();
}

void AppController::setDrumSwing(double v)
{
    auto* t = drummerTrack();
    v = std::clamp(v, 0.0, 1.0);
    if (!t || v == t->style.swing) return;
    t->style.swing = v; perform(*t); emit drummerChanged();
}

void AppController::setDrumTime(int v)
{
    auto* t = drummerTrack();
    v = std::clamp(v, -1, 1);
    if (!t || v == t->style.time) return;
    t->style.time = v; perform(*t); emit drummerChanged();
}

QString AppController::grooveTitle() const
{
    const int g = groove();
    for (const QVariant& v : grooves()) if (v.toMap()["index"].toInt() == g) return v.toMap()["title"].toString();
    return g >= 0 && library ? QString::fromStdString(library->grooves[(size_t) g].mood.empty() ? std::string("Groove") : library->grooves[(size_t) g].mood) : QString();
}

int AppController::grooveNumber() const
{
    const QVariantList list = grooves();
    for (int i = 0; i < list.size(); ++i) if (list[i].toMap()["index"].toInt() == groove()) return i + 1;
    return 0;
}

void AppController::stepGroove(int step)
{
    const QVariantList list = grooves();
    if (list.isEmpty()) return;
    const int at = grooveNumber() - 1;
    const int next = at < 0 ? 0 : ((at + step) % (int) list.size() + (int) list.size()) % (int) list.size();
    pickGroove(list[next].toMap()["index"].toInt());
}


void AppController::setKitVolume(int track, int channel, double v)
{
    if (track < 0 || track >= (int) session.tracks.size() || channel < 0 || channel >= musicbrew::kBuses || !session.tracks[(size_t) track].drums) return;
    v = std::clamp(v, 0.0, 1.0);
    session.tracks[(size_t) track].drums->gain[channel].store((float) v);
    QVariantMap m = trackList[track].toMap(); QVariantList kit = m["kit"].toList();
    QVariantMap c = kit[channel].toMap(); c["volume"] = v; kit[channel] = c; m["kit"] = kit; trackList[track] = m;
    markChanged();
    emit tracksChanged();
}

void AppController::setKitMute(int track, int channel, bool on)
{
    if (track < 0 || track >= (int) session.tracks.size() || channel < 0 || channel >= musicbrew::kBuses || !session.tracks[(size_t) track].drums) return;
    session.tracks[(size_t) track].drums->mute[channel].store(on);
    QVariantMap m = trackList[track].toMap(); QVariantList kit = m["kit"].toList();
    QVariantMap c = kit[channel].toMap(); c["mute"] = on; kit[channel] = c; m["kit"] = kit; trackList[track] = m;
    markChanged();
    emit tracksChanged();
}

void AppController::loadStemsDemo()
{
    session.tracks.clear();
    const QDir dir(QStringLiteral(MB_DEMO_DIR));
    const char* parts[][2] = { { "drums_kick.flac", "Kick" }, { "drums_snare.flac", "Snare" }, { "drums_hihat.flac", "Hi-hat" }, { "drums_toms.flac", "Toms" } };
    int ok = 0;
    for (const auto& p : parts)
        if (addFile(dir.filePath(QLatin1String(p[0])), "drums", 0.0, 16)) { session.tracks.back().name = p[1]; ++ok; }   // 4 bars, repeated
    if (ok > 0)
    {
        session.tempo = 110.0;                      // the demo was played at 110 BPM
        engine.setMetronome(false);
        emit tempoChanged(); emit metronomeChanged();
        say(QStringLiteral("Demo loaded: four drum tracks at 110 BPM. Audio does not stretch yet, so keep the tempo at 110."));
    }
    sessionChanged();
}

void AppController::removeTrack(int index)
{
    if (index < 0 || index >= (int) session.tracks.size()) return;
    session.tracks.erase(session.tracks.begin() + index);
    trackLevel.erase(trackLevel.begin() + index);
    sessionChanged();
    emit drummerChanged();
}

void AppController::setTrackVolume(int index, double v)
{
    if (index < 0 || index >= (int) session.tracks.size()) return;
    session.tracks[(size_t) index].shared->gain.store((float) std::clamp(v, 0.0, 1.0));
    QVariantMap m = trackList[index].toMap(); m["volume"] = std::clamp(v, 0.0, 1.0); trackList[index] = m;
    markChanged();
    emit tracksChanged();
}

void AppController::setTrackMute(int index, bool on)
{
    if (index < 0 || index >= (int) session.tracks.size()) return;
    session.tracks[(size_t) index].shared->mute.store(on);
    QVariantMap m = trackList[index].toMap(); m["mute"] = on; trackList[index] = m;
    markChanged();
    emit tracksChanged();
}

void AppController::setTrackSolo(int index, bool on)
{
    if (index < 0 || index >= (int) session.tracks.size()) return;
    session.tracks[(size_t) index].shared->solo.store(on);
    QVariantMap m = trackList[index].toMap(); m["solo"] = on; trackList[index] = m;
    markChanged();
    emit tracksChanged();
}

void AppController::setVolume(double v)
{
    v = std::clamp(v, 0.0, 1.0);
    if (v == engine.getVolume()) return;
    engine.setVolume((float) v);
    QSettings().setValue("mixer/volume", v);
    emit volumeChanged();
}

void AppController::setDark(bool d)
{
    if (d == isDark) return;
    isDark = d;
    QSettings().setValue("theme/dark", d);
    emit darkChanged();
}

void AppController::setTouch(bool t)
{
    if (t == isTouch) return;
    isTouch = t;
    QSettings().setValue("input/touch", t);
    emit touchChanged();
}

QString AppController::positionText() const
{
    const double b = engine.positionBeats();
    const int bar = (int) (b / 4.0), beat = (int) std::fmod(b, 4.0), tick = (int) (std::fmod(b, 1.0) * 4.0);
    return QStringLiteral("%1.%2.%3").arg(bar + 1, 3, 10, QLatin1Char('0')).arg(beat + 1).arg(tick + 1);
}

QString AppController::audioStatus() const
{
    if (!output.running())
        return output.error().empty() ? QStringLiteral("Audio off") : QString::fromStdString(output.error());
    QString s = QStringLiteral("PipeWire · %1 · %2 kHz").arg(QString::fromStdString(output.state())).arg(output.sampleRate() / 1000.0, 0, 'g', 3);
    if (output.bufferFrames() > 0)
        s += QStringLiteral(" · %1 frames (%2 ms)").arg(output.bufferFrames()).arg(1000.0 * output.bufferFrames() / output.sampleRate(), 0, 'f', 1);
    s += QStringLiteral(" · dropouts %1").arg(output.dropouts());
    return s;
}
