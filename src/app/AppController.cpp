// MusicBrew - the bridge between the QML interface and the engine.
#include "AppController.hpp"
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <algorithm>
#include <cmath>

AppController::AppController(bool startAudio, QObject* parent) : QObject(parent)
{
    QSettings s;
    isDark = s.value("theme/dark", true).toBool();
    isTouch = s.value("input/touch", false).toBool();
    session.tempo = s.value("transport/tempo", 120.0).toDouble();
    engine.setMetronome(s.value("transport/metronome", true).toBool());
    engine.setVolume((float) s.value("mixer/volume", 0.8).toDouble());
    engine.prepare(48000.0);
    sessionChanged();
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
        engine.collectGarbage();   // free snapshots the audio thread has finished with
        emit tick();
    });
    timer.start(33);
}

AppController::~AppController() { output.stop(); }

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
    QSettings().setValue("transport/metronome", on);
    emit metronomeChanged();
}

void AppController::say(const QString& text) { msg = text; emit messageChanged(); }

void AppController::sessionChanged()
{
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
        trackList.append(QVariantMap { { "name", QString::fromStdString(t.name) }, { "kind", QString::fromStdString(t.kind) },
                                       { "volume", (double) t.shared->gain.load() }, { "mute", t.shared->mute.load() },
                                       { "solo", t.shared->solo.load() }, { "regions", regions } });
    }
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

void AppController::loadDemo()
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
}

void AppController::setTrackVolume(int index, double v)
{
    if (index < 0 || index >= (int) session.tracks.size()) return;
    session.tracks[(size_t) index].shared->gain.store((float) std::clamp(v, 0.0, 1.0));
    QVariantMap m = trackList[index].toMap(); m["volume"] = std::clamp(v, 0.0, 1.0); trackList[index] = m;
    emit tracksChanged();
}

void AppController::setTrackMute(int index, bool on)
{
    if (index < 0 || index >= (int) session.tracks.size()) return;
    session.tracks[(size_t) index].shared->mute.store(on);
    QVariantMap m = trackList[index].toMap(); m["mute"] = on; trackList[index] = m;
    emit tracksChanged();
}

void AppController::setTrackSolo(int index, bool on)
{
    if (index < 0 || index >= (int) session.tracks.size()) return;
    session.tracks[(size_t) index].shared->solo.store(on);
    QVariantMap m = trackList[index].toMap(); m["solo"] = on; trackList[index] = m;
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
