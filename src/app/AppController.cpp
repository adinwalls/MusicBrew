// MusicBrew - the bridge between the QML interface and the engine.
#include "../engine/Tempo.hpp"
#include "../engine/Guess.hpp"
#include "../plugins/Lv2Host.hpp"
#include <QCoreApplication>
#include <QGuiApplication>
#include <QCursor>
#include "../engine/Align.hpp"
#include <QEventLoop>
#include "AppController.hpp"
#if defined(MB_TABLET)
#include "ConvertAudio.hpp"
#include "Share.hpp"
#endif
#include "Updater.hpp"
#if defined(MB_TABLET)
#include "../../android/BringSong.hpp"
#include "../../android/Shelf.hpp"
#endif
#include "../engine/Suno.hpp"
#include "../engine/MidiFile.hpp"
#include <array>
#include <QDateTime>
#include <QLocale>
#include <QDir>
#include <sndfile.h>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QRandomGenerator>
#include <algorithm>
#include <cmath>
#include <map>
#include <thread>

static std::shared_ptr<const musicbrew::Instrument> loadSound(const QString& id, double rate, std::string& error);
#if defined(MB_TABLET)
#include "Microphone.hpp"
static const QString kNoMicrophone = QStringLiteral("Android does not let MusicBrew use the microphone. Allow it in Android's settings: Apps, MusicBrew, Permissions.");
static bool hearsItself() { return !Microphone::headphones(); }
#else
static bool hearsItself() { return false; }
#endif

// Where the kits, grooves and demo live: beside an installed program (/usr/bin/musicbrew finds /usr/share/musicbrew),
// or in the source folder when run straight from a build.
// On a tablet they are inside the .apk, and are copied out when they are wanted (android/Shelf.hpp).
static QDir sharedFolder(const char* name, const char* inSource)
{
#if defined(MB_TABLET)
    Q_UNUSED(inSource)
    Shelf::bring(QLatin1String(name));
    return QDir(Shelf::path(QLatin1String(name)));
#endif
    const QDir installed(QCoreApplication::applicationDirPath() + QStringLiteral("/../share/musicbrew/") + QLatin1String(name));
    return installed.exists() ? installed : QDir(QString::fromUtf8(inSource));
}


AppController::AppController(bool startAudio, QObject* parent) : QObject(parent)
{
    // Dropbox: songs go up when saved and come down when they have changed elsewhere.
    updater = new Updater(this);
    inbox = new SunoInbox(this);
    connect(inbox, &SunoInbox::addWanted, this, &AppController::addSunoStems);
#if defined(MB_TABLET)
    songsDir = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("Songs"));     // the app's own space: Android lets it keep whole folders only there
#else
    songsDir = QSettings().value("songs/folder").toString();
#endif
    if (songsDir.isEmpty() || !QDir().mkpath(songsDir))      // not chosen yet, or the chosen one is gone (a drive not plugged in)
        songsDir = QDir(QStandardPaths::writableLocation(QStandardPaths::MusicLocation)).filePath(QStringLiteral("MusicBrew"));
    QDir().mkpath(songsFolder());
    cloud = new Dropbox(songsFolder(), this);
    connect(cloud, &Dropbox::songsChanged, this, &AppController::songsChanged);
    connect(this, &AppController::songChanged, cloud, [this] { cloud->setOpenSong(name, dirty); });
    connect(cloud, &Dropbox::songFetched, this, [this](const QString& n, bool ok) {
        if (ok) openSong(QDir(songsFolder()).filePath(n + QStringLiteral(".musicbrew")));
        else say(QStringLiteral("Could not download “%1”: %2").arg(n, cloud->status()));
    });
    connect(cloud, &Dropbox::songUpdated, this, [this](const QString& n) {      // a newer version of the open song arrived
        if (n.compare(name, Qt::CaseInsensitive) != 0 || dirty || taking) return;
        openSong(QDir(songsFolder()).filePath(name + QStringLiteral(".musicbrew")));
        say(QStringLiteral("“%1” was changed on another computer. This is the newer version from Dropbox.").arg(n));
    });
    connect(cloud, &Dropbox::conflictKept, this, [this](const QString& n, const QString& copy) {
        emit songsChanged();
        say(QStringLiteral("“%1” was changed here and on another computer. Both are kept: the other one is “%2”.").arg(n, copy));
    });
    QTimer::singleShot(1500, cloud, &Dropbox::syncNow);
    tidyImports();
    connect(&autosaveTimer, &QTimer::timeout, this, &AppController::autosave);
    followTimer.setSingleShot(true); followTimer.setInterval(450);
    connect(&followTimer, &QTimer::timeout, this, &AppController::followTempo);
    autosaveTimer.start(qEnvironmentVariableIsSet("MB_AUTOSAVE_MS") ? qEnvironmentVariableIntValue("MB_AUTOSAVE_MS") : 30000);
    QSettings s;
    isDark = s.value("theme/dark", true).toBool();
    isTouch = tablet() || s.value("input/touch", false).toBool();
    session.tempo = s.value("transport/tempo", 120.0).toDouble();
    engine.setMetronome(s.value("transport/metronome", true).toBool());
    engine.setVolume(0.8f);   // master at unity: levels are set on the tracks (there is no master control for now)
    engine.prepare(48000.0);
    engine.setMasterStrip(musicbrew::makeMasterStrip(48000.0, musicbrew::Engine::kMaxBlock));   // console bus, tape and the Space reverb
    {
        std::string error;
        const QDir grooves = sharedFolder("drummer", MB_DRUMMER_DIR);
        library = musicbrew::DrummerLibrary::loadAll({ grooves.filePath("rock.txt").toStdString(), grooves.filePath("hiphop.txt").toStdString(), grooves.filePath("pop.txt").toStdString() }, error);
        if (!library) say(QStringLiteral("The Drummer could not load its grooves: %1").arg(QString::fromStdString(error)));
    }
    sessionChanged();
    dirty = false;
    midi.start([this](int note, int velocity) { midiIn(note, velocity); });
    output.setInputTarget(s.value("audio/input").toString().toStdString());
    bufferFrames = std::clamp(QSettings().value("audio/buffer", 256).toInt(), 64, 2048);
    if (startAudio) output.start(48000, bufferFrames);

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
        // Drive lights: quick up, slow down, so a hot moment stays readable.
        mHeat = std::max((double) engine.takeMasterHeat(), mHeat * 0.95);
        mLimited = std::max((double) engine.takeLimited(), mLimited * 0.9);
        if (const int sec = sectionIndex(); sec != sectionSeen) { sectionSeen = sec; emit drummerChanged(); }      // the playhead moved into another section
        if ((int) output.inputs().size() != inputsSeen) { inputsSeen = (int) output.inputs().size(); emit inputsChanged(); }     // an interface was plugged in or pulled out
        heats.clear(); trackHeat.resize(session.tracks.size(), 0.0);
        for (size_t i = 0; i < session.tracks.size(); ++i)
        {
            auto& sh = *session.tracks[i].shared;
            trackHeat[i] = std::max(sh.strip && sh.strip->drive && sh.drive.load() > 0.001f ? (double) sh.strip->drive->takeHeat() : 0.0, trackHeat[i] * 0.95);
            heats.append(trackHeat[i]);
        }
        kitLevelList.clear();
        if (selected >= 0 && selected < (int) session.tracks.size() && session.tracks[(size_t) selected].drums)
            for (int b = 0; b < musicbrew::kBuses; ++b)
            {
                kitLevel[b] = std::max((double) session.tracks[(size_t) selected].drums->takePeak(b), kitLevel[b] * 0.82);
                kitLevelList.append(kitLevel[b]);
            }
        // Recording: drain what the input has captured; when the engine stops, turn it into a region.
        inLevel = std::max((double) engine.takeInputPeak(), inLevel * 0.82);
        if (midi.changes() != midiSeen)      // a keyboard was plugged in or pulled out
        {
            midiSeen = midi.changes(); emit midiChanged();
            if (tablet())
            {
                const auto names = midi.keyboards();
                say(names.empty() ? QStringLiteral("The MIDI keyboard was unplugged.")
                                  : QStringLiteral("“%1” is ready. %2").arg(QString::fromStdString(names.back()), instrumentTrack() ? QStringLiteral("It plays the selected track.") : QStringLiteral("Tap Instruments to add something for it to play.")));
            }
        }
        {
            std::lock_guard<std::mutex> hold(liveLock);
            if (heldChanged)
            {
                heldChanged = false; heldList.clear();
                for (int n = 0; n < 128; ++n) if (heldNow[n]) heldList.append(n);
                QMetaObject::invokeMethod(this, &AppController::heldNotesChanged, Qt::QueuedConnection);
            }
        }
        if (noteTaking)
        {
            if (wasCountingIn && !engine.isCountingIn()) countInEnded = std::chrono::steady_clock::now();
            wasCountingIn = engine.isCountingIn();
            if (engine.isPlaying()) takeEndBeat = std::max(takeEndBeat, engine.positionBeats());
        }
        if (taking)
        {
            float l[8192], r[8192];
            for (size_t n; (n = engine.readCaptured(l, r, 8192)) > 0;) { takeL.insert(takeL.end(), l, l + n); takeR.insert(takeR.end(), r, r + n); }
            if (!engine.isPlaying()) finishTake(); else growForTake();
        }
        if (wasPlaying != engine.isPlaying()) { wasPlaying = engine.isPlaying(); emit playingChanged(); }   // the engine stops itself at the end of a take
        engine.collectGarbage();   // free snapshots the audio thread has finished with
        {
            const auto* t = effectTrack();
            const auto* rider = t ? dynamic_cast<const musicbrew::LevelInsert*>(t->level.get()) : nullptr;
            auto* comp = t ? dynamic_cast<musicbrew::CompInsert*>(const_cast<musicbrew::Insert*>(t->comp.get())) : nullptr;
            rideNow = rider && rider->enabled.load() ? rider->rideDb() : 0.0;
            auto* ampFx = t ? dynamic_cast<musicbrew::AmpInsert*>(const_cast<musicbrew::Insert*>(t->amp.get())) : nullptr;
            const bool ampOn = ampFx && ampFx->enabled.load();
            heatNow = std::max(ampOn ? (double) ampFx->takeHeat() : 0.0, heatNow * 0.8);
            heatGuitar = std::max(ampOn ? (double) ampFx->takeHeatOf(0) : 0.0, heatGuitar * 0.8);
            heatBass = std::max(ampOn ? (double) ampFx->takeHeatOf(1) : 0.0, heatBass * 0.8);
            compNow = std::min(comp && comp->enabled.load() ? (double) comp->takeReduction() : 0.0, compNow * 0.85);
            for (auto& tr : session.tracks) if (auto* lv = dynamic_cast<musicbrew::LevelInsert*>(tr.level.get())) lv->collect();
        }
        if (++autoTicks >= 3)       // controls that follow a line: the faders and knobs on screen keep up, ten times a second
        {
            autoTicks = 0;
            bool moved = false, knobs = false;
            for (int i = 0; i < (int) session.tracks.size() && i < trackList.size(); ++i)
            {
                const auto& t = session.tracks[(size_t) i];
                bool any = false;
                for (const auto& l : t.automation) if (!l.points.empty()) { any = true; if (l.chain >= 0 && i == selected) knobs = true; }
                if (!any) continue;
                QVariantMap m = trackList[i].toMap();
                const double g = t.shared->gain.load(), pn = t.shared->pan.load(), sd = t.shared->send.load();
                if (m.value("volume").toDouble() != g || m.value("pan").toDouble() != pn || m.value("send").toDouble() != sd)
                { m["volume"] = g; m["pan"] = pn; m["send"] = sd; trackList[i] = m; moved = true; }
            }
            if (moved) emit tracksChanged();
            if (knobs && engine.isPlaying()) emit rackValuesChanged();
        }
        idlePlugins();
        emit tick();
    });
    timer.start(33);
    chordTimer.setSingleShot(true);
    connect(&chordTimer, &QTimer::timeout, this, &AppController::playQueuedChord);
    connect(this, &AppController::chordsChanged, this, &AppController::fittingChordsChanged);
    connect(this, &AppController::keyChanged, this, &AppController::fittingChordsChanged);
    connect(this, &AppController::drummerChanged, this, &AppController::feelChanged);
    connect(this, &AppController::effectChanged, this, &AppController::rackValuesChanged);
    drumTimer.setSingleShot(true); drumDrawTimer.setSingleShot(true);
    connect(&drumTimer, &QTimer::timeout, this, [this] { performNow(); engine.publish(session.makeSnapshot(engine.sampleRate())); });
    connect(&drumDrawTimer, &QTimer::timeout, this, [this] { sessionChanged(); });
    connect(this, &AppController::selectedTrackChanged, this, [this] {
        if (!sheet.isEmpty() && sheet.value("target").toInt() == 0) sheet.clear();     // the sheet was about the track that was selected
        emit pluginsChanged(); emit pluginValuesChanged();
    });
}

AppController::~AppController()
{
    if (loader.joinable()) loader.join();
    if (chordLoader.joinable()) chordLoader.join();
    midi.stop();
    output.stop();
    for (auto& p : shownPlugins) static_cast<musicbrew::Lv2Insert*>(p.get())->closeWindow();
    QDir(autosaveFolder()).removeRecursively();      // a normal close: nothing to recover next time
}

void AppController::setPlaying(bool p)
{
    if (p == engine.isPlaying()) return;
    // Stopping puts the playhead back where it started, ready to play or record the same passage again.
    if (p) returnBeat = engine.positionBeats();
    else if (returnBeat >= 0.0) engine.seek(returnBeat);
    engine.setPlaying(p);
    wasPlaying = p;
    emit playingChanged();
}

// ---------------- recording ----------------

void AppController::addAudioTrack()
{
    remember();
    if (session.tracks.size() >= 32) return;
    int n = 1;
    for (const auto& t : session.tracks) if (t.groove < 0) ++n;
    musicbrew::Track t;
    t.name = QStringLiteral("Audio %1").arg(n).toStdString();
    t.kind = "audio";
    t.shared->send.store(0.4f);
    session.tracks.push_back(std::move(t));
    sessionChanged();
    setSelectedTrack((int) session.tracks.size() - 1);
}

void AppController::record()
{
    if (taking) { setPlaying(false); return; }               // the timer finishes the take
    if (exporting) return;
    if (!output.running()) { say(QStringLiteral("Recording needs the audio to be running.")); return; }
    if (engine.isPlaying()) setPlaying(false);
    if (instrumentTrack())        // an instrument track records the notes that are played, not sound
    {
        takeTrack = selected;
        takeL.clear(); takeR.clear();
        taking = true;
        { std::lock_guard<std::mutex> hold(liveLock); played.clear(); noteTaking = true; }
        wasCountingIn = true; countInEnded = std::chrono::steady_clock::now();
        engine.punchFrom.store(-1); engine.punchTo.store(-1);
        returnBeat = engine.positionBeats(); takeEndBeat = returnBeat;
        engine.startRecording(4);
        wasPlaying = true; emit playingChanged();
        say(QStringLiteral("Count-in… then play “%1”. Press Space or the record button to stop.").arg(QString::fromStdString(session.tracks[(size_t) takeTrack].name)));
        return;
    }
#if defined(MB_TABLET)
    if (!Microphone::allowed()) { Microphone::ask(this, [this](bool yes) { if (yes) record(); else say(kNoMicrophone); }); return; }
#endif
    // Record onto the selected track if it is an audio track, otherwise onto a new one.
    if (selected < 0 || selected >= (int) session.tracks.size() || session.tracks[(size_t) selected].groove >= 0 || session.tracks[(size_t) selected].kit)
        addAudioTrack();
    if (!output.startInput()) { say(QStringLiteral("Could not open the audio input.")); return; }
    takeTrack = selected;
    takeL.clear(); takeR.clear();
    taking = true;
    const QString onto = QString::fromStdString(session.tracks[(size_t) takeTrack].name);
    if (punchA >= 0.0 && punchB > punchA)      // punch in: the song plays from a bar before, and only the marked stretch is recorded
    {
        const double spb = engine.sampleRate() * 60.0 / session.tempo, pre = std::max(0.0, punchA - 4.0);
        engine.punchFrom.store((int64_t) std::llround(punchA * spb)); engine.punchTo.store((int64_t) std::llround(punchB * spb));
        engine.seek(pre); returnBeat = pre;
        engine.startRecording(punchA - pre < 3.99 ? 4 : 0);   // a count-in only when there is no bar of song to lead in
        wasPlaying = true; emit playingChanged();
        say(QStringLiteral("Punching in on “%1”: recording only inside the marked stretch. It stops by itself.").arg(onto));
        return;
    }
    engine.punchFrom.store(-1); engine.punchTo.store(-1);
    returnBeat = engine.positionBeats();
    engine.startRecording(4);                                 // one bar of clicks, then the song and the take start together
    wasPlaying = true; emit playingChanged();
    say(QStringLiteral("Count-in… recording onto “%1”. Press Space or the record button to stop.").arg(onto)
        + (hearsItself() ? QStringLiteral(" With headphones the song would stay out of the recording.") : QString()));
}

void AppController::allowMicrophone()
{
#if defined(MB_TABLET)
    Microphone::ask(this, [this](bool yes) { if (yes) { updateInput(); emit inputsChanged(); } else say(kNoMicrophone); });
#endif
}

void AppController::lineUp()
{
#if defined(MB_TABLET)
    if (taking || exporting || loading) return;
    if (!Microphone::allowed()) { Microphone::ask(this, [this](bool yes) { if (yes) lineUp(); else say(kNoMicrophone); }); return; }
    if (engine.isPlaying()) setPlaying(false);
    if (!output.running() || !output.startInput()) { lineUpSaid = QStringLiteral("Could not open the microphone."); emit inputsChanged(); return; }
    catchUp();
    // An empty song at 120 for the clicks to play in; the real one comes back in finishLineUp().
    returnBeat = engine.positionBeats();
    auto* quiet = new musicbrew::Snapshot;
    quiet->samplesPerBeat = 0.5 * engine.sampleRate(); quiet->loopLength = (int64_t) (60.0 * engine.sampleRate());
    engine.publish(quiet);
    clickBefore = engine.getMetronome(); volumeBefore = engine.getVolume();
    engine.setMetronome(true); engine.setVolume(0.8f);
    engine.punchFrom.store(-1); engine.punchTo.store(-1);
    engine.seek(0.0);
    takeL.clear(); takeR.clear();
    taking = lining = true;
    engine.startRecording(0);
    wasPlaying = true; emit playingChanged();
    lineUpSaid = QStringLiteral("Listening to the clicks…"); emit inputsChanged();
    QTimer::singleShot(5500, this, [this] { if (lining) setPlaying(false); });
#endif
}

// takeL starts where Android says the first beat was heard. Finds each click, and how far from its beat it really is.
void AppController::finishLineUp()
{
    lining = false;
    engine.setMetronome(clickBefore); engine.setVolume(volumeBefore);
    engine.publish(session.makeSnapshot(engine.sampleRate()));
    if (returnBeat >= 0.0) engine.seek(returnBeat);
    const double sr = engine.sampleRate();
    const int span = (int) (0.06 * sr), from = (int) (-0.05 * sr), to = (int) (0.2 * sr);
    std::vector<double> off;
    for (int beat = 1; ; ++beat)
    {
        const int64_t at = (int64_t) (beat * 0.5 * sr);
        if (at + to + span > (int64_t) takeL.size()) break;
        // The click itself (Engine::renderClick) is slid along the recording; its phase does not matter, so both of its waves are tried.
        const double hz = beat % 4 == 0 ? 1760.0 : 880.0;
        std::vector<double> c((size_t) span), s((size_t) span), fit((size_t) (to - from));
        for (int i = 0; i < span; ++i) { const double e = std::exp(-i / sr / 0.012), w = 2.0 * M_PI * hz * i / sr; c[(size_t) i] = e * std::cos(w); s[(size_t) i] = e * std::sin(w); }
        for (int d = from; d < to; ++d)
        {
            double a = 0.0, b = 0.0; const float* x = takeL.data() + at + d;
            for (int i = 0; i < span; i += 2) { a += x[i] * c[(size_t) i]; b += x[i] * s[(size_t) i]; }
            fit[(size_t) (d - from)] = std::hypot(a, b);
        }
        const auto best = std::max_element(fit.begin(), fit.end());
        const double peak = *best, where = (double) (best - fit.begin() + from) / sr;
        std::nth_element(fit.begin(), fit.begin() + (long) (fit.size() / 2), fit.end());
        if (peak > 0.01 && peak > 5.0 * fit[fit.size() / 2]) off.push_back(where);
    }
    takeL.clear(); takeR.clear();
    double middle = 0.0; int agree = 0;
    if (!off.empty())
    {
        std::nth_element(off.begin(), off.begin() + (long) (off.size() / 2), off.end());
        middle = off[off.size() / 2];
        for (const double o : off) agree += std::fabs(o - middle) < 0.002;
    }
    if (agree >= 5 && agree * 3 >= (int) off.size() * 2)
    {
        QSettings().setValue("record/lineUp", middle);
        const double ms = std::fabs(middle) * 1000.0;
        lineUpSaid = ms < 1.0 ? QStringLiteral("Recordings already land on the beat.")
                              : QStringLiteral("Done. Recordings landed %1 ms %2, and are now moved to the beat.").arg(ms, 0, 'f', 0).arg(middle > 0.0 ? QStringLiteral("late") : QStringLiteral("early"));
    }
    else lineUpSaid = QStringLiteral("The microphone did not hear the clicks well enough. Unplug headphones, turn the volume up, keep the room quiet, and try again.");
    say(lineUpSaid);
    updateInput();
    emit inputsChanged();
}

// A take may go on past the end of the song: the song grows before the playhead gets there, and the drummer and the click go
// on with it. Afterwards it is as long as what is in it again. Half an hour is the longest clip a song can hold.
void AppController::growForTake()
{
    if (lining || engine.punchTo.load() >= 0) return;
    const double at = engine.positionBeats(), most = std::max(0.0, returnBeat) + std::floor(29.0 * session.tempo / 4.0) * 4.0;
    if (at < songLength - 16.0 || songLength >= most) return;
    session.takeBeats = std::min(most, songLength + 64.0);
    sessionChanged();
}

void AppController::finishTake()
{
    taking = false;
    engine.stopRecording();
    if (session.takeBeats > 0.0) { session.takeBeats = 0.0; sessionChanged(); }
    const double latency = output.roundTripLatency();          // ask while both streams are still open
    float l[8192], r[8192];
    for (size_t n; (n = engine.readCaptured(l, r, 8192)) > 0;) { takeL.insert(takeL.end(), l, l + n); takeR.insert(takeR.end(), r, r + n); }
    updateInput();
    if (noteTaking) { takeL.clear(); takeR.clear(); finishNotes(); return; }
    int64_t start = engine.recordStart();
    const int64_t punchFrom = engine.punchFrom.exchange(-1), punchTo = engine.punchTo.exchange(-1);
    // What was played along to left the speakers late and came back through the input later still:
    // drop that much from the front so the take lines up with what was heard.
    // On top of the delays PipeWire reports, the input always arrives one buffer behind the output
    // (measured by feeding the click back into the input: 256 samples at a 256-sample buffer).
    const double measured = tablet() && !lining ? QSettings().value("record/lineUp", 0.0).toDouble() : 0.0;      // lineUp()
    const size_t shift = std::min(takeL.size(), (size_t) std::llround(std::max(0.0, latency + measured) * engine.sampleRate()) + (size_t) (tablet() ? 0 : std::max(0, output.bufferFrames())));      // Android's figure is already exact
    takeL.erase(takeL.begin(), takeL.begin() + (long) shift); takeR.erase(takeR.begin(), takeR.begin() + (long) shift);
    if (lining) { finishLineUp(); return; }
    if (start >= 0 && punchFrom >= 0 && punchTo > punchFrom)      // a punched take is cut to its range exactly
    {
        const size_t front = std::min(takeL.size(), (size_t) std::max<int64_t>(0, punchFrom - start));
        takeL.erase(takeL.begin(), takeL.begin() + (long) front); takeR.erase(takeR.begin(), takeR.begin() + (long) front);
        const size_t keep = std::min(takeL.size(), (size_t) (punchTo - punchFrom));
        takeL.resize(keep); takeR.resize(keep);
        start = std::max(start, punchFrom);
    }
    if (start < 0 || takeL.size() < (size_t) (0.25 * engine.sampleRate()) || takeTrack < 0 || takeTrack >= (int) session.tracks.size())
    { takeL.clear(); takeR.clear(); say(QStringLiteral("Nothing was recorded.")); return; }

    // One input (a microphone or a guitar on input 1) is used on both sides.
    double eL = 0.0, eR = 0.0, peak = 0.0;
    for (size_t i = 0; i < takeL.size(); ++i) { eL += (double) takeL[i] * takeL[i]; eR += (double) takeR[i] * takeR[i]; peak = std::max(peak, (double) std::max(std::fabs(takeL[i]), std::fabs(takeR[i]))); }
    if (eR < eL * 0.01) takeR = takeL; else if (eL < eR * 0.01) takeL = takeR;

    auto clip = std::make_shared<musicbrew::AudioClip>();
    clip->sampleRate = engine.sampleRate();
    clip->name = QStringLiteral("Take %1").arg(++takeNumber).toStdString();
    // Kept as a file straight away, so the take survives and saving the song can copy it in.
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/takes");
    QDir().mkpath(dir);
    const QString file = QDir(dir).filePath(QStringLiteral("take-%1.wav").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"))));
    SF_INFO info {}; info.samplerate = (int) engine.sampleRate(); info.channels = 2; info.format = SF_FORMAT_WAV | SF_FORMAT_FLOAT;
    if (SNDFILE* f = sf_open(file.toStdString().c_str(), SFM_WRITE, &info))
    {
        std::vector<float> inter(takeL.size() * 2);
        for (size_t i = 0; i < takeL.size(); ++i) { inter[2 * i] = takeL[i]; inter[2 * i + 1] = takeR[i]; }
        sf_writef_float(f, inter.data(), (sf_count_t) takeL.size());
        sf_close(f);
        clip->path = file.toStdString();
    }
    const double seconds = (double) takeL.size() / engine.sampleRate();
    clip->left = std::move(takeL); clip->right = std::move(takeR);
    takeL.clear(); takeR.clear();
    remember();
    musicbrew::Region taken { clip, (double) start / engine.samplesPerBeat() };
    taken.follows = true; taken.tempo = session.tempo;      // played to this song's beat, so it follows the tempo from now on
    const int older = placeTake(session.tracks[(size_t) takeTrack], taken);
    if (peak >= 0.003) guessSound(session.tracks[(size_t) takeTrack]);
    alignNote.clear();
    sessionChanged();
    say(peak < 0.003 ? QStringLiteral("Recorded %1 s, but it is silent. Check the input in your system's sound settings.").arg(seconds, 0, 'f', 1)
                     : older > 0 ? QStringLiteral("Recorded %1 s as a new take; the one before is kept underneath. Use the ◄ ► on the clip to switch takes.").arg(seconds, 0, 'f', 1)
                     : alignNote.isEmpty() ? QStringLiteral("Recorded %1 s onto “%2”%3. Ctrl+Z undoes it.").arg(seconds, 0, 'f', 1).arg(QString::fromStdString(session.tracks[(size_t) takeTrack].name),
                                                                         clip->path.empty() ? QStringLiteral(" (could not write the take to disk, so it will not be saved)") : QString())
                                           : QStringLiteral("Recorded %1 s. ").arg(seconds, 0, 'f', 1) + alignNote);
}

// Remembers where every clip is (and the tempo and bar lines) so the next change can be undone.
static std::array<std::shared_ptr<musicbrew::Insert> musicbrew::Track::*, 7> fxSlots()
{
    return { &musicbrew::Track::level, &musicbrew::Track::tune, &musicbrew::Track::insert, &musicbrew::Track::amp, &musicbrew::Track::eq, &musicbrew::Track::comp, &musicbrew::Track::space };
}

// ---------------- other people's plugins ----------------

static constexpr int kPlugins = musicbrew::TrackRT::kPlugins;
static musicbrew::Lv2Insert* asPlugin(const std::shared_ptr<musicbrew::Insert>& p) { return dynamic_cast<musicbrew::Lv2Insert*>(p.get()); }

// What a song keeps of its plugins: which one, whether it is on, and everything it was set to.
static QJsonArray pluginsToJson(const std::shared_ptr<musicbrew::Insert>* held)
{
    QJsonArray out;
    for (int i = 0; i < kPlugins; ++i)
        if (auto* p = asPlugin(held[i]))
            out.append(QJsonObject { { "uri", QString::fromStdString(p->info().uri) }, { "name", QString::fromStdString(p->info().name) },
                                     { "enabled", p->enabled.load() }, { "state", QString::fromStdString(p->saveState()) } });
    return out;
}

static QJsonArray keptArray(const std::string& text) { return QJsonDocument::fromJson(QByteArray::fromStdString(text)).array(); }
static std::string keptText(const QJsonArray& a) { return a.isEmpty() ? std::string() : QJsonDocument(a).toJson(QJsonDocument::Compact).toStdString(); }
static QJsonArray joined(QJsonArray a, const QJsonArray& more) { for (const auto& v : more) a.append(v); return a; }

// Returns the ones this computer does not have, to be saved back with the song.
static std::string pluginsFromJson(const QJsonArray& saved, std::shared_ptr<musicbrew::Insert>* held, double sampleRate, QStringList& problems)
{
    int at = 0;
    QJsonArray kept;
    for (const auto& v : saved)
    {
        if (at >= kPlugins) break;
        const QJsonObject o = v.toObject();
        std::string error;
        auto p = musicbrew::Lv2Insert::create(o.value("uri").toString().toStdString(), sampleRate, error);
        if (!p) { problems << QStringLiteral("the plugin “%1” (%2)").arg(o.value("name").toString(o.value("uri").toString()), AppController::tablet() ? QStringLiteral("it stays in the song for your computer") : QStringLiteral("is it installed? It stays in the song")); kept.append(v); continue; }
        const QString state = o.value("state").toString();
        if (!state.isEmpty()) p->loadState(state.toStdString());
        p->enabled.store(o.value("enabled").toBool(true));
        held[at++] = p;
    }
    return keptText(kept);
}

const std::shared_ptr<musicbrew::Insert>* AppController::pluginSlots(int target) const
{
    if (target == 1) return session.masterPlugins;
    if (selected < 0 || selected >= (int) session.tracks.size()) return nullptr;
    return session.tracks[(size_t) selected].plugins;
}

std::shared_ptr<musicbrew::Insert> AppController::pluginAt(int target, int slot) const
{
    if (target == 2)
    {
        const auto* t = instrumentTrack();
        return t && slot == 0 ? std::dynamic_pointer_cast<musicbrew::Insert>(t->player) : nullptr;
    }
    const auto* held = pluginSlots(target);
    return held && slot >= 0 && slot < kPlugins ? held[slot] : nullptr;
}

QVariantList AppController::pluginList(int target) const
{
    QVariantList out;
    const auto* held = pluginSlots(target);
    for (int i = 0; held && i < kPlugins; ++i)
        if (auto* p = asPlugin(held[i]))
            out.append(QVariantMap { { "slot", i }, { "name", QString::fromStdString(p->info().name) }, { "enabled", p->enabled.load() },
                                     { "hasWindow", p->info().hasWindow }, { "open", p->windowOpen() } });
    return out;
}

void AppController::choosePlugin(int target)
{
    const auto* held = pluginSlots(target);
    if (!held) { say(QStringLiteral("Select a track first, then add a plugin to it.")); return; }
    if (std::all_of(held, held + kPlugins, [](const auto& p) { return p != nullptr; })) { say(QStringLiteral("That is four plugins already. Remove one to make room.")); return; }
    QVariantList list;
    for (const auto& p : musicbrew::Lv2Insert::available())       // the first call looks through the computer's plugin folders
        list.append(QVariantMap { { "uri", QString::fromStdString(p.uri) }, { "name", QString::fromStdString(p.name) }, { "maker", QString::fromStdString(p.maker) } });
    const QString onto = target == 1 ? QStringLiteral("the master") : QStringLiteral("“%1”").arg(QString::fromStdString(session.tracks[(size_t) selected].name));
    sheet = { { "mode", QStringLiteral("choose") }, { "target", target }, { "list", list }, { "title", QStringLiteral("Add a plugin to ") + onto }, { "hint", QStringLiteral("Type to find a plugin") },
              { "empty", QStringLiteral("No LV2 effect plugins were found on this computer. Install one (they live in ~/.lv2 or /usr/lib/lv2) and open this list again.") } };
    emit pluginsChanged();
}

void AppController::chooseInstrument()
{
    const auto* t = instrumentTrack();
    if (!t) { say(QStringLiteral("Select an instrument track first (+ Instruments makes one).")); return; }
    QVariantList list;
    for (const auto& p : musicbrew::Lv2Insert::available(true))
        list.append(QVariantMap { { "uri", QString::fromStdString(p.uri) }, { "name", QString::fromStdString(p.name) }, { "maker", QString::fromStdString(p.maker) } });
    sheet = { { "mode", QStringLiteral("choose") }, { "target", 2 }, { "list", list }, { "hint", QStringLiteral("Type to find an instrument") },
              { "title", QStringLiteral("Choose an instrument for “%1”").arg(QString::fromStdString(t->name)) },
              { "empty", QStringLiteral("No LV2 instrument plugins were found on this computer. Install one (they live in ~/.lv2 or /usr/lib/lv2), then open this list again.") } };
    emit pluginsChanged();
}

void AppController::closePluginSheet()
{
    if (sheet.isEmpty()) return;
    sheet.clear();
    emit pluginsChanged();
}

void AppController::addPlugin(int target, const QString& uri)
{
    if (target == 2) { setInstrumentPlugin(uri); return; }
    if (target == 3) { sheet.clear(); emit pluginsChanged(); addAudioFiles({ QUrl::fromLocalFile(uri) }); return; }
    auto* held = pluginSlots(target);
    if (!held || taking || exporting) return;
    int at = 0;
    while (at < kPlugins && held[at]) ++at;
    if (at >= kPlugins) { say(QStringLiteral("That is four plugins already. Remove one to make room.")); return; }
    std::string error;
    auto p = musicbrew::Lv2Insert::create(uri.toStdString(), engine.sampleRate(), error);
    if (!p) { say(QString::fromStdString(error)); return; }
    remember();
    held[at] = p;
    sheet.clear();
    sessionChanged();
    say(QStringLiteral("%1 is on %2.").arg(QString::fromStdString(p->info().name), target == 1 ? QStringLiteral("the master") : QStringLiteral("“%1”").arg(QString::fromStdString(session.tracks[(size_t) selected].name))));
    showPlugin(target, at);
}

void AppController::removePlugin(int target, int slot)
{
    if (target == 2) { if (pluginAt(2, slot)) chooseSound(QStringLiteral("piano")); return; }       // the track goes back to the piano
    auto* held = pluginSlots(target);
    if (!held || slot < 0 || slot >= kPlugins || !held[slot] || taking || exporting) return;
    remember();
    if (auto* p = asPlugin(held[slot])) p->closeWindow();
    held[slot].reset();
    if (sheet.value("mode").toString() == QLatin1String("knobs") && sheet.value("target").toInt() == target && sheet.value("slot").toInt() == slot) sheet.clear();
    sessionChanged();
}

void AppController::setPluginEnabled(int target, int slot, bool on)
{
    auto* held = pluginSlots(target);
    if (!held || slot < 0 || slot >= kPlugins || !held[slot]) return;
    held[slot]->enabled.store(on);
    markChanged();
    emit pluginsChanged();
}

void AppController::showPlugin(int target, int slot)
{
    const std::shared_ptr<musicbrew::Insert> held = pluginAt(target, slot);
    auto* p = asPlugin(held);
    if (!p) return;
    const QString name = QString::fromStdString(p->info().name);
    if (p->info().hasWindow)
    {
        std::string error;
        const QString onto = target == 1 ? QStringLiteral("master") : QString::fromStdString(session.tracks[(size_t) selected].name);
        if (p->openWindow(QStringLiteral("%1 on %2 - MusicBrew").arg(name, onto).toStdString(), error))
        {
            if (std::find(shownPlugins.begin(), shownPlugins.end(), held) == shownPlugins.end()) shownPlugins.push_back(held);
            markChanged();      // what is changed in the plugin's own window is saved with the song
            emit pluginsChanged();
            return;
        }
        say(QString::fromStdString(error));
    }
    QVariantList knobs;
    for (const auto& k : p->knobs())
        knobs.append(QVariantMap { { "name", QString::fromStdString(k.name) }, { "min", k.min }, { "max", k.max }, { "def", k.def }, { "toggle", k.toggle }, { "whole", k.whole } });
    if (knobs.isEmpty()) { if (!p->info().hasWindow) say(QStringLiteral("%1 has nothing to set.").arg(name)); return; }
    sheet = { { "mode", QStringLiteral("knobs") }, { "target", target }, { "slot", slot }, { "name", name }, { "knobs", knobs } };
    emit pluginsChanged();
    emit pluginValuesChanged();
}

QVariantList AppController::pluginValues() const
{
    QVariantList out;
    if (sheet.value("mode").toString() != QLatin1String("knobs")) return out;
    if (auto* p = asPlugin(pluginAt(sheet.value("target").toInt(), sheet.value("slot").toInt())))
        for (int i = 0; i < (int) p->knobs().size(); ++i) out.append((double) p->param(i));
    return out;
}

void AppController::setPluginKnob(int knob, double value)
{
    if (sheet.value("mode").toString() != QLatin1String("knobs")) return;
    const auto held = pluginAt(sheet.value("target").toInt(), sheet.value("slot").toInt());
    auto* p = asPlugin(held);
    if (!p || knob < 0 || knob >= (int) p->knobs().size()) return;
    const auto& k = p->knobs()[(size_t) knob];
    p->setParam(knob, (float) std::clamp(k.whole || k.toggle ? std::round(value) : value, (double) k.min, (double) k.max));
    markChanged();
    emit pluginValuesChanged();     // only the values: the knobs themselves stay as they are while one is dragged
}

// About 30 times a second: plugin windows need their turn, and one whose plugin has left the song is closed.
void AppController::idlePlugins()
{
    if (shownPlugins.empty()) return;
    bool changed = false;
    for (size_t i = shownPlugins.size(); i-- > 0;)
    {
        auto* p = static_cast<musicbrew::Lv2Insert*>(shownPlugins[i].get());
        bool inSong = std::find(std::begin(session.masterPlugins), std::end(session.masterPlugins), shownPlugins[i]) != std::end(session.masterPlugins);
        for (const auto& t : session.tracks)
            inSong = inSong || std::find(std::begin(t.plugins), std::end(t.plugins), shownPlugins[i]) != std::end(t.plugins)
                            || (t.player && dynamic_cast<musicbrew::Insert*>(t.player.get()) == shownPlugins[i].get());
        if (inSong) p->idle(); else p->closeWindow();
        if (!p->windowOpen()) { shownPlugins.erase(shownPlugins.begin() + (long) i); changed = true; }
    }
    if (changed) emit pluginsChanged();
}

AppController::UndoState AppController::capture() const
{
    UndoState u;
    for (const auto& t : session.tracks)
    {
        TrackState ts { t, t.shared->gain.load(), t.shared->pan.load(), t.shared->send.load(), t.shared->tape.load(), t.shared->drive.load(), t.shared->mute.load(), t.shared->solo.load(), {}, {}, {} };
        int k = 0;
        for (auto slot : fxSlots())
        {
            if (const auto& fx = t.*slot) { ts.fx[k].enabled = fx->enabled.load(); for (int p = 0; p < fx->numParams(); ++p) ts.fx[k].params.push_back(fx->param(p)); }
            ++k;
        }
        if (t.drums) for (int bus = 0; bus < musicbrew::kBuses; ++bus) { ts.kitGain.push_back(t.drums->gain[bus].load()); ts.kitMute.push_back(t.drums->mute[bus].load()); }
        u.tracks.push_back(std::move(ts));
    }
    u.sections = session.sections; u.chords = session.chords;
    u.tempo = session.tempo; u.gridOffset = session.gridOffset; u.keyRoot = session.keyRoot; u.keyMinor = session.keyMinor; u.keyChoices = session.keyChoices;
    u.masterLoud = engine.masterLoud.load();
    u.volume = engine.getVolume(); u.masterTape = engine.masterTape.load(); u.masterDrive = engine.masterDrive.load();
    u.spaceReturn = engine.spaceReturn.load(); u.spacePreset = engine.spacePreset.load(); u.analog = engine.analog.load();
    for (int i = 0; i < musicbrew::TrackRT::kPlugins; ++i) u.masterPlugins[i] = session.masterPlugins[i];
    return u;
}

void AppController::restore(const UndoState& u)
{
    setPlaying(false);
    session.tracks.clear();
    for (const auto& ts : u.tracks)
    {
        const musicbrew::Track& t = ts.track;
        t.shared->gain.store(ts.gain); t.shared->pan.store(ts.pan); t.shared->send.store(ts.send); t.shared->tape.store(ts.tape); t.shared->drive.store(ts.drive);
        t.shared->mute.store(ts.mute); t.shared->solo.store(ts.solo);
        int k = 0;
        for (auto slot : fxSlots())
        {
            if (const auto& fx = t.*slot)
            {
                fx->enabled.store(ts.fx[k].enabled);
                for (int p = (int) ts.fx[k].params.size() - 1; p >= 0; --p) fx->setParam(p, ts.fx[k].params[(size_t) p]);     // last first: TuneBrew's Tune knob moves the others
            }
            ++k;
        }
        if (t.drums) for (size_t bus = 0; bus < ts.kitGain.size(); ++bus) { t.drums->gain[bus].store(ts.kitGain[bus]); t.drums->mute[bus].store(ts.kitMute[bus]); }
        session.tracks.push_back(t);
    }
    const bool tempoWas = session.tempo != u.tempo;
    followTimer.start();      // a step taken while a tempo change was settling: finish the re-timing
    session.sections = u.sections;
    const bool chordsWere = session.chords != u.chords;
    session.chords = u.chords; readyBase = u.chords; readyKept = false; readyNow = -1;
    session.tempo = u.tempo; session.gridOffset = u.gridOffset; session.keyRoot = u.keyRoot; session.keyMinor = u.keyMinor; session.keyChoices = u.keyChoices;
    engine.masterLoud.store(u.masterLoud);
    engine.setVolume(u.volume); engine.masterTape.store(u.masterTape); engine.masterDrive.store(u.masterDrive);
    engine.spaceReturn.store(u.spaceReturn); engine.spacePreset.store(u.spacePreset); engine.analog.store(u.analog);
    for (int i = 0; i < musicbrew::TrackRT::kPlugins; ++i) session.masterPlugins[i] = u.masterPlugins[i];
    sheet.clear();
    if (selected >= (int) session.tracks.size()) selected = (int) session.tracks.size() - 1;
    trackLevel.assign(session.tracks.size(), 0.0);
    sessionChanged();
    updateInput();
    if (tempoWas) emit tempoChanged();
    if (chordsWere) { emit chordsChanged(); emit readyMadeChanged(); }
    emit volumeChanged(); emit mixerChanged(); emit keyChanged(); emit effectChanged(); emit drummerChanged(); emit selectedTrackChanged();
}

// Remembers the song as it is now, so the change about to be made can be undone.
void AppController::remember(const QString& tag)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool same = !tag.isEmpty() && tag == lastUndoTag && now - lastUndoAt < 1500;     // one drag of a knob is one step
    lastUndoTag = tag; lastUndoAt = now;
    if (same) return;
    performNow();
    undoStack.push_back(capture());
    if (undoStack.size() > 100) undoStack.erase(undoStack.begin());
    redoStack.clear();
}

// Undoes the last change to the song: clips, takes, tracks, the mixer, effects, the Drummer, tempo and key.
void AppController::undoTake()
{
    if (taking || exporting) return;
    if (undoStack.empty()) { say(QStringLiteral("Nothing to undo.")); return; }
    redoStack.push_back(capture());
    const UndoState u = std::move(undoStack.back());
    undoStack.pop_back();
    lastUndoTag.clear();
    restore(u);
    say(QStringLiteral("Undone. Ctrl+Shift+Z puts it back."));
}

void AppController::redo()
{
    if (taking || exporting) return;
    if (redoStack.empty()) { say(QStringLiteral("Nothing to redo.")); return; }
    undoStack.push_back(capture());
    const UndoState u = std::move(redoStack.back());
    redoStack.pop_back();
    lastUndoTag.clear();
    restore(u);
    say(QStringLiteral("Redone."));
}

// The input stays open while a take is running or a track is being monitored.
void AppController::updateInput()
{
    bool monitor = false;
    for (const auto& t : session.tracks) monitor = monitor || t.shared->monitor.load();
    if (monitor && output.running() && !output.startInput()) { monitor = false; say(QStringLiteral("Could not open the audio input.")); }
    engine.monitorOn.store(monitor && output.inputRunning());
    if (listening && !monitor && output.running()) output.startInput();          // Settings is showing the input's level
    if (!monitor && !taking && !listening) output.stopInput();
}

// Listens to the longest clip on an audio track and tags the track with the instrument it seems to be.
// A tag the person chose, or one already there, is left alone.
void AppController::guessSound(musicbrew::Track& t)
{
    if (t.kind != "audio" || t.groove >= 0 || t.kit || t.soundsChosen || !t.sounds.empty()) return;
    const musicbrew::AudioClip* longest = nullptr;
    for (const auto& reg : t.regions) if (reg.clip && (!longest || reg.clip->frames() > longest->frames())) longest = reg.clip.get();
    if (!longest) return;
    t.sounds = musicbrew::guessInstrument(longest->left, longest->right, longest->sampleRate).name;
}

void AppController::nextTrackSound(int index)
{
    if (index < 0 || index >= (int) session.tracks.size()) return;
    musicbrew::Track& t = session.tracks[(size_t) index];
    if (t.kind != "audio" || t.groove >= 0 || t.kit) return;
    static const char* const kSounds[] = { "", "Guitar", "Bass", "Vocal", "Keys", "Synth", "Drums" };
    constexpr int count = 7;
    int at = 0;
    for (int i = 0; i < count; ++i) if (t.sounds == kSounds[i]) at = i;
    remember(QStringLiteral("sound%1").arg(index));
    t.sounds = kSounds[(at + 1) % count];
    t.soundsChosen = true;
    markChanged();
    if (index < trackList.size()) { QVariantMap m = trackList[index].toMap(); m["sounds"] = QString::fromStdString(t.sounds); trackList[index] = m; }
    emit tracksChanged();
}

void AppController::setTrackMonitor(int index, bool on)
{
    if (index < 0 || index >= (int) session.tracks.size()) return;
#if defined(MB_TABLET)
    if (on && hearsItself()) { say(QStringLiteral("Plug in headphones first: through the speaker, the microphone would hear itself and howl.")); return; }
    if (on && !Microphone::allowed()) { Microphone::ask(this, [this, index](bool yes) { if (yes) setTrackMonitor(index, true); else say(kNoMicrophone); }); return; }
#endif
    for (size_t i = 0; i < session.tracks.size(); ++i) session.tracks[i].shared->monitor.store(on && (int) i == index);
    updateInput();
    for (int i = 0; i < trackList.size(); ++i) { QVariantMap m = trackList[i].toMap(); m["monitor"] = session.tracks[(size_t) i].shared->monitor.load(); trackList[i] = m; }
    emit tracksChanged();
    if (on) say(engine.monitorOn.load() ? QStringLiteral("Monitoring “%1”: you hear your input through this track. Use headphones, or it will feed back.").arg(QString::fromStdString(session.tracks[(size_t) index].name))
                                        : QStringLiteral("Monitoring needs the audio to be running."));
}

// ---------------- tempo and grid ----------------

// Sets the song's tempo and bar lines from the audio on a track (its first clip).
void AppController::matchTempo(int track)
{
    if (taking || exporting) return;
    if (track < 0) track = selected;
    if (track < 0 || track >= (int) session.tracks.size() || session.tracks[(size_t) track].regions.empty())
    { say(QStringLiteral("Select a track with audio on it first.")); return; }
    const auto clip = session.tracks[(size_t) track].regions[0].clip;
    const auto e = musicbrew::findTempo(clip->left.data(), clip->right.data(), (long) clip->frames(), engine.sampleRate());
    if (e.bpm <= 0.0 || e.confidence < 1.5)
    { say(QStringLiteral("Could not find a steady beat in “%1”. Set the tempo by hand; [ and ] move the bar lines.").arg(QString::fromStdString(clip->name))); return; }
    setPlaying(false);
    remember(QStringLiteral("tempo"));
    setTempo(e.bpm);
    const auto& r = session.tracks[(size_t) track].regions[0];
    const double clipStart = r.startBeat - (double) r.offset / (engine.sampleRate() * 60.0 / session.tempo);   // where the file's start sits, in beats
    session.gridOffset = std::fmod(clipStart + e.firstBeat * session.tempo / 60.0 + e.downbeat + 400.0, 4.0);
    sessionChanged();
    emit tempoChanged();
    const QString key = session.keyRoot < 0 ? detectKey(track) : QString();
    say(QStringLiteral("Tempo set to %1 BPM from “%2”. %3Turn the click on (M) and play to check it. If the high click is on the wrong beat, [ and ] move the bar lines by a beat.")
            .arg(QString::number(session.tempo, 'f', session.tempo == std::round(session.tempo) ? 0 : 2), QString::fromStdString(clip->name), key.isEmpty() ? key : key + QLatin1Char(' ')));
}

// ---------------- the song's key ----------------

static QString keyName(int root, bool minor, bool brief = false)
{
    static const char* names[12] = { "C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B" };
    return QString::fromUtf8(names[((root % 12) + 12) % 12]) + (brief ? (minor ? QStringLiteral(" min") : QStringLiteral(" maj")) : (minor ? QStringLiteral(" minor") : QStringLiteral(" major")));
}
QString AppController::songKey() const { return session.keyRoot < 0 ? QString() : keyName(session.keyRoot, session.keyMinor); }
QString AppController::songKeyShort() const { return session.keyRoot < 0 ? QString() : keyName(session.keyRoot, session.keyMinor, true); }
QStringList AppController::keyChoices() const
{
    QStringList out;
    for (const auto& k : session.keyChoices) out << keyName(k.first, k.second);
    return out;
}

// Every TuneBrew tunes to the song's key. `scale` is VoxBrew's scale number when the key was set there by hand
// (the two share one scale list), or -1 for plain major or minor.
void AppController::tuneToSongKey(int scale)
{
    if (session.keyRoot < 0) return;
    for (auto& t : session.tracks)
        if (t.tune)
        {
            t.tune->setParam(musicbrew::TuneInsert::pKey, (float) session.keyRoot);
            t.tune->setParam(musicbrew::TuneInsert::pScale, (float) (scale > 0 ? scale : session.keyMinor ? voxbrew::kMinor : voxbrew::kMajor));
        }
}

void AppController::applySongKey()
{
    if (session.keyRoot < 0) return;
    for (auto& t : session.tracks)
        if (auto* v = dynamic_cast<musicbrew::VoxInsert*>(t.insert.get()))
        { v->setParam(voxbrew::pKey, (float) session.keyRoot); v->setParam(voxbrew::pScale, (float) (session.keyMinor ? voxbrew::kMinor : voxbrew::kMajor)); }
    tuneToSongKey(-1);
    markChanged();
    emit effectChanged();
    emit keyChanged();
}

QString AppController::detectKey(int track)
{
    if (track < 0 || track >= (int) session.tracks.size() || session.tracks[(size_t) track].regions.empty()) return {};
    const auto clip = session.tracks[(size_t) track].regions[0].clip;
    const auto e = musicbrew::findKey(clip->left.data(), clip->right.data(), (long) clip->frames(), engine.sampleRate());
    if (e.candidates.empty()) return QStringLiteral("Could not hear a key in “%1”.").arg(QString::fromStdString(clip->name));
    session.keyChoices.clear();
    for (const auto& c : e.candidates) session.keyChoices.emplace_back(c.root, c.minor);
    session.keyRoot = e.candidates[0].root; session.keyMinor = e.candidates[0].minor;
    applySongKey();
    QStringList others = keyChoices(); others.removeFirst();
    return QStringLiteral("Key: %1%2 (or %3: press K to try the next).").arg(songKey(), e.confidence < 0.05 ? QStringLiteral(", a close call") : QString(), others.join(QStringLiteral(", ")));
}

void AppController::findSongKey(int track)
{
    if (taking || exporting) return;
    if (track < 0) track = selected;
    const QString text = detectKey(track);
    say(text.isEmpty() ? QStringLiteral("Select a track with audio on it first, then press Shift+K to find the key.") : text);
}

// Steps through the keys the song might be. Every VoxBrew follows.
void AppController::nextKey()
{
    remember();
    if (session.keyChoices.empty()) { findSongKey(-1); return; }
    size_t at = 0;
    for (size_t i = 0; i < session.keyChoices.size(); ++i)
        if (session.keyChoices[i].first == session.keyRoot && session.keyChoices[i].second == session.keyMinor) at = i + 1;
    const auto k = session.keyChoices[at % session.keyChoices.size()];
    session.keyRoot = k.first; session.keyMinor = k.second;
    applySongKey();
    say(QStringLiteral("Key: %1 (choice %2 of %3). K tries the next; Shift+K listens again.").arg(songKey()).arg(at % session.keyChoices.size() + 1).arg(session.keyChoices.size()));
}

// Moves the bar lines: by whole beats, or by milliseconds for fine adjustment.
void AppController::nudgeGrid(int beats, double ms)
{
    remember();
    session.gridOffset = std::fmod(session.gridOffset + beats + ms / 1000.0 * session.tempo / 60.0 + 400.0, 4.0);
    sessionChanged();
    say(beats != 0 ? QStringLiteral("Bar lines moved by a beat.") : QStringLiteral("Bar lines moved by %1 ms.").arg(ms, 0, 'f', 0));
}

void AppController::setSnap(bool on)
{
    if (on == snapOn) return;
    snapOn = on;
    emit snapChanged();
    say(on ? QStringLiteral("Snap on: clips land on the grid. Hold Shift while dragging to place them freely.") : QStringLiteral("Snap off."));
}

// The nearest grid line to a beat. The grid is finer when the timeline is zoomed in further.
double AppController::snapBeat(double beat, double pixelsPerBeat, bool free) const
{
    if (!snapOn || free) return beat;
    const double step = pixelsPerBeat >= 32.0 ? 0.25 : pixelsPerBeat >= 3.0 ? 1.0 : 4.0;
    const double snapped = session.gridOffset + std::round((beat - session.gridOffset) / step) * step;
    return snapped < 0.0 ? snapped + step : snapped;
}

// How far a clip being dragged should move: whole grid steps from where it is, so a clip that is in time
// stays in time whatever silence it has at its front. `start` is where it sits now.
double AppController::snapMove(double start, double deltaBeats, double pixelsPerBeat, bool free) const
{
    if (!snapOn || free) return std::max(-start, deltaBeats);
    const double step = pixelsPerBeat >= 32.0 ? 0.25 : pixelsPerBeat >= 3.0 ? 1.0 : 4.0;
    double d = std::round(deltaBeats / step) * step;
    while (start + d < -1e-9) d += step;
    return d;
}

// ---------------- editing regions ----------------

// Moves a region in time and, if toTrack is another audio track, onto that track.
void AppController::moveRegion(int track, int index, double startBeat, int toTrack)
{
    if (taking || exporting || track < 0 || track >= (int) session.tracks.size()) return;
    if (session.tracks[(size_t) track].synth)      // a clip of notes: in time, or onto another instrument track
    {
        auto& notes = session.tracks[(size_t) track].noteRegions;
        if (index < 0 || index >= (int) notes.size()) return;
        remember();
        musicbrew::NoteRegion r = notes[(size_t) index];
        r.startBeat = std::max(0.0, startBeat);
        if (toTrack != track && toTrack >= 0 && toTrack < (int) session.tracks.size() && session.tracks[(size_t) toTrack].synth)
        {
            notes.erase(notes.begin() + index);
            session.tracks[(size_t) toTrack].noteRegions.push_back(r);
            setSelectedTrack(toTrack);
        }
        else notes[(size_t) index] = r;
        sessionChanged();
        return;
    }
    auto& from = session.tracks[(size_t) track].regions;
    if (index < 0 || index >= (int) from.size()) return;
    remember();
    musicbrew::Region r = from[(size_t) index];
    r.startBeat = std::max(0.0, startBeat);
    const bool other = toTrack != track && toTrack >= 0 && toTrack < (int) session.tracks.size()
                       && session.tracks[(size_t) toTrack].groove < 0 && !session.tracks[(size_t) toTrack].kit && !session.tracks[(size_t) toTrack].synth;
    if (other)
    {
        from.erase(from.begin() + index);
        session.tracks[(size_t) toTrack].regions.push_back(r);
        setSelectedTrack(toTrack);
    }
    else from[(size_t) index] = r;
    sessionChanged();
}

// Sets where a region starts and ends on the timeline; the audio underneath stays where it is.
void AppController::trimRegion(int track, int index, double startBeat, double endBeat)
{
    if (taking || exporting || track < 0 || track >= (int) session.tracks.size()) return;
    if (session.tracks[(size_t) track].synth)      // the notes stay where they are in the song; the clip's edges decide which are played
    {
        auto& notes = session.tracks[(size_t) track].noteRegions;
        if (index < 0 || index >= (int) notes.size()) return;
        remember();
        auto& r = notes[(size_t) index];
        const double a = std::max(0.0, startBeat), b = std::max(a + 0.25, endBeat);
        for (auto& n : r.notes) n.beat -= a - r.startBeat;
        r.startBeat = a; r.lengthBeats = b - a;
        sessionChanged();
        return;
    }
    auto& list = session.tracks[(size_t) track].regions;
    if (index < 0 || index >= (int) list.size()) return;
    remember();
    auto& r = list[(size_t) index];
    const double spb = engine.sampleRate() * 60.0 / session.tempo;
    const int64_t total = (int64_t) r.clip->frames(), least = (int64_t) (0.05 * engine.sampleRate());
    const int64_t oldEnd = r.offset + r.frames();
    // The clip's own start and end on the timeline are the limits.
    const double clipStart = r.startBeat - (double) r.offset / spb;
    int64_t a = std::clamp<int64_t>((int64_t) std::llround((startBeat - clipStart) * spb), 0, total);
    int64_t b = std::clamp<int64_t>((int64_t) std::llround((endBeat - clipStart) * spb), 0, total);
    if (clipStart + (double) a / spb < 0.0) a = (int64_t) std::ceil(-clipStart * spb);
    if (std::llabs(a - r.offset) < 2) a = r.offset;
    if (std::llabs(b - oldEnd) < 2) b = oldEnd;
    if (b - a < least) { if (a != r.offset) a = std::max<int64_t>(0, b - least); else b = std::min(total, a + least); }
    r.offset = a; r.length = b >= total ? 0 : b - a;
    r.startBeat = clipStart + (double) a / spb;
    sessionChanged();
}

// ---------------- the input ----------------

QStringList AppController::inputNames() const
{
    QStringList out { QStringLiteral("System default") };
    for (const auto& in : output.inputs()) out << QString::fromStdString(in.second);
    return out;
}
int AppController::inputIndex() const
{
    const auto list = output.inputs();
    for (size_t i = 0; i < list.size(); ++i) if (list[i].first == output.inputTarget()) return (int) i + 1;
    return 0;
}
void AppController::setInputIndex(int index)
{
    if (taking) return;
    const auto list = output.inputs();
    const std::string target = index >= 1 && index <= (int) list.size() ? list[(size_t) index - 1].first : std::string();
    if (target == output.inputTarget()) return;
    output.setInputTarget(target);
    QSettings().setValue("audio/input", QString::fromStdString(target));
    if (output.inputRunning()) { output.stopInput(); updateInput(); }       // open it again on the new input
    emit inputsChanged();
    say(QStringLiteral("Recording from: %1.").arg(inputNames().value(inputIndex())));
}
void AppController::setInputListening(bool on)
{
    if (on == listening) return;
    listening = on;
    updateInput();
    emit inputsChanged();
}

// ---------------- takes ----------------

// Puts a new take on a track. Whatever was playing in the same stretch is kept but silenced: clips that
// stick out past the take are cut at its edges first, so only the covered part gives way. Returns how many
// clips were covered.
int AppController::placeTake(musicbrew::Track& t, musicbrew::Region take)
{
    const double spb = engine.sampleRate() * 60.0 / session.tempo;
    const int64_t a = (int64_t) std::llround(take.startBeat * spb), b = a + take.frames(), least = (int64_t) (0.02 * engine.sampleRate());
    std::vector<musicbrew::Region> made;
    int covered = 0;
    for (const musicbrew::Region& r : t.regions)
    {
        const int64_t start = (int64_t) std::llround(r.startBeat * spb), end = start + r.frames();
        if (r.muted || end <= a + least || start >= b - least) { made.push_back(r); continue; }
        ++covered;
        auto piece = [&](int64_t from, int64_t to, bool muted)      // the part of r between two song positions
        {
            if (to - from < least) return;
            musicbrew::Region p = r;
            p.offset = r.offset + (from - start); p.length = to - from; p.startBeat = (double) from / spb;
            if (from > start) p.fadeIn = 0.0;
            if (to < end) p.fadeOut = 0.0;
            p.muted = muted; p.aligned.reset(); p.alignedFor = 0;
            made.push_back(p);
        };
        piece(start, std::min(end, a), false);                       // what sticks out before the take keeps playing
        piece(std::max(start, a), std::min(end, b), true);           // what the take covers is kept, silenced
        piece(std::max(start, b), end, false);                       // what sticks out after keeps playing
    }
    made.push_back(take);
    t.regions = std::move(made);
    return covered;
}

// The takes that share a clip's stretch of song: every clip on the track that overlaps it by more than half of the shorter one.
std::vector<int> AppController::takesAt(const musicbrew::Track& t, int index) const
{
    std::vector<int> group;
    if (index < 0 || index >= (int) t.regions.size()) return group;
    const double spb = engine.sampleRate() * 60.0 / session.tempo;
    const auto& me = t.regions[(size_t) index];
    const int64_t a = (int64_t) std::llround(me.startBeat * spb), b = a + me.frames();
    for (int i = 0; i < (int) t.regions.size(); ++i)
    {
        const auto& r = t.regions[(size_t) i];
        const int64_t c = (int64_t) std::llround(r.startBeat * spb), d = c + r.frames();
        if (i == index || std::min(b, d) - std::max(a, c) > std::min(b - a, d - c) / 2) group.push_back(i);
    }
    return group;
}

// Switches to the next (or previous) take in a clip's stretch of song.
void AppController::nextTake(int track, int index, int step)
{
    if (taking || exporting || track < 0 || track >= (int) session.tracks.size()) return;
    auto& t = session.tracks[(size_t) track];
    const std::vector<int> group = takesAt(t, index);
    if (group.size() < 2) return;
    remember();
    size_t at = 0;
    for (size_t i = 0; i < group.size(); ++i) if (group[i] == index) at = i;
    const size_t pick = (at + group.size() + (size_t) (step < 0 ? group.size() - 1 : 1)) % group.size();
    for (size_t i = 0; i < group.size(); ++i) t.regions[(size_t) group[i]].muted = i != pick;
    sessionChanged();
    say(QStringLiteral("Take %1 of %2.").arg(pick + 1).arg(group.size()));
}

// ---------------- punch in ----------------

void AppController::setPunch(double fromBeat, double toBeat)
{
    if (taking) return;
    if (toBeat < fromBeat) std::swap(fromBeat, toBeat);
    fromBeat = std::max(0.0, fromBeat); toBeat = std::min(toBeat, songLength);
    if (toBeat - fromBeat < 0.5) { clearPunch(); return; }
    punchA = fromBeat; punchB = toBeat;
    emit punchChanged();
    say(QStringLiteral("Punch in set. Press R: the song plays from a bar before, and only the marked stretch is recorded. Double-click the ruler to clear it."));
}

void AppController::clearPunch()
{
    if (punchA < 0.0) return;
    punchA = punchB = -1.0;
    emit punchChanged();
    say(QStringLiteral("Punch in cleared."));
}

// Cuts in two whichever clips on the selected track lie under the playhead (or just the picked clip).
void AppController::splitAtPlayhead(int track, int index)
{
    if (taking || exporting) return;
    if (track < 0) track = selected;
    if (track < 0 || track >= (int) session.tracks.size()) return;
    auto& list = session.tracks[(size_t) track].regions;
    const double spb = engine.sampleRate() * 60.0 / session.tempo;
    const double beat = returnBeat >= 0.0 && !engine.isPlaying() ? returnBeat : engine.positionBeats();
    if (session.tracks[(size_t) track].synth)
    {
        auto& notes = session.tracks[(size_t) track].noteRegions;
        std::vector<musicbrew::NoteRegion> cutUp;
        bool cutAny = false;
        for (int i = 0; i < (int) notes.size(); ++i)
        {
            const musicbrew::NoteRegion& r = notes[(size_t) i];
            const double into = beat - r.startBeat;
            if ((index >= 0 && i != index) || into < 0.05 || into > r.lengthBeats - 0.05) { cutUp.push_back(r); continue; }
            if (!cutAny) { remember(); cutAny = true; }
            musicbrew::NoteRegion left = r, right = r;
            left.lengthBeats = into; left.notes.clear();
            right.startBeat = beat; right.lengthBeats = r.lengthBeats - into; right.notes.clear();
            for (const auto& n : r.notes)        // a note belongs to the piece it starts in; one held across the cut stops there
            {
                if (n.beat < into) { left.notes.push_back(n); left.notes.back().length = std::min(n.length, into - n.beat); }
                else { right.notes.push_back(n); right.notes.back().beat -= into; }
            }
            cutUp.push_back(left); cutUp.push_back(right);
        }
        if (!cutAny) { say(QStringLiteral("Put the playhead on a clip (click the ruler), select its track, then split.")); return; }
        notes = std::move(cutUp);
        sessionChanged();
        say(QStringLiteral("Split at the playhead. Ctrl+Z joins it again."));
        return;
    }
    const int64_t cut = (int64_t) std::llround(beat * spb), least = (int64_t) (0.02 * engine.sampleRate());
    std::vector<musicbrew::Region> made;
    bool any = false;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const musicbrew::Region& r = list[(size_t) i];
        const int64_t start = (int64_t) std::llround(r.startBeat * spb), into = cut - start;
        if (r.muted || (index >= 0 && i != index) || into < least || into > r.frames() - least) { made.push_back(r); continue; }
        if (!any) { remember(); any = true; }
        musicbrew::Region left = r, right = r;
        left.length = into; left.fadeOut = 0.0;
        right.offset = r.offset + into; right.length = r.length > 0 ? r.length - into : 0; right.fadeIn = 0.0;
        right.startBeat = r.startBeat + (double) into / spb;
        left.aligned.reset(); left.alignedFor = 0; right.aligned.reset(); right.alignedFor = 0;     // a double is lined up again, piece by piece
        made.push_back(left); made.push_back(right);
    }
    if (!any) { say(QStringLiteral("Put the playhead on a clip (click the ruler), select its track, then split.")); return; }
    list = std::move(made);
    sessionChanged();
    say(QStringLiteral("Split at the playhead. Ctrl+Z joins it again."));
}

// The fades at a clip's ends, in beats as the timeline shows them.
void AppController::setRegionFade(int track, int index, double inBeats, double outBeats)
{
    if (taking || exporting || track < 0 || track >= (int) session.tracks.size()) return;
    auto& list = session.tracks[(size_t) track].regions;
    if (index < 0 || index >= (int) list.size()) return;
    remember();
    auto& r = list[(size_t) index];
    const double seconds = (double) r.frames() / engine.sampleRate(), beat = 60.0 / session.tempo;
    r.fadeIn = std::clamp(inBeats * beat, 0.0, seconds);
    r.fadeOut = std::clamp(outBeats * beat, 0.0, seconds - r.fadeIn);
    sessionChanged();
}

void AppController::removeRegion(int track, int index)
{
    if (taking || exporting || track < 0 || track >= (int) session.tracks.size()) return;
    if (auto& notes = session.tracks[(size_t) track].noteRegions; session.tracks[(size_t) track].synth)
    {
        if (index < 0 || index >= (int) notes.size()) return;
        remember();
        notes.erase(notes.begin() + index);
        sessionChanged();
        say(QStringLiteral("Clip removed. Ctrl+Z brings it back."));
        return;
    }
    auto& list = session.tracks[(size_t) track].regions;
    if (index < 0 || index >= (int) list.size()) return;
    remember();
    list.erase(list.begin() + index);
    sessionChanged();
    say(QStringLiteral("Clip removed. Ctrl+Z brings it back."));
}

void AppController::copyRegion(int track, int index, bool cut)
{
    if (taking || exporting || track < 0 || track >= (int) session.tracks.size()) return;
    if (auto& notes = session.tracks[(size_t) track].noteRegions; session.tracks[(size_t) track].synth)
    {
        if (index < 0 || index >= (int) notes.size()) { say(QStringLiteral("Click a clip first, then copy it.")); return; }
        copiedNotes = notes[(size_t) index]; notesCopied = true; copied = {};
        emit clipCopiedChanged();
        if (cut) { remember(); notes.erase(notes.begin() + index); sessionChanged(); }
        say(QStringLiteral("%1 “%2”. Click the ruler where it should go, select an instrument track, and press Ctrl+V.").arg(cut ? QStringLiteral("Cut") : QStringLiteral("Copied"), QString::fromStdString(copiedNotes.name)));
        return;
    }
    auto& list = session.tracks[(size_t) track].regions;
    if (index < 0 || index >= (int) list.size()) { say(QStringLiteral("Click a clip first, then copy it.")); return; }
    notesCopied = false;
    copied = list[(size_t) index];
    copiedFrom = session.tracks[(size_t) track].shared;
    emit clipCopiedChanged();
    const QString clipName = QString::fromStdString(copied.clip->name);
    if (cut)
    {
        remember();
        list.erase(list.begin() + index);
        sessionChanged();
    }
    say(QStringLiteral("%1 “%2”. Click the ruler where it should go, select a track, and press Ctrl+V.").arg(cut ? QStringLiteral("Cut") : QStringLiteral("Copied"), clipName));
}

// Pastes at the playhead, or where it was asked. It goes on the selected track if that is an audio track, otherwise on the track it came from.
int AppController::pasteRegion(int track, double beat)
{
    if (taking || exporting) return -1;
    const bool asked = track >= 0 && track < (int) session.tracks.size();
    const double at = std::max(0.0, beat >= 0.0 ? beat : editBeat());
    const QString again = QStringLiteral("That clip is already there. Click the ruler where the copy should go, or use Repeat.");
    if (notesCopied)
    {
        auto plays = [this](int i) { return i >= 0 && i < (int) session.tracks.size() && session.tracks[(size_t) i].synth != nullptr; };
        int onto = asked ? (plays(track) ? track : -1) : instrumentTrack() ? selected : -1;
        for (int i = 0; !asked && onto < 0 && i < (int) session.tracks.size(); ++i) if (plays(i)) onto = i;
        if (onto < 0) { say(asked ? QStringLiteral("“%1” is notes: it goes on an instrument track.").arg(QString::fromStdString(copiedNotes.name)) : QStringLiteral("Select an instrument track to paste onto.")); return -1; }
        auto& list = session.tracks[(size_t) onto].noteRegions;
        for (const auto& r : list)
            if (std::fabs(r.startBeat - at) < 0.01 && r.lengthBeats == copiedNotes.lengthBeats && r.name == copiedNotes.name && r.notes.size() == copiedNotes.notes.size()) { say(again); return -1; }
        remember();
        musicbrew::NoteRegion r = copiedNotes;
        r.startBeat = at;
        list.push_back(r);
        const int made = (int) list.size() - 1;
        setSelectedTrack(onto);
        sessionChanged();
        say(QStringLiteral("Pasted “%1” onto “%2”.").arg(QString::fromStdString(r.name), QString::fromStdString(session.tracks[(size_t) onto].name)));
        return made;
    }
    if (!copied.clip) { say(QStringLiteral("Nothing to paste. Click a clip and press Ctrl+C first.")); return -1; }
    auto audio = [this](int i) { return i >= 0 && i < (int) session.tracks.size() && session.tracks[(size_t) i].groove < 0 && !session.tracks[(size_t) i].kit && !session.tracks[(size_t) i].synth; };
    int to = asked ? (audio(track) ? track : -1) : audio(selected) ? selected : -1;
    if (!asked && to < 0) for (int i = 0; i < (int) session.tracks.size(); ++i) if (audio(i) && session.tracks[(size_t) i].shared == copiedFrom.lock()) to = i;
    if (to < 0) { say(asked ? QStringLiteral("“%1” is audio: it goes on an audio track.").arg(QString::fromStdString(copied.clip->name)) : QStringLiteral("Select an audio track to paste onto.")); return -1; }
    auto& list = session.tracks[(size_t) to].regions;
    for (const auto& r : list)
        if (!r.muted && r.clip == copied.clip && std::fabs(r.startBeat - at) < 0.01 && r.offset == copied.offset && r.frames() == copied.frames()) { say(again); return -1; }
    remember();
    musicbrew::Region r = copied;
    r.startBeat = at;
    r.aligned.reset(); r.alignedFor = 0;      // a double is lined up where it now is
    list.push_back(r);
    const int made = (int) list.size() - 1;
    setSelectedTrack(to);
    sessionChanged();
    say(QStringLiteral("Pasted “%1” onto “%2”.").arg(QString::fromStdString(r.clip->name), QString::fromStdString(session.tracks[(size_t) to].name)));
    return made;
}

// A copy straight after the clip, so that a part can be looped by asking again. With snap on it stays in time: a clip that
// is a hair off whole beats counts as whole, and one that stops in the middle of nowhere is repeated from its next bar.
int AppController::repeatRegion(int track, int index)
{
    if (taking || exporting) return -1;
    const QString first = QStringLiteral("Click a clip first, then repeat it.");
    if (track < 0 || track >= (int) session.tracks.size()) { say(first); return -1; }
    auto& t = session.tracks[(size_t) track];
    if (index < 0 || index >= (int) (t.synth ? t.noteRegions.size() : t.regions.size())) { say(first); return -1; }
    const double spb = engine.sampleRate() * 60.0 / session.tempo;
    auto beats = [&](const musicbrew::Region& r) { return (double) r.frames() / spb; };
    const double start = t.synth ? t.noteRegions[(size_t) index].startBeat : t.regions[(size_t) index].startBeat;
    const double length = t.synth ? t.noteRegions[(size_t) index].lengthBeats : beats(t.regions[(size_t) index]);
    double step = length;
    if (snapOn)
    {
        const double whole = std::round(length);
        step = whole >= 1.0 && std::fabs(length - whole) < 0.15 ? whole : std::ceil(length / 4.0) * 4.0;
    }
    const double at = start + step, end = at + length;
    auto inTheWay = [&](double a, double len) { return a < end - 0.15 && a + len > at + 0.15; };
    bool taken = false;
    for (int i = 0; i < (int) t.noteRegions.size() && t.synth; ++i) taken = taken || (i != index && inTheWay(t.noteRegions[(size_t) i].startBeat, t.noteRegions[(size_t) i].lengthBeats));
    for (int i = 0; i < (int) t.regions.size() && !t.synth; ++i) taken = taken || (i != index && !t.regions[(size_t) i].muted && inTheWay(t.regions[(size_t) i].startBeat, beats(t.regions[(size_t) i])));
    if (taken) { say(QStringLiteral("There is no room to repeat it: another clip comes right after. Move that one first, or repeat the last one.")); return -1; }
    remember();
    QString name;
    int made = -1;
    if (t.synth)
    {
        musicbrew::NoteRegion r = t.noteRegions[(size_t) index];
        r.startBeat = at; name = QString::fromStdString(r.name);
        t.noteRegions.push_back(r); made = (int) t.noteRegions.size() - 1;
    }
    else
    {
        musicbrew::Region r = t.regions[(size_t) index];
        r.startBeat = at; r.aligned.reset(); r.alignedFor = 0; name = QString::fromStdString(r.clip->name);
        t.regions.push_back(r); made = (int) t.regions.size() - 1;
    }
    sessionChanged();
    say(QStringLiteral("Repeated “%1”. Again for one more; Ctrl+Z takes it away.").arg(name));
    return made;
}

// ---------------- export ----------------

void AppController::exportMix(const QString& file)
{
    if (taking || exporting || session.tracks.empty()) return;
    setPlaying(false);
    exporting = true;
    say(QStringLiteral("Exporting the mix…"));
    QTimer::singleShot(80, this, [this, file] { if (file.isEmpty()) exportToUsualPlaces(false); else exportNow(file); exporting = false; });
}

// Stems: every track written as its own file, each starting at the start of the song so they line up
// when dropped into another program. Each is what that track sounds like in the mix (its effects, the
// console and tape, and its share of the Space reverb).
void AppController::exportStems(const QString& folder)
{
    if (taking || exporting || session.tracks.empty()) return;
    setPlaying(false);
    exporting = true;
    say(QStringLiteral("Exporting the tracks…"));
    QTimer::singleShot(80, this, [this, folder] { if (folder.isEmpty()) exportToUsualPlaces(true); else exportStemsNow(folder); exporting = false; });
}

static QString cleanName(QString n);

// Where exports go. On a tablet, the Music folder other apps see, not the one Android keeps for this app alone.
static QString musicFolder()
{
#if defined(Q_OS_ANDROID)
    return QStringLiteral("/storage/emulated/0/Music");
#else
    return QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
#endif
}

bool AppController::exportStemsNow(const QString& toFolder)
{
    catchUp();
    QString folder = toFolder;
    if (folder.isEmpty())
        folder = musicFolder() + QStringLiteral("/MusicBrew/Exports/%1 tracks %2")
                     .arg(name.isEmpty() ? QStringLiteral("Untitled") : name, QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm.ss")));
    if (!QDir().mkpath(folder)) { say(QStringLiteral("Could not make the folder %1.").arg(folder)); return false; }
    const bool wasRunning = output.running();
    if (wasRunning) output.stop();
    stemsMode = true;
    std::vector<bool> solos;
    for (auto& t : session.tracks) { solos.push_back(t.shared->solo.load()); t.shared->solo.store(false); }
    int written = 0, number = 0;
    QStringList quiet;
    for (auto& t : session.tracks)
    {
        ++number;
        if (t.shared->mute.load() || (t.regions.empty() && t.noteRegions.empty() && !t.drums)) continue;      // muted and empty tracks are left out
        t.shared->solo.store(true);
        stemLabel = QStringLiteral("%1 (%2 of %3)").arg(QString::fromStdString(t.name)).arg(number).arg(session.tracks.size());
        QString file = cleanName(QString::fromStdString(t.name));
        if (file.isEmpty()) file = QStringLiteral("Track");
        if (exportNow(QDir(folder).filePath(QStringLiteral("%1 %2.wav").arg(number, 2, 10, QLatin1Char('0')).arg(file)))) ++written;
        else quiet << QString::fromStdString(t.name);
        t.shared->solo.store(false);
    }
    for (size_t i = 0; i < session.tracks.size() && i < solos.size(); ++i) session.tracks[i].shared->solo.store(solos[i]);
    stemsMode = false; stemLabel.clear();
    lastExport = folder;
    if (wasRunning) { output.start(48000, bufferFrames); updateInput(); }
    say(written == 0 ? QStringLiteral("No tracks to export: they are all empty, muted or silent.")
                     : QStringLiteral("Exported %1 track%2 to %3%4").arg(written).arg(written == 1 ? "" : "s").arg(folder,
                           quiet.isEmpty() ? QString() : QStringLiteral(" (left out as silent: %1)").arg(quiet.join(QStringLiteral(", ")))));
    return written > 0;
}

bool AppController::exportNow(const QString& toFile)
{
    catchUp();
    QString file = toFile;
    if (file.isEmpty())
    {
        const QString dir = musicFolder() + QStringLiteral("/MusicBrew/Exports");
        QDir().mkpath(dir);
        file = QDir(dir).filePath(QStringLiteral("%1 %2.wav").arg(name.isEmpty() ? QStringLiteral("Untitled") : name, QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm.ss"))));
    }
    // The live audio stops while the engine renders the song as fast as it can.
    const bool wasRunning = !stemsMode && output.running();       // exporting stems stops and starts the audio once, around all of them
    if (wasRunning) output.stop();
    chordQueue.clear(); hushChord();
    const bool click = engine.getMetronome(), monitor = engine.monitorOn.exchange(false);
    engine.setMetronome(false);
    engine.stopRecording();
    engine.setPlaying(false);           // or the start of the song would go by in the silence below
    engine.stopAtEnd.store(true);
    engine.rewind();
    {   // let whatever was still ringing (reverb, echoes, an effect's buffers) die away first, so the file starts clean
        float l[512], r[512];
        for (int i = 0; i < (int) (4.0 * engine.sampleRate() / 512.0); ++i) engine.process(l, r, 512);
    }
    engine.setPlaying(true);
    const double sr = engine.sampleRate();
    const int64_t most = (int64_t) (songLength * sr * 60.0 / session.tempo) + (int64_t) (12.0 * sr);
    std::vector<float> inter;
    inter.reserve((size_t) most * 2);
    float l[512], r[512], peak = 0.0f;
    int64_t tail = 0;
    for (int64_t done = 0; done < most && tail < (int64_t) (10.0 * sr); done += 512)
    {
        engine.process(l, r, 512);
        for (int i = 0; i < 512; ++i) { inter.push_back(l[i]); inter.push_back(r[i]); peak = std::max(peak, std::max(std::fabs(l[i]), std::fabs(r[i]))); }
        if (!engine.isPlaying()) tail += 512;       // the reverb and echoes ring out
        if (done % (512 * 400) == 0)                // keep the window alive and show how far it is
        {
            say((stemsMode ? QStringLiteral("Exporting %1… ").arg(stemLabel) : QStringLiteral("Exporting the mix… ")) + QStringLiteral("%1%").arg((int) std::min<int64_t>(99, done * 100 / std::max<int64_t>(1, most - (int64_t) (12.0 * sr)))));
            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        }
    }
    engine.setPlaying(false);
    engine.stopAtEnd.store(false);
    engine.rewind();
    engine.setMetronome(click);
    engine.monitorOn.store(monitor);
    if (wasRunning) { output.start(48000, bufferFrames); updateInput(); }

    size_t frames = inter.size() / 2;
    while (frames > 0 && std::fabs(inter[2 * frames - 2]) < 1e-4f && std::fabs(inter[2 * frames - 1]) < 1e-4f) --frames;   // drop the silence at the end
    frames = std::min(inter.size() / 2, frames + (size_t) (0.3 * sr));
    if (peak < 1e-4f) { say(QStringLiteral("Nothing to export: the mix is silent.")); return false; }
    SF_INFO info {}; info.samplerate = (int) sr; info.channels = 2; info.format = SF_FORMAT_WAV | SF_FORMAT_PCM_24;
    SNDFILE* f = sf_open(file.toStdString().c_str(), SFM_WRITE, &info);
    if (!f) { say(QStringLiteral("Could not write %1.").arg(file)); return false; }
    sf_writef_float(f, inter.data(), (sf_count_t) frames);
    sf_close(f);
    lastExport = file;
    say(QStringLiteral("Exported %1 s to %2%3").arg((double) frames / sr, 0, 'f', 1).arg(file, peak >= 0.999f ? QStringLiteral(" (the mix hit the top: lower the master fader a little and export again)") : QString()));
    return true;
}

// Exports also go to Dropbox: a copy lands in the MusicBrew folder inside the Dropbox folder on this computer
// (Dropbox/MusicBrew/Exports, or an Exports folder beside the songs when they are kept elsewhere in Dropbox),
// and the Dropbox app carries it to the other computers. The export in Music/MusicBrew/Exports stays as before.
bool AppController::exportToUsualPlaces(bool stems)
{
    lastExport.clear();
    if (!(stems ? exportStemsNow(QString()) : exportNow(QString()))) return false;
    if (tablet()) say(stems ? QStringLiteral("Exported the tracks to this tablet's Music folder.") : QStringLiteral("Exported the mix to this tablet's Music folder."));
    const struct Told { AppController& a; ~Told() { if (a.tablet()) { a.exportSaid = a.msg; emit a.messageChanged(); } } } told { *this };      // the Share button stands beside this message
    const QString said = message();
    if (exportsToDropbox() && cloud->signedIn() && cloud->folderChosen())      // MusicBrew's own sync: it goes up on its own, now or when there is a connection
    {
        cloud->sendExport(lastExport);
        say(said + (said.endsWith(QLatin1Char('.')) ? QString() : QStringLiteral(".")) + QStringLiteral(" A copy is going to Exports in your Dropbox folder."));
        return true;
    }
    const QString copy = copyExportToDropbox(lastExport);
    if (!copy.isEmpty()) say(said + (said.endsWith(QLatin1Char('.')) ? QString() : QStringLiteral(".")) + QStringLiteral(" A copy is in %1.").arg(shownPath(copy)));
    return true;
}

QVariantMap AppController::shareInfo() const
{
    const QFileInfo f(lastExport);
    qint64 bytes = f.size(); int files = 1;
    if (f.isDir()) { bytes = 0; files = 0; for (const QFileInfo& x : QDir(lastExport).entryInfoList({ QStringLiteral("*.wav") }, QDir::Files)) { bytes += x.size(); ++files; } }
    const double mb = (double) bytes / 1e6;
    auto shown = [](double v) { return v < 1.0 ? QStringLiteral("under 1 MB") : QStringLiteral("about %1 MB").arg((int) std::lround(v)); };
    return { { "there", files > 0 && f.exists() }, { "tracks", f.isDir() }, { "files", files }, { "name", f.isDir() ? f.fileName() : f.completeBaseName() }, { "size", shown(mb) },
             { "smallSize", shown(mb / 288000.0 * 32000.0 ) } };          // 48000 Hz, two sides, 3 bytes each, against 256 kbit/s
}

void AppController::shareExport(bool small)
{
#if defined(MB_TABLET)
    const QFileInfo f(lastExport);
    if (!f.exists()) { say(QStringLiteral("That export is not there any more. Export again, then share it.")); return; }
    const QString title = f.isDir() ? f.fileName() : f.completeBaseName();
    QStringList files;
    if (f.isDir()) for (const QFileInfo& x : QDir(lastExport).entryInfoList({ QStringLiteral("*.wav") }, QDir::Files, QDir::Name)) files << x.filePath();
    else files << lastExport;
    const QString m4a = f.path() + QLatin1Char('/') + f.completeBaseName() + QStringLiteral(".m4a");
    auto send = [this, title](const QStringList& what) { if (!shareFiles(what, title)) say(QStringLiteral("Android could not open its list of apps to share with.")); };
    if (!small || f.isDir()) { send(files); return; }
    if (QFile::exists(m4a) && QFileInfo(m4a).lastModified() >= f.lastModified()) { send({ m4a }); return; }
    if (loading || taking || exporting) { say(QStringLiteral("Wait until this has finished, then share it.")); return; }
    loading = true; emit busyChanged();
    say(QStringLiteral("Making a small file to send…"));
    if (loader.joinable()) loader.join();
    loader = std::thread([this, from = lastExport, m4a, send] {
        QString error;
        const QString part = m4a + QStringLiteral(".part");        // whole, or not there
        const bool ok = convertToM4a(from, part, error) && (!QFile::exists(m4a) || QFile::remove(m4a)) && QFile::rename(part, m4a);
        if (!ok) QFile::remove(part);
        QMetaObject::invokeMethod(this, [this, ok, error, m4a, send] {
            loading = false; emit busyChanged();
            if (!ok) { say(QStringLiteral("Could not share it: %1. The full-quality file can still be shared.").arg(error)); exportSaid = msg; emit messageChanged(); return; }
            say(QStringLiteral("The small file is beside the export, in this tablet's Music folder.")); exportSaid = msg; emit messageChanged();
            send({ m4a });
        }, Qt::QueuedConnection);
    });
#else
    Q_UNUSED(small)
#endif
}

bool AppController::exportsToDropbox() const { return QSettings().value("exports/dropbox", true).toBool(); }

void AppController::setExportsToDropbox(bool on)
{
    if (on == exportsToDropbox()) return;
    QSettings().setValue("exports/dropbox", on);
    emit exportsToDropboxChanged();
}

// The Dropbox folders on this computer. The Dropbox app writes where they are in ~/.dropbox/info.json;
// without that file, ~/Dropbox is where it puts its folder unless told otherwise.
static QStringList dropboxFolders()
{
    QStringList out;
    QFile info(QDir::home().filePath(QStringLiteral(".dropbox/info.json")));
    if (info.open(QIODevice::ReadOnly))
    {
        const QJsonObject o = QJsonDocument::fromJson(info.readAll()).object();
        for (const QString& account : { QStringLiteral("personal"), QStringLiteral("business") })
        {
            const QString path = o.value(account).toObject().value(QStringLiteral("path")).toString();
            if (!path.isEmpty() && QFileInfo(path).isDir()) out << QDir::cleanPath(path);
        }
    }
    const QString plain = QDir::home().filePath(QStringLiteral("Dropbox"));
    if (QFileInfo(plain).isDir() && !out.contains(plain)) out << plain;
    return out;
}

QString AppController::dropboxExportsFolder() const
{
    if (!exportsToDropbox()) return QString();
    const QStringList boxes = dropboxFolders();
    if (boxes.isEmpty()) return QString();
    const QString songs = QDir::cleanPath(songsDir);
    for (const QString& box : boxes)       // songs kept in a folder inside Dropbox: the exports go beside them
        if (songs.startsWith(box + QLatin1Char('/'))) return QDir(songs).filePath(QStringLiteral("Exports"));
    return QDir(boxes.first()).filePath(QStringLiteral("MusicBrew/Exports"));
}

QString AppController::copyExportToDropbox(const QString& path)
{
    const QString to = dropboxExportsFolder();
    const QFileInfo from(path);
    if (to.isEmpty() || path.isEmpty() || !from.exists()) return QString();
    if (QFileInfo(from.absolutePath()) == QFileInfo(to)) return QString();      // it was exported straight into Dropbox
    const QString target = QDir(to).filePath(from.fileName());
    bool ok = QDir().mkpath(to);
    if (ok && from.isDir())                 // the tracks: a folder of WAV files
    {
        ok = QDir().mkpath(target);
        for (const QFileInfo& f : QDir(path).entryInfoList(QDir::Files))
        {
            const QString dest = QDir(target).filePath(f.fileName());
            QFile::remove(dest);
            ok = QFile::copy(f.filePath(), dest) && ok;
        }
    }
    else if (ok) { QFile::remove(target); ok = QFile::copy(path, target); }
    if (!ok) { say(message() + (message().endsWith(QLatin1Char('.')) ? QString() : QStringLiteral(".")) + QStringLiteral(" It could not be copied to %1.").arg(shownPath(to))); return QString(); }
    return to;
}

// ---------------- effects ----------------

musicbrew::Track* AppController::effectTrack()
{
    if (selected < 0 || selected >= (int) session.tracks.size()) return nullptr;
    auto& t = session.tracks[(size_t) selected];
    return t.groove < 0 && !t.kit ? &t : nullptr;       // audio tracks
}
musicbrew::VoxInsert* AppController::vox() const
{
    auto* t = effectTrack();
    return t && t->insert ? dynamic_cast<musicbrew::VoxInsert*>(t->insert.get()) : nullptr;
}
bool AppController::effectsShown() const { return effectTrack() != nullptr; }

QVariantMap AppController::effect() const
{
    auto* v = vox();
    if (!v) return {};
    QVariantList values;
    for (int i = 0; i < v->numParams(); ++i) values.append((double) v->param(i));
    return { { "type", "voxbrew" }, { "name", "VoxBrew" }, { "enabled", v->enabled.load() }, { "values", values } };
}

QVariantList AppController::effectSpecs() const
{
    QVariantList out;
    for (int i = 0; i < voxbrew::pCount; ++i)
    {
        const auto& s = voxbrew::kSpecs[i];
        out.append(QVariantMap { { "name", QString::fromUtf8(s.name) }, { "short", QString::fromUtf8(s.shortName) }, { "min", s.min }, { "max", s.max },
                                 { "def", s.def }, { "unit", QString::fromUtf8(s.unit) }, { "kind", (int) s.kind }, { "help", QString::fromUtf8(s.description) } });
    }
    return out;
}

QStringList AppController::effectPresets() const
{
    QStringList out;
    for (int i = 0; i < voxbrew::kNumPresets; ++i) out << QString::fromUtf8(voxbrew::kPresets[i].name);
    return out;
}

QString AppController::effectText(int param, double value) const
{
    if (param < 0 || param >= voxbrew::pCount) return {};
    const auto& s = voxbrew::kSpecs[param];
    char buf[64];
    if (s.kind == voxbrew::kChoice) { voxbrew::choiceLabel(param, (int) std::lround(value), buf, sizeof buf); QString t = QString::fromUtf8(buf); const int colon = t.indexOf(": "); return colon >= 0 ? t.mid(colon + 2) : t; }
    if (s.kind == voxbrew::kBool) return value > 0.5 ? QStringLiteral("On") : QStringLiteral("Off");
    if (s.kind == voxbrew::kInt) return QString::number((int) std::lround(value));
    const QString unit = QString::fromUtf8(s.unit);
    if (unit == "dB") return value <= -59.9 ? QStringLiteral("Off") : QStringLiteral("%1 dB").arg(value, 0, 'f', 1);
    if (unit == "st") return QStringLiteral("%1 st").arg(value, 0, 'f', 1);
    return QStringLiteral("%1 %2").arg(std::lround(value)).arg(unit).trimmed();
}

QString AppController::effectReadout() const
{
    auto* v = vox();
    if (!v) return {};
    auto name = [](float midi) { char b[16]; voxbrew::noteName((int) std::lround(midi), b, sizeof b); return QString::fromLatin1(b); };
    const float in = v->inputNote();
    QStringList voices;
    for (int i = 1; i < voxbrew::Harmonizer::kNumVoices; ++i) if (v->voiceNote(i) > 1.0f) voices << name(v->voiceNote(i));
    return in > 1.0f ? QStringLiteral("You %1   Voices %2").arg(name(in), voices.isEmpty() ? QStringLiteral("—") : voices.join(' ')) : QStringLiteral("Listening…");
}

static std::shared_ptr<musicbrew::Insert>* slotOf(musicbrew::Track& t, const QString& type)
{
    return type == QLatin1String("levelbrew") ? &t.level : type == QLatin1String("tunebrew") ? &t.tune : type == QLatin1String("voxbrew") ? &t.insert : type == QLatin1String("amp") ? &t.amp : type == QLatin1String("eq") ? &t.eq : type == QLatin1String("compressor") ? &t.comp : type == QLatin1String("spacebrew") ? &t.space : nullptr;
}

void AppController::addEffect(const QString& type)
{
    remember();
    auto* t = effectTrack();
    auto* slot = t ? slotOf(*t, type) : nullptr;
    if (!slot || *slot) return;
    if (type != QLatin1String("voxbrew"))
    {
        if (type == QLatin1String("levelbrew")) *slot = std::make_shared<musicbrew::LevelInsert>(engine.sampleRate());
        else if (type == QLatin1String("tunebrew")) *slot = std::make_shared<musicbrew::TuneInsert>(engine.sampleRate());
        else if (type == QLatin1String("spacebrew")) *slot = std::make_shared<musicbrew::SpaceInsert>(engine.sampleRate());
        else if (type == QLatin1String("eq")) *slot = std::make_shared<musicbrew::EqInsert>(engine.sampleRate());
        else if (type == QLatin1String("amp")) *slot = std::make_shared<musicbrew::AmpInsert>(engine.sampleRate());
        else *slot = std::make_shared<musicbrew::CompInsert>(engine.sampleRate());
        const QString trackName = QString::fromStdString(t->name);
        const bool empty = t->regions.empty();
        sessionChanged();
        applySongKey();
        emit effectChanged();
        if (type == QLatin1String("tunebrew"))
        {
            say(session.keyRoot < 0 ? QStringLiteral("TuneBrew added to “%1”. The song has no key yet, so it tunes to the nearest semitone; press Shift+K on a track with the music, or set the key on VoxBrew.").arg(trackName)
                                    : QStringLiteral("TuneBrew added to “%1”, in the song's key: %2. K tries the next likely key.").arg(trackName, songKey()));
            return;
        }
        if (type == QLatin1String("eq"))
        {
            say(QStringLiteral("EQ added to “%1”. For a voice, try Low cut around 80 to 100 Hz first.").arg(trackName));
            return;
        }
        if (type == QLatin1String("spacebrew"))
        {
            say(QStringLiteral("SpaceBrew added to “%1”: a reverb and echo of its own. The Space knob in the mixer is still the shared reverb; turn one of them down if it gets washy.").arg(trackName));
            return;
        }
        if (type == QLatin1String("amp"))
        {
            say(QStringLiteral("AmpBrew added to “%1”: a guitar amp on the left, a bass amp on the right. Press IN on the track to play through it.").arg(trackName));
            return;
        }
        say(type == QLatin1String("levelbrew")
                ? (empty ? QStringLiteral("LevelBrew added to “%1”. It starts riding as soon as there is a take on the track.").arg(trackName)
                         : QStringLiteral("LevelBrew added to “%1”. It has read the take; the picture shows the ride.").arg(trackName))
                : QStringLiteral("Compressor added to “%1”. Turn Squeeze up until the meter moves a few dB on the loud lines.").arg(trackName));
        return;
    }
    t->insert = std::make_shared<musicbrew::VoxInsert>(engine.sampleRate());
    const QString trackName = QString::fromStdString(t->name);
    sessionChanged();
    applySongKey();
    emit effectChanged();
    say(session.keyRoot < 0 ? QStringLiteral("VoxBrew added to “%1”. Set the key of the song first.").arg(trackName)
                            : QStringLiteral("VoxBrew added to “%1”, in the song's key: %2. If the harmonies sound off, K tries the next likely key.").arg(trackName, songKey()));
}

void AppController::removeEffect(const QString& type)
{
    remember();
    auto* t = effectTrack();
    auto* slot = t ? slotOf(*t, type) : nullptr;
    if (!slot || !*slot) return;
    slot->reset();
    sessionChanged();
    emit effectChanged();
}

void AppController::setEffectEnabled(const QString& type, bool on)
{
    remember();
    auto* t = effectTrack();
    auto* slot = t ? slotOf(*t, type) : nullptr;
    if (!slot || !*slot || (*slot)->enabled.load() == on) return;
    (*slot)->enabled.store(on); markChanged(); emit effectChanged();
}

static std::string autoIdOf(const QString& type, int knob);

void AppController::setRackKnob(const QString& type, int knob, double value)
{
    auto* t = effectTrack();
    if (t && automated(*t, QString::fromStdString(autoIdOf(type, knob)))) return;
    remember(QStringLiteral("knob %1 %2 %3").arg(selected).arg(type).arg(knob));
    auto* slot = t ? slotOf(*t, type) : nullptr;
    if (!slot || !*slot || type == QLatin1String("voxbrew")) return;
    (*slot)->setParam(knob, (float) value); markChanged();
    if (type == QLatin1String("levelbrew")) emit effectChanged(); else emit rackValuesChanged();        // LevelBrew's picture follows its knobs
}

QVariantMap AppController::rackValues() const
{
    QVariantMap out;
    const auto* t = effectTrack();
    if (!t) return out;
    const std::pair<const char*, const musicbrew::Insert*> all[] = { { "levelbrew", t->level.get() }, { "tunebrew", t->tune.get() }, { "amp", t->amp.get() }, { "eq", t->eq.get() }, { "compressor", t->comp.get() }, { "spacebrew", t->space.get() } };
    for (const auto& [type, fx] : all)
    {
        if (!fx) continue;
        QVariantList v;
        for (int i = 0; i < fx->numParams(); ++i) v.append((double) fx->param(i));
        out.insert(QString::fromLatin1(type), v);
    }
    return out;
}

QVariantList AppController::rack() const
{
    QVariantList out;
    const auto* t = effectTrack();
    if (!t) return out;
    auto knobs = [](const musicbrew::Insert* fx, const musicbrew::EffectKnob* k, int n)
    {
        QVariantList list;
        for (int i = 0; i < n; ++i)
            list.append(QVariantMap { { "name", QString::fromLatin1(k[i].name) }, { "min", k[i].min }, { "max", k[i].max }, { "def", k[i].def },
                                      { "unit", QString::fromLatin1(k[i].unit) }, { "value", fx ? (double) fx->param(i) : (double) k[i].def } });
        return list;
    };
    auto entry = [](const char* type, const char* name, const char* role, const char* about, const musicbrew::Insert* fx, QVariantList k)
    {
        return QVariantMap { { "type", QString::fromLatin1(type) }, { "name", QString::fromLatin1(name) }, { "role", QString::fromLatin1(role) }, { "about", QString::fromUtf8(about) },
                             { "present", fx != nullptr }, { "enabled", fx && fx->enabled.load() }, { "knobs", k } };
    };
    out.append(entry("levelbrew", "LevelBrew", "Vocal rider", "LevelBrew reads the whole take and rides its level, like a hand on the fader, so quiet lines come up and loud ones come down.",
                     t->level.get(), knobs(t->level.get(), musicbrew::LevelInsert::kKnobs, musicbrew::LevelInsert::pCount)));
    out.append(entry("tunebrew", "TuneBrew", "Pitch correction", "TuneBrew pulls each sung note to the nearest note of the song's key: gently for a natural voice, or hard for the robotic sound.",
                     t->tune.get(), knobs(t->tune.get(), musicbrew::TuneInsert::kKnobs, musicbrew::TuneInsert::pCount)));
    out.append(entry("voxbrew", "VoxBrew", "Harmonizer", "VoxBrew turns one voice into a tuned lead and harmonies in key.", t->insert.get(), {}));
    out.append(entry("amp", "AmpBrew", "Twin vintage amps", "AmpBrew plays the track through two small valve amps at once, a guitar amp and a bass amp, with one trailing the other.",
                     t->amp.get(), knobs(t->amp.get(), musicbrew::AmpInsert::kKnobs, musicbrew::AmpInsert::pCount)));
    out.append(entry("eq", "EQ", "Tone", "The EQ cuts rumble and gives the track more or less low, middle and top.",
                     t->eq.get(), knobs(t->eq.get(), musicbrew::EqInsert::kKnobs, musicbrew::EqInsert::pCount)));
    out.append(entry("compressor", "Compressor", "Squeeze", "The compressor holds the loudest moments down so the track sits steady and dense. The loudness stays the same.",
                     t->comp.get(), knobs(t->comp.get(), musicbrew::CompInsert::kKnobs, musicbrew::CompInsert::pCount)));
    out.append(entry("spacebrew", "SpaceBrew", "Reverb and echo", "SpaceBrew gives this track a reverb and echo of its own, apart from the Space every track shares.",
                     t->space.get(), knobs(t->space.get(), musicbrew::SpaceInsert::kKnobs, musicbrew::SpaceInsert::pCount)));
    return out;
}

// What TuneBrew hears and does, for its display.
QString AppController::tuneReadout() const
{
    const auto* t = effectTrack();
    const auto* tune = t ? dynamic_cast<const musicbrew::TuneInsert*>(t->tune.get()) : nullptr;
    if (!tune) return {};
    static const char* names[12] = { "C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B" };
    const float hz = tune->sungHz(), target = tune->targetNote();
    if (hz <= 0.0f || target < 0.0f) return QStringLiteral("Listening…");
    const int note = (int) std::lround(target);
    const double off = 1200.0 * std::log2(hz / (440.0 * std::pow(2.0, (note - 69) / 12.0)));
    return QStringLiteral("%1%2   sung %3%4 cents").arg(QString::fromUtf8(names[((note % 12) + 12) % 12])).arg(note / 12 - 1).arg(off >= 0 ? QStringLiteral("+") : QString()).arg(off, 0, 'f', 0);
}

QVariantMap AppController::levelCurve() const
{
    const auto* t = effectTrack();
    const auto* rider = t ? dynamic_cast<const musicbrew::LevelInsert*>(t->level.get()) : nullptr;
    if (!rider) return {};
    const double seconds = songLength * 60.0 / session.tempo;
    std::vector<float> level, ride;
    rider->display(240, seconds, level, ride);
    QVariantList l, r;
    for (float v : level) l.append((double) v);
    for (float v : ride) r.append((double) v);
    return { { "seconds", seconds }, { "level", l }, { "ride", r } };
}

// A track's clips as one mono line from the start of the song (what the track plays, before its effects).
std::vector<float> AppController::trackMono(const musicbrew::Track& t) const
{
    const double spb = engine.sampleRate() * 60.0 / session.tempo;
    std::vector<float> mono((size_t) std::max<int64_t>(1, (int64_t) std::llround(songLength * spb)), 0.0f);
    for (const auto& r : t.regions)
    {
        if (r.muted) continue;
        const auto& clip = r.playClip();
        const int64_t start = (int64_t) std::llround(r.startBeat * spb), off = r.playOffset(), n = std::min<int64_t>(r.playFrames(), (int64_t) mono.size() - start);
        for (int64_t i = 0; i < n; ++i) mono[(size_t) (start + i)] += 0.5f * (clip->left[(size_t) (off + i)] + clip->right[(size_t) (off + i)]);
    }
    return mono;
}

// ---------------- doubles ----------------

QString AppController::leadNameOf(const musicbrew::Track& t) const
{
    if (t.guide) for (const auto& other : session.tracks) if (other.shared == t.guide) return QString::fromStdString(other.name);
    return {};
}

static double tightnessOf(int sync) { return sync <= 0 ? 0.0 : sync == 1 ? 0.5 : sync == 2 ? 0.85 : 1.0; }

// Lines every double up with its lead. Each clip is only worked out again when it, its lead or the
// tightness has changed. Runs before the song is handed to the audio engine.
void AppController::alignDoubles()
{
    const double sr = engine.sampleRate(), spb = sr * 60.0 / session.tempo;
    bool waiting = false;
    for (auto& t : session.tracks)
    {
        if (!t.guide) continue;
        const musicbrew::Track* lead = nullptr;
        for (const auto& other : session.tracks) if (other.shared == t.guide && &other != &t) lead = &other;
        if (!lead) { t.guide.reset(); for (auto& r : t.regions) { r.aligned.reset(); r.alignedFor = 0; } continue; }   // the lead is gone: an ordinary track again
        if (t.sync <= 0) { for (auto& r : t.regions) { r.aligned.reset(); r.alignedFor = 0; } continue; }
        uint64_t leadSig = 1469598103934665603ull;
        auto mix = [](uint64_t& sig, uint64_t v) { sig = (sig ^ v) * 1099511628211ull; };
        for (const auto& r : lead->regions) { if (r.muted) continue; mix(leadSig, (uint64_t) (uintptr_t) r.clip.get()); mix(leadSig, (uint64_t) std::llround(r.startBeat * spb / 48.0)); mix(leadSig, (uint64_t) r.offset); mix(leadSig, (uint64_t) r.frames()); }
        std::vector<float> leadMono;
        for (auto& r : t.regions)
        {
            if (r.muted) continue;
            uint64_t sig = leadSig;
            mix(sig, (uint64_t) (uintptr_t) r.clip.get()); mix(sig, (uint64_t) std::llround(r.startBeat * spb / 48.0)); mix(sig, (uint64_t) r.offset); mix(sig, (uint64_t) r.frames()); mix(sig, (uint64_t) t.sync + 7);
            if (sig == r.alignedFor) continue;
            if (lead->regions.empty()) { r.aligned.reset(); r.alignedFor = sig; continue; }
            if (!waiting) { QGuiApplication::setOverrideCursor(Qt::WaitCursor); waiting = true; }
            if (leadMono.empty()) leadMono = trackMono(*lead);
            const int64_t start = (int64_t) std::llround(r.startBeat * spb), n = r.frames();
            // The same stretch of song from both takes, starting together.
            std::vector<float> leadPart((size_t) n, 0.0f), mine((size_t) n);
            for (int64_t i = 0; i < n; ++i)
            {
                if (start + i >= 0 && start + i < (int64_t) leadMono.size()) leadPart[(size_t) i] = leadMono[(size_t) (start + i)];
                mine[(size_t) i] = 0.5f * (r.clip->left[(size_t) (r.offset + i)] + r.clip->right[(size_t) (r.offset + i)]);
            }
            const musicbrew::TimeMap map = musicbrew::alignTakes(leadPart.data(), (long) n, mine.data(), (long) n, sr);
            auto out = std::make_shared<musicbrew::AudioClip>();
            out->sampleRate = sr; out->name = r.clip->name;
            musicbrew::stretchToMap(r.clip->left.data() + r.offset, r.clip->right.data() + r.offset, (long) n, sr, map, tightnessOf(t.sync), (long) n, out->left, out->right);
            r.aligned = out; r.alignedFor = sig;
            const int matched = (int) std::lround(100.0 * map.matched);
            alignNote = matched < 40 ? QStringLiteral("“%1” does not seem to be the same performance as “%2”, so it was left as it is.").arg(QString::fromStdString(t.name), QString::fromStdString(lead->name))
                                     : QStringLiteral("“%1” lined up with “%2”: it was %3 ms out on average, %4% of it matched.").arg(QString::fromStdString(t.name), QString::fromStdString(lead->name)).arg(map.averageShift() * 1000.0, 0, 'f', 0).arg(matched);
        }
    }
    if (waiting) { QGuiApplication::restoreOverrideCursor(); if (!alignNote.isEmpty()) QTimer::singleShot(0, this, [this, note = alignNote] { if (!taking) say(note); }); }
}

// Adds a double under the selected vocal track: a second take that is kept in time with it.
void AppController::addDouble()
{
    if (taking || exporting || session.tracks.size() >= 32) return;
    auto* sel = effectTrack();
    if (!sel) { say(QStringLiteral("Select the vocal track you want to double first.")); return; }
    int lead = selected;
    if (sel->guide) for (int i = 0; i < (int) session.tracks.size(); ++i) if (session.tracks[(size_t) i].shared == sel->guide) lead = i;   // from a double: another double of the same lead
    const musicbrew::Track& from = session.tracks[(size_t) lead];
    int count = 0, at = lead + 1;
    for (int i = 0; i < (int) session.tracks.size(); ++i) if (session.tracks[(size_t) i].guide == from.shared) { ++count; at = std::max(at, i + 1); }
    musicbrew::Track t;
    t.name = (QString::fromStdString(from.name) + QStringLiteral(" double") + (count > 0 ? QStringLiteral(" %1").arg(count + 1) : QString())).toStdString();
    t.kind = "audio";
    t.guide = from.shared;
    t.shared->send.store(from.shared->send.load());
    if (from.tune)      // tuned like its lead
    {
        t.tune = std::make_shared<musicbrew::TuneInsert>(engine.sampleRate());
        for (int p = 0; p < from.tune->numParams(); ++p) t.tune->setParam(p, from.tune->param(p));
    }
    const QString leadName = QString::fromStdString(from.name);
    session.tracks.insert(session.tracks.begin() + at, std::move(t));
    remember();
    sessionChanged();
    setSelectedTrack(at);
    say(QStringLiteral("Double added under “%1”. Record or drop the second take onto it and it lines itself up with the lead.").arg(leadName));
}

void AppController::setDoubleSync(int level)
{
    remember();
    auto* t = effectTrack();
    if (!t || !t->guide || taking || exporting) return;
    level = std::clamp(level, 0, 3);
    if (level == t->sync) return;
    t->sync = level;
    alignNote.clear();
    sessionChanged();
    static const char* names[4] = { "Off: the double plays as it was sung", "Loose: pulled halfway to the lead", "Tight: pulled most of the way to the lead", "Locked: every syllable on the lead" };
    say(alignNote.isEmpty() || level == 0 ? QString::fromLatin1(names[level]) + QLatin1Char('.') : QString::fromLatin1(names[level]) + QStringLiteral(". ") + alignNote);
}

// A rider needs to have read its track before the song plays. This renders the track's clips to one mono
// line and hands it over, but only when the clips have changed since last time.
void AppController::feedRiders()
{
    const double spb = engine.sampleRate() * 60.0 / session.tempo;
    for (auto& t : session.tracks)
    {
        auto* rider = dynamic_cast<musicbrew::LevelInsert*>(t.level.get());
        if (!rider) continue;
        uint64_t sig = 1469598103934665603ull;
        auto mix = [&sig](uint64_t v) { sig = (sig ^ v) * 1099511628211ull; };
        for (const auto& r : t.regions) { mix((uint64_t) (uintptr_t) r.playClip().get()); mix((uint64_t) std::llround(r.startBeat * spb)); mix((uint64_t) r.playOffset()); mix((uint64_t) r.playFrames()); }
        mix((uint64_t) t.regions.size() + 1);
        if (sig == rider->signature()) continue;
        rider->setAudio(trackMono(t), sig);
    }
}

void AppController::setEffectParam(int param, double value)
{
    remember(QStringLiteral("vox %1 %2").arg(selected).arg(param));
    auto* v = vox();
    if (!v) return;
    v->setParam(param, (float) value); markChanged(); emit effectChanged();
    // Setting the key by hand on VoxBrew sets the song's key.
    if (param == voxbrew::pKey || param == voxbrew::pScale)
    {
        const int scale = (int) v->param(voxbrew::pScale);
        session.keyRoot = (int) v->param(voxbrew::pKey);
        session.keyMinor = scale == voxbrew::kMinor || scale == voxbrew::kHarmonicMinor || scale == voxbrew::kMelodicMinor || scale == voxbrew::kMinorPent || scale == voxbrew::kBlues || scale == voxbrew::kDorian;
        tuneToSongKey(scale);
        emit keyChanged();
    }
}

void AppController::loadEffectPreset(int index)
{
    remember();
    auto* v = vox();
    if (!v) return;
    v->loadPreset(index); markChanged(); emit effectChanged();
    say(QStringLiteral("VoxBrew: %1.").arg(effectPresets().value(index)));
}

// ---------------- mixer ----------------

// ---- Automation ----------------------------------------------------------------------------------------------------
// The effect knobs that can follow a line: the ones that are safe to turn from the audio thread and that
// make sense to move during a song.
namespace
{
struct AutoKnobs { const char* type; int chain; const musicbrew::EffectKnob* knobs; int count; const char* title; std::vector<const char*> symbols; };
const std::vector<AutoKnobs>& autoKnobs()
{
    static const std::vector<AutoKnobs> list = {
        { "tunebrew", 1, musicbrew::TuneInsert::kKnobs, musicbrew::TuneInsert::pCount, "TuneBrew", { "amount", "retune" } },
        { "amp", 3, musicbrew::AmpInsert::kKnobs, musicbrew::AmpInsert::pCount, "AmpBrew", { "drive", "blend", "tone" } },
        { "eq", 4, musicbrew::EqInsert::kKnobs, musicbrew::EqInsert::pCount, "EQ", { "lowCut", "low", "mid", "high", "deEss" } },
        { "compressor", 5, musicbrew::CompInsert::kKnobs, musicbrew::CompInsert::pCount, "Compressor", { "squeeze" } },
        { "spacebrew", 6, musicbrew::SpaceInsert::kKnobs, musicbrew::SpaceInsert::pCount, "SpaceBrew", { "mix", "echo", "repeats" } },
    };
    return list;
}
// Works out what a line's id means. False: there is no such control.
bool autoTarget(const std::string& id, musicbrew::AutoLane& lane, QString* name = nullptr, QString* unit = nullptr)
{
    lane.id = id; lane.param = 0; lane.min = 0.0f; lane.max = 1.0f;
    if (id == "volume") { lane.chain = musicbrew::AutoRT::kVolume; if (name) *name = QStringLiteral("Volume"); return true; }
    if (id == "pan") { lane.chain = musicbrew::AutoRT::kPan; if (name) *name = QStringLiteral("Pan"); return true; }
    if (id == "space") { lane.chain = musicbrew::AutoRT::kSend; if (name) *name = QStringLiteral("Space"); return true; }
    const size_t colon = id.find(':');
    if (colon == std::string::npos) return false;
    for (const auto& fx : autoKnobs())
        if (id.compare(0, colon, fx.type) == 0)
            for (int i = 0; i < fx.count; ++i)
                if (id.compare(colon + 1, std::string::npos, fx.knobs[i].symbol) == 0 && std::find_if(fx.symbols.begin(), fx.symbols.end(), [&](const char* sy) { return id.compare(colon + 1, std::string::npos, sy) == 0; }) != fx.symbols.end())
                {
                    lane.chain = fx.chain; lane.param = i; lane.min = fx.knobs[i].min; lane.max = fx.knobs[i].max;
                    if (name) *name = QStringLiteral("%1: %2").arg(QString::fromLatin1(fx.title), QString::fromLatin1(fx.knobs[i].name));
                    if (unit) *unit = QString::fromLatin1(fx.knobs[i].unit);
                    return true;
                }
    return false;
}
const std::shared_ptr<musicbrew::Insert>& chainOf(const musicbrew::Track& t, int chain)
{
    static const std::shared_ptr<musicbrew::Insert> none;
    return chain == 1 ? t.tune : chain == 3 ? t.amp : chain == 4 ? t.eq : chain == 5 ? t.comp : chain == 6 ? t.space : none;
}
// Where a control stands now, as 0..1 of its travel.
double autoNow(const musicbrew::Track& t, const musicbrew::AutoLane& lane)
{
    if (lane.chain == musicbrew::AutoRT::kVolume) return t.shared->gain.load();
    if (lane.chain == musicbrew::AutoRT::kPan) return (t.shared->pan.load() + 1.0) * 0.5;
    if (lane.chain == musicbrew::AutoRT::kSend) return t.shared->send.load();
    const auto& fx = chainOf(t, lane.chain);
    return fx && lane.max > lane.min ? std::clamp((fx->param(lane.param) - lane.min) / (lane.max - lane.min), 0.0f, 1.0f) : 0.5;
}
musicbrew::AutoLane* laneOf(musicbrew::Track& t, const std::string& id)
{
    for (auto& l : t.automation) if (l.id == id) return &l;
    return nullptr;
}
} // namespace

// The id of the line an effect's knob would follow ("": that knob cannot be automated).
static std::string autoIdOf(const QString& type, int knob)
{
    for (const auto& fx : autoKnobs())
        if (type == QLatin1String(fx.type) && knob >= 0 && knob < fx.count)
            for (const char* sy : fx.symbols) if (std::strcmp(sy, fx.knobs[knob].symbol) == 0) return std::string(fx.type) + ":" + sy;
    return {};
}

QVariantList AppController::automationChoices(int track) const
{
    QVariantList out;
    if (track < 0 || track >= (int) session.tracks.size()) return out;
    const auto& t = session.tracks[(size_t) track];
    auto add = [&](const std::string& id)
    {
        musicbrew::AutoLane lane; QString name;
        if (!autoTarget(id, lane, &name)) return;
        bool used = false;
        for (const auto& l : t.automation) if (l.id == id && !l.points.empty()) used = true;
        out.append(QVariantMap { { "id", QString::fromStdString(id) }, { "name", name }, { "used", used }, { "shown", t.autoShown == id } });
    };
    add("volume"); add("pan"); add("space");
    for (const auto& fx : autoKnobs())
        if (chainOf(t, fx.chain))
            for (const char* sy : fx.symbols) add(std::string(fx.type) + ":" + sy);
    return out;
}

QVariant AppController::autoMapOf(const musicbrew::Track& t) const
{
    if (t.autoShown.empty()) return {};
    musicbrew::AutoLane lane; QString name;
    if (!autoTarget(t.autoShown, lane, &name)) return {};
    QVariantList points;
    for (const auto& l : t.automation) if (l.id == t.autoShown) for (const auto& p : l.points) { points.append(p.beat); points.append((double) p.value); }
    return QVariantMap { { "id", QString::fromStdString(t.autoShown) }, { "name", name }, { "points", points }, { "now", autoNow(t, lane) } };
}

// A change to a line alone: the clips are as they were, so only the engine and the track's own entry are told.
void AppController::autoChanged(int track)
{
    markChanged();
    engine.publish(session.makeSnapshot(engine.sampleRate()));
    if (track >= 0 && track < trackList.size()) { QVariantMap m = trackList[track].toMap(); m["auto"] = autoMapOf(session.tracks[(size_t) track]); trackList[track] = m; }
    emit tracksChanged();
}

// True when that control follows a line on the track (so it cannot be set by hand).
bool AppController::automated(const musicbrew::Track& t, const QString& id, bool tell)
{
    for (const auto& l : t.automation)
        if (!l.points.empty() && l.id == id.toStdString())
        {
            musicbrew::AutoLane lane; QString name;
            autoTarget(l.id, lane, &name);
            if (tell) say(QStringLiteral("%1 follows its automation line on “%2”. Move the line to change it, or clear the line.").arg(name, QString::fromStdString(t.name)));
            return true;
        }
    return false;
}

void AppController::showAutomation(int track, const QString& id)
{
    if (track < 0 || track >= (int) session.tracks.size()) return;
    auto& t = session.tracks[(size_t) track];
    musicbrew::AutoLane lane;
    t.autoShown = !id.isEmpty() && autoTarget(id.toStdString(), lane) ? id.toStdString() : std::string();
    autoChanged(track);
}

int AppController::addAutoPoint(int track, double beat, double value)
{
    if (taking || exporting || track < 0 || track >= (int) session.tracks.size()) return -1;
    auto& t = session.tracks[(size_t) track];
    musicbrew::AutoLane fresh;
    if (t.autoShown.empty() || !autoTarget(t.autoShown, fresh)) return -1;
    remember();
    auto* lane = laneOf(t, t.autoShown);
    if (!lane) { t.automation.push_back(fresh); lane = &t.automation.back(); }
    const musicbrew::AutoPoint p { std::max(0.0, beat), (float) std::clamp(value, 0.0, 1.0) };
    const auto at = std::upper_bound(lane->points.begin(), lane->points.end(), p, [](const musicbrew::AutoPoint& a, const musicbrew::AutoPoint& b) { return a.beat < b.beat; });
    const int index = (int) (at - lane->points.begin());
    lane->points.insert(at, p);
    autoChanged(track);
    return index;
}

int AppController::moveAutoPoint(int track, int point, double beat, double value)
{
    if (taking || exporting || track < 0 || track >= (int) session.tracks.size()) return -1;
    auto& t = session.tracks[(size_t) track];
    auto* lane = laneOf(t, t.autoShown);
    if (!lane || point < 0 || point >= (int) lane->points.size()) return -1;
    remember(QStringLiteral("auto %1 %2 %3").arg(track).arg(QString::fromStdString(t.autoShown)).arg(point));
    auto& pts = lane->points;
    const double lo = point > 0 ? pts[(size_t) point - 1].beat : 0.0, hi = point + 1 < (int) pts.size() ? pts[(size_t) point + 1].beat : 1.0e9;
    pts[(size_t) point] = { std::clamp(beat, lo, hi), (float) std::clamp(value, 0.0, 1.0) };
    autoChanged(track);
    return point;
}

void AppController::removeAutoPoint(int track, int point)
{
    if (taking || exporting || track < 0 || track >= (int) session.tracks.size()) return;
    auto& t = session.tracks[(size_t) track];
    auto* lane = laneOf(t, t.autoShown);
    if (!lane || point < 0 || point >= (int) lane->points.size()) return;
    remember();
    lane->points.erase(lane->points.begin() + point);
    autoChanged(track);
}

void AppController::clearAutomation(int track)
{
    if (taking || exporting || track < 0 || track >= (int) session.tracks.size()) return;
    auto& t = session.tracks[(size_t) track];
    auto* lane = laneOf(t, t.autoShown);
    if (!lane || lane->points.empty()) return;
    remember();
    lane->points.clear();
    autoChanged(track);
}

QString AppController::autoText(int track, double value) const
{
    if (track < 0 || track >= (int) session.tracks.size()) return {};
    const auto& t = session.tracks[(size_t) track];
    musicbrew::AutoLane lane; QString name, unit;
    if (!autoTarget(t.autoShown, lane, &name, &unit)) return {};
    value = std::clamp(value, 0.0, 1.0);
    if (lane.chain == musicbrew::AutoRT::kVolume || lane.chain == musicbrew::AutoRT::kSend)
    {
        if (value < 0.004) return QStringLiteral("Off");
        const double db = 20.0 * std::log10((double) musicbrew::TrackShared::faderToGain((float) value));
        return QStringLiteral("%1%2 dB").arg(db >= 0.05 ? QStringLiteral("+") : QString()).arg(db, 0, 'f', 1);
    }
    if (lane.chain == musicbrew::AutoRT::kPan)
    {
        const int p = (int) std::lround((value * 2.0 - 1.0) * 100.0);
        return p == 0 ? QStringLiteral("Centre") : QStringLiteral("%1 %2").arg(p < 0 ? QStringLiteral("L") : QStringLiteral("R")).arg(std::abs(p));
    }
    const double v = lane.min + value * (lane.max - lane.min);
    return QStringLiteral("%1 %2").arg(v, 0, 'f', unit == QLatin1String("dB") ? 1 : 0).arg(unit).trimmed();
}

void AppController::setTrackValue(int index, const char* key, double v, std::atomic<float> musicbrew::TrackShared::* field, double lo)
{
    if (index < 0 || index >= (int) session.tracks.size()) return;
    if (automated(session.tracks[(size_t) index], QLatin1String(key) == QLatin1String("send") ? QStringLiteral("space") : QString::fromLatin1(key))) return;
    remember(QStringLiteral("%1 %2").arg(QLatin1String(key)).arg(index));
    v = std::clamp(v, lo, 1.0);
    ((*session.tracks[(size_t) index].shared).*field).store((float) v);
    QVariantMap m = trackList[index].toMap(); m[QLatin1String(key)] = v; trackList[index] = m;
    markChanged();
    emit tracksChanged();
}
void AppController::setTrackPan(int index, double v) { setTrackValue(index, "pan", v, &musicbrew::TrackShared::pan, -1.0); }
void AppController::setTrackSend(int index, double v) { setTrackValue(index, "send", v, &musicbrew::TrackShared::send, 0.0); }
void AppController::setTrackTape(int index, double v) { setTrackValue(index, "tape", v, &musicbrew::TrackShared::tape, 0.0); }
void AppController::setTrackDrive(int index, double v) { setTrackValue(index, "drive", v, &musicbrew::TrackShared::drive, 0.0); }
void AppController::setMasterDrive(double v) { remember(QStringLiteral("master drive")); engine.masterDrive.store((float) std::clamp(v, 0.0, 1.0)); markChanged(); emit mixerChanged(); }
void AppController::setAnalog(bool on) { remember(QStringLiteral("analog")); if (on == analog()) return; engine.analog.store(on); markChanged(); emit mixerChanged(); }
void AppController::setMasterLoud(double v) { remember(QStringLiteral("master loud")); engine.masterLoud.store((float) std::clamp(v, 0.0, 1.0)); markChanged(); emit mixerChanged(); }
void AppController::setMasterTape(double v) { remember(QStringLiteral("master tape")); engine.masterTape.store((float) std::clamp(v, 0.0, 1.0)); markChanged(); emit mixerChanged(); }
void AppController::setSpaceReturn(double v) { remember(QStringLiteral("space return")); engine.spaceReturn.store((float) std::clamp(v, 0.0, 1.0)); markChanged(); emit mixerChanged(); }
void AppController::setSpacePreset(int index)
{
    remember();
    index = std::clamp(index, 0, spacebrew::kNumPresets - 1);
    if (index == spacePreset()) return;
    engine.spacePreset.store(index); markChanged(); emit mixerChanged();
}
QVariantList AppController::spacePresets() const
{
    QVariantList out;
    for (int i = 0; i < spacebrew::kNumPresets; ++i)
    {
        const auto& p = spacebrew::kPresets[i];
        const int space = std::max(0, spacebrew::findSpace(p.space));
        out.append(QVariantMap { { "name", QString::fromUtf8(p.name) }, { "space", QString::fromUtf8(spacebrew::kSpaces[space].name) },
                                 { "setting", QString::fromUtf8(p.setting) }, { "use", QString::fromUtf8(p.use) } });
    }
    return out;
}

void AppController::setTempo(double bpm)
{
    remember(QStringLiteral("tempo"));
    bpm = std::clamp(std::round(bpm * 100.0) / 100.0, 40.0, 240.0);
    if (bpm == session.tempo) return;
    // Straight away the audio stays where it is in time (its position in beats changes with the tempo). Once the
    // tempo has settled, the audio that follows the tempo is re-timed and goes back to its own bars (followTempo).
    const double k = bpm / session.tempo;
    bool any = false;
    for (auto& t : session.tracks) for (auto& r : t.regions)
    {
        if (r.follows && r.tempo <= 0.0) r.tempo = session.tempo;
        any = any || r.follows;
        r.startBeat *= k;
    }
    if (any) followTimer.start();
    session.gridOffset = std::fmod(session.gridOffset * k, 4.0);
    session.tempo = bpm;
    QSettings().setValue("transport/tempo", bpm);
    engine.publish(session.makeSnapshot(engine.sampleRate()));      // heard at once; the timeline follows ten times a second while the tempo is dragged
    markChanged();
    if (!drumDrawTimer.isActive()) drumDrawTimer.start(100);
    emit tempoChanged();
}

// A take re-timed to last `rate` times as long. Splits and copies of one take share the result.
std::shared_ptr<const musicbrew::AudioClip> AppController::retimed(const std::shared_ptr<const musicbrew::AudioClip>& take, double rate)
{
    if (std::abs(rate - 1.0) < 2e-5) return take;
    const auto key = std::make_pair(take.get(), std::lround(rate * 100000.0));
    if (auto it = stretched.find(key); it != stretched.end()) if (auto have = it->second.lock()) return have;
    auto out = std::make_shared<musicbrew::AudioClip>();
    out->sampleRate = take->sampleRate; out->name = take->name;
    musicbrew::stretchBy(take->left.data(), take->right.data(), take->frames(), take->sampleRate, rate, out->left, out->right);
    stretched[key] = out;
    return out;
}

void AppController::followTempo()
{
    if (taking || exporting || loading) { followTimer.start(); return; }
    std::vector<musicbrew::Region*> late;
    for (auto& t : session.tracks) for (auto& r : t.regions)
        if (r.follows && r.tempo > 0.0 && std::abs(r.tempo - session.tempo) > 1e-6) late.push_back(&r);
    if (late.empty()) return;
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    // The takes are re-timed side by side, each from the original, never from an earlier re-timing.
    std::map<std::pair<const musicbrew::AudioClip*, long>, std::pair<std::shared_ptr<const musicbrew::AudioClip>, double>> wanted;
    for (auto* r : late) { const double rate = r->rate * r->tempo / session.tempo; wanted[{ r->take().get(), std::lround(rate * 100000.0) }] = { r->take(), rate }; }
    std::vector<std::thread> workers;
    std::mutex guard;
    std::map<std::pair<const musicbrew::AudioClip*, long>, std::shared_ptr<const musicbrew::AudioClip>> made;
    std::vector<std::pair<std::pair<const musicbrew::AudioClip*, long>, std::pair<std::shared_ptr<const musicbrew::AudioClip>, double>>> jobs(wanted.begin(), wanted.end());
    std::atomic<size_t> next { 0 };
    for (unsigned w = 0; w < std::min<unsigned>(std::max(1u, std::thread::hardware_concurrency()), (unsigned) jobs.size()); ++w)
        workers.emplace_back([&] {
            for (size_t i; (i = next.fetch_add(1)) < jobs.size(); )
            {
                const auto& [key, job] = jobs[i];
                std::shared_ptr<const musicbrew::AudioClip> out = job.first;
                if (std::abs(job.second - 1.0) >= 2e-5)
                {
                    auto clip = std::make_shared<musicbrew::AudioClip>();
                    clip->sampleRate = job.first->sampleRate; clip->name = job.first->name;
                    musicbrew::stretchBy(job.first->left.data(), job.first->right.data(), job.first->frames(), job.first->sampleRate, job.second, clip->left, clip->right);
                    out = clip;
                }
                std::lock_guard<std::mutex> lock(guard);
                made[key] = out;
            }
        });
    for (auto& w : workers) w.join();
    for (auto* r : late)
    {
        const double f = r->tempo / session.tempo, rate = r->rate * f;      // f: how much longer everything lasts now
        const auto take = r->take();
        const auto clip = made[{ take.get(), std::lround(rate * 100000.0) }];
        const bool plain = clip == take;
        r->clip = clip; r->source = plain ? nullptr : take; r->rate = plain ? 1.0 : rate;
        r->offset = std::clamp<int64_t>((int64_t) std::llround((double) r->offset * f), 0, std::max<int64_t>(0, (int64_t) clip->frames() - 1));
        if (r->length > 0) r->length = std::max<int64_t>(1, (int64_t) std::llround((double) r->length * f));
        r->fadeIn *= f; r->fadeOut *= f;
        r->startBeat *= f;                   // back to the bar it was on
        r->tempo = session.tempo;
        r->aligned.reset(); r->alignedFor = 0;
    }
    QGuiApplication::restoreOverrideCursor();
    sessionChanged();
    say(QStringLiteral("Recordings re-timed to %1 BPM. Their pitch is unchanged.").arg(session.tempo));
}

// The selected track's audio follows the tempo (keeps its place in the bars), or stays as it is.
void AppController::setFollowsTempo(bool on)
{
    if (selected < 0 || selected >= (int) session.tracks.size() || taking) return;
    remember();
    for (auto& r : session.tracks[(size_t) selected].regions) { r.follows = on; if (on && r.tempo <= 0.0) r.tempo = session.tempo; }
    sessionChanged();
    say(on ? QStringLiteral("“%1” follows the tempo: change the BPM and it speeds up or slows down with the song, at the same pitch.").arg(QString::fromStdString(session.tracks[(size_t) selected].name))
           : QStringLiteral("“%1” no longer follows the tempo: it stays as it is when the BPM changes.").arg(QString::fromStdString(session.tracks[(size_t) selected].name)));
}

void AppController::setMetronome(bool on)
{
    if (on == engine.getMetronome()) return;
    engine.setMetronome(on);
    markChanged();
    QSettings().setValue("transport/metronome", on);
    emit metronomeChanged();
}

QObject* AppController::updates() const { return updater; }

void AppController::say(const QString& text)
{
    msg = text;
    if (tablet())      // there is no keyboard and no mouse
        for (const auto& [desk, glass] : { std::pair { "or Ctrl+Z", "or the curved arrow" }, { "; Ctrl+Z", "; the curved arrow" }, { "Ctrl+Z", "The curved arrow" }, { " Ctrl+Shift+Z puts it back.", "" },
                                           { "Click the ruler where it should go, select an instrument track, and press Ctrl+V.", "Tap an empty spot on a track, then Paste here." }, { "Click the ruler where it should go, select a track, and press Ctrl+V.", "Tap an empty spot on a track, then Paste here." },
                                           { "Click the ruler", "Tap the ruler" }, { "Click a clip and press Ctrl+C first.", "Tap a clip, then Copy." }, { "Click a clip first", "Tap a clip first" }, { "Double-click", "Double-tap" }, { "(click the ruler)", "(tap the ruler)" }, { "Press R:", "Tap the red button:" }, { "Press Space or the record button", "Tap the red button" }, { "R records what you play.", "The red button records what you play." },
                                           { "Click the keys below to play it, or its name", "Tap the keys below to play it, or its name" }, { " A MIDI keyboard is picked up as soon as it is plugged in.", "" }, { "Check the input in your system's sound settings.", "Check the microphone under the settings cog." } })
            msg.replace(QLatin1String(desk), QLatin1String(glass));
    emit messageChanged();
}

void AppController::sessionChanged()
{
    performNow(); drumDrawTimer.stop();
    markChanged();
    for (auto& t : session.tracks)       // every track gets its analog channel (made here, off the audio thread)
        if (!t.shared->strip) t.shared->strip = musicbrew::makeChannelStrip(engine.sampleRate());
    songLength = session.lengthBeats(engine.sampleRate());
    for (auto& t : session.tracks) if (auto* sp = dynamic_cast<musicbrew::SpaceInsert*>(t.space.get())) sp->setTempo(session.tempo);     // echoes set in beats follow the tempo
    alignDoubles();
    feedRiders();
    engine.publish(session.makeSnapshot(engine.sampleRate()));
    trackLevel.resize(session.tracks.size(), 0.0);
    const double spb = engine.sampleRate() * 60.0 / session.tempo;
    songLength = session.lengthBeats(engine.sampleRate());
    trackList.clear();
    const QVariantList lanesBefore = std::exchange(laneList, {});
    int colour = -1;        // audio tracks take the colours in turn; a double wears its lead's; the stems of one song share one
    int tint = 0;
    std::map<std::string, int> groupColour;
    for (const auto& t : session.tracks)
    {
        if (t.kind != "drums" && !t.guide)
        {
            const auto g = t.group.empty() ? groupColour.end() : groupColour.find(t.group);
            if (g != groupColour.end()) tint = g->second;
            else { tint = ++colour; if (!t.group.empty()) groupColour[t.group] = tint; }
        }
        QVariantList regions;
        for (const auto& r : t.regions)
        {
            const double lengthBeats = (double) r.frames() / spb;
            // The waveform is worked out once per clip: a whole song is millions of samples.
            const auto& drawn = r.playClip();       // a lined-up double shows what it plays
            auto& cached = peakCache[drawn.get()];
            auto& peaks = cached.second;
            if (peaks.isEmpty() || cached.first.lock() != drawn)
            {
                peaks.clear(); cached.first = drawn;
                const long shown = drawn->frames();
                const int n = (int) std::clamp<long>(shown / 960, 8, 6000);    // a peak per 20 ms, so the waveform holds up when zoomed in
                for (int i = 0; i < n; ++i)
                {
                    const long a = shown * i / n, b = std::max(a + 1, shown * (i + 1) / n);
                    float pk = 0.0f;
                    for (long k = a; k < b; ++k) pk = std::max(pk, std::max(std::fabs(drawn->left[(size_t) k]), std::fabs(drawn->right[(size_t) k])));
                    peaks.append(pk);
                }
            }
            // A trimmed region shows its part of the waveform.
            const double total = std::max<double>(1.0, (double) drawn->frames());
            const int first = std::clamp((int) std::floor((double) r.playOffset() / total * peaks.size()), 0, (int) peaks.size() - 1);
            const int count = std::clamp((int) std::ceil((double) r.playFrames() / total * peaks.size()), 1, (int) peaks.size() - first);
            regions.append(QVariantMap { { "startBeat", r.startBeat }, { "lengthBeats", lengthBeats }, { "name", QString::fromStdString(r.clip->name) + (r.aligned ? QStringLiteral("  ·  in sync") : QString()) },
                                         { "peaks", count == peaks.size() ? peaks : peaks.mid(first, count) }, { "audio", true }, { "muted", r.muted },
                                         { "takes", (int) takesAt(t, (int) (&r - t.regions.data())).size() }, { "take", takeNumberOf(t, (int) (&r - t.regions.data())) },
                                         { "fadeInBeats", r.fadeIn * session.tempo / 60.0 }, { "fadeOutBeats", r.fadeOut * session.tempo / 60.0 },
                                         { "beforeBeats", (double) r.offset / spb }, { "afterBeats", (double) ((int64_t) r.clip->frames() - r.offset - r.frames()) / spb } });
        }
        for (const auto& r : t.noteRegions)
        {
            QVariantList notes;      // flat: beat, length, pitch, velocity, number in the clip, ...
            int lo = 127, hi = 0;
            for (const auto& n : r.notes)
            {
                if (n.beat < -1e-6 || n.beat >= r.lengthBeats - 1e-6) continue;
                notes.append(n.beat); notes.append(std::min(n.length, r.lengthBeats - n.beat)); notes.append(n.pitch); notes.append((double) n.velocity); notes.append((int) (&n - r.notes.data()));
                lo = std::min(lo, n.pitch); hi = std::max(hi, n.pitch);
            }
            regions.append(QVariantMap { { "startBeat", r.startBeat }, { "lengthBeats", r.lengthBeats }, { "name", QString::fromStdString(r.name) }, { "midi", true },
                                         { "notes", notes }, { "low", lo }, { "high", hi }, { "beforeBeats", 100000.0 }, { "afterBeats", 100000.0 } });
        }
        QVariantList kit;
        for (size_t ri = 0; ri < t.drumRegions.size(); ++ri)
        {
            const auto& r = t.drumRegions[ri];
            if (!r.pattern) continue;
            const double lengthBeats = (ri + 1 < t.drumRegions.size() ? std::min(songLength - session.gridOffset, t.drumRegions[ri + 1].startBeat) : songLength - session.gridOffset) - r.startBeat;
            if (lengthBeats <= 0.0) continue;
            QVariantList hits;   // flat: beat, kit channel, velocity, ...
            for (double offset = 0.0; offset < lengthBeats && (offset == 0.0 || !r.pattern->once); offset += std::max(1.0, r.pattern->lengthBeats))
                for (const auto& h : r.pattern->hits)
                    if (h.beat < r.pattern->lengthBeats && offset + h.beat < lengthBeats) { hits.append(offset + h.beat); hits.append(musicbrew::busOf(h.piece)); hits.append((double) h.velocity); }
            QVariantMap region { { "startBeat", r.startBeat + session.gridOffset }, { "lengthBeats", lengthBeats }, { "name", QStringList { QString::fromStdString(r.pattern->name), ri < t.ownHits.size() && t.ownHits[ri] ? QStringLiteral("your notes") : QString() }.filter(QRegularExpression(QStringLiteral("."))).join(QStringLiteral("  ·  ")) }, { "hits", hits } };
            if (t.groove >= 0) region["drummer"] = true;
            if (t.groove >= 0 && !session.sections.empty()) region["section"] = (int) ri;      // a Drummer plays one region for each section
            regions.append(region);
        }
        if (t.drums)
            for (int b = 0; b < musicbrew::kBuses; ++b)
            {
                QVariantList offIn;     // the sections this piece leaves out (a Drummer track with sections)
                for (size_t i = 0; i < t.sectionKit.size(); ++i) if (!((t.sectionKit[i].plays(kitOn(t)) >> b) & 1)) offIn.append((int) i);
                kit.append(QVariantMap { { "name", b == musicbrew::BusPercussion ? percussionOf(t) : QString::fromLatin1(musicbrew::busName(b)) }, { "volume", (double) t.drums->gain[b].load() },
                                         { "mute", t.drums->mute[b].load() }, { "offIn", offIn } });
            }
        trackList.append(QVariantMap { { "name", QString::fromStdString(t.name) }, { "kind", QString::fromStdString(t.kind) }, { "sounds", QString::fromStdString(t.sounds) },
                                       { "volume", (double) t.shared->gain.load() }, { "mute", t.shared->mute.load() },
                                       { "solo", t.shared->solo.load() }, { "colour", std::max(0, tint) }, { "group", !t.group.empty() }, { "monitor", t.shared->monitor.load() },
                                       { "double", t.guide != nullptr }, { "audio", !t.regions.empty() }, { "followsTempo", !t.regions.empty() && std::all_of(t.regions.begin(), t.regions.end(), [](const musicbrew::Region& r) { return r.follows; }) }, { "sync", t.sync }, { "lead", leadNameOf(t) },
                                       { "pan", (double) t.shared->pan.load() }, { "send", (double) t.shared->send.load() }, { "tape", (double) t.shared->tape.load() },
                                       { "drive", (double) t.shared->drive.load() }, { "drummer", t.groove >= 0 }, { "instrument", QString::fromStdString(t.instrumentId) }, { "bass", t.synth && !t.player && soundIsBass(t.instrumentId) },
                                       { "effect", t.insert ? QString::fromLatin1(t.insert->type()) : QString() },
                                       { "effects", (QString::fromLatin1(t.level ? "LVL " : "") + QString::fromLatin1(t.tune ? "TUNE " : "") + QString::fromLatin1(t.insert ? "VOX " : "") + QString::fromLatin1(t.amp ? "AMP " : "") + QString::fromLatin1(t.eq ? "EQ " : "") + QString::fromLatin1(t.comp ? "COMP " : "") + QString::fromLatin1(t.space ? "SPACE " : "") + QString::fromLatin1(std::any_of(std::begin(t.plugins), std::end(t.plugins), [](const auto& p) { return p != nullptr; }) ? "PLUG" : "")).trimmed() },
                                       { "kitName", t.kit ? QString::fromStdString(t.kit->name) : QString() }, { "kit", kit }, { "auto", autoMapOf(t) } });
        laneList.append(QVariant(regions));
    }
    if (selected >= (int) session.tracks.size()) { selected = (int) session.tracks.size() - 1; emit selectedTrackChanged(); emit drummerChanged(); }
    updateLive();
    emit effectChanged();
    emit tracksChanged();
    QVariantList stamps;
    for (int i = 0; i < laneList.size(); ++i) stamps.append(i < lanesBefore.size() && i < stampList.size() && lanesBefore[i] == laneList[i] ? stampList[i] : QVariant(++laneStamp));
    if (stamps != stampList) { stampList = stamps; emit laneStampsChanged(); }
    emit lanesChanged();
    emit pluginsChanged();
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
    addClip(clip, kind, startBeat, repeatEveryBeats);
    return true;
}

void AppController::addClip(const std::shared_ptr<const musicbrew::AudioClip>& clip, const QString& kind, double startBeat, int repeatEveryBeats)
{
    musicbrew::Track t;
    t.name = clip->name;
    t.kind = kind.toStdString();
    t.shared->send.store(clip->frames() > (long) (30.0 * engine.sampleRate()) ? 0.0f : 0.3f);   // a whole song or stem starts dry
    if (repeatEveryBeats > 0)
        for (double b = startBeat; b < musicbrew::Engine::kMinBeats; b += repeatEveryBeats) t.regions.push_back({ clip, b });
    else
        t.regions.push_back({ clip, startBeat });
    guessSound(t);
    session.tracks.push_back(std::move(t));
}

// ---------------- MIDI files (ImportFiles.cpp calls this) ----------------

bool AppController::importMidi(const QString& path)
{
    if (taking || exporting) { say(QStringLiteral("Stop recording or exporting first, then add the MIDI file again.")); return false; }
    musicbrew::MidiSong midi;
    std::string error;
    const QString title = QFileInfo(path).completeBaseName();
    if (!musicbrew::readMidiFile(path.toStdString(), midi, error)) { say(QStringLiteral("Could not add “%1”: %2").arg(title, QString::fromStdString(error))); return false; }
    const int room = 32 - (int) session.tracks.size();
    if (room <= 0) { say(QStringLiteral("A song holds 32 tracks. Remove one to make room for the MIDI file.")); return false; }
    std::vector<std::shared_ptr<const musicbrew::Instrument>> sounds;     // loaded first, so a failure changes nothing
    for (const auto& part : midi.parts) sounds.push_back(instrumentFor(QLatin1String(part.sound())));
    if (std::none_of(sounds.begin(), sounds.end(), [](const auto& x) { return x != nullptr; })) return false;   // instrumentFor has said why

    setPlaying(false);
    remember();
    const bool empty = session.tracks.empty();
    double start = session.gridOffset;          // bar 1 of the file lands on the song's first bar line...
    if (empty)
    {
        if (midi.tempo > 0.0) { session.tempo = std::clamp(std::round(midi.tempo * 100.0) / 100.0, 40.0, 240.0); emit tempoChanged(); }
    }
    else                                        // ...or, in a song with tracks already, on the bar the playhead is in
    {
        const double g = session.gridOffset, at = std::max(0.0, engine.positionBeats());
        start = at <= g ? g : g + std::floor((at - g) / 4.0 + 1e-6) * 4.0;
    }
    // Suno's MIDI counts from the first moment of the song's audio, wherever its bar lines are. It goes exactly under that
    // audio, second for second, or on the song's first bar when there is none.
    double stretch = 1.0;
    const bool suno = musicbrew::fromSuno(midi);
    if (suno)
    {
        start = session.gridOffset;
        const musicbrew::Region* under = nullptr; bool stem = false;
        for (const auto& t : session.tracks)
            for (const auto& r : t.regions)
            {
                const bool its = t.group.rfind("suno:", 0) == 0;
                if (!r.clip || (!its && (r.clip->name.rfind("take-", 0) == 0 ||          // (a take recorded here can start anywhere)
                                         (double) r.clip->frames() < 30.0 * engine.sampleRate()))) continue;
                if (!under || (its && !stem) || (its == stem && r.startBeat < under->startBeat)) { under = &r; stem = its; }
            }
        if (under)
        {
            // `now`: the tempo the audio is in time with at the moment; `its`: the one it came with, before it was re-timed.
            const double now = under->follows && under->tempo > 0.0 ? under->tempo : session.tempo, its = now * (under->follows ? under->rate : 1.0);
            start = under->startBeat * now / session.tempo - (double) under->offset / engine.sampleRate() * now / 60.0;
            if (midi.tempo > 0.0) stretch = its / midi.tempo;
        }
        for (auto& part : midi.parts)
        {
            for (auto& n : part.notes) { n.beat *= stretch; n.length *= stretch; }
            if (start < 0.0)      // the audio was moved to begin before the song: what lies before it is left out
            {
                part.notes.erase(std::remove_if(part.notes.begin(), part.notes.end(), [&](const musicbrew::Note& n) { return n.beat + start < 0.0; }), part.notes.end());
                for (auto& n : part.notes) n.beat += start;
            }
            double last = 0.0;
            for (const auto& n : part.notes) last = std::max(last, n.beat + n.length);
            part.lengthBeats = std::max(4.0, std::ceil(last / 4.0 - 1e-6) * 4.0);
        }
        start = std::max(0.0, start);
    }
    const std::string group = (suno ? "sunomidi:" : "midi:") + std::to_string(QDateTime::currentMSecsSinceEpoch());
    std::map<std::string, int> used;
    for (const auto& t : session.tracks) ++used[t.name];
    QStringList names;
    bool drums = false, onPiano = false;
    int unlike = 0;          // strokes on something none of our kits have
    const int firstNew = (int) session.tracks.size();
    int left = 0;
    for (size_t i = 0; i < midi.parts.size(); ++i)
    {
        const auto& part = midi.parts[i];
        if ((int) names.size() >= room) { ++left; continue; }
        if (const auto kit = kits.find(QStringLiteral("big-rusty")); part.drums() && kit != kits.end() && library && !library->grooves.empty())
        {
            // A Drummer track that plays the file's own notes: they can be edited, or handed to the drummer.
            auto p = std::make_shared<musicbrew::DrumPattern>();
            p->once = true; p->name = part.name;
            const double from = start - session.gridOffset;
            for (const auto& n : part.notes)
                if (const int piece = musicbrew::drumOfMidi(n.pitch); piece >= 0) p->hits.push_back({ from + n.beat, (uint8_t) piece, n.velocity }); else ++unlike;
            if (!p->hits.empty())
            {
                std::stable_sort(p->hits.begin(), p->hits.end(), [](const auto& x, const auto& y) { return x.beat < y.beat; });
                p->lengthBeats = std::max(64.0, std::ceil((p->hits.back().beat + 0.5) / 4.0) * 4.0);
                musicbrew::Track t;
                const int n = ++used[part.name];
                t.name = n > 1 ? part.name + " " + std::to_string(n) : part.name;
                t.kind = "drums"; t.group = group; t.groove = 0; t.percussion = true;
                for (size_t g = 0; g < library->drummers.size(); ++g) if (library->drummers[g].name == "Dex") if (const auto list = library->groovesOf((int) g, {}); !list.empty()) t.groove = list.front();
                t.kit = kit->second; t.kitId = "big-rusty"; t.drums = std::make_shared<musicbrew::DrumShared>();
                t.shared->send.store(0.3f);
                if (session.sections.empty()) t.ownHits = { p };
                else for (size_t k = 0; k < session.sections.size(); ++k)
                {
                    const double a = session.sections[k].startBar * 4.0, b = k + 1 < session.sections.size() ? session.sections[k + 1].startBar * 4.0 : std::max(a + 4.0, p->lengthBeats);
                    t.ownHits.push_back(p->slice(a, b - a));
                }
                t.sectionFeel.resize(session.sections.size(), { t.loudness, t.complexity });
                performInto(t);
                drums = true;
                names << QString::fromStdString(t.name);
                session.tracks.push_back(std::move(t));
                continue;
            }
        }
        const auto& sound = sounds[i];
        if (!sound) continue;
        musicbrew::Track t;
        const int n = ++used[part.name];
        t.name = n > 1 ? part.name + " " + std::to_string(n) : part.name;
        t.kind = "instrument"; t.group = group;
        t.instrument = sound; t.instrumentId = part.sound(); t.synth = std::make_shared<musicbrew::InstrumentShared>();
        t.shared->send.store(t.instrumentId == "bass" || part.drums() ? 0.0f : 0.3f);
        musicbrew::NoteRegion r;
        r.name = t.name; r.startBeat = start; r.lengthBeats = part.lengthBeats; r.notes = part.notes;
        t.noteRegions.push_back(std::move(r));
        onPiano = onPiano || part.drums();
        names << QString::fromStdString(t.name);
        session.tracks.push_back(std::move(t));
    }
    sessionChanged();
    setSelectedTrack(firstNew);
    if (drums) emit drummerChanged();
    QString note = names.size() == 1 ? (drums ? QStringLiteral("Added “%1” on a drum kit. “Edit notes” shows its strokes.") : QStringLiteral("Added “%1” as an instrument track.")).arg(title)
                                     : QStringLiteral("Added “%1” as %2 tracks: %3.").arg(title).arg(names.size()).arg(names.join(QStringLiteral(", ")));
    importKeyNote.clear();
    if (const auto key = musicbrew::keyOfNotes(midi.parts); key.root >= 0)
    {
        if (session.keyRoot < 0)
        {
            session.keyRoot = key.root; session.keyMinor = key.minor; session.keyChoices = { { key.root, key.minor } };
            applySongKey(); emit keyChanged();
            importKeyNote = QStringLiteral(" It is in %1.").arg(songKey());
        }
        else if (const int by = musicbrew::shiftToKey(midi.parts, { session.keyRoot, session.keyMinor }); by != 0)
        {
            importKeyNote = QStringLiteral(" “%1” is written in %2, but the song is in %3.").arg(title, keyName(key.root, key.minor), songKey());
            if (importOfferShift != by) importOfferTracks.clear();
            importOfferShift = by; importOffer = QStringLiteral("Move it to %1").arg(songKey());
            for (size_t i = (size_t) firstNew; i < session.tracks.size(); ++i) if (!session.tracks[i].noteRegions.empty()) importOfferTracks.push_back(session.tracks[i].shared);
        }
    }
    note += importKeyNote;
    if (empty && midi.tempo > 0.0) note += QStringLiteral(" The song is now at %1 BPM, the file's tempo.").arg(session.tempo, 0, 'f', session.tempo == std::round(session.tempo) ? 0 : 2);
    if (midi.tempoChanges) note += QStringLiteral(" The file changes tempo later on; the song keeps one tempo, so the notes stay on their beats.");
    if (unlike > 0) note += QStringLiteral(" %1 stroke%2 for percussion the kit does not have %3 left out.").arg(unlike).arg(unlike == 1 ? QString() : QStringLiteral("s"), unlike == 1 ? QStringLiteral("was") : QStringLiteral("were"));
    if (onPiano) note += QStringLiteral(" The drum part plays on the piano until you choose a drum instrument for it with + Add instrument.");
    if (left > 0) note += QStringLiteral(" %1 more part%2 did not fit: a song holds 32 tracks.").arg(left).arg(left == 1 ? QString() : QStringLiteral("s"));
    note += QStringLiteral(" Ctrl+Z takes it out again.");
    say(note);
    return true;
}

void AppController::takeOffer()
{
    if (offer().isEmpty() || taking || exporting) return;
    remember();
    int moved = 0;
    for (auto& t : session.tracks)
        if (std::any_of(importOfferTracks.begin(), importOfferTracks.end(), [&](const auto& w) { return w.lock() == t.shared; }))
        {
            for (auto& r : t.noteRegions) for (auto& n : r.notes) n.pitch = std::clamp(n.pitch + importOfferShift, 0, 127);
            ++moved;
        }
    importOfferTracks.clear();
    sessionChanged();
    say(QStringLiteral("Moved the notes %1 semitone%2 %3, into %4. Ctrl+Z puts them back.").arg(std::abs(importOfferShift)).arg(std::abs(importOfferShift) == 1 ? QString() : QStringLiteral("s"), importOfferShift < 0 ? QStringLiteral("down") : QStringLiteral("up"), songKey()));
}

void AppController::shiftNotes(int track, int clip, int semitones)
{
    if (taking || exporting || track < 0 || track >= (int) session.tracks.size() || clip < 0 || clip >= (int) session.tracks[(size_t) track].noteRegions.size()) return;
    auto& r = session.tracks[(size_t) track].noteRegions[(size_t) clip];
    for (const auto& n : r.notes) if (n.pitch + semitones < 0 || n.pitch + semitones > 127) return;
    remember(QStringLiteral("shift %1 %2").arg(track).arg(clip));
    for (auto& n : r.notes) n.pitch += semitones;
    sessionChanged();
}

void AppController::addSunoStems(const QStringList& files, const QString& title)
{
    if (taking || exporting) { inbox->showFailed(QStringLiteral("Stop recording or exporting first, then add the stems again.")); return; }
    struct Loaded { musicbrew::suno::Stem stem; std::shared_ptr<const musicbrew::AudioClip> clip; QString file; };
    std::vector<Loaded> all;
    QStringList unread;
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    for (const QString& f : files)
    {
        if (!SunoInbox::isAudio(f)) continue;       // Suno's zip can hold a MIDI file too; not used yet
        std::string error;
        auto clip = readAlready.count(f) ? readAlready[f] : musicbrew::AudioClip::load(f.toStdString(), engine.sampleRate(), error);
        if (!clip || clip->frames() == 0) { unread << QFileInfo(f).fileName(); continue; }
        all.push_back({ musicbrew::suno::readName(QFileInfo(f).completeBaseName().toStdString(), title.toStdString()), clip, f });
    }
    QGuiApplication::restoreOverrideCursor();
    if (all.empty()) { inbox->showFailed(unread.isEmpty() ? QStringLiteral("There was no audio to add.") : QStringLiteral("Could not read %1.").arg(unread.join(QStringLiteral(", ")))); return; }

    // Suno's zip has the whole song beside the stems. It helps find the beat and the key, but is not added with them.
    const bool stems = std::any_of(all.begin(), all.end(), [](const Loaded& l) { return !l.stem.fullMix; });
    std::vector<const Loaded*> adding;
    const Loaded* mix = nullptr;
    for (const auto& l : all) { if (l.stem.fullMix && stems) { if (!mix) mix = &l; } else adding.push_back(&l); }
    std::stable_sort(adding.begin(), adding.end(), [](const Loaded* a, const Loaded* b) { return a->stem.order < b->stem.order; });
    const int room = 32 - (int) session.tracks.size();
    if (room <= 0) { inbox->showFailed(QStringLiteral("A song holds 32 tracks, and this one is full.")); return; }
    const int leftOut = std::max(0, (int) adding.size() - room);
    if (leftOut > 0) adding.resize((size_t) room);

    // The beat: the drums hear it best, then the whole song, then the longest stem. A tempo in a name wins.
    const Loaded* beatFrom = nullptr;
    for (const auto* l : adding) if (l->stem.drums) { beatFrom = l; break; }
    if (!beatFrom) beatFrom = mix;
    if (!beatFrom) for (const auto* l : adding) if (!beatFrom || l->clip->frames() > beatFrom->clip->frames()) beatFrom = l;
    const auto beat = musicbrew::findTempo(beatFrom->clip->left.data(), beatFrom->clip->right.data(), beatFrom->clip->frames(), engine.sampleRate());
    const bool heard = beat.bpm > 0.0 && beat.confidence >= 1.5;
    double named = musicbrew::suno::tempoInName(title.toStdString());
    for (const auto& l : all) if (named <= 0.0) named = musicbrew::suno::tempoInName(QFileInfo(l.file).completeBaseName().toStdString());
    const bool empty = session.tracks.empty();
    const double bpm = musicbrew::suno::tidyTempo(named > 0.0 ? named : heard ? beat.bpm : 0.0, empty ? 0.0 : session.tempo);
    const double downbeat = heard ? beat.firstBeat + beat.downbeat * 60.0 / beat.bpm : 0.0;    // seconds into the files

    setPlaying(false);
    remember();
    double start = 0.0;                    // where the stems start, in the song's beats
    double clipTempo = session.tempo;      // the tempo the stems are in
    if (empty)
    {
        // An empty song takes the stems' tempo and bar lines, so nothing is stretched.
        if (bpm > 0.0) { session.tempo = std::clamp(std::round(bpm * 100.0) / 100.0, 40.0, 240.0); clipTempo = session.tempo; emit tempoChanged(); }
        if (heard) session.gridOffset = std::fmod(downbeat * session.tempo / 60.0 + 400.0, 4.0);
    }
    else
    {
        // The bar the playhead is in; the stems' first downbeat lands on it. They are stretched to the song's tempo.
        const double g = session.gridOffset, at = std::max(0.0, engine.positionBeats());
        const double bar = at <= g ? g : g + std::floor((at - g) / 4.0 + 1e-6) * 4.0;
        start = musicbrew::suno::startBeat(bar, downbeat, bpm > 0.0 ? bpm : session.tempo);
        if (bpm > 0.0) clipTempo = bpm;
        // Suno's MIDI is there already: the stems go exactly over it.
        const auto isMidi = [](const musicbrew::Track& t) { return t.group.rfind("sunomidi:", 0) == 0; };
        if (std::any_of(session.tracks.begin(), session.tracks.end(), isMidi) && std::none_of(session.tracks.begin(), session.tracks.end(), [](const musicbrew::Track& t) { return !t.regions.empty(); })) start = g;
    }

    const std::string group = "suno:" + std::to_string(QDateTime::currentMSecsSinceEpoch());
    std::map<std::string, int> used;
    QStringList names;
    const int firstNew = (int) session.tracks.size();
    for (const auto* l : adding)
    {
        musicbrew::Track t;
        const std::string label = l->stem.fullMix ? title.toStdString() : l->stem.label;
        const int n = ++used[label];
        t.name = n > 1 ? label + " " + std::to_string(n) : label;
        t.sounds = l->stem.sounds;
        t.soundsChosen = !t.sounds.empty();
        t.group = group;
        t.shared->send.store(0.0f);          // Suno's stems carry their own reverb
        musicbrew::Region r { l->clip, start * session.tempo / clipTempo };    // re-timing (followTempo) brings it to `start`
        r.follows = true;                    // they stay in time with the song if its tempo changes
        r.tempo = clipTempo;
        t.regions.push_back(std::move(r));
        guessSound(t);
        names << QString::fromStdString(t.name);
        session.tracks.push_back(std::move(t));
    }

    // The key, for an empty song or one without a key: from the whole song, the instrumental, or the stems that are not drums.
    if (session.keyRoot < 0)
    {
        const Loaded* keyFrom = mix;
        for (const auto* l : adding) if (!keyFrom && l->stem.label == "Instrumental") keyFrom = l;
        std::vector<float> sum;
        if (!keyFrom)
            for (const auto* l : adding)
            {
                if (l->stem.drums) continue;
                if (sum.size() < l->clip->left.size()) sum.resize(l->clip->left.size(), 0.0f);
                for (size_t i = 0; i < l->clip->left.size(); ++i) sum[i] += 0.5f * (l->clip->left[i] + l->clip->right[i]);
            }
        const float* kl = keyFrom ? keyFrom->clip->left.data() : sum.data();
        const float* kr = keyFrom ? keyFrom->clip->right.data() : sum.data();
        const long kn = keyFrom ? keyFrom->clip->frames() : (long) sum.size();
        const auto key = kn > 0 ? musicbrew::findKey(kl, kr, kn, engine.sampleRate()) : musicbrew::KeyEstimate {};
        if (!key.candidates.empty())
        {
            session.keyChoices.clear();
            for (const auto& c : key.candidates) session.keyChoices.emplace_back(c.root, c.minor);
            session.keyRoot = key.candidates[0].root; session.keyMinor = key.candidates[0].minor;
            applySongKey();
        }
    }

    sessionChanged();
    const bool stretched = std::abs(clipTempo - session.tempo) > 1e-6;
    if (stretched) followTempo();
    selected = firstNew;
    emit selectedTrackChanged(); emit drummerChanged(); emit effectChanged();
    seek(start);

    // One line for the card: the tempo, the key and where they went.
    const double into = bpm > 0.0 ? std::fmod(downbeat * bpm / 60.0, 4.0) : 0.0;
    const int barShown = (int) std::floor((start + into - session.gridOffset) / 4.0 + 0.5) + 1;
    auto bpmText = [](double v) { return QString::number(v, 'f', std::abs(v - std::round(v)) < 0.005 ? 0 : 2); };
    QStringList bits;
    if (bpm <= 0.0) bits << QStringLiteral("No steady beat heard, so they are as they came");
    else if (empty) bits << QStringLiteral("%1 BPM").arg(bpmText(session.tempo));
    else if (stretched) bits << QStringLiteral("Stretched from %1 to %2 BPM").arg(bpmText(clipTempo), bpmText(session.tempo))
                             + (std::abs(std::log(clipTempo / session.tempo)) > 0.14 ? QStringLiteral(" (a big change: Undo if it sounds wrong)") : QString());
    else bits << QStringLiteral("%1 BPM, like the song").arg(bpmText(session.tempo));
    if (!songKey().isEmpty()) bits << songKey();
    bits << QStringLiteral("from bar %1").arg(std::max(1, barShown));
    if (leftOut > 0) bits << QStringLiteral("%1 left out (32 tracks at most)").arg(leftOut);
    if (!unread.isEmpty()) bits << QStringLiteral("could not read %1").arg(unread.join(QStringLiteral(", ")));
    const QString detail = bits.join(QStringLiteral(" · "));
    say(QStringLiteral("Added %1 from Suno: %2. Ctrl+Z takes them off again.").arg(title, names.join(QStringLiteral(", "))));
    inbox->showAdded(title, names, detail, start);
}

void AppController::setSelectedTrack(int index)
{
    index = std::clamp(index, -1, (int) session.tracks.size() - 1);
    if (index == selected) return;
    selected = index;
    updateLive();
    emit selectedTrackChanged();
    emit drummerChanged();
    emit effectChanged();
}

void AppController::loadDemo() { addDrummer(-1); }

void AppController::addDrummer(int drummerIndex)
{
    remember();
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
        t.kit = kits[QStringLiteral("big-rusty")]; t.kitId = "big-rusty"; t.drums = std::make_shared<musicbrew::DrumShared>();
        t.shared->send.store(0.3f);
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
    withKits({ QStringLiteral("big-rusty") }, create);
}

// The kits a Drummer can play, in the order the chooser steps through them (folder under resources/kits, name shown).
static const char* const kKitIds[] = { "big-rusty", "virtuosity", "swirly", "unruly", "muldjord", "drs", "808" };
static const char* const kKitNames[] = { "Big Rusty", "Virtuosity", "Swirly", "Unruly", "Muldjord", "DRS", "808" };
static constexpr int kKitCount = 7;
static const char* const kKitAbout[] = {
    "Oversized 1980s rock kit, played with sticks", "Clean, natural jazz kit, played with sticks", "Small kit played with brushes, soft and close", "Lo-fi, rough and full of character",
    "Studio kit for heavy rock and metal. Asks for a credit: DrumGizmo.org", "Studio rock kit. Asks for a credit: DrumGizmo.org", "Electronic drums for hip-hop and pop" };
QVariantList AppController::kitList() const { QVariantList out; for (int i = 0; i < kKitCount; ++i) out.append(QVariantMap { { "name", QLatin1String(kKitNames[i]) }, { "about", QLatin1String(kKitAbout[i]) } }); return out; }
QStringList AppController::kitNames() const { QStringList out; for (const char* n : kKitNames) out << QLatin1String(n); return out; }

void AppController::withKits(QStringList ids, std::function<void()> then)
{
    QStringList missing;
    for (const QString& id : ids) if (!kits.count(id) && !missing.contains(id)) missing << id;
    if (missing.isEmpty()) { then(); return; }
    if (loading) return;
    loading = true; emit busyChanged();
    say(QStringLiteral("Loading the drum kit…"));
    const QDir dir = sharedFolder("kits", MB_KITS_DIR);
    const double rate = engine.sampleRate();
    if (loader.joinable()) loader.join();
    // Decoding a kit takes a few seconds, so it happens off the interface thread.
    loader = std::thread([this, missing, dir, rate, then] {
        std::string error;
        std::map<QString, std::shared_ptr<const musicbrew::DrumKit>> loaded;
        for (const QString& id : missing)
        {
#if defined(MB_TABLET)
            const QString extra = Shelf::has(QStringLiteral("kits/") + id + QStringLiteral("-stir")) ? id + QStringLiteral("-stir") : QStringLiteral("percussion");
            QString why;
            if (!Shelf::bring(QStringLiteral("kits/") + id, &why) || !Shelf::bring(QStringLiteral("kits/") + extra, &why)) { error = why.toStdString(); continue; }
#else
            // Each kit loads with the hand percussion; the brush kit brings its own instead, the stir of the brush on the snare.
            const QString extra = dir.exists(id + QStringLiteral("-stir")) ? id + QStringLiteral("-stir") : QStringLiteral("percussion");
#endif
            if (auto k = musicbrew::DrumKit::load(std::vector<std::string> { dir.filePath(id).toStdString(), dir.filePath(extra).toStdString() }, rate, error))
                loaded[id] = k;
        }
        QMetaObject::invokeMethod(this, [this, loaded, missing, error, then] {
            loading = false; emit busyChanged();
            if (loaded.size() != (size_t) missing.size()) { say(QStringLiteral("Could not load the drum kit: %1").arg(QString::fromStdString(error))); return; }
            for (const auto& [id, k] : loaded) kits[id] = k;
            then();
        }, Qt::QueuedConnection);
    });
}

int AppController::drumKit() const
{
    auto* t = drummerTrack();
    for (int i = 0; t && i < kKitCount; ++i) if (t->kitId == kKitIds[i]) return i;
    return 0;
}

void AppController::setDrumKit(int index)
{
    remember();
    auto* t = drummerTrack();
    index = ((index % kKitCount) + kKitCount) % kKitCount;
    if (!t || index == drumKit()) return;
    const QString id = QLatin1String(kKitIds[index]);
    const int track = selected;
    withKits({ id }, [this, id, track] {
        if (track >= (int) session.tracks.size() || session.tracks[(size_t) track].groove < 0) return;
        auto& tr = session.tracks[(size_t) track];
        tr.kit = kits[id]; tr.kitId = id.toStdString();
        sessionChanged();
        emit drummerChanged();
        // The two DrumGizmo kits are free to use but ask for a credit on anything released with them.
        const bool credit = id == QLatin1String("muldjord") || id == QLatin1String("drs");
        say(QStringLiteral("Kit: %1.").arg(kitNames().value(drumKit()))
            + (credit ? QStringLiteral(" If you release music made with this kit, its licence asks for the credit “Drum samples provided by DrumGizmo.org” (see Settings > About).") : QString()));
    });
}

// The randomiser: a player, one of their grooves and a kit, all picked at random. With a mood chosen, the
// groove comes from that mood. One press is one step to undo.
void AppController::randomDrummer()
{
    auto* t = drummerTrack();
    if (!t || !library || loading) return;
    std::vector<int> pool;
    const std::string want = moodFilter().toStdString();
    for (size_t g = 0; g < library->grooves.size(); ++g) if ((int) g != t->groove && (want.empty() || library->grooves[g].mood == want)) pool.push_back((int) g);
    if (pool.empty()) return;
    // The player first, then one of their grooves, so a player with few grooves comes up as often as one with many.
    std::vector<int> players;
    for (int g : pool) if (std::find(players.begin(), players.end(), library->grooves[(size_t) g].drummer) == players.end()) players.push_back(library->grooves[(size_t) g].drummer);
    auto& rng = *QRandomGenerator::global();
    const int player = players[(size_t) rng.bounded((int) players.size())];
    std::vector<int> theirs;
    for (int g : pool) if (library->grooves[(size_t) g].drummer == player) theirs.push_back(g);
    const int groove = theirs[(size_t) rng.bounded((int) theirs.size())];
    int kit = rng.bounded(kKitCount - 1);
    if (kit >= drumKit()) ++kit;                       // never the kit that is already on
    const QString id = QLatin1String(kKitIds[kit]);
    const int track = selected;
    remember();
    withKits({ id }, [this, id, track, groove] {
        if (track >= (int) session.tracks.size() || session.tracks[(size_t) track].groove < 0) return;
        auto& tr = session.tracks[(size_t) track];
        tr.kit = kits[id]; tr.kitId = id.toStdString();
        tr.groove = groove;
        perform(tr);
        sessionChanged();
        markChanged();
        emit drummerChanged();
        const auto& g = library->grooves[(size_t) groove];
        const bool credit = id == QLatin1String("muldjord") || id == QLatin1String("drs");
        say(QStringLiteral("%1 on the %2 kit, playing %3. Press Random again for another, or Ctrl+Z to go back.")
                .arg(QString::fromStdString(library->drummers[(size_t) g.drummer].name), kitNames().value(drumKit()), grooveTitle())
            + (credit ? QStringLiteral(" (This kit asks for the credit “Drum samples provided by DrumGizmo.org” on released music.)") : QString()));
    });
}

// ---------------- songs ----------------

void AppController::markChanged() { ++changes; if (!dirty) { dirty = true; emit songChanged(); } }
void AppController::setClean(const QString& songName)
{
    name = songName; dirty = false;
    QDir(autosaveFolder()).removeRecursively();      // saved, opened or started afresh: nothing to recover
    emit songChanged();
}

bool AppController::songsFolderChosen() const { return QSettings().contains("songs/folder"); }

QString AppController::shownPath(const QString& path) const
{
    const QString home = QDir::homePath();
    return path == home ? QStringLiteral("Home") : path.startsWith(home + QLatin1Char('/')) ? path.mid(home.size() + 1) : path;
}

// Songs are kept in one folder the user chooses: any folder on the computer, such as one inside a Dropbox
// (or other synced) folder, which is the simple way to have them on every computer.
bool AppController::setSongsFolder(const QString& path)
{
    if (taking || exporting || path.isEmpty()) return false;
    const QString folder = QDir::cleanPath(path);
    if (!QDir().mkpath(folder) || !QFileInfo(folder).isWritable()) { say(QStringLiteral("MusicBrew cannot save in %1.").arg(shownPath(folder))); return false; }
    const bool moved = folder != songsDir;
    songsDir = folder;
    QSettings().setValue("songs/folder", folder);
    cloud->setSongsFolder(folder);
    emit songsFolderChanged(); emit songsChanged(); emit exportsToDropboxChanged();      // the Dropbox exports folder can follow the songs
    if (moved && !name.isEmpty()) { markChanged(); emit songChanged(); }      // the open song is not in the new folder until it is saved there
    say(!moved ? QStringLiteral("Songs are saved in %1.").arg(shownPath(folder))
        : name.isEmpty() ? QStringLiteral("Songs are now saved in %1.").arg(shownPath(folder))
                         : QStringLiteral("Songs are now saved in %1. Save to put “%2” there too; the copy in the old folder stays where it is.").arg(shownPath(folder), name));
    return true;
}

QVariantList AppController::folderChoices() const
{
    QVariantList out;
    const QDir home(QDir::homePath());
    for (const QString& synced : { QStringLiteral("Dropbox"), QStringLiteral("Nextcloud"), QStringLiteral("Sync"), QStringLiteral("pCloudDrive"), QStringLiteral("OneDrive"), QStringLiteral("Google Drive") })
        if (home.exists(synced))
            out.append(QVariantMap { { "name", synced }, { "path", home.filePath(synced + QStringLiteral("/MusicBrew")) }, { "note", QStringLiteral("on every computer that syncs it") } });
    out.append(QVariantMap { { "name", QStringLiteral("Music") }, { "path", QDir(QStandardPaths::writableLocation(QStandardPaths::MusicLocation)).filePath(QStringLiteral("MusicBrew")) }, { "note", QStringLiteral("on this computer only") } });
    return out;
}

QStringList AppController::foldersIn(const QString& path) const
{
    QStringList out;
    for (const QFileInfo& f : QDir(path).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase))
        if (f.suffix() != QLatin1String("musicbrew")) out << f.fileName();      // a song is a folder too, but not one to keep songs in
    return out;
}

QString AppController::folderAbove(const QString& path) const
{
    QDir d(path);
    return d.cdUp() ? d.absolutePath() : path;
}

QString AppController::makeFolderIn(const QString& path, const QString& folderName)
{
    const QString clean = cleanName(folderName);
    if (clean.isEmpty()) return QString();
    if (!QDir(path).mkpath(clean)) { say(QStringLiteral("Could not make a folder there.")); return QString(); }
    return QDir(path).filePath(clean);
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
    // Songs that are in Dropbox but not on this computer yet: opening one downloads it.
    if (cloud) for (const QString& n : cloud->cloudSongs())
        out.append(QVariantMap { { "name", n }, { "path", QStringLiteral("dropbox:") + n }, { "when", QStringLiteral("In Dropbox · click to download") }, { "cloud", true } });
    return out;
}

// Removes a saved song. It goes to the system's wastebasket, so a mistake can be put right there.
bool AppController::deleteSong(const QString& path)
{
    const QFileInfo info(path);
    // Only song folders inside the songs folder, and never the one that is open (its audio lives in there).
    if (!info.isDir() || info.suffix() != QLatin1String("musicbrew") || QFileInfo(info.absolutePath()) != QFileInfo(songsFolder())) return false;
    if (info.completeBaseName() == name) { say(QStringLiteral("“%1” is the song that is open. Start a new song first, then delete it.").arg(name)); return false; }
#if defined(MB_TABLET)
    if (!QDir(path).removeRecursively()) { say(QStringLiteral("Could not delete “%1”.").arg(info.completeBaseName())); return false; }      // Android has no wastebasket for an app's own files
    say(QStringLiteral("“%1” is deleted from this tablet.").arg(info.completeBaseName()));
    emit songsChanged();
    return true;
#endif
    QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));   // the wastebasket lives in here
    if (!QFile::moveToTrash(path)) { say(QStringLiteral("Could not move “%1” to the wastebasket.").arg(info.completeBaseName())); return false; }
    say(QStringLiteral("“%1” is in the wastebasket.").arg(info.completeBaseName()));
    emit songsChanged();
    return true;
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
    if (taking) return;
    session.tracks.clear(); keptTracks = QJsonArray(); keptMaster.clear();
    for (auto& p : session.masterPlugins) p.reset();
    sheet.clear();
    session.tempo = 120.0; session.gridOffset = 0.0; session.sections.clear();
    chordsFromJson({});
    session.keyRoot = -1; session.keyMinor = false; session.keyChoices.clear(); emit keyChanged();
    undoStack.clear(); redoStack.clear();
    engine.setVolume(0.8f); emit volumeChanged();
    engine.masterDrive.store(0.0f); engine.masterLoud.store(0.0f);
    engine.analog.store(true); engine.masterTape.store(0.3f); engine.spaceReturn.store(0.8f); engine.spacePreset.store(7);
    emit mixerChanged();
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
    cloud->setOpenSong(name, dirty);
    cloud->syncNow();                       // goes up to Dropbox in the background, if signed in
    return true;
}

// A song is a folder: project.json, plus Audio/ holding a copy of every audio file it uses, so the
// song still opens after the originals are moved or deleted.
// Autosave: every half minute, unsaved work is written to a recovery copy that points at the audio where
// it already is (nothing is copied). It is removed on every save and on a normal close, so finding one at
// start-up means MusicBrew did not close properly.
QString AppController::autosaveFolder() const { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/recovery.musicbrew"); }

void AppController::autosave()
{
    if (!dirty || taking || exporting || loading || (session.tracks.empty() && session.chords.empty()) || changes == changesKept) return;
    const QString was = msg;
    if (saveTo(autosaveFolder(), true)) changesKept = changes;
    else say(was);          // a failed autosave is not worth interrupting for
}

bool AppController::recover()
{
    if (!QFile::exists(autosaveFolder() + QStringLiteral("/project.json"))) return false;
    openSong(autosaveFolder());
    return true;
}

// Whether two files hold the same audio. Read through once and then remembered, so saving stays quick.
static QString pairOf(const QFileInfo& a, const QFileInfo& b)
{
    return QStringLiteral("%1|%2|%3|%4|%5").arg(a.absoluteFilePath(), b.absoluteFilePath()).arg(a.size()).arg(a.lastModified().toMSecsSinceEpoch()).arg(b.lastModified().toMSecsSinceEpoch());
}
bool AppController::sameAudio(const QFileInfo& a, const QFileInfo& b)
{
    if (a.size() != b.size()) return false;
    const QString key = pairOf(a, b);
    if (sameFiles.contains(key)) return true;
    QFile x(a.filePath()), y(b.filePath());
    if (!x.open(QIODevice::ReadOnly) || !y.open(QIODevice::ReadOnly)) return !x.exists();      // the original is gone: the song's own copy is all there is
    while (!x.atEnd()) { const QByteArray p = x.read(1 << 20); if (p.isEmpty() || p != y.read(1 << 20)) return false; }
    sameFiles.insert(key);
    return true;
}

bool AppController::saveTo(const QString& folder, bool recovery)
{
    catchUp();
    QDir dir(folder);
    if (!dir.mkpath(QStringLiteral("Audio"))) { say(QStringLiteral("Could not create %1").arg(folder)); return false; }
    const QString audioDir = dir.filePath(QStringLiteral("Audio"));
    std::map<std::string, QString> stored;     // source path -> file name inside Audio/
    auto store = [&](const std::string& source) -> QString {
        if (recovery) return QFileInfo(QString::fromStdString(source)).absoluteFilePath();     // a recovery copy points at the audio where it is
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
                // the same name on disk is fine if it is the same file from an earlier save (a newer export of a part has its name, and often its size)
                if (!taken && (!there.exists() || sameAudio(src, there))) break;
                file = src.completeBaseName() + QStringLiteral(" %1.").arg(n) + src.suffix();
            }
            const QString target = QDir(audioDir).filePath(file);
            if (!QFile::exists(target))
            {
                if (!QFile::copy(src.filePath(), target)) return QString();
                sameFiles.insert(pairOf(src, QFileInfo(target)));
            }
        }
        stored[source] = file;
        return file;
    };

    QJsonArray tracks;
    for (const auto& t : session.tracks)
    {
        QJsonObject o { { "name", QString::fromStdString(t.name) }, { "kind", QString::fromStdString(t.kind) },
                        { "sounds", QString::fromStdString(t.sounds) }, { "soundsChosen", t.soundsChosen },
                        { "volume", (double) t.shared->gain.load() }, { "mute", t.shared->mute.load() }, { "solo", t.shared->solo.load() },
                        { "pan", (double) t.shared->pan.load() }, { "space", (double) t.shared->send.load() }, { "tape", (double) t.shared->tape.load() }, { "drive", (double) t.shared->drive.load() } };
        if (!t.group.empty()) o["group"] = QString::fromStdString(t.group);
        QJsonArray regions;
        for (const auto& r : t.regions)
        {
            if (r.take()->path.empty()) continue;
            const QString file = store(r.take()->path);        // the take as recorded; a re-timed one is worked out again on opening
            if (file.isEmpty()) { say(QStringLiteral("Could not copy %1 into the song.").arg(QString::fromStdString(r.take()->path))); return false; }
            QJsonObject ro { { "file", file }, { "startBeat", r.startBeat } };
            if (r.follows) { ro["followsTempo"] = true; ro["tempo"] = r.tempo > 0.0 ? r.tempo : session.tempo; }
            if (r.source) ro["rate"] = r.rate;
            if (r.offset > 0) ro["offsetSeconds"] = (double) r.offset / engine.sampleRate();
            if (r.length > 0) ro["lengthSeconds"] = (double) r.length / engine.sampleRate();
            if (r.fadeIn > 0.0) ro["fadeInSeconds"] = r.fadeIn;
            if (r.fadeOut > 0.0) ro["fadeOutSeconds"] = r.fadeOut;
            if (r.muted) ro["muted"] = true;
            regions.append(ro);
        }
        for (const auto& v : keptArray(t.keptRegions)) regions.append(v);      // audio that could not be read here
        if (!regions.isEmpty()) o["regions"] = regions;
        if (auto* v = dynamic_cast<musicbrew::VoxInsert*>(t.insert.get()))
        {
            QJsonObject params;
            for (int i = 0; i < voxbrew::pCount; ++i) if (voxbrew::kSpecs[i].kind != voxbrew::kOutput) params[QString::fromLatin1(voxbrew::kSpecs[i].symbol)] = (double) v->param(i);
            o["effects"] = QJsonArray { QJsonObject { { "type", "voxbrew" }, { "enabled", v->enabled.load() }, { "params", params } } };
        }
        {
            QJsonArray fx = o.value("effects").toArray();
            auto simple = [&fx](const musicbrew::Insert* i, const musicbrew::EffectKnob* k, int n)
            {
                if (!i) return;
                QJsonObject params;
                for (int p = 0; p < n; ++p) params[QString::fromLatin1(k[p].symbol)] = (double) i->param(p);
                fx.append(QJsonObject { { "type", QString::fromLatin1(i->type()) }, { "enabled", i->enabled.load() }, { "params", params } });
            };
            simple(t.level.get(), musicbrew::LevelInsert::kKnobs, musicbrew::LevelInsert::pCount);
            simple(t.tune.get(), musicbrew::TuneInsert::kKnobs, musicbrew::TuneInsert::pCount);
            simple(t.amp.get(), musicbrew::AmpInsert::kKnobs, musicbrew::AmpInsert::pCount);
            simple(t.eq.get(), musicbrew::EqInsert::kKnobs, musicbrew::EqInsert::pCount);
            simple(t.comp.get(), musicbrew::CompInsert::kKnobs, musicbrew::CompInsert::pCount);
            simple(t.space.get(), musicbrew::SpaceInsert::kKnobs, musicbrew::SpaceInsert::pCount);
            if (!fx.isEmpty()) o["effects"] = fx;
        }
        if (t.synth)
        {
            QJsonArray clips;
            for (const auto& r : t.noteRegions)
            {
                QJsonArray notes;
                for (const auto& n : r.notes) notes.append(QJsonArray { n.beat, n.length, n.pitch, (double) n.velocity });
                clips.append(QJsonObject { { "name", QString::fromStdString(r.name) }, { "startBeat", r.startBeat }, { "lengthBeats", r.lengthBeats }, { "notes", notes } });
            }
            QJsonObject in { { "sound", QString::fromStdString(t.instrumentId) }, { "clips", clips } };
            if (auto* p = dynamic_cast<musicbrew::Lv2Insert*>(t.player.get()))
                in["plugin"] = QJsonObject { { "uri", QString::fromStdString(p->info().uri) }, { "name", QString::fromStdString(p->info().name) }, { "state", QString::fromStdString(p->saveState()) } };
            else if (!t.keptInstrument.empty()) { in["sound"] = QStringLiteral("plugin"); in["plugin"] = QJsonDocument::fromJson(QByteArray::fromStdString(t.keptInstrument)).object(); }      // the piano only stands in for it here
            if (t.arp.pattern > 0) in["arp"] = QJsonObject { { "pattern", t.arp.pattern }, { "speed", t.arp.speed }, { "octaves", t.arp.octaves } };
            o["instrument"] = in;
        }
        if (t.groove >= 0 && library && t.drums)
        {
            QJsonArray kitLevels, kitMutes;
            for (int b = 0; b < musicbrew::kBuses; ++b) { kitLevels.append((double) t.drums->gain[b].load()); kitMutes.append(t.drums->mute[b].load()); }
            o["drummer"] = QJsonObject { { "style", QString::fromStdString(library->style) },
                                         { "groove", QString::fromStdString(library->grooves[(size_t) t.groove].id) },
                                         { "kit", QString::fromStdString(t.kitId.empty() ? std::string("big-rusty") : t.kitId) },
                                         { "loudness", t.loudness }, { "complexity", t.complexity }, { "percussion", t.percussion },
                                         { "fills", t.style.fills }, { "swing", t.style.swing }, { "time", t.style.time },
                                         { "kitLevels", kitLevels }, { "kitMutes", kitMutes } };
            if (!t.sectionFeel.empty())
            {
                QJsonArray feels;
                for (const auto& f : t.sectionFeel) feels.append(QJsonArray { f.first, f.second });
                QJsonObject dr = o["drummer"].toObject(); dr["sectionFeel"] = feels; o["drummer"] = dr;
            }
            if (std::any_of(t.ownHits.begin(), t.ownHits.end(), [](const auto& p) { return p != nullptr; }))      // the person's own notes: for each section its length and, drum by drum, beat and velocity
            {
                QJsonArray own;
                for (const auto& p : t.ownHits)
                {
                    if (!p) { own.append(QJsonValue()); continue; }
                    QJsonObject drums;
                    for (int piece = 0; piece < musicbrew::kPieces; ++piece)
                    {
                        QJsonArray flat;
                        for (const auto& h : p->hits) if (h.piece == piece) { flat.append(std::round(h.beat * 1e5) / 1e5); flat.append(std::round(h.velocity * 1e3) / 1e3); }
                        if (!flat.isEmpty()) drums[QLatin1String(musicbrew::pieceName(piece))] = flat;
                    }
                    own.append(QJsonObject { { "beats", p->lengthBeats }, { "drums", drums }, { "once", p->once } });
                }
                QJsonObject dr = o["drummer"].toObject(); dr["ownNotes"] = own; o["drummer"] = dr;
            }
            if (!t.sectionKit.empty())      // the kit pieces each section has its own say over: [channels, which of them play]
            {
                QJsonArray kits;
                for (const auto& k : t.sectionKit) kits.append(QJsonArray { (int) k.set, (int) k.on });
                QJsonObject dr = o["drummer"].toObject(); dr["sectionKit"] = kits; o["drummer"] = dr;
            }
            if (!t.sectionTime.empty())     // each section's time: -1 half, 0 normal, 1 double, 2 as the track
            {
                QJsonArray times;
                for (int v : t.sectionTime) times.append(v);
                QJsonObject dr = o["drummer"].toObject(); dr["sectionTime"] = times; o["drummer"] = dr;
            }
        }
        if (t.guide)
            for (int i = 0; i < (int) session.tracks.size(); ++i)
                if (session.tracks[(size_t) i].shared == t.guide) { o["doubleOf"] = i; o["sync"] = t.sync; }
        if (const QJsonArray plugins = joined(pluginsToJson(t.plugins), keptArray(t.keptPlugins)); !plugins.isEmpty()) o["plugins"] = plugins;
        QJsonArray lines;
        for (const auto& l : t.automation)
        {
            if (l.points.empty()) continue;
            QJsonArray points;
            for (const auto& pt : l.points) points.append(QJsonArray { pt.beat, (double) pt.value });
            lines.append(QJsonObject { { "control", QString::fromStdString(l.id) }, { "points", points } });
        }
        if (!lines.isEmpty()) o["automation"] = lines;
        if (!t.autoShown.empty()) o["automationShown"] = QString::fromStdString(t.autoShown);
        tracks.append(o);
    }
    for (const auto& v : keptTracks) tracks.append(v);      // tracks this computer could not load stay in the song
    QJsonArray savedChoices;
    for (const auto& k : session.keyChoices) savedChoices.append(k.first * 2 + (k.second ? 1 : 0));
    const QJsonObject root { { "format", "MusicBrew song" }, { "version", 1 }, { "tempo", session.tempo }, { "gridOffset", session.gridOffset }, { "key", session.keyRoot }, { "keyMinor", session.keyMinor }, { "keyChoices", savedChoices },
                             { "metronome", engine.getMetronome() }, { "selectedTrack", selected }, { "tracks", tracks },
                             { "mixer", QJsonObject { { "analog", analog() }, { "level", volume() }, { "tape", masterTape() }, { "drive", masterDrive() }, { "loud", masterLoud() }, { "spaceLevel", spaceReturn() },
                                                      { "space", QString::fromUtf8(spacebrew::kPresets[spacePreset()].id) } } } };
    QJsonObject rootOut = root;
    if (const QJsonArray plugins = joined(pluginsToJson(session.masterPlugins), keptArray(keptMaster)); !plugins.isEmpty()) rootOut["masterPlugins"] = plugins;
    if (!session.sections.empty())
    {
        QJsonArray secs;
        for (const auto& sec : session.sections) secs.append(QJsonObject { { "name", QString::fromStdString(sec.name) }, { "startBar", sec.startBar } });
        rootOut["sections"] = secs;
    }
    if (!session.chords.empty()) rootOut["chords"] = chordsToJson();
    if (chordsOn || !session.chords.empty()) rootOut["chordsShown"] = chordsOn;
    if (recovery) { rootOut["recovery"] = true; rootOut["songName"] = name; rootOut["keptAt"] = QDateTime::currentDateTime().toString(QStringLiteral("d MMM, HH:mm")); }
    const QByteArray bytes = QJsonDocument(rootOut).toJson();
    if (!recovery) keepVersion(dir, QByteArray(), QDateTime());      // a song from before versions existed: its last save becomes the first version
    QSaveFile out(dir.filePath(QStringLiteral("project.json")));    // written whole or not at all
    if (!out.open(QIODevice::WriteOnly) || out.write(bytes) < 0 || !out.commit())
    {
        say(QStringLiteral("Could not write the song: %1").arg(out.errorString()));
        return false;
    }
    if (!recovery) keepVersion(dir, bytes, QDateTime::currentDateTime());
    return true;
}

// Versions: every save also leaves a copy of the song file in Versions/, named by its time, and none is ever
// removed. The audio is not copied again: a song's Audio folder only ever grows, so every version still finds its takes.
static QStringList versionFiles(const QDir& song)
{
    return QDir(song.filePath(QStringLiteral("Versions"))).entryList({ QStringLiteral("*.json") }, QDir::Files, QDir::Name | QDir::Reversed);
}
static QByteArray readAll(const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }

// With no bytes given: if the song has a save but no versions yet, that save becomes the first version.
void AppController::keepVersion(const QDir& song, QByteArray bytes, QDateTime when)
{
    const QStringList have = versionFiles(song);
    if (bytes.isEmpty())
    {
        const QFileInfo last(song.filePath(QStringLiteral("project.json")));
        if (!have.isEmpty() || !last.exists()) return;
        bytes = readAll(last.filePath()); when = last.lastModified();
        if (bytes.isEmpty()) return;
    }
    const QDir dir(song.filePath(QStringLiteral("Versions")));
    if (!have.isEmpty() && readAll(dir.filePath(have.first())) == bytes) return;      // nothing changed since the last one
    if (!song.mkpath(QStringLiteral("Versions"))) return;
    QString file = when.toString(QStringLiteral("yyyy-MM-dd HH.mm.ss"));
    for (int n = 2; dir.exists(file + QStringLiteral(".json")) || (!have.isEmpty() && file + QStringLiteral(".json") < have.first()); ++n)
    {
        if (n > 50) return;
        file = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm.ss")) + QStringLiteral(" %1").arg(n);     // always after the newest
    }
    QSaveFile out(dir.filePath(file + QStringLiteral(".json")));
    if (out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size()) out.commit();      // a version that fails to write must not fail the save
}

// The notes people give versions ("before the new bridge") live beside them, in the song's version-names.json.
static QJsonObject versionNames(const QDir& song) { return QJsonDocument::fromJson(readAll(song.filePath(QStringLiteral("version-names.json")))).object(); }

void AppController::nameVersion(const QString& file, const QString& label)
{
    if (name.isEmpty() || QFileInfo(file).fileName() != file) return;
    const QDir song(QDir(songsFolder()).filePath(name + QStringLiteral(".musicbrew")));
    if (!QFile::exists(song.filePath(QStringLiteral("Versions/") + file))) return;
    QJsonObject names = versionNames(song);
    const QString text = label.simplified().left(60);
    if (text.isEmpty()) names.remove(file); else names[file] = text;
    QSaveFile out(song.filePath(QStringLiteral("version-names.json")));
    if (!out.open(QIODevice::WriteOnly) || out.write(QJsonDocument(names).toJson()) < 0 || !out.commit()) { say(QStringLiteral("Could not keep that name: %1").arg(out.errorString())); return; }
    emit songChanged();
}

QVariantList AppController::versions() const
{
    QVariantList out;
    if (name.isEmpty()) return out;
    const QDir song(QDir(songsFolder()).filePath(name + QStringLiteral(".musicbrew")));
    const QByteArray now = readAll(song.filePath(QStringLiteral("project.json")));
    const QDate today = QDate::currentDate();
    const QStringList files = versionFiles(song);
    const QJsonObject names = versionNames(song);
    // Two versions can hold the same song; the one gone back to is the one that is open, else the newest that matches.
    bool marked = false;
    const bool wentBack = files.contains(restored) && readAll(song.filePath(QStringLiteral("Versions/") + restored)) == now;
    for (const QString& file : files)
    {
        const QByteArray bytes = readAll(song.filePath(QStringLiteral("Versions/") + file));
        const QJsonObject root = QJsonDocument::fromJson(bytes).object();
        if (root.value("format").toString() != QLatin1String("MusicBrew song")) continue;
        const QDateTime when = QDateTime::fromString(file.left(19), QStringLiteral("yyyy-MM-dd HH.mm.ss"));
        const QString day = when.date() == today ? QStringLiteral("Today") : when.date() == today.addDays(-1) ? QStringLiteral("Yesterday") : when.toString(QStringLiteral("d MMM yyyy"));
        const int n = (int) root.value("tracks").toArray().size();
        const bool current = !marked && (wentBack ? file == restored : bytes == now);     // the newest one that matches what is saved now
        marked = marked || current;
        out.append(QVariantMap { { "file", file }, { "when", day + when.toString(QStringLiteral(", HH:mm:ss")) }, { "current", current }, { "label", names.value(file).toString() },
                                 { "detail", QStringLiteral("%1 %2 · %3 BPM").arg(n).arg(n == 1 ? QStringLiteral("track") : QStringLiteral("tracks")).arg(root.value("tempo").toDouble(120.0)) } });
    }
    return out;
}

bool AppController::restoreVersion(const QString& file)
{
    if (loading || taking || name.isEmpty()) return false;
    const QString keep = name;
    if (dirty && !saveSong()) return false;                     // what is open now becomes a version first
    const QDir song(QDir(songsFolder()).filePath(keep + QStringLiteral(".musicbrew")));
    const QByteArray bytes = QFileInfo(file).fileName() == file ? readAll(song.filePath(QStringLiteral("Versions/") + file)) : QByteArray();
    if (QJsonDocument::fromJson(bytes).object().value("format").toString() != QLatin1String("MusicBrew song")) { say(QStringLiteral("That version could not be read.")); return false; }
    QSaveFile out(song.filePath(QStringLiteral("project.json")));
    if (!out.open(QIODevice::WriteOnly) || out.write(bytes) < 0 || !out.commit()) { say(QStringLiteral("Could not go back to that version: %1").arg(out.errorString())); return false; }
    restored = file;
    openSong(song.path());
    emit songsChanged();
    return true;
}

void AppController::openSong(const QString& path)
{
    if (loading || taking) return;
    if (path.startsWith(QLatin1String("dropbox:")))      // only in Dropbox so far: fetch it, then open it
    {
        say(QStringLiteral("Downloading “%1” from Dropbox…").arg(path.mid(8)));
        cloud->fetchSong(path.mid(8));
        return;
    }
    const QDir dir(path);
    QFile in(dir.filePath(QStringLiteral("project.json")));
    QJsonParseError parse {};
    const QJsonDocument doc = in.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.readAll(), &parse) : QJsonDocument();
    const QJsonObject root = doc.object();
    const bool recovering = root.value("recovery").toBool() && QFileInfo(path).absoluteFilePath() == QFileInfo(autosaveFolder()).absoluteFilePath();
    if (root.value("format").toString() != QLatin1String("MusicBrew song"))
    {
        say(QStringLiteral("%1 is not a MusicBrew song%2").arg(QFileInfo(path).fileName(), parse.error ? QStringLiteral(" (%1).").arg(parse.errorString()) : QStringLiteral(".")));
        return;
    }
    if (root.value("version").toInt() > 1) { say(QStringLiteral("This song was made with a newer MusicBrew.")); return; }
    const QJsonArray tracks = root.value("tracks").toArray();
    QStringList needed;      // the kits this song's drummers play
    for (const auto& v : tracks)
        if (v.toObject().contains("drummer"))
        {
            const QString id = v.toObject().value("drummer").toObject().value("kit").toString(QStringLiteral("big-rusty"));
            bool known = false;
            for (const char* k : kKitIds) known = known || id == QLatin1String(k);
            needed << (known ? id : QStringLiteral("big-rusty"));
        }

    // What takes time is read off the interface thread, several files at once: the audio, takes re-timed to the song's
    // tempo, and the instruments. Then the song is put together from it in one go.
    struct Got
    {
        std::map<QString, std::shared_ptr<const musicbrew::AudioClip>> clips;
        std::map<QString, std::string> errors;
        std::map<QString, std::vector<double>> rates;
        std::map<QString, std::shared_ptr<const musicbrew::Instrument>> sounds;
        std::vector<std::shared_ptr<const musicbrew::AudioClip>> stretched;      // held until the song is built, which finds them in this->stretched
        std::mutex guard;
    };
    auto got = std::make_shared<Got>();
    for (const auto& tv : tracks)
    {
        const QJsonObject o = tv.toObject();
        for (const auto& rv : o.value("regions").toArray())
        {
            const QJsonObject r = rv.toObject();
            const QString file = recovering ? r.value("file").toString() : QFileInfo(r.value("file").toString()).fileName();
            auto& rates = got->rates[file];
            const double rate = r.value("rate").toDouble(1.0);
            if (std::abs(rate - 1.0) >= 2e-5 && rate >= 0.25 && rate <= 4.0 && std::none_of(rates.begin(), rates.end(), [&](double x) { return std::lround(x * 100000.0) == std::lround(rate * 100000.0); })) rates.push_back(rate);
        }
        if (o.contains("instrument"))
        {
            QString sound = o.value("instrument").toObject().value("sound").toString(QStringLiteral("piano"));
            if (sound == QLatin1String("plugin") && tablet()) sound = QStringLiteral("piano");
            if (sound != QLatin1String("plugin") && !instruments.count(sound) && (sound == QLatin1String("pad") || soundNamed(sound))) got->sounds[sound] = nullptr;
        }
    }

    auto build = [this, root, tracks, dir, path, recovering, got] {
        std::vector<musicbrew::Track> made;
        std::vector<int> doubleOf;
        std::map<QString, std::shared_ptr<const musicbrew::AudioClip>> clips;
        QStringList problems;
        QJsonArray unloaded;      // tracks this computer could not load: kept as they were, and saved back
        for (const auto& v : tracks)
        {
            const QJsonObject o = v.toObject();
            musicbrew::Track t;
            t.name = o.value("name").toString().toStdString();
            t.kind = o.value("kind").toString("audio").toStdString();
            t.sounds = o.value("sounds").toString().toStdString();
            t.soundsChosen = o.value("soundsChosen").toBool(false);
            t.group = o.value("group").toString().toStdString();
            doubleOf.push_back(o.contains("doubleOf") ? o.value("doubleOf").toInt(-1) : -1);
            t.sync = std::clamp(o.value("sync").toInt(2), 0, 3);
            t.shared->gain.store((float) std::clamp(o.value("volume").toDouble(0.8), 0.0, 1.0));
            t.shared->mute.store(o.value("mute").toBool()); t.shared->solo.store(o.value("solo").toBool());
            t.shared->pan.store((float) std::clamp(o.value("pan").toDouble(0.0), -1.0, 1.0));
            for (const auto& lv : o.value("automation").toArray())
            {
                musicbrew::AutoLane lane;
                if (!autoTarget(lv.toObject().value("control").toString().toStdString(), lane)) continue;
                for (const auto& pv : lv.toObject().value("points").toArray())
                    if (pv.toArray().size() == 2) lane.points.push_back({ std::max(0.0, pv.toArray()[0].toDouble()), (float) std::clamp(pv.toArray()[1].toDouble(), 0.0, 1.0) });
                std::stable_sort(lane.points.begin(), lane.points.end(), [](const musicbrew::AutoPoint& a, const musicbrew::AutoPoint& b) { return a.beat < b.beat; });
                if (!lane.points.empty()) t.automation.push_back(std::move(lane));
            }
            { musicbrew::AutoLane lane; const std::string shown = o.value("automationShown").toString().toStdString(); if (autoTarget(shown, lane)) t.autoShown = shown; }
            t.shared->send.store((float) std::clamp(o.value("space").toDouble(0.0), 0.0, 1.0));
            t.shared->tape.store((float) std::clamp(o.value("tape").toDouble(0.0), 0.0, 1.0));
            t.shared->drive.store((float) std::clamp(o.value("drive").toDouble(0.0), 0.0, 1.0));
            QJsonArray lost;
            for (const auto& rv : o.value("regions").toArray())
            {
                const QJsonObject r = rv.toObject();
                // A song's audio is never outside its own Audio folder; only MusicBrew's own recovery copy may point elsewhere.
                const QString file = recovering ? r.value("file").toString() : QFileInfo(r.value("file").toString()).fileName();
                if (!clips.count(file))
                {
                    clips[file] = got->clips[file];
                    if (!clips[file]) problems << QStringLiteral("%1 (%2)").arg(file, QString::fromStdString(got->errors[file]));
                }
                if (!clips[file]) lost.append(rv);
                if (clips[file])
                {
                    musicbrew::Region reg { clips[file], std::max(0.0, r.value("startBeat").toDouble()) };
                    reg.follows = r.value("followsTempo").toBool(file.startsWith(QLatin1String("take-")));     // songs from before this existed: takes recorded here follow
                    reg.tempo = std::max(0.0, r.value("tempo").toDouble(0.0));
                    if (const double rate = r.value("rate").toDouble(1.0); std::abs(rate - 1.0) >= 2e-5 && rate >= 0.25 && rate <= 4.0)
                    {
                        reg.source = clips[file]; reg.rate = rate; reg.clip = retimed(clips[file], rate);       // offsets below are in the re-timed take
                    }
                    reg.offset = std::clamp<int64_t>((int64_t) std::llround(r.value("offsetSeconds").toDouble(0.0) * engine.sampleRate()), 0, std::max<int64_t>(0, (int64_t) reg.clip->frames() - 1));
                    reg.length = std::max<int64_t>(0, (int64_t) std::llround(r.value("lengthSeconds").toDouble(0.0) * engine.sampleRate()));
                    reg.muted = r.value("muted").toBool(false);
                    reg.fadeIn = std::max(0.0, r.value("fadeInSeconds").toDouble(0.0)); reg.fadeOut = std::max(0.0, r.value("fadeOutSeconds").toDouble(0.0));
                    t.regions.push_back(reg);
                }
            }
            t.keptRegions = keptText(lost);
            for (const auto& ev : o.value("effects").toArray())
            {
                const QJsonObject e = ev.toObject();
                const QString type = e.value("type").toString();
                if (type == QLatin1String("levelbrew") || type == QLatin1String("compressor") || type == QLatin1String("tunebrew") || type == QLatin1String("spacebrew") || type == QLatin1String("eq") || type == QLatin1String("amp"))
                {
                    const bool rider = type == QLatin1String("levelbrew"), tuner = type == QLatin1String("tunebrew"), spacer = type == QLatin1String("spacebrew"), toner = type == QLatin1String("eq"), amper = type == QLatin1String("amp");
                    std::shared_ptr<musicbrew::Insert> fx;
                    if (rider) fx = std::make_shared<musicbrew::LevelInsert>(engine.sampleRate());
                    else if (tuner) fx = std::make_shared<musicbrew::TuneInsert>(engine.sampleRate());
                    else if (spacer) fx = std::make_shared<musicbrew::SpaceInsert>(engine.sampleRate());
                    else if (toner) fx = std::make_shared<musicbrew::EqInsert>(engine.sampleRate());
                    else if (amper) fx = std::make_shared<musicbrew::AmpInsert>(engine.sampleRate());
                    else fx = std::make_shared<musicbrew::CompInsert>(engine.sampleRate());
                    const auto* k = rider ? musicbrew::LevelInsert::kKnobs : tuner ? musicbrew::TuneInsert::kKnobs : spacer ? musicbrew::SpaceInsert::kKnobs : toner ? musicbrew::EqInsert::kKnobs : amper ? musicbrew::AmpInsert::kKnobs : musicbrew::CompInsert::kKnobs;
                    const QJsonObject params = e.value("params").toObject();
                    for (int p = fx->numParams() - 1; p >= 0; --p) if (params.contains(QLatin1String(k[p].symbol))) fx->setParam(p, (float) params.value(QLatin1String(k[p].symbol)).toDouble());
                    fx->enabled.store(e.value("enabled").toBool(true));
                    (rider ? t.level : tuner ? t.tune : spacer ? t.space : toner ? t.eq : amper ? t.amp : t.comp) = fx;
                    continue;
                }
                if (type != QLatin1String("voxbrew") || t.insert) continue;
                auto v = std::make_shared<musicbrew::VoxInsert>(engine.sampleRate());
                const QJsonObject params = e.value("params").toObject();
                for (int i = 0; i < voxbrew::pCount; ++i)
                    if (params.contains(QLatin1String(voxbrew::kSpecs[i].symbol))) v->setParam(i, (float) params.value(QLatin1String(voxbrew::kSpecs[i].symbol)).toDouble());
                v->enabled.store(e.value("enabled").toBool(true));
                t.insert = v;
            }
            if (o.contains("instrument"))
            {
                const QJsonObject in = o.value("instrument").toObject();
                QString sound = in.value("sound").toString(QStringLiteral("piano"));
                if (const QJsonObject a = in.value("arp").toObject(); !a.isEmpty())
                    t.arp = { std::clamp(a.value("pattern").toInt(), 0, (int) musicbrew::Arp::kPatterns - 1), std::clamp(a.value("speed").toInt(2), 0, musicbrew::Arp::kSpeeds - 1), std::clamp(a.value("octaves").toInt(1), 1, 3) };
                if (sound == QLatin1String("plugin"))
                {
                    // An instrument plugin, set as it was. If this computer does not have it, the notes play on the piano.
                    const QJsonObject pl = in.value("plugin").toObject();
                    std::string error;
                    if (auto p = musicbrew::Lv2Insert::create(pl.value("uri").toString().toStdString(), engine.sampleRate(), error, true))
                    {
                        if (const QString state = pl.value("state").toString(); !state.isEmpty()) p->loadState(state.toStdString());
                        t.player = p;
                        t.instrument = musicbrew::Instrument::makeExternal(p->info().name);
                    }
                    else
                    {
                        problems << QStringLiteral("the instrument plugin “%1” on “%2” (it plays on the piano here)").arg(pl.value("name").toString(pl.value("uri").toString()), QString::fromStdString(t.name));
                        sound = QStringLiteral("piano");
                        t.keptInstrument = QJsonDocument(pl).toJson(QJsonDocument::Compact).toStdString();
                    }
                }
                if (!t.player) t.instrument = instrumentFor(sound);
                if (!t.instrument) { problems << QStringLiteral("the instrument of “%1”").arg(QString::fromStdString(t.name)); unloaded.append(o); doubleOf.pop_back(); continue; }
                t.kind = "instrument"; t.instrumentId = sound.toStdString(); t.synth = std::make_shared<musicbrew::InstrumentShared>();
                for (const auto& cv : in.value("clips").toArray())
                {
                    const QJsonObject c = cv.toObject();
                    musicbrew::NoteRegion r;
                    r.name = c.value("name").toString().toStdString();
                    r.startBeat = std::max(0.0, c.value("startBeat").toDouble()); r.lengthBeats = std::max(0.25, c.value("lengthBeats").toDouble(4.0));
                    for (const auto& nv : c.value("notes").toArray())
                    {
                        const QJsonArray n = nv.toArray();
                        if (n.size() < 4) continue;
                        r.notes.push_back({ n[0].toDouble(), std::max(0.01, n[1].toDouble()), std::clamp(n[2].toInt(60), 0, 127), (float) std::clamp(n[3].toDouble(0.8), 0.0, 1.0) });
                    }
                    t.noteRegions.push_back(std::move(r));
                }
            }
            if (o.contains("drummer"))
            {
                const QJsonObject d = o.value("drummer").toObject();
                const std::string id = d.value("groove").toString().toStdString();
                for (size_t g = 0; library && g < library->grooves.size(); ++g) if (library->grooves[g].id == id) t.groove = (int) g;
                const QString kitId = d.value("kit").toString(QStringLiteral("big-rusty"));
                if (t.groove < 0 || !kits.count(kitId)) { problems << QStringLiteral("the groove or kit of “%1”").arg(QString::fromStdString(t.name)); unloaded.append(o); doubleOf.pop_back(); continue; }
                t.kit = kits[kitId]; t.kitId = kitId.toStdString(); t.drums = std::make_shared<musicbrew::DrumShared>();
                t.loudness = std::clamp(d.value("loudness").toDouble(0.5), 0.0, 1.0);
                t.complexity = std::clamp(d.value("complexity").toDouble(0.5), 0.0, 1.0);
                t.percussion = d.value("percussion").toBool();
                for (const auto& fv : d.value("sectionFeel").toArray())
                    t.sectionFeel.emplace_back(std::clamp(fv.toArray().at(0).toDouble(0.5), 0.0, 1.0), std::clamp(fv.toArray().at(1).toDouble(0.5), 0.0, 1.0));
                for (const auto& ov : d.value("ownNotes").toArray())
                {
                    if (!ov.isObject()) { t.ownHits.push_back(nullptr); continue; }
                    auto p = std::make_shared<musicbrew::DrumPattern>();
                    p->lengthBeats = std::clamp(ov.toObject().value("beats").toDouble(64.0), 1.0, 100000.0);
                    p->once = ov.toObject().value("once").toBool();
                    const QJsonObject drums = ov.toObject().value("drums").toObject();
                    for (auto it = drums.begin(); it != drums.end(); ++it)
                    {
                        const int piece = musicbrew::pieceFromName(it.key().toStdString());
                        const QJsonArray flat = it.value().toArray();
                        for (int k = 0; piece >= 0 && k + 1 < flat.size(); k += 2) p->hits.push_back({ std::max(0.0, flat[k].toDouble()), (uint8_t) piece, (float) std::clamp(flat[k + 1].toDouble(0.8), 0.0, 1.0) });
                    }
                    std::stable_sort(p->hits.begin(), p->hits.end(), [](const auto& x, const auto& y) { return x.beat < y.beat; });
                    t.ownHits.push_back(p);
                }
                for (const auto& kv : d.value("sectionKit").toArray())
                    t.sectionKit.push_back({ (uint8_t) (kv.toArray().at(0).toInt(0) & 0x3f), (uint8_t) (kv.toArray().at(1).toInt(0) & 0x3f) });
                for (const auto& tv : d.value("sectionTime").toArray()) t.sectionTime.push_back(std::clamp(tv.toInt(musicbrew::Track::kTrackTime), -1, (int) musicbrew::Track::kTrackTime));
                t.style.fills = std::clamp(d.value("fills").toDouble(0.5), 0.0, 1.0);
                t.style.swing = std::clamp(d.value("swing").toDouble(0.0), 0.0, 1.0);
                t.style.time = std::clamp(d.value("time").toInt(0), -1, 1);
                const QJsonArray levels = d.value("kitLevels").toArray(), mutes = d.value("kitMutes").toArray();
                for (int b = 0; b < musicbrew::kBuses; ++b)
                {
                    if (b < levels.size()) t.drums->gain[b].store((float) std::clamp(levels[b].toDouble(0.8), 0.0, 1.0));
                    if (b < mutes.size()) t.drums->mute[b].store(mutes[b].toBool());
                }
                performInto(t);
            }
            t.keptPlugins = pluginsFromJson(o.value("plugins").toArray(), t.plugins, engine.sampleRate(), problems);
            made.push_back(std::move(t));
        }
        for (size_t i = 0; i < made.size() && i < doubleOf.size(); ++i)      // doubles find their leads again
            if (doubleOf[i] >= 0 && doubleOf[i] < (int) made.size() && doubleOf[i] != (int) i) made[i].guide = made[(size_t) doubleOf[i]].shared;
        engine.setPlaying(false); engine.rewind();
        session.tracks = std::move(made);
        keptTracks = unloaded;
        for (auto& p : session.masterPlugins) p.reset();
        keptMaster = pluginsFromJson(root.value("masterPlugins").toArray(), session.masterPlugins, engine.sampleRate(), problems);
        sheet.clear();
        undoStack.clear();
        session.tempo = std::clamp(std::round(root.value("tempo").toDouble(120.0) * 100.0) / 100.0, 40.0, 240.0);
        session.gridOffset = std::clamp(root.value("gridOffset").toDouble(0.0), 0.0, 3.9999);
        session.sections.clear();
        for (const auto& sv : root.value("sections").toArray())
        {
            const int bar = std::max(0, sv.toObject().value("startBar").toInt(0));
            if (session.sections.empty() ? bar == 0 : bar > session.sections.back().startBar) session.sections.push_back({ sv.toObject().value("name").toString(QStringLiteral("Verse")).toStdString(), bar });
        }
        settleKits();
        for (auto& t : session.tracks) if (t.groove >= 0) { t.sectionFeel.resize(session.sections.size(), { t.loudness, t.complexity }); performInto(t); }
        session.keyRoot = std::clamp(root.value("key").toInt(-1), -1, 11); session.keyMinor = root.value("keyMinor").toBool(false);
        chordsFromJson(root);
        session.keyChoices.clear();
        for (const auto& kv : root.value("keyChoices").toArray()) { const int k = std::clamp(kv.toInt(0), 0, 23); session.keyChoices.emplace_back(k / 2, k % 2 == 1); }
        emit keyChanged();
        engine.setMetronome(root.value("metronome").toBool(true));
        if (root.contains("mixer"))
        {
            const QJsonObject m = root.value("mixer").toObject();
            engine.analog.store(m.value("analog").toBool(true));
            engine.setVolume((float) std::clamp(m.value("level").toDouble(0.8), 0.0, 1.0)); emit volumeChanged();
            engine.masterTape.store((float) std::clamp(m.value("tape").toDouble(0.3), 0.0, 1.0));
            engine.masterDrive.store((float) std::clamp(m.value("drive").toDouble(0.0), 0.0, 1.0));
            engine.masterLoud.store((float) std::clamp(m.value("loud").toDouble(0.0), 0.0, 1.0));
            engine.spaceReturn.store((float) std::clamp(m.value("spaceLevel").toDouble(0.8), 0.0, 1.0));
            const std::string id = m.value("space").toString().toStdString();
            for (int i = 0; i < spacebrew::kNumPresets; ++i) if (id == spacebrew::kPresets[i].id) engine.spacePreset.store(i);
            emit mixerChanged();
        }
        selected = -1;
        emit playingChanged(); emit tempoChanged(); emit metronomeChanged();
        sessionChanged();
        setSelectedTrack(std::clamp(root.value("selectedTrack").toInt(-1), -1, (int) session.tracks.size() - 1));
        emit selectedTrackChanged(); emit drummerChanged();
        const QFileInfo info(path);
        // A song in the songs folder keeps its name; one opened from elsewhere is saved as a new song.
        if (recovering)
        {
            name = root.value("songName").toString(); dirty = true; ++changes; changesKept = changes;
            emit songChanged();
            say(QStringLiteral("%3This is your work as it was at %1%2. Save it to keep it.")
                    .arg(root.value("keptAt").toString(QStringLiteral("the last autosave")), problems.isEmpty() ? QString() : QStringLiteral(" (could not load: %1)").arg(problems.join(QStringLiteral(", "))),
                         tablet() ? QString() : QStringLiteral("MusicBrew did not close properly last time. ")));      // on a tablet apps are closed all the time
            return;
        }
        setClean(QFileInfo(info.absolutePath()) == QFileInfo(songsFolder()) ? info.completeBaseName() : QString());
        if (name.isEmpty() && (!session.tracks.empty() || !session.chords.empty())) markChanged();
        say(problems.isEmpty() ? QStringLiteral("Opened “%1”.").arg(info.completeBaseName())
                               : QStringLiteral("Opened “%1”, but could not load: %2.%3").arg(info.completeBaseName(), problems.join(QStringLiteral(", ")), keptTracks.isEmpty() ? QString() : QStringLiteral(" Those tracks stay in the song; a newer MusicBrew may be needed here.")));
    };
    if (got->rates.empty() && got->sounds.empty()) { withKits(needed, build); return; }
    loading = true; emit busyChanged();
    const QString title = recovering ? QStringLiteral("your work") : QStringLiteral("“%1”").arg(QFileInfo(path).completeBaseName());
    say(QStringLiteral("Opening %1…").arg(title));
    if (loader.joinable()) loader.join();
    const double rate = engine.sampleRate();
    loader = std::thread([this, got, dir, recovering, rate, title, needed, build] {
        std::vector<std::function<void()>> jobs;
        for (const auto& [file, rates] : got->rates)
            jobs.push_back([&got = *got, this, file = file, rates = rates, dir, recovering, rate] {
                std::string error;
                auto clip = musicbrew::AudioClip::load((recovering ? file : dir.filePath(QStringLiteral("Audio/") + file)).toStdString(), rate, error);
                std::vector<std::shared_ptr<const musicbrew::AudioClip>> made;
                for (double r : rates)
                    if (clip)
                    {
                        auto out = std::make_shared<musicbrew::AudioClip>();
                        out->sampleRate = clip->sampleRate; out->name = clip->name;
                        musicbrew::stretchBy(clip->left.data(), clip->right.data(), clip->frames(), clip->sampleRate, r, out->left, out->right);
                        made.push_back(out);
                    }
                std::lock_guard<std::mutex> hold(got.guard);
                got.clips[file] = clip; got.errors[file] = error;
                for (size_t i = 0; i < made.size(); ++i)
                {
                    got.stretched.push_back(made[i]);
                    QMetaObject::invokeMethod(this, [this, key = std::make_pair(clip.get(), std::lround(rates[i] * 100000.0)), out = made[i]] { stretched[key] = out; }, Qt::QueuedConnection);
                }
            });
        for (const auto& [sound, none] : got->sounds)
            jobs.push_back([&got = *got, sound = sound, rate] {
                std::string error;
                auto made = loadSound(sound, rate, error);
                std::lock_guard<std::mutex> hold(got.guard);
                got.sounds.at(sound) = made;
            });
        std::atomic<size_t> next { 0 }, done { 0 };
        const size_t all = jobs.size();
        auto work = [&] {
            for (size_t i; (i = next.fetch_add(1)) < all; )
            {
                jobs[i]();
                const int part = (int) ++done;
                if (all > 2) QMetaObject::invokeMethod(this, [this, title, part, all] { if (loading) say(QStringLiteral("Opening %1… %2 of %3").arg(title).arg(part).arg(all)); }, Qt::QueuedConnection);
            }
        };
        std::vector<std::thread> workers;       // two on a tablet: each needs room for a whole file, several times over
        for (unsigned w = 1; w < std::min<unsigned>({ tablet() ? 2u : 6u, std::max(1u, std::thread::hardware_concurrency()), (unsigned) all }); ++w) workers.emplace_back(work);
        work();
        for (auto& w : workers) w.join();
        QMetaObject::invokeMethod(this, [this, got, needed, build] {
            for (const auto& [id, sound] : got->sounds) if (sound) instruments[id] = sound;
            loading = false; emit busyChanged();
            withKits(needed, build);
        }, Qt::QueuedConnection);
    });
}

void AppController::finishLoading()
{
    while (loading) { QCoreApplication::processEvents(QEventLoop::AllEvents, 20); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
}

// The tablet left MusicBrew, or came back to it. Android may close an app that is out of sight at any moment, without
// a word, so what is unsaved is kept first; the next start brings it back.
void AppController::awake(bool front)
{
    if (front == !asleep) return;
    asleep = !front;
    if (front) { output.start(48000, bufferFrames); updateInput(); return; }
    setPlaying(false);
    if (taking) finishTake();            // the timer that ends a take does not run while the app is out of sight
    autosave();
    output.stop();
}

void AppController::bringSong(const QUrl& from)
{
#if defined(MB_TABLET)
    if (loading || taking || exporting) return;
    const QString where = from.isLocalFile() ? from.toLocalFile() : QString::fromUtf8(from.toEncoded());
    loading = true; emit busyChanged();
    say(QStringLiteral("Bringing in the song…"));
    if (loader.joinable()) loader.join();
    loader = std::thread([this, where, to = songsFolder()] {
        QString error;
        const QStringList names = bringSongs(where, to, error);
        QMetaObject::invokeMethod(this, [this, names, error] {
            loading = false; emit busyChanged(); emit songsChanged();
            if (names.isEmpty()) { say(error); return; }
            if (names.size() == 1 && !dirty) { openSong(QDir(songsFolder()).filePath(names.first() + QStringLiteral(".musicbrew"))); return; }
            say(names.size() == 1 ? QStringLiteral("“%1” is with your songs now.").arg(names.first()) : QStringLiteral("%1 songs are with yours now.").arg(names.size()));
        }, Qt::QueuedConnection);
    });
#else
    Q_UNUSED(from)
#endif
}

// Something to play straight away: the keys demo with a drummer.
void AppController::tryDemo()
{
    if (loading) return;
    newSong();
    loadKeysDemo();
    addDrummer(-1);
}

void AppController::checkUp()
{
    tryDemo();
    finishLoading();
    qInfo("MusicBrew: demo has %d tracks", (int) session.tracks.size());
    const bool saved = saveSong(QStringLiteral("Check"));
    newSong();
    openSong(QDir(songsFolder()).filePath(QStringLiteral("Check.musicbrew")));
    finishLoading();
    qInfo("MusicBrew: song %s with %d tracks: %s", saved && session.tracks.size() == 4 ? "opened" : "failed", (int) session.tracks.size(), qPrintable(msg));
    setPlaying(true);
    QTimer::singleShot(8000, this, [this] {
        const double at = positionBeats();
        qInfo("MusicBrew: song %s at beat %.1f, peak %.2f, %s", at > 1.0 && std::max(level[0], level[1]) > 0.01 ? "playing" : "failed to play", at, std::max(level[0], level[1]), qPrintable(audioStatus()));
        setPlaying(false);
        const bool ok = exportNow(QString());
        qInfo("MusicBrew: export %s: %s", ok ? "done" : "failed", qPrintable(msg));
#if defined(__ANDROID__)
        const size_t before = session.tracks.size();       // an M4A, through Android's own decoder
        addAudioFiles({ QUrl(QStringLiteral("assets:/check/tone.m4a")) });
        finishLoading();
        const auto* in = session.tracks.size() == before + 1 && !session.tracks.back().regions.empty() ? session.tracks.back().regions[0].clip.get() : nullptr;
        const double loud = in ? *std::max_element(in->left.begin(), in->left.end()) : 0.0;
        qInfo("MusicBrew: import %s, %.2f s, peak %.2f: %s", in && in->frames() > 0.9 * in->sampleRate && in->frames() < 1.2 * in->sampleRate && loud > 0.05 ? "done" : "failed", in ? (double) in->frames() / in->sampleRate : 0.0, loud, qPrintable(msg));
#endif
#if defined(__ANDROID__)
        {   // what another app gets when the export is shared, in both sizes
            QString why;
            const QString m4a = QFileInfo(lastExport).path() + QStringLiteral("/check.m4a"), wav = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/check.wav");
            const bool made = convertToM4a(lastExport, m4a, why), back = made && convertToWav(m4a, wav, why);
            QFile big(shareLink(lastExport)), small(shareLink(m4a));
            const bool read = big.open(QIODevice::ReadOnly) && big.read(4) == "RIFF" && small.open(QIODevice::ReadOnly) && small.read(8).endsWith("ftyp");
            qInfo("MusicBrew: small %s, %lld bytes of %lld, %lld again: %s", made && back && read ? "done" : "failed", QFileInfo(m4a).size(), QFileInfo(lastExport).size(), QFileInfo(wav).size(), qPrintable(why + QLatin1Char(' ') + big.fileName()));
        }
#endif
        addAudioTrack();
        record();
        QTimer::singleShot(8000, this, [this] {      // the count-in takes 2.5 seconds of it
            const double late = output.roundTripLatency();
            setPlaying(false);
            if (taking) finishTake();
            const bool took = !session.tracks.empty() && session.tracks.back().kind == "audio" && !session.tracks.back().regions.empty();
            qInfo("MusicBrew: take %s, %.0f ms late: %s", took ? "done" : "failed", late * 1000.0, qPrintable(msg));
#if defined(__ANDROID__)
            qInfo("MusicBrew: share %s", shareFiles({ lastExport }, QStringLiteral("Check")) ? "done" : "failed");        // Android's list comes up over MusicBrew
#endif
        });
    });
}

musicbrew::Track* AppController::drummerTrack()
{
    if (!library || selected < 0 || selected >= (int) session.tracks.size()) return nullptr;
    auto& t = session.tracks[(size_t) selected];
    return t.groove >= 0 ? &t : nullptr;
}
const musicbrew::Track* AppController::drummerTrack() const { return const_cast<AppController*>(this)->drummerTrack(); }

void AppController::performSoon(musicbrew::Track& t)
{
    if (const auto due = drumsDue.lock(); due && due != t.shared) performNow();
    drumsDue = t.shared;
    markChanged();
    emit feelChanged();
    if (!drumTimer.isActive()) drumTimer.start(100);
    drumDrawTimer.start(300);
}

void AppController::catchUp() { if (!drumsDue.expired() || drumDrawTimer.isActive()) sessionChanged(); }

void AppController::performNow()
{
    drumTimer.stop();
    const auto due = drumsDue.lock();
    drumsDue.reset();
    if (due) for (auto& t : session.tracks) if (t.shared == due) performInto(t);
}

void AppController::perform(musicbrew::Track& t)
{
    if (!library || t.groove < 0) return;
    performInto(t);
    sessionChanged();
}

// The kit pieces a track plays as a whole, a bit for each kit channel: the drums the kit mixer has on, and the
// drummer's percussion if it plays along.
uint8_t AppController::kitOn(const musicbrew::Track& t)
{
    uint8_t on = t.percussion ? (uint8_t) (1u << musicbrew::BusPercussion) : 0;
    if (t.drums) for (int b = 0; b < musicbrew::BusPercussion; ++b) if (!t.drums->mute[b].load()) on |= (uint8_t) (1u << b);
    return on;
}
void AppController::setKitOn(musicbrew::Track& t, uint8_t on)
{
    t.percussion = (on >> musicbrew::BusPercussion) & 1;
    if (t.drums) for (int b = 0; b < musicbrew::BusPercussion; ++b) t.drums->mute[b].store(!((on >> b) & 1));
}
// Keeps each Drummer track's kit pieces in step with the song's sections, in their simplest form (see settleKit).
void AppController::settleKits()
{
    for (auto& t : session.tracks)
    {
        if (t.groove < 0) continue;
        if (session.sections.empty()) { t.sectionKit.clear(); t.sectionTime.clear(); continue; }
        // Time: a section with the track's own time needs no say of its own; when every section has the same, it is the track's.
        t.sectionTime.resize(session.sections.size(), musicbrew::Track::kTrackTime);
        for (auto& v : t.sectionTime) if (v == t.style.time || v < -1 || v > 1) v = musicbrew::Track::kTrackTime;
        if (std::all_of(t.sectionTime.begin(), t.sectionTime.end(), [&](int v) { return v == t.sectionTime.front(); }))
        {
            if (t.sectionTime.front() != musicbrew::Track::kTrackTime) t.style.time = t.sectionTime.front();
            t.sectionTime.clear();
        }
        t.sectionKit.resize(session.sections.size());
        uint8_t on = kitOn(t);
        musicbrew::settleKit(on, t.sectionKit);
        setKitOn(t, on);
        if (std::all_of(t.sectionKit.begin(), t.sectionKit.end(), [](const musicbrew::SectionKit& s) { return s == musicbrew::SectionKit {}; })) t.sectionKit.clear();
    }
}

// Works out what a Drummer plays: one stretch for each section of the song, each with its own place on the
// Feel pad and a fill leading into the next; the last section carries on to the end of the song.
void AppController::performInto(musicbrew::Track& t)
{
    if (!library || t.groove < 0) return;
    t.drumRegions.clear();
    const auto own = [&](size_t i) { return i < t.ownHits.size() ? t.ownHits[i] : nullptr; };
    if (session.sections.empty())
    {
        if (!own(0)) { t.drumRegions = { { library->perform(t.groove, t.loudness, t.complexity, 16, t.percussion, t.style), 0.0, 64.0 } }; return; }
        auto pattern = std::make_shared<musicbrew::DrumPattern>(*own(0));
        if (!t.percussion) musicbrew::keepBuses(*pattern, (uint8_t) ~(1u << musicbrew::BusPercussion));
        t.drumRegions = { { pattern, 0.0, pattern->lengthBeats } };
        return;
    }
    for (size_t i = 0; i < session.sections.size(); ++i)
    {
        const bool last = i + 1 == session.sections.size();
        const int bars = last ? 16 : std::max(1, session.sections[i + 1].startBar - session.sections[i].startBar);
        const uint8_t plays = i < t.sectionKit.size() ? t.sectionKit[i].plays(kitOn(t)) : kitOn(t);     // the pieces this section leaves out
        const bool percussion = (plays >> musicbrew::BusPercussion) & 1;
        auto pattern = own(i) ? std::make_shared<musicbrew::DrumPattern>(*own(i)) : drummerPlays(t, i, bars, last, percussion);
        musicbrew::keepBuses(*pattern, own(i) ? plays : (uint8_t) (plays | (1u << musicbrew::BusPercussion)));
        pattern->name = session.sections[i].name;
        t.drumRegions.push_back({ pattern, session.sections[i].startBar * 4.0, bars * 4.0 });
    }
}

// What the Drummer plays in one section, every drum of it.
std::shared_ptr<musicbrew::DrumPattern> AppController::drummerPlays(const musicbrew::Track& t, size_t i, int bars, bool last, bool percussion) const
{
    const auto feel = i < t.sectionFeel.size() ? t.sectionFeel[i] : std::make_pair(t.loudness, t.complexity);
    musicbrew::DrummerStyle style = t.style;
    style.endFill = !last;
    if (i < t.sectionTime.size() && t.sectionTime[i] != musicbrew::Track::kTrackTime) style.time = t.sectionTime[i];   // this section's own half or double time
    return library->perform(t.groove, feel.first, feel.second, bars, percussion, style);
}

// ---------------- the drummer's notes, changed by hand ----------------

size_t AppController::drumSectionAt(double beat) const { return (size_t) std::max(0, sectionAt(beat + session.gridOffset)); }

std::pair<double, double> AppController::drumStretch(size_t i) const
{
    const double end = songLength - session.gridOffset, from = i < session.sections.size() ? session.sections[i].startBar * 4.0 : 0.0;
    return { from, i + 1 < session.sections.size() ? session.sections[i + 1].startBar * 4.0 : std::max(from + 4.0, end) };
}

std::shared_ptr<const musicbrew::DrumPattern> AppController::drumsIn(const musicbrew::Track& t, size_t i) const
{
    if (i < t.ownHits.size() && t.ownHits[i]) return t.ownHits[i];
    if (session.sections.empty()) return library->perform(t.groove, t.loudness, t.complexity, 16, true, t.style);
    const bool last = i + 1 >= session.sections.size();
    const auto [from, to] = drumStretch(i);
    return drummerPlays(t, i, last ? 16 : (int) std::lround((to - from) / 4.0), last, true);
}

static const musicbrew::Track* drummerAt(const musicbrew::Session& s, int track)
{
    return track >= 0 && track < (int) s.tracks.size() && s.tracks[(size_t) track].groove >= 0 && s.tracks[(size_t) track].kit ? &s.tracks[(size_t) track] : nullptr;
}

QVariantList AppController::drumRows(int track, double beat) const
{
    using namespace musicbrew;
    static const std::pair<int, const char*> kRows[] = { { Kick, "Kick" }, { Snare, "Snare" }, { Sidestick, "Side stick" }, { Rimshot, "Rim shot" }, { HatClosed, "Hi-hat" }, { HatHard, "Hi-hat, hard" },
        { HatOpen, "Hi-hat, open" }, { HatPedal, "Hi-hat, foot" }, { TomHi, "High tom" }, { TomMid, "Middle tom" }, { TomLo, "Low tom" }, { Crash, "Crash" }, { Crash2, "Crash 2" }, { Ride, "Ride" }, { RideBell, "Ride bell" },
        { ShakerDown, "Shaker" }, { ShakerUp, "Shaker, back" }, { CabasaSoft, "Cabasa" }, { CabasaHard, "Cabasa, hard" }, { Tambourine, "Tambourine" } };
    QVariantList out;
    const auto* t = drummerAt(session, track);
    if (!t || !library) return out;
    const size_t i = drumSectionAt(beat);
    const uint8_t plays = i < t->sectionKit.size() ? t->sectionKit[i].plays(kitOn(*t)) : kitOn(*t);
    for (const auto& [piece, name] : kRows)
        if (!t->kit->pieces[(size_t) piece].layers.empty())
            out.append(QVariantMap { { "piece", piece }, { "name", QString::fromLatin1(name) }, { "on", ((plays >> busOf(piece)) & 1) != 0 } });
    return out;
}

QVariantList AppController::drumHits(int track, double from, double to) const
{
    QVariantList out;
    const auto* t = drummerAt(session, track);
    if (!t || !library || to <= from) return out;
    for (size_t i = drumSectionAt(from), last = drumSectionAt(to); i <= last; ++i)
    {
        const auto [a, b] = drumStretch(i);
        const double lo = std::max(a, from), hi = std::min(b, to);
        if (hi <= lo) continue;
        const auto shown = drumsIn(*t, i)->slice(lo - a, hi - lo);      // (held here while it is read)
        for (const auto& h : shown->hits) { out.append(lo + h.beat); out.append((int) h.piece); out.append((double) h.velocity); }
    }
    return out;
}

QVariantMap AppController::drumPlace(int track, double beat) const
{
    const auto* t = drummerAt(session, track);
    if (!t) return {};
    const size_t i = drumSectionAt(beat);
    const auto [a, b] = drumStretch(i);
    return { { "name", i < session.sections.size() ? QString::fromStdString(session.sections[i].name) : QStringLiteral("Whole song") }, { "start", a }, { "end", b }, { "own", i < t->ownHits.size() && t->ownHits[i] } };
}

// The strokes of one drum in a stretch of a pattern, by their number.
static constexpr double kHair = 1e-6;
static std::vector<size_t> strokesAt(const musicbrew::DrumPattern& p, int piece, double from, double to)
{
    std::vector<size_t> found;
    for (size_t k = 0; k < p.hits.size(); ++k) if (p.hits[k].piece == piece && p.hits[k].beat >= from - kHair && p.hits[k].beat < to - kHair) found.push_back(k);
    return found;
}

// The notes of a section as the person's own, as long as the section is now (a pattern that repeated is written out).
std::shared_ptr<musicbrew::DrumPattern> AppController::ownDrums(const musicbrew::Track& t, size_t i) const
{
    const auto [a, b] = drumStretch(i);
    const auto now = drumsIn(t, i);
    const bool mine = i < t.ownHits.size() && t.ownHits[i];
    return now->slice(0.0, mine ? std::max(now->lengthBeats, b - a) : b - a);
}

void AppController::drumsChanged(musicbrew::Track& t)
{
    for (auto& p : t.ownHits) if (p && !std::is_sorted(p->hits.begin(), p->hits.end(), [](const auto& x, const auto& y) { return x.beat < y.beat; }))
    {
        auto sorted = std::make_shared<musicbrew::DrumPattern>(*p);
        std::stable_sort(sorted->hits.begin(), sorted->hits.end(), [](const auto& x, const auto& y) { return x.beat < y.beat; });
        p = sorted;
    }
    perform(t);
    emit drummerChanged();
}

bool AppController::tapDrum(int track, int piece, double beat, double step)
{
    if (!drummerAt(session, track) || !library || exporting || piece < 0 || piece >= musicbrew::kPieces || step <= 0.0 || beat < 0.0 || beat >= songLength - session.gridOffset) return false;
    auto& t = session.tracks[(size_t) track];
    if (t.kit->pieces[(size_t) piece].layers.empty()) return false;
    const size_t here = drumSectionAt(beat), first = drumSectionAt(std::max(0.0, beat - step / 2.0));
    remember();
    t.ownHits.resize(std::max<size_t>(1, session.sections.size()));
    const bool firstTime = std::none_of(t.ownHits.begin(), t.ownHits.end(), [](const auto& p) { return p != nullptr; });
    bool gone = false;
    for (size_t i = first; i <= here; ++i)                // (a stroke played a little early may belong to the section before)
    {
        auto p = ownDrums(t, i);
        const double a = drumStretch(i).first;
        const auto found = strokesAt(*p, piece, beat - step / 2.0 - a, beat + step / 2.0 - a);
        if (found.empty()) continue;
        for (size_t k = found.size(); k-- > 0;) p->hits.erase(p->hits.begin() + (long) found[k]);
        t.ownHits[i] = p; gone = true;
    }
    if (!gone)
    {
        auto p = ownDrums(t, here);
        p->hits.push_back({ beat - drumStretch(here).first, (uint8_t) piece, 0.8f });
        t.ownHits[here] = p;
        // Writing for a drum that is switched off here switches it on.
        const int bus = musicbrew::busOf(piece);
        uint8_t on = kitOn(t);
        if (const uint8_t plays = here < t.sectionKit.size() ? t.sectionKit[here].plays(on) : on; !((plays >> bus) & 1))
        {
            if (session.sections.empty()) on |= (uint8_t) (1u << bus);
            else { t.sectionKit.resize(session.sections.size()); musicbrew::toggleKitPiece(on, t.sectionKit, (int) here, bus); }
            setKitOn(t, on);
            settleKits();
        }
        if (!engine.isPlaying()) hearDrum(track, piece, 0.8);
    }
    drumsChanged(t);
    if (firstTime) say(session.sections.empty() ? QStringLiteral("These drums are now yours: the drummer leaves them alone. “Back to the drummer” hands them back.")
                                                : QStringLiteral("The drums in “%1” are now yours: the drummer leaves them alone. “Back to the drummer” hands them back.").arg(QString::fromStdString(session.sections[here].name)));
    return !gone;
}

void AppController::setDrumHard(int track, int piece, double beat, double step, double velocity)
{
    if (!drummerAt(session, track) || !library || exporting || step <= 0.0) return;
    auto& t = session.tracks[(size_t) track];
    velocity = std::clamp(velocity, 0.05, 1.0);
    bool did = false;
    for (size_t i = drumSectionAt(std::max(0.0, beat - step / 2.0)); i <= drumSectionAt(beat); ++i)
    {
        auto p = ownDrums(t, i);
        const double a = drumStretch(i).first;
        const auto found = strokesAt(*p, piece, beat - step / 2.0 - a, beat + step / 2.0 - a);
        if (found.empty()) continue;
        if (!did) { remember(); t.ownHits.resize(std::max<size_t>(1, session.sections.size())); did = true; }
        for (size_t k : found) p->hits[k].velocity = (float) velocity;
        t.ownHits[i] = p;
    }
    if (!did) return;
    if (!engine.isPlaying()) hearDrum(track, piece, velocity);
    drumsChanged(t);
}

void AppController::hearDrum(int track, int piece, double velocity)
{
    if (const auto* t = drummerAt(session, track); t && t->drums && piece >= 0 && piece < musicbrew::kPieces) t->drums->tap(piece, (float) velocity);
}

void AppController::backToDrummer(int track, double beat)
{
    if (!drummerAt(session, track) || exporting) return;
    auto& t = session.tracks[(size_t) track];
    const size_t i = drumSectionAt(beat);
    if (i >= t.ownHits.size() || !t.ownHits[i]) return;
    remember();
    t.ownHits[i] = nullptr;
    if (std::none_of(t.ownHits.begin(), t.ownHits.end(), [](const auto& p) { return p != nullptr; })) t.ownHits.clear();
    drumsChanged(t);
    say(QStringLiteral("The drummer plays here again. Your notes are gone, but Ctrl+Z brings them back."));
}

// After a change to how the drummer plays: why nothing changed where the notes are the person's own.
void AppController::sayOwnStay(const musicbrew::Track& t, int section)
{
    bool any = false;
    for (size_t i = 0; i < t.ownHits.size(); ++i) any = any || (t.ownHits[i] && (section < 0 || (int) i == section));
    if (any) say(QStringLiteral("The drums you wrote yourself stay as they are. “Edit notes”, then “Back to the drummer”, hands them back."));
}

// ---------------- sections ----------------

static const char* const kSectionNames[] = { "Intro", "Verse", "Pre-chorus", "Chorus", "Bridge", "Solo", "Outro" };

// Which section a song position is in (-1: the song has none).
int AppController::sectionAt(double beat) const
{
    int at = -1;
    for (size_t i = 0; i < session.sections.size(); ++i) if (beat - session.gridOffset >= session.sections[i].startBar * 4.0 - 1e-6) at = (int) i;
    return session.sections.empty() ? -1 : std::max(0, at);
}
double AppController::editBeat() const { return returnBeat >= 0.0 && !engine.isPlaying() ? returnBeat : engine.positionBeats(); }
int AppController::sectionIndex() const { return sectionAt(editBeat()); }

QVariantList AppController::sections() const
{
    QVariantList out;
    const int songBars = (int) std::ceil((songLength - session.gridOffset) / 4.0 - 1e-6);
    for (size_t i = 0; i < session.sections.size(); ++i)
    {
        const int end = i + 1 < session.sections.size() ? session.sections[i + 1].startBar : std::max(songBars, session.sections[i].startBar + 1);
        out.append(QVariantMap { { "name", QString::fromStdString(session.sections[i].name) }, { "startBar", session.sections[i].startBar }, { "bars", end - session.sections[i].startBar } });
    }
    return out;
}

void AppController::sectionsChangedNow()
{
    settleKits();
    for (auto& t : session.tracks) if (t.groove >= 0) { t.sectionFeel.resize(session.sections.size(), { t.loudness, t.complexity }); performInto(t); }
    sessionChanged();
    emit drummerChanged();
}

// Starts a new section at the playhead's bar. The first use also names what comes before it.
void AppController::splitSection()
{
    if (taking || exporting) return;
    const int bar = std::max(0, (int) std::floor((editBeat() - session.gridOffset) / 4.0 + 1e-6));
    remember();
    if (session.sections.empty()) session.sections.push_back({ bar == 0 ? "Verse" : "Intro", 0 });
    if (bar == 0) { sectionsChangedNow(); say(QStringLiteral("The song now has sections. Click the ruler further along and press Split here to start the next one.")); return; }
    for (const auto& sec : session.sections) if (sec.startBar == bar) { say(QStringLiteral("A section already starts at this bar.")); return; }
    const int before = sectionAt(editBeat());
    const std::string was = session.sections[(size_t) before].name;
    for (auto& t : session.tracks)                                                 // notes of the person's own are cut where the section is
        if ((size_t) before < t.ownHits.size() && t.ownHits[(size_t) before])
        {
            const auto mine = ownDrums(t, (size_t) before);
            const auto [from, to] = drumStretch((size_t) before);
            const double cut = bar * 4.0 - from;
            t.ownHits.resize(session.sections.size());
            t.ownHits[(size_t) before] = mine->slice(0.0, cut);
            t.ownHits.insert(t.ownHits.begin() + before + 1, mine->slice(cut, std::max(4.0, to - bar * 4.0)));
        }
        else if (!t.ownHits.empty()) { t.ownHits.resize(session.sections.size()); t.ownHits.insert(t.ownHits.begin() + before + 1, nullptr); }
    std::string name = "Verse";                                                    // the next name along from the one it follows
    for (size_t i = 0; i + 1 < std::size(kSectionNames); ++i) if (was == kSectionNames[i]) name = kSectionNames[i + 1];
    session.sections.insert(session.sections.begin() + before + 1, { name, bar });
    for (auto& t : session.tracks)                                                 // the new section starts with the feel of the one it was cut from
        if (t.groove >= 0)
        {
            t.sectionFeel.resize(session.sections.size() - 1, { t.loudness, t.complexity }); t.sectionFeel.insert(t.sectionFeel.begin() + before + 1, t.sectionFeel[(size_t) before]);
            if (!t.sectionKit.empty()) { t.sectionKit.resize(session.sections.size() - 1); t.sectionKit.insert(t.sectionKit.begin() + before + 1, t.sectionKit[(size_t) before]); }   // and its kit pieces
            if (!t.sectionTime.empty()) { t.sectionTime.resize(session.sections.size() - 1, musicbrew::Track::kTrackTime); t.sectionTime.insert(t.sectionTime.begin() + before + 1, t.sectionTime[(size_t) before]); }   // and its time
        }
    sectionsChangedNow();
    say(QStringLiteral("New section “%1” from bar %2. The Feel pad now sets how the drummer plays in this section; the arrows rename it.").arg(QString::fromStdString(name)).arg(bar + 1));
}

void AppController::renameSection(int step)
{
    const int i = sectionIndex();
    if (i < 0) return;
    remember(QStringLiteral("section name"));
    const int n = (int) std::size(kSectionNames);
    int at = 0;
    for (int k = 0; k < n; ++k) if (session.sections[(size_t) i].name == kSectionNames[k]) at = k;
    session.sections[(size_t) i].name = kSectionNames[((at + step) % n + n) % n];
    sectionsChangedNow();
}

// Joins the section at the playhead to the one before it.
void AppController::removeSection()
{
    const int i = sectionIndex();
    if (i < 0 || taking || exporting) return;
    remember();
    if (session.sections.size() <= 1 || i == 0)
    {
        if (session.sections.size() > 1) { say(QStringLiteral("The first section has nothing before it to join. Put the playhead in a later one.")); return; }
        session.sections.clear();
        for (auto& t : session.tracks) if (t.groove >= 0)
        {
            if (!t.sectionFeel.empty()) { t.loudness = t.sectionFeel[0].first; t.complexity = t.sectionFeel[0].second; } t.sectionFeel.clear();
            if (!t.sectionKit.empty()) setKitOn(t, t.sectionKit[0].plays(kitOn(t)));     // the kit pieces of what was the first section
            t.sectionKit.clear();
            if (!t.sectionTime.empty() && t.sectionTime[0] != musicbrew::Track::kTrackTime) t.style.time = t.sectionTime[0];   // and its time
            t.sectionTime.clear();
        }
        sectionsChangedNow();
        say(QStringLiteral("The song is one piece again."));
        return;
    }
    for (auto& t : session.tracks)        // notes of the person's own on either side: what both played becomes theirs
    {
        if (t.ownHits.empty()) continue;
        t.ownHits.resize(session.sections.size());
        if (t.ownHits[(size_t) i] || t.ownHits[(size_t) i - 1])
        {
            const auto first = drumStretch((size_t) i - 1);
            auto both = drumsIn(t, (size_t) i - 1)->slice(0.0, first.second - first.first);
            const auto second = ownDrums(t, (size_t) i);
            for (const auto& h : second->hits) both->hits.push_back({ both->lengthBeats + h.beat, h.piece, h.velocity });
            both->lengthBeats += second->lengthBeats; both->once = both->once || second->once;
            t.ownHits[(size_t) i - 1] = both;
        }
        t.ownHits.erase(t.ownHits.begin() + i);
    }
    session.sections.erase(session.sections.begin() + i);
    for (auto& t : session.tracks) if (t.groove >= 0 && i < (int) t.sectionFeel.size()) t.sectionFeel.erase(t.sectionFeel.begin() + i);
    for (auto& t : session.tracks) if (t.groove >= 0 && i < (int) t.sectionKit.size()) t.sectionKit.erase(t.sectionKit.begin() + i);
    for (auto& t : session.tracks) if (t.groove >= 0 && i < (int) t.sectionTime.size()) t.sectionTime.erase(t.sectionTime.begin() + i);
    sectionsChangedNow();
    say(QStringLiteral("Joined to the section before."));
}

int AppController::drummer() const { auto* t = drummerTrack(); return t ? library->grooves[(size_t) t->groove].drummer : -1; }

static QString styleName(const std::string& s) { return s == "hiphop" ? QStringLiteral("Hip-hop") : s == "pop" ? QStringLiteral("Pop") : QStringLiteral("Rock"); }

QVariantList AppController::drummers() const
{
    QVariantList out;
    if (!library) return out;
    for (size_t i = 0; i < library->drummers.size(); ++i)
    {
        const auto& d = library->drummers[i];
        out.append(QVariantMap { { "name", QString::fromStdString(d.name) }, { "about", QString::fromStdString(d.about) } });
    }
    return out;
}

QVariantList AppController::moodList() const
{
    QVariantList out;
    if (!library) return out;
    const int d = drummer();
    auto count = [&](const std::string& m) { return d < 0 ? 0 : (int) library->groovesOf(d, m).size(); };
    out.append(QVariantMap { { "name", QString() }, { "count", count({}) } });
    for (const auto& m : library->moods) if (const int n = count(m)) out.append(QVariantMap { { "name", QString::fromStdString(m) }, { "count", n } });
    return out;
}

// The mood only counts while the selected track's drummer has it.
QString AppController::moodFilter() const
{
    const int d = drummer();
    return d >= 0 && !mood.isEmpty() && !library->groovesOf(d, mood.toStdString()).empty() ? mood : QString();
}

// Choosing a mood plays it: the first groove this drummer has in it, unless they are already on one.
void AppController::setMoodFilter(const QString& m)
{
    if (m == moodFilter()) return;
    mood = m;
    const QVariantList list = grooves();
    if (!list.isEmpty() && grooveNumber() == 0) pickGroove(list.first().toMap()["index"].toInt());
    emit drummerChanged();
}

QVariantList AppController::grooves() const
{
    QVariantList out;
    const int d = drummer();
    if (d < 0) return out;
    // Grooves are named after Adin's moods; repeats of a name are numbered.
    const QString only = moodFilter();
    std::map<std::string, int> seen, total;
    for (int g : library->groovesOf(d, {})) ++total[library->grooves[(size_t) g].mood];
    for (int g : library->groovesOf(d, {}))
    {
        const auto& gr = library->grooves[(size_t) g];
        const int n = ++seen[gr.mood];
        if (!only.isEmpty() && QString::fromStdString(gr.mood) != only) continue;
        QString title = gr.mood.empty() ? QStringLiteral("Groove") : QString::fromStdString(gr.mood);
        if (total[gr.mood] > 1) title += QStringLiteral(" %1").arg(n);
        out.append(QVariantMap { { "index", g }, { "title", title }, { "bpm", std::round(gr.bpm) }, { "name", title },
                                 { "about", QStringLiteral("%1, played at %2 BPM").arg(styleName(gr.style)).arg(std::round(gr.bpm)) } });
    }
    return out;
}


void AppController::pickDrummer(int index)
{
    remember();
    auto* t = drummerTrack();
    if (!t || index < 0 || index >= (int) library->drummers.size()) return;
    auto list = library->groovesOf(index, mood.toStdString());
    if (list.empty()) { mood.clear(); list = library->groovesOf(index, {}); }      // this drummer does not have that mood
    if (list.empty()) return;
    // Keep the same mood if this drummer has it.
    const std::string current = library->grooves[(size_t) t->groove].mood;
    int pick = list.front();
    for (int g : list) if (library->grooves[(size_t) g].mood == current) { pick = g; break; }
    t->groove = pick;
    perform(*t);
    emit drummerChanged();
    say(QStringLiteral("%1 is on drums: %2.").arg(QString::fromStdString(library->drummers[(size_t) index].name), QString::fromStdString(library->drummers[(size_t) index].about).toLower()));
    sayOwnStay(*t);
}

void AppController::pickGroove(int index)
{
    remember();
    auto* t = drummerTrack();
    if (!t || index < 0 || index >= (int) library->grooves.size() || index == t->groove) return;
    const bool intoHipHop = library->grooves[(size_t) index].style == "hiphop" && library->grooves[(size_t) t->groove].style != "hiphop";
    t->groove = index;
    perform(*t);
    emit drummerChanged();
    sayOwnStay(*t);
    if (intoHipHop && t->kitId != "808") say(QStringLiteral("A hip-hop groove. These were chosen for the 808 kit: tap the kit's name beside Kit pieces to change to it."));
}

void AppController::setDrumPad(double loudness, double complexity)
{
    remember(QStringLiteral("pad %1").arg(selected));
    auto* t = drummerTrack();
    if (!t) return;
    loudness = std::clamp(loudness, 0.0, 1.0); complexity = std::clamp(complexity, 0.0, 1.0);
    if (const int sec = sectionIndex(); sec >= 0)       // with sections, the pad belongs to the one the playhead is in
    {
        t->sectionFeel.resize(session.sections.size(), { t->loudness, t->complexity });
        if (t->sectionFeel[(size_t) sec] == std::make_pair(loudness, complexity)) return;
        t->sectionFeel[(size_t) sec] = { loudness, complexity };
    }
    else
    {
        if (loudness == t->loudness && complexity == t->complexity) return;
        t->loudness = loudness; t->complexity = complexity;
    }
    performSoon(*t);
    sayOwnStay(*t, std::max(0, sectionIndex()));
}

void AppController::setDrumPercussion(bool on)
{
    remember();
    auto* t = drummerTrack();
    if (!t) return;
    if (!t->sectionKit.empty()) { setKitPieceEverywhere(*t, musicbrew::BusPercussion, on); perform(*t); emit drummerChanged(); return; }   // with sections: every section alike
    if (t->percussion == on) return;
    t->percussion = on;
    perform(*t);
    emit drummerChanged();
}

QString AppController::percussionOf(const musicbrew::Track& t) const
{
    if (!library || t.groove < 0) return QStringLiteral("Percussion");
    if (t.kitId == "swirly") return QStringLiteral("Brush stir");
    QString p = QString::fromStdString(library->drummers[(size_t) library->grooves[(size_t) t.groove].drummer].percussion);
    return p.isEmpty() ? QStringLiteral("Percussion") : p.left(1).toUpper() + p.mid(1);
}

QString AppController::percussionName() const { auto* t = drummerTrack(); return t ? percussionOf(*t) : QString(); }

void AppController::setDrumFills(double v)
{
    remember(QStringLiteral("fills %1").arg(selected));
    auto* t = drummerTrack();
    v = std::clamp(v, 0.0, 1.0);
    if (!t || v == t->style.fills) return;
    t->style.fills = v; performSoon(*t); sayOwnStay(*t);
}

void AppController::setDrumSwing(double v)
{
    remember(QStringLiteral("swing %1").arg(selected));
    auto* t = drummerTrack();
    v = std::clamp(v, 0.0, 1.0);
    if (!t || v == t->style.swing) return;
    t->style.swing = v; performSoon(*t); sayOwnStay(*t);
}

void AppController::setDrumTime(int v)
{
    remember();
    auto* t = drummerTrack();
    v = std::clamp(v, -1, 1);
    if (!t || (v == t->style.time && t->sectionTime.empty())) return;
    t->style.time = v; t->sectionTime.clear();          // the whole track: every section alike
    perform(*t); emit drummerChanged(); sayOwnStay(*t);
}

QVariantList AppController::drumTimes() const
{
    QVariantList out;
    const auto* t = drummerTrack();
    if (!t) return out;
    for (size_t i = 0; i < session.sections.size(); ++i)
        out.append(i < t->sectionTime.size() && t->sectionTime[i] != musicbrew::Track::kTrackTime ? t->sectionTime[i] : t->style.time);
    return out;
}

void AppController::setDrumTimeIn(int v, int section)
{
    auto* t = drummerTrack();
    if (!t) return;
    if (section < 0 || section >= (int) session.sections.size()) { setDrumTime(v); return; }
    v = std::clamp(v, -1, 1);
    t->sectionTime.resize(session.sections.size(), musicbrew::Track::kTrackTime);
    if (t->sectionTime[(size_t) section] == v || (t->sectionTime[(size_t) section] == musicbrew::Track::kTrackTime && v == t->style.time)) return;
    remember();
    t->sectionTime[(size_t) section] = v;
    settleKits();
    perform(*t); emit drummerChanged(); sayOwnStay(*t, section);
}

QString AppController::grooveStyle() const
{
    const int g = groove();
    if (g < 0 || !library) return QString();
    const std::string& s = library->grooves[(size_t) g].style;
    return s == "hiphop" ? QStringLiteral("hip-hop") : QString::fromStdString(s);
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
    remember();
    const QVariantList list = grooves();
    if (list.isEmpty()) return;
    const int at = grooveNumber() - 1;
    const int next = at < 0 ? 0 : ((at + step) % (int) list.size() + (int) list.size()) % (int) list.size();
    pickGroove(list[next].toMap()["index"].toInt());
}


void AppController::setKitVolume(int track, int channel, double v)
{
    remember(QStringLiteral("kit %1 %2").arg(track).arg(channel));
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
    remember();
    if (track < 0 || track >= (int) session.tracks.size() || channel < 0 || channel >= musicbrew::kBuses || !session.tracks[(size_t) track].drums) return;
    auto& tr = session.tracks[(size_t) track];
    if (tr.groove >= 0 && !tr.sectionKit.empty() && channel < musicbrew::BusPercussion) { setKitPieceEverywhere(tr, channel, !on); perform(tr); emit drummerChanged(); return; }   // with sections: every section alike
    tr.drums->mute[channel].store(on);
    QVariantMap m = trackList[track].toMap(); QVariantList kit = m["kit"].toList();
    QVariantMap c = kit[channel].toMap(); c["mute"] = on; kit[channel] = c; m["kit"] = kit; trackList[track] = m;
    markChanged();
    emit tracksChanged();
}

void AppController::switchKitPiece(int track, int channel, int section)
{
    if (track < 0 || track >= (int) session.tracks.size() || channel < 0 || channel >= musicbrew::kBuses) return;
    auto& t = session.tracks[(size_t) track];
    if (!t.drums) return;
    const bool sections = t.groove >= 0 && !session.sections.empty();
    if (!sections || section >= (int) session.sections.size()) section = -1;
    if (!sections && channel == musicbrew::BusPercussion) { if (track == selected) setDrumPercussion(!t.percussion); return; }
    if (!sections) { setKitMute(track, channel, !t.drums->mute[channel].load()); return; }
    remember();
    if (section < 0)
    {
        // The whole track. A piece that is on in every section goes off in all of them; one that is off in some or all comes back in all.
        const uint8_t on = kitOn(t);
        bool everywhere = (on >> channel) & 1;
        for (const auto& sk : t.sectionKit) everywhere = everywhere && ((sk.plays(on) >> channel) & 1);
        setKitPieceEverywhere(t, channel, !everywhere);
    }
    else
    {
        t.sectionKit.resize(session.sections.size());
        uint8_t on = kitOn(t);
        musicbrew::toggleKitPiece(on, t.sectionKit, section, channel);
        setKitOn(t, on);
        settleKits();
    }
    perform(t);
    emit drummerChanged();
}

// One kit piece on or off in the whole of a Drummer track, whatever the sections had.
void AppController::setKitPieceEverywhere(musicbrew::Track& t, int channel, bool on)
{
    const uint8_t bit = (uint8_t) (1u << channel);
    for (auto& sk : t.sectionKit) { sk.set &= (uint8_t) ~bit; sk.on &= (uint8_t) ~bit; }
    setKitOn(t, on ? kitOn(t) | bit : kitOn(t) & ~bit);
    settleKits();
}

void AppController::loadStemsDemo()
{
    session.tracks.clear();
    const QDir dir = sharedFolder("demo", MB_DEMO_DIR);
    const char* parts[][2] = { { "drums_kick.flac", "Kick" }, { "drums_snare.flac", "Snare" }, { "drums_hihat.flac", "Hi-hat" }, { "drums_toms.flac", "Toms" } };
    int ok = 0;
    for (const auto& p : parts)
        if (addFile(dir.filePath(QLatin1String(p[0])), "drums", 0.0, 16)) { session.tracks.back().name = p[1]; ++ok; }   // 4 bars, repeated
    if (ok > 0)
    {
        session.tempo = 110.0;                      // the demo was played at 110 BPM
        engine.setMetronome(false);
        emit tempoChanged(); emit metronomeChanged();
        say(QStringLiteral("Demo loaded: four drum tracks at 110 BPM. These are imported files, so they keep their speed if the tempo changes."));
    }
    sessionChanged();
}

// ---------------- instrument tracks ----------------

// Our own sounds, from the list beside their samples (written by tools/instruments/build_sampled.py).
const std::vector<AppController::Sound>& AppController::soundList() const
{
    if (sounds.empty())
    {
        QFile list(sharedFolder("instruments", MB_INSTRUMENTS_DIR).filePath(QStringLiteral("sounds.txt")));
        if (list.open(QIODevice::ReadOnly))
            for (const QString& line : QString::fromUtf8(list.readAll()).split(QLatin1Char('\n')))
            {
                const QStringList c = line.split(QStringLiteral(" | "));
                if (!line.startsWith(QLatin1Char('#')) && c.size() >= 5) sounds.push_back({ c[0], c[1], c[2], c[3], c[4].toInt() });
            }
        if (sounds.empty()) sounds.push_back({ QStringLiteral("pad"), QStringLiteral("Pads"), QStringLiteral("Pad"), QStringLiteral("Soft synth pad"), 36 });      // it needs no files
    }
    return sounds;
}

const AppController::Sound* AppController::soundNamed(const QString& id) const
{
    for (const auto& s : soundList()) if (s.id == id) return &s;
    return nullptr;
}

QVariantList AppController::instrumentSounds() const
{
    QVariantList out;
    for (const auto& s : soundList()) out << QVariantMap { { "id", s.id }, { "group", s.group }, { "name", s.name }, { "about", s.about } };
    return out;
}

// Any thread. `id` is one of soundList().
static std::shared_ptr<const musicbrew::Instrument> loadSound(const QString& id, double rate, std::string& error)
{
    if (id == QLatin1String("pad")) return musicbrew::Instrument::makePad();
#if defined(MB_TABLET)
    QString why;
    if (!Shelf::bringSound(id, &why)) { error = why.toStdString(); return nullptr; }
#endif
    return musicbrew::Instrument::load(sharedFolder("instruments", MB_INSTRUMENTS_DIR).filePath(id).toStdString(), rate, error);
}

std::shared_ptr<const musicbrew::Instrument> AppController::readSound(const QString& id, double rate, std::string& error) { return loadSound(id, rate, error); }

std::shared_ptr<const musicbrew::Instrument> AppController::instrumentFor(const QString& id)
{
    if (auto it = instruments.find(id); it != instruments.end()) return it->second;
    std::shared_ptr<const musicbrew::Instrument> made;
    if (id == QLatin1String("pad")) made = musicbrew::Instrument::makePad();
    else if (const Sound* s = soundNamed(id))
    {
        std::string error;
        QGuiApplication::setOverrideCursor(Qt::WaitCursor);
        made = loadSound(id, engine.sampleRate(), error);
        QGuiApplication::restoreOverrideCursor();
        if (!made) say(QStringLiteral("Could not load “%1”: %2").arg(s->name, QString::fromStdString(error)));
    }
    if (made) instruments[id] = made;
    return made;
}

// The reverb and echo that belong to a sound go on the track as its SpaceBrew effect, to be seen and changed there.
// A change of sound changes them too, but only while they are still as the last sound set them.
static bool spaceIsFrom(const musicbrew::Insert* fx, const musicbrew::Instrument::Space& s)
{
    const auto* sp = dynamic_cast<const musicbrew::SpaceInsert*>(fx);
    if (s.preset < 0 || !sp) return s.preset < 0 && !sp;
    auto is = [&](int p, float v) { return std::fabs(sp->param(p) - v) < 0.01f; };
    return sp->enabled.load() && is(musicbrew::SpaceInsert::pPreset, (float) s.preset) && is(musicbrew::SpaceInsert::pMix, s.mix)
        && is(musicbrew::SpaceInsert::pEchoOn, s.echo > 0.0f ? 1.0f : 0.0f) && (s.echo <= 0.0f || (is(musicbrew::SpaceInsert::pSync, (float) s.echoSync) && is(musicbrew::SpaceInsert::pEcho, s.echo)));
}

void AppController::spaceForSound(musicbrew::Track& t, const musicbrew::Instrument* was)
{
    if (was && !spaceIsFrom(t.space.get(), was->space)) return;       // changed or taken off by hand: it stays that way
    const auto& s = t.instrument->space;
    if (s.preset < 0)
    {
        if (was && was->space.preset >= 0) t.shared->send.store(t.instrumentId == "bass" ? 0.0f : 0.3f);
        t.space.reset();
        return;
    }
    auto fx = std::make_shared<musicbrew::SpaceInsert>(engine.sampleRate());
    fx->setParam(musicbrew::SpaceInsert::pPreset, (float) s.preset);
    fx->setParam(musicbrew::SpaceInsert::pMix, s.mix);
    if (s.echo > 0.0f)
    {
        fx->setParam(musicbrew::SpaceInsert::pEchoOn, 1.0f); fx->setParam(musicbrew::SpaceInsert::pSync, (float) s.echoSync); fx->setParam(musicbrew::SpaceInsert::pEcho, s.echo);
        fx->setParam(musicbrew::SpaceInsert::pRepeats, 35.0f); fx->setParam(musicbrew::SpaceInsert::pPingPong, 1.0f);
    }
    fx->setTempo(session.tempo);
    t.space = fx;
    t.shared->send.store(0.0f);          // it has its own room
}

musicbrew::Track* AppController::instrumentTrack()
{
    if (selected < 0 || selected >= (int) session.tracks.size()) return nullptr;
    auto& t = session.tracks[(size_t) selected];
    return t.synth && t.instrument ? &t : nullptr;
}

QString AppController::instrumentSound() const
{
    const auto* t = instrumentTrack();
    return t && !t->player ? QString::fromStdString(t->instrumentId) : QString();
}

bool AppController::soundIsBass(const std::string& id) const { const Sound* s = soundNamed(QString::fromStdString(id)); return s && s->low <= 24; }

int AppController::arpPattern() const { const auto* t = instrumentTrack(); return t ? t->arp.pattern : 0; }
int AppController::arpSpeed() const { const auto* t = instrumentTrack(); return t ? t->arp.speed : 2; }
int AppController::arpOctaves() const { const auto* t = instrumentTrack(); return t ? t->arp.octaves : 1; }
void AppController::setArp(int pattern, int speed, int octaves)
{
    auto* t = instrumentTrack();
    if (!t || t->player || taking || exporting) return;
    const musicbrew::Arp to { std::clamp(pattern, 0, (int) musicbrew::Arp::kPatterns - 1), std::clamp(speed, 0, musicbrew::Arp::kSpeeds - 1), std::clamp(octaves, 1, 3) };
    if (to.pattern == t->arp.pattern && to.speed == t->arp.speed && to.octaves == t->arp.octaves) return;
    remember();
    t->arp = to;
    sessionChanged();
    emit effectChanged();
}

int AppController::instrumentLow() const
{
    const auto* t = instrumentTrack();
    const Sound* s = t ? soundNamed(QString::fromStdString(t->instrumentId)) : nullptr;
    return s ? s->low : 36;
}

void AppController::addInstrument(const QString& id)
{
    if (taking || session.tracks.size() >= 32) return;
    const Sound* what = soundNamed(id);
    if (!what) what = &soundList().front();
    auto sound = instrumentFor(what->id);
    if (!sound) return;
    remember();
    musicbrew::Track t;
    t.name = what->name.toStdString(); t.kind = "instrument";
    t.instrument = sound; t.instrumentId = what->id.toStdString(); t.synth = std::make_shared<musicbrew::InstrumentShared>();
    t.shared->send.store(t.instrumentId == "bass" ? 0.0f : 0.3f);       // a bass stays dry
    spaceForSound(t, nullptr);
    session.tracks.push_back(std::move(t));
    sessionChanged();
    setSelectedTrack((int) session.tracks.size() - 1);
    say(midi.keyboards().empty() ? QStringLiteral("%1 added. Click the keys below to play it, or its name to choose another sound. A MIDI keyboard is picked up as soon as it is plugged in. R records what you play.").arg(what->name)
                                 : QStringLiteral("%1 added. Play it from your keyboard, or click its name below to choose another sound. R records what you play.").arg(what->name));
}

// The track's name, and its clips' names, follow a change of sound, unless they were changed by hand.
void AppController::renameForSound(musicbrew::Track& t, const std::string& to)
{
    const std::string was = t.instrument ? t.instrument->name : std::string();
    auto follows = [&](const std::string& name) {
        if (!was.empty() && name == was) return true;
        for (const auto& s : soundList()) if (s.name.toStdString() == name) return true;
        return false;
    };
    if (follows(t.name)) t.name = to;
    for (auto& r : t.noteRegions) if (follows(r.name)) r.name = to;
}

// A sound read by the instrument to play, so that a track can have it at once.
void AppController::keepSound(const QString& id, std::shared_ptr<const musicbrew::Instrument> sound) { instruments.try_emplace(id, std::move(sound)); }

// One of several tried in a row on the same track: a single Undo brings back the one there was.
void AppController::trySound(const QString& id)
{
    trying = true;
    chooseSound(id);
    trying = false;
}

void AppController::chooseSound(const QString& id)
{
    auto* t = instrumentTrack();
    const Sound* what = soundNamed(id);
    if (!t || !what || taking || exporting || id == instrumentSound()) return;
    auto sound = instrumentFor(id);
    if (!sound) return;
    const QString tag = trying ? QStringLiteral("sound %1").arg(selected) : QString();
    if (!trying || lastUndoTag != tag) remember(tag);
    renameForSound(*t, what->name.toStdString());
    const auto was = t->instrument;
    t->instrument = sound; t->instrumentId = id.toStdString();
    spaceForSound(*t, was.get());
    t->keptInstrument.clear();
    t->player.reset();               // a plugin that played it is let go (Undo brings it back); its window closes by itself
    if (sheet.value("mode").toString() == QLatin1String("knobs") && sheet.value("target").toInt() == 2) sheet.clear();
    sessionChanged();
#if defined(MB_TABLET)
    std::erase_if(instruments, [&](const auto& it) { return it.second.use_count() == 1 && it.first != id; });      // there is less memory here
#endif
}

QString AppController::instrumentPlugin() const
{
    const auto* t = instrumentTrack();
    return t && t->player && t->instrument ? QString::fromStdString(t->instrument->name) : QString();
}

// The selected instrument track is played by a plugin from now on: its notes stay, and what it sounds like is the plugin's.
void AppController::setInstrumentPlugin(const QString& uri)
{
    auto* t = instrumentTrack();
    if (!t || taking || exporting) return;
    std::string error;
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    auto p = musicbrew::Lv2Insert::create(uri.toStdString(), engine.sampleRate(), error, true);
    QGuiApplication::restoreOverrideCursor();
    if (!p) { say(QString::fromStdString(error)); return; }
    const std::string name = p->info().name;
    remember();
    renameForSound(*t, name);
    t->instrument = musicbrew::Instrument::makeExternal(name);
    t->instrumentId = "plugin"; t->keptInstrument.clear();
    t->player = p;
    t->shared->send.store(0.0f);     // a plugin brings its own sound, reverb often included
    sheet.clear();
    sessionChanged();
    say(QStringLiteral("%1 now plays “%2”. Play it from the keys below or your MIDI keyboard; Sounds switches back to one of our own.").arg(QString::fromStdString(name), QString::fromStdString(t->name)));
    showPlugin(2, 0);
}

QString AppController::midiStatus() const
{
    if (tablet() && midi.keyboards().empty()) return QStringLiteral("Tap the keys, or plug in a MIDI keyboard");
    if (!tablet() && !midi.running()) return QStringLiteral("MIDI is not available on this computer. Click the keys to play.");
    const auto names = midi.keyboards();
    if (names.empty()) return QStringLiteral("No MIDI keyboard found. Plug one in, or click the keys.");
    QStringList list;
    for (const auto& n : names) list << QString::fromStdString(n);
    return QStringLiteral("Playing from ") + list.join(QStringLiteral(", "));
}

// The keyboard plays the selected track. Keys still held when the selection moves are let go on the track they were played on.
void AppController::updateLive()
{
    auto* t = instrumentTrack();
    std::shared_ptr<musicbrew::InstrumentShared> now = t ? t->synth : nullptr;
    std::lock_guard<std::mutex> hold(liveLock);
    if (now == liveSynth) return;
    if (liveSynth)
    {
        for (int n = 0; n < 128; ++n) if (heldNow[n]) liveSynth->push((uint8_t) n, 0);
        liveSynth->push(255, 0);
    }
    for (bool& h : heldNow) h = false;
    heldChanged = true;
    liveSynth = std::move(now);
}

// A key pressed or let go, on a MIDI keyboard (its own thread) or on the screen.
void AppController::midiIn(int note, int velocity)
{
    lastMidi = std::chrono::steady_clock::now().time_since_epoch().count();
    if (keysElsewhere.load()) emit midiPlayed(note, velocity); else noteIn(note, velocity);
}
bool AppController::keyboardPlaying() const
{
    const auto ago = std::chrono::steady_clock::now().time_since_epoch() - std::chrono::steady_clock::duration(lastMidi.load());
    return lastMidi.load() != 0 && ago < std::chrono::seconds(20) && instrumentTrack() != nullptr;
}
void AppController::setKeysElsewhere(bool on)
{
    if (on == keysElsewhere.exchange(on)) return;
    for (int n = 0; n < 128; ++n) noteIn(n, 0);       // what is held stays behind
    noteIn(255, 0);
}
void AppController::noteIn(int note, int velocity)
{
    std::lock_guard<std::mutex> hold(liveLock);
    if (!liveSynth || (note < 128 && velocity == 0 && !heldNow[note])) return;      // (some keyboards let go of every key there is)
    liveSynth->push((uint8_t) note, (uint8_t) velocity);
    if (note < 128) { heldNow[note] = velocity > 0; heldChanged = true; }
    if (noteTaking) played.push_back({ engine.positionBeats(), note, velocity, engine.isCountingIn(), std::chrono::steady_clock::now() });
}

void AppController::playNote(int pitch, double velocity)
{
    if (pitch < 0 || pitch > 127) return;
    noteIn(pitch, velocity <= 0.0 ? 0 : std::clamp((int) std::lround(velocity * 127.0), 1, 127));
}

// Turns what was played during the take into a clip of notes.
void AppController::finishNotes()
{
    std::vector<Played> events;
    { std::lock_guard<std::mutex> hold(liveLock); noteTaking = false; events.swap(played); }
    const int64_t start = engine.recordStart();
    if (start < 0 || takeTrack < 0 || takeTrack >= (int) session.tracks.size() || !session.tracks[(size_t) takeTrack].synth) { say(QStringLiteral("Nothing was recorded.")); return; }
    const double startBeat = (double) start / engine.samplesPerBeat();
    // A key is pressed to what is heard, and that left the engine a moment earlier.
    const double late = output.outputLatency() * session.tempo / 60.0;
    const double endBeat = std::max(startBeat + 0.25, takeEndBeat - late);
    musicbrew::NoteRegion clip;
    clip.name = session.tracks[(size_t) takeTrack].name;
    clip.startBeat = startBeat;
    std::vector<musicbrew::PlayedKey> keys;
    for (const auto& e : events)
    {
        if (e.countingIn)       // played during the count-in: a first note that came a touch early still counts, the rest was warming up
        {
            if (e.velocity > 0 && e.note < 128 && std::chrono::duration<double>(countInEnded - e.at).count() > 0.2) continue;
            keys.push_back({ 0.0, e.note, e.velocity });
        }
        else keys.push_back({ e.beat - late - startBeat, e.note, e.velocity });
    }
    clip.notes = musicbrew::notesFromKeys(keys, endBeat - startBeat);
    if (clip.notes.empty()) { say(QStringLiteral("Nothing was played.")); return; }
    clip.lengthBeats = std::max(1.0, std::ceil(endBeat - startBeat - 1e-6));
    remember();
    session.tracks[(size_t) takeTrack].noteRegions.push_back(clip);
    const int count = (int) session.tracks[(size_t) takeTrack].noteRegions.back().notes.size();
    sessionChanged();
    say(QStringLiteral("Recorded %1 %2 onto “%3”. Ctrl+Z undoes it.").arg(count).arg(count == 1 ? QStringLiteral("note") : QStringLiteral("notes"), QString::fromStdString(clip.name)));
}

// ---------------- the piano roll ----------------

musicbrew::NoteRegion* AppController::noteClip(int track, int clip)
{
    if (taking || exporting || track < 0 || track >= (int) session.tracks.size() || !session.tracks[(size_t) track].synth) return nullptr;
    auto& list = session.tracks[(size_t) track].noteRegions;
    return clip >= 0 && clip < (int) list.size() ? &list[(size_t) clip] : nullptr;
}

int AppController::addNoteClip(int track, double beat)
{
    if (taking || exporting || track < 0 || track >= (int) session.tracks.size() || !session.tracks[(size_t) track].synth) return -1;
    remember();
    auto& t = session.tracks[(size_t) track];
    musicbrew::NoteRegion r;
    r.name = t.name;
    r.startBeat = std::max(0.0, std::floor((beat - session.gridOffset) / 4.0 + 1e-6) * 4.0 + session.gridOffset);      // the bar the playhead is in
    r.lengthBeats = 16.0;
    for (const auto& other : t.noteRegions)      // it stops where the next clip starts
        if (other.startBeat > r.startBeat + 0.01) r.lengthBeats = std::min(r.lengthBeats, std::max(1.0, other.startBeat - r.startBeat));
    t.noteRegions.push_back(r);
    sessionChanged();
    return (int) t.noteRegions.size() - 1;
}

int AppController::addNote(int track, int clip, double beat, double length, int pitch, double velocity)
{
    auto* r = noteClip(track, clip);
    if (!r || beat < 0.0 || beat >= r->lengthBeats) return -1;
    remember();
    r->notes.push_back({ beat, std::clamp(length, 0.05, r->lengthBeats - beat), std::clamp(pitch, 0, 127), (float) std::clamp(velocity, 0.05, 1.0) });
    sessionChanged();
    return (int) r->notes.size() - 1;
}

void AppController::setNote(int track, int clip, int note, double beat, double length, int pitch)
{
    auto* r = noteClip(track, clip);
    if (!r || note < 0 || note >= (int) r->notes.size()) return;
    remember(QStringLiteral("note %1 %2 %3").arg(track).arg(clip).arg(note));
    auto& n = r->notes[(size_t) note];
    n.beat = std::clamp(beat, 0.0, std::max(0.0, r->lengthBeats - 0.05));
    n.length = std::clamp(length, 0.05, r->lengthBeats - n.beat);
    n.pitch = std::clamp(pitch, 0, 127);
    sessionChanged();
}

void AppController::setNoteVelocity(int track, int clip, int note, double velocity)
{
    auto* r = noteClip(track, clip);
    if (!r || note < 0 || note >= (int) r->notes.size()) return;
    remember(QStringLiteral("velocity %1 %2 %3").arg(track).arg(clip).arg(note));
    r->notes[(size_t) note].velocity = (float) std::clamp(velocity, 0.05, 1.0);
    sessionChanged();
}

void AppController::removeNote(int track, int clip, int note)
{
    auto* r = noteClip(track, clip);
    if (!r || note < 0 || note >= (int) r->notes.size()) return;
    remember();
    r->notes.erase(r->notes.begin() + note);
    sessionChanged();
}

void AppController::fixTiming(int track, int clip, double grid)
{
    auto* r = noteClip(track, clip);
    if (!r || grid <= 0.0) return;
    remember();
    int moved = 0;
    const double origin = r->startBeat - session.gridOffset;      // grid lines are counted from the song's first bar line, not the clip's edge
    for (auto& n : r->notes)
    {
        const double to = std::clamp(std::round((origin + n.beat) / grid) * grid - origin, 0.0, std::max(0.0, r->lengthBeats - 0.05));
        if (std::abs(to - n.beat) > 1e-6) ++moved;
        n.beat = to;
    }
    sessionChanged();
    say(moved == 0 ? QStringLiteral("Every note is already on the grid.") : QStringLiteral("Moved %1 %2 onto the grid. Ctrl+Z puts them back.").arg(moved).arg(moved == 1 ? QStringLiteral("note") : QStringLiteral("notes")));
}

// A short song for trying the instruments: four bars of piano chords over a bass line and a pad.
void AppController::loadKeysDemo()
{
    session.tracks.clear();
    const int chords[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 48, 52, 55 }, { 55, 59, 62 } };      // A minor, F, C, G
    const int roots[4] = { 33, 29, 36, 31 };
    const char* const ids[3] = { "piano", "bass", "pad" };
    const char* const names[3] = { "Piano", "Bass", "Pad" };
    for (int which = 0; which < 3; ++which)
    {
        auto sound = instrumentFor(QLatin1String(ids[which]));
        if (!sound) continue;
        musicbrew::Track t;
        t.name = names[which]; t.kind = "instrument";
        t.instrument = sound; t.instrumentId = ids[which]; t.synth = std::make_shared<musicbrew::InstrumentShared>();
        t.shared->send.store(which == 1 ? 0.0f : 0.3f);
        musicbrew::NoteRegion r;
        r.name = t.name; r.startBeat = 0.0; r.lengthBeats = 16.0;
        for (int bar = 0; bar < 4; ++bar)
        {
            if (which == 0) for (int beat = 0; beat < 4; ++beat) for (int k = 0; k < 3; ++k) r.notes.push_back({ bar * 4.0 + beat, 0.9, chords[bar][k], beat == 0 ? 0.8f : 0.55f });
            if (which == 1) for (int half = 0; half < 8; ++half) r.notes.push_back({ bar * 4.0 + half * 0.5, 0.45, roots[bar] + (half == 7 ? 7 : 0), half % 2 == 0 ? 0.8f : 0.6f });
            if (which == 2) for (int k = 0; k < 3; ++k) r.notes.push_back({ bar * 4.0, 4.0, chords[bar][k] + 12, 0.6f });
        }
        t.noteRegions.push_back(std::move(r));
        session.tracks.push_back(std::move(t));
    }
    session.tempo = 96.0;
    engine.setMetronome(false);
    emit tempoChanged(); emit metronomeChanged();
    sessionChanged();
    setSelectedTrack(0);
}

void AppController::removeTrack(int index)
{
    remember();
    if (taking || index < 0 || index >= (int) session.tracks.size()) return;
    session.tracks.erase(session.tracks.begin() + index);
    updateInput();
    trackLevel.erase(trackLevel.begin() + index);
    sessionChanged();
    emit drummerChanged();
}


void AppController::setTrackVolume(int index, double v)
{
    if (index < 0 || index >= (int) session.tracks.size() || automated(session.tracks[(size_t) index], QStringLiteral("volume"))) return;
    remember(QStringLiteral("volume %1").arg(index));
    session.tracks[(size_t) index].shared->gain.store((float) std::clamp(v, 0.0, 1.0));
    QVariantMap m = trackList[index].toMap(); m["volume"] = std::clamp(v, 0.0, 1.0); trackList[index] = m;
    markChanged();
    emit tracksChanged();
}

void AppController::setTrackName(int index, const QString& name)
{
    const QString clean = name.simplified().left(40);
    if (index < 0 || index >= (int) session.tracks.size() || clean.isEmpty() || clean.toStdString() == session.tracks[(size_t) index].name) return;
    remember();
    session.tracks[(size_t) index].name = clean.toStdString();
    sessionChanged();       // doubles show their lead's name too
}

void AppController::setTrackMute(int index, bool on)
{
    remember();
    if (index < 0 || index >= (int) session.tracks.size()) return;
    session.tracks[(size_t) index].shared->mute.store(on);
    QVariantMap m = trackList[index].toMap(); m["mute"] = on; trackList[index] = m;
    markChanged();
    emit tracksChanged();
}

void AppController::setTrackSolo(int index, bool on)
{
    remember();
    if (index < 0 || index >= (int) session.tracks.size()) return;
    session.tracks[(size_t) index].shared->solo.store(on);
    QVariantMap m = trackList[index].toMap(); m["solo"] = on; trackList[index] = m;
    markChanged();
    emit tracksChanged();
}

void AppController::setVolume(double v)
{
    remember(QStringLiteral("master volume"));
    v = std::clamp(v, 0.0, 1.0);
    if (v == engine.getVolume()) return;
    engine.setVolume((float) v);
    markChanged();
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
    const double b = engine.positionBeats() - session.gridOffset + 4.0;     // what comes before the first bar line is bar 0
    const int bar = (int) (b / 4.0) - 1, beat = (int) std::fmod(b, 4.0), tick = (int) (std::fmod(b, 1.0) * 4.0);
    return QStringLiteral("%1.%2.%3").arg(bar + 1, 3, 10, QLatin1Char('0')).arg(beat + 1).arg(tick + 1);
}

// The audio buffer: how much sound is handed over at a time. Small is quick to answer (hearing yourself, playing
// keys); a larger one gives a slower computer room and cures crackles. Changing it restarts the audio.
void AppController::setBuffer(int frames)
{
    frames = frames <= 256 ? 256 : frames <= 512 ? 512 : frames <= 1024 ? 1024 : 2048;
    if (frames == bufferFrames || taking || exporting) return;
    bufferFrames = frames;
    QSettings().setValue("audio/buffer", frames);
    if (output.running()) { setPlaying(false); output.stop(); output.start(48000, bufferFrames); updateInput(); }
    emit bufferChanged();
}

QString AppController::audioStatus() const
{
    if (!output.running())
        return output.error().empty() ? QStringLiteral("Audio off") : QString::fromStdString(output.error());
    if (tablet()) return output.state() == "playing" ? QStringLiteral("Sound delay %1 ms · dropouts %2").arg((int) std::lround(output.outputLatency() * 1000.0)).arg(output.dropouts()) : QStringLiteral("No sound");
    QString s = QStringLiteral("PipeWire · %1 · %2 kHz").arg(QString::fromStdString(output.state())).arg(output.sampleRate() / 1000.0, 0, 'g', 3);
    if (output.bufferFrames() > 0)
        s += QStringLiteral(" · %1 frames (%2 ms)").arg(output.bufferFrames()).arg(1000.0 * output.bufferFrames() / output.sampleRate(), 0, 'f', 1);
    s += QStringLiteral(" · dropouts %1").arg(output.dropouts());
    return s;
}
