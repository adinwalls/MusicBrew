// Songs on the tablet, without a screen or a speaker: the same AppController as the app, with Android's own parts under it.
#include "../src/app/AppController.hpp"
#include "../vendor/miniz/miniz.h"
#include "Shelf.hpp"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>

static int failed = 0;
static void check(bool ok, const QString& what) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", qPrintable(what)); std::fflush(stdout); failed += !ok; }
static QJsonObject read(const QString& f) { QFile in(f); return in.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.readAll()).object() : QJsonObject(); }
static void write(const QString& f, const QByteArray& b) { QDir().mkpath(QFileInfo(f).path()); QFile out(f); if (out.open(QIODevice::WriteOnly)) out.write(b); }
static QByteArray tone(double seconds, int rate)      // 16-bit mono WAV
{
    const int n = (int) (seconds * rate); QByteArray b; auto put = [&](quint32 v, int k) { for (int i = 0; i < k; ++i) b.append((char) (v >> (8 * i))); };
    b += "RIFF"; put(36 + 2 * n, 4); b += "WAVEfmt "; put(16, 4); put(1, 2); put(1, 2); put(rate, 4); put(rate * 2, 4); put(2, 2); put(16, 2); b += "data"; put(2 * n, 4);
    for (int i = 0; i < n; ++i) put((quint32) (int) (8000 * std::sin(i * 2 * M_PI * 440 / rate)), 2);
    return b;
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName("MusicBrewTest"); QCoreApplication::setApplicationName("SongTest");
    QTemporaryDir place, unpacked;
    Shelf::setUp(QStringLiteral(MB_LIBRARY), unpacked.path());
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).removeRecursively();      // the test's own, from last time
    AppController a(false);
    const QString songs = a.songsFolder();
    auto wait = [&] { do { a.finishLoading(); for (int i = 0; i < 5; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10); } while (a.busy()); };
    auto project = [&](const QString& name) { return songs + "/" + name + ".musicbrew/project.json"; };

    a.tryDemo(); wait();
    check(a.tracks().size() == 4, QStringLiteral("the demo has piano, bass, pad and drums (%1 tracks)").arg(a.tracks().size()));
    check(a.saveSong("Demo"), "it saves");
    const QJsonObject first = read(project("Demo"));
    a.newSong(); a.openSong(songs + "/Demo.musicbrew"); wait();
    check(a.tracks().size() == 4 && a.songName() == "Demo" && !a.modified(), "it opens again: " + a.message());
    a.saveSong();
    check(read(project("Demo")).value("tracks") == first.value("tracks"), "saving it again changes nothing in it");
    {   // The Feel pad: it moves at once, the drums follow, and only their part of the timeline is drawn again.
        int drums = 0; while (drums < 4 && !a.tracks()[drums].toMap().value("drummer").toBool()) ++drums;
        a.setSelectedTrack(drums);
        const QVariantList before = a.laneStamps(); const QVariant lane = a.lane(drums); const double was = a.drumLoudness();
        QElapsedTimer t; t.start();
        for (int i = 0; i < 100; ++i) a.setDrumPad(0.95 - 0.001 * i, 0.9);
        const double each = t.nsecsElapsed() / 1e8;
        check(std::fabs(a.drumLoudness() - 0.851) < 1e-9 && each < 1.0, QStringLiteral("the Feel pad moves at once (%1 ms a step)").arg(each, 0, 'f', 3));
        t.start(); while (t.elapsed() < 600) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        int moved = 0; for (int i = 0; i < 4; ++i) moved += a.laneStamps()[i] != before[i];
        check(moved == 1 && a.laneStamps()[drums] != before[drums] && a.lane(drums) != lane, "the drummer plays it, and the other tracks are left alone");
        a.undoTake();
        check(std::fabs(a.drumLoudness() - was) < 1e-9 && a.lane(drums) == lane, "undo brings the old playing back");
        // The drummer first, then only the moods they have, then only what that leaves.
        bool fits = true;
        for (int d = 0; d < a.drummers().size(); ++d)
        {
            a.pickDrummer(d);
            for (const QVariant& m : a.moodList()) { a.setMoodFilter(m.toMap()["name"].toString()); fits = fits && a.moodFilter() == m.toMap()["name"].toString() && a.grooves().size() == m.toMap()["count"].toInt() && a.grooves().size() > 0 && a.grooveNumber() > 0; }
        }
        check(fits && a.kitList().size() == a.kitNames().size(), "every mood offered has grooves, and one of them plays");
        a.saveSong();
        a.setDrumPad(0.7, 0.7); a.setTempo(a.tempo() + 1); a.saveSong();
        t.start(); while (t.elapsed() < 500) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        check(!a.modified(), "a song saved straight after a change stays saved");
    }
    const QString mix = place.filePath("mix.wav");
    check(a.exportNow(mix) && QFileInfo(mix).size() > 3000000, "it exports: " + a.message());
    { const QString again = place.filePath("again.wav"); a.setPlaying(true); const bool ok = a.exportNow(again); const double off = (double) (QFileInfo(again).size() - QFileInfo(mix).size()) / 6.0 / 48000.0;
      check(ok && std::fabs(off) < 0.05, QStringLiteral("exporting while it plays gives the whole song (%1 ms longer: the tape is never twice at the same point)").arg(off * 1000.0)); }
    a.exportStemsNow(place.filePath("tracks"));
    check(QDir(place.filePath("tracks")).entryList({ "*.wav" }).size() == 4, "every track exports, instruments too: " + a.message());

    {   // Importing: audio files, an M4A, a MIDI file, and what cannot be read, all chosen together.
        a.newSong();
        const QString in = place.filePath("chosen");
        write(in + "/vocal.wav", tone(2.0, 44100));
        QFile::copy(QStringLiteral(MB_LIBRARY "/check/tone.m4a"), in + "/voice memo.m4a");
        const QByteArray midi = QByteArray::fromHex("4d546864000000060000000101e0" "4d54726b0000001400903c64" "8360803c00" "00904064" "8360804000" "00ff2f00");
        write(in + "/tune.mid", midi); write(in + "/no ending", midi);
        write(in + "/notes.txt", "shopping"); write(in + "/song.zip", "PK");
        QList<QUrl> urls;
        for (const char* f : { "vocal.wav", "voice memo.m4a", "tune.mid", "no ending", "notes.txt", "song.zip" }) urls << QUrl::fromLocalFile(in + "/" + f);
        a.addAudioFiles(urls);
        check(a.busy(), "importing does not hold the screen up");
        wait();
        QStringList kinds; for (const QVariant& v : a.tracks()) kinds << v.toMap()["name"].toString();
        check(a.tracks().size() == 4, "two audio and two MIDI files give four tracks: " + kinds.join(", ") + " | " + a.message());
        check(a.message().contains("notes.txt") && a.message().contains("song.zip") && !a.message().contains("Ctrl"), "and the other two are named");
        QDir(in).removeRecursively();
        check(a.saveSong("Imported"), "it saves after the originals are gone: " + a.message());
        const QStringList kept = QDir(songs + "/Imported.musicbrew/Audio").entryList(QDir::Files);
        check(kept == QStringList({ "vocal.wav", "voice memo.wav" }), "the song holds its own copies, the M4A as a WAV: " + kept.join(", "));
        // The same name and size, but another recording: it must not be taken for the one the song already has.
        QByteArray other = tone(2.0, 44100); for (int i = 44; i < other.size(); ++i) other[i] = 0;
        write(in + "/vocal.wav", other);
        a.addAudioFiles({ QUrl::fromLocalFile(in + "/vocal.wav") }); wait(); a.saveSong();
        QFile second(songs + "/Imported.musicbrew/Audio/vocal 2.wav");
        check(second.open(QIODevice::ReadOnly) && second.readAll() == other, "a newer file of the same name and size is kept beside the old one");
        a.saveSong();
        check(QDir(songs + "/Imported.musicbrew/Audio").entryList(QDir::Files).size() == 3, "and saving again copies nothing more");
        a.newSong(); a.openSong(songs + "/Imported.musicbrew"); wait();
        check(a.tracks().size() == 5 && a.message().startsWith("Opened") && !a.message().contains("could not"), "it opens again: " + a.message());
        for (const char* f : { "Drums", "Bass", "Vocals" }) write(in + "/" + QString::number(f[0] % 7) + " " + f + ".wav", tone(1.0, 44100));
        a.newSong(); urls.clear();
        for (const QFileInfo& f : QDir(in).entryInfoList({ "? *.wav" }, QDir::Files)) urls << QUrl::fromLocalFile(f.filePath());
        a.addAudioFiles(urls); wait();
        check(a.tracks().size() == 3, "stems from Suno go in as one song: " + a.message());
        a.newSong();
    }

    // A song from the desktop with things the tablet cannot load.
    const QJsonObject plug { { "uri", "urn:example:verb" }, { "name", "Verb" }, { "enabled", true }, { "state", "abc" } };
    const QJsonObject synth { { "uri", "urn:example:synth" }, { "name", "Big Synth" }, { "state", "xyz" } };
    const QJsonObject lost { { "file", "strange.m4a" }, { "startBeat", 8 } };
    QJsonObject root { { "format", "MusicBrew song" }, { "version", 1 }, { "tempo", 100 }, { "masterPlugins", QJsonArray { plug } },
        { "tracks", QJsonArray {
            QJsonObject { { "name", "Guitar" }, { "kind", "audio" }, { "plugins", QJsonArray { plug } }, { "regions", QJsonArray { QJsonObject { { "file", "tone.wav" }, { "startBeat", 0 }, { "followsTempo", true }, { "tempo", 90 }, { "rate", 1.1 } }, lost } } },
            QJsonObject { { "name", "Lead" }, { "kind", "instrument" }, { "instrument", QJsonObject { { "sound", "plugin" }, { "plugin", synth }, { "clips", QJsonArray { QJsonObject { { "name", "a" }, { "startBeat", 0 }, { "lengthBeats", 4 }, { "notes", QJsonArray { QJsonArray { 0, 1, 60, 0.8 } } } } } } } } } } } };
    const QString made = place.filePath("From desktop.musicbrew");
    write(made + "/project.json", QJsonDocument(root).toJson());
    write(made + "/Audio/tone.wav", tone(3.0, 44100));
    write(made + "/Audio/strange.m4a", "not really audio");
    a.bringSong(QUrl::fromLocalFile(place.path())); wait();
    check(a.songName() == "From desktop" && a.tracks().size() == 2, "a folder with a song in it comes in and opens: " + a.message());
    check(a.saveSong(), "and saves");
    QJsonObject back = read(project("From desktop"));
    const QJsonArray t = back.value("tracks").toArray();
    check(back.value("masterPlugins").toArray() == QJsonArray { plug } && t.at(0)["plugins"].toArray() == QJsonArray { plug }, "its plugins are still in it");
    check(t.at(1)["instrument"]["sound"] == "plugin" && t.at(1)["instrument"]["plugin"].toObject() == synth, "its instrument plugin is still in it");
    check(t.at(0)["regions"].toArray().size() == 2 && t.at(0)["regions"][1].toObject() == lost && QFile::exists(songs + "/From desktop.musicbrew/Audio/strange.m4a"), "the audio that could not be read is still in it");
    check(std::fabs(t.at(0)["regions"][0]["rate"].toDouble() - 1.1) < 1e-9, "a take that follows the tempo keeps its place");
    check(t.at(0)["regions"][0]["tempo"].toDouble() == 90.0, "and the tempo it was recorded at");
    a.setSelectedTrack(1); a.chooseSound("felt"); a.saveSong();
    check(read(project("From desktop"))["tracks"][1]["instrument"]["sound"] == "felt", "choosing another sound replaces the instrument plugin");
    a.saveSong("Copy");
    check(read(project("Copy"))["tracks"][0]["regions"].toArray().size() == 2, "saved under another name it is still whole");

    // The same as a .zip, with entries in it that must not be let out of the song's folder.
    const QString zip = place.filePath("From desktop.zip"), other = place.filePath("nothing.zip");
    {
        mz_zip_archive z {}; mz_zip_writer_init_file(&z, qPrintable(zip), 0);
        auto add = [&](const char* as, const QByteArray& b) { mz_zip_writer_add_mem(&z, as, b.constData(), (size_t) b.size(), 6); };
        add("Songs/From desktop.musicbrew/project.json", QJsonDocument(root).toJson()); add("Songs/From desktop.musicbrew/Audio/tone.wav", tone(3.0, 48000));
        add("Songs/From desktop.musicbrew/../../../escaped.txt", "x"); add("Songs/From desktop.musicbrew/Audio/..", "x"); add("Songs/From desktop.musicbrew/Audio/../project.json", "x"); add("/escaped.txt", "x"); add("Songs/From desktop.musicbrew/run.sh", "x");
        mz_zip_writer_finalize_archive(&z); mz_zip_writer_end(&z);
        mz_zip_archive y {}; mz_zip_writer_init_file(&y, qPrintable(other), 0); mz_zip_writer_add_mem(&y, "a.txt", "x", 1, 6); mz_zip_writer_finalize_archive(&y); mz_zip_writer_end(&y);
    }
    a.bringSong(QUrl::fromLocalFile(zip)); wait();
    check(a.songName() == "From desktop 2" && a.tracks().size() == 2, "a .zip comes in beside the song of the same name: " + a.message());
    QStringList inside; { QDir d(songs + "/From desktop 2.musicbrew"); inside = d.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDir::Name); }
    check(inside == QStringList { "Audio", "project.json" } && !QFile::exists(QFileInfo(songs).path() + "/escaped.txt"), "and only what belongs to a song is taken from it (" + inside.join(", ") + ")");
    a.bringSong(QUrl::fromLocalFile(other)); wait(); check(a.message().contains("no MusicBrew song"), "a .zip without a song says so: " + a.message());
    write(place.filePath("bad.zip"), "hello"); a.bringSong(QUrl::fromLocalFile(place.filePath("bad.zip"))); wait(); check(a.message().contains(".zip"), "a file that is not a .zip says so: " + a.message());
    check(QDir(songs).entryList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot).filter(".arriving").isEmpty(), "nothing half copied is left behind");

    {   // The chord row.
        AppController c(false);
        auto line = [&] { QStringList l; for (const auto& v : c.chords()) { const auto m = v.toMap(); l << QStringLiteral("%1@%2+%3").arg(m["name"].toString()).arg(m["beat"].toDouble()).arg(m["length"].toDouble()); } return l.join(' '); };
        auto is = [&](const QString& want, const QString& what) { check(line() == want, what + ": " + line()); };
        check(!c.chordsShown() && c.chords().isEmpty(), "a new song has no chord row");
        c.setChordsShown(true);
        QStringList fits; for (const auto& v : c.fittingChords()) fits << v.toMap()["name"].toString();
        check(fits.join(' ') == "C Dm Em F G Am G7", "seven chords that go together: " + fits.join(' '));
        c.setChord(0, 4, 0, 0); c.setChord(4, 4, 9, 1); c.setChord(8, 4, 5, 0); c.setChord(12, 4, 0, 0);
        is("C@0+4 Am@4+4 F@8+4 C@12+4", "chords go in one by one");
        c.setChord(12, 4, 7, 2); is("C@0+4 Am@4+4 F@8+4 G7@12+4", "changing one C leaves the other alone");
        c.setChordLength(4, 8); is("C@0+4 Am@4+8 G7@12+4", "a longer chord covers the next, and the rest stays where it was");
        c.undoTake(); is("C@0+4 Am@4+4 F@8+4 G7@12+4", "undo");
        c.redo(); c.undoTake();
        c.setChordLength(4, 6); is("C@0+4 Am@4+6 F@10+2 G7@12+4", "or covers half of it");
        c.setChordLength(4, 2); is("C@0+4 Am@4+2 F@10+2 G7@12+4", "a shorter one leaves a gap");
        c.removeChords(0, 4); is("Am@4+2 F@10+2 G7@12+4", "one is removed");
        c.copyChords(4, 12); check(c.copiedChordBeats() == 8, "a stretch is copied: " + c.message());
        c.pasteChords(16); is("Am@4+2 F@10+2 G7@12+4 Am@16+2 F@22+2", "and pasted, gaps and all");
        c.setChord(16, 4, 2, 1); is("Am@4+2 F@10+2 G7@12+4 Dm@16+2 F@22+2", "the copy is changed on its own");
        const QString kept = line();
        c.openReadyMade(-1); bool ok = c.readyMade().size() == 99 && c.readyMadeTitle().contains("bar 1"); const QVariantList ready = c.readyMade();
        c.openReadyMade(64); c.pickReadyMade(3); const QString one = line(); c.pickReadyMade(5);
        check(ok && one.startsWith(kept) && one != line() && line().startsWith(kept), QStringLiteral("ready-made ones are tried one after another, each in place of the last: ") + ready[3].toMap()["name"].toString() + " (" + ready[3].toMap()["about"].toString() + ")");
        c.undoTake(); is(kept, "one undo takes them away again");
        {
            AppController k(false); auto fit = [&] { QStringList l; for (const auto& v : k.fittingChords()) l << v.toMap()["name"].toString(); return l.join(' '); };
            k.setChord(0, 4, 11, 0); k.setChord(4, 4, 6, 0); k.setChord(8, 4, 11, 0); const QString b = fit(); k.newSong();
            k.setChord(0, 4, 3, 0); k.setChord(4, 4, 10, 0); k.setChord(8, 4, 3, 0);
            check(b == "B C♯m D♯m E F♯ G♯m F♯7" && fit() == "E♭ Fm Gm A♭ B♭ Cm B♭7", "chords are spelt as their key is written: " + b + ", " + fit());
        }
        c.setTempo(90); c.saveSong("Chords only"); const bool saved = !c.modified();
        c.newSong(); check(saved && !c.chordsShown() && c.chords().isEmpty(), "a new song starts without them");
        c.openSong(songs + "/Chords only.musicbrew"); c.finishLoading();
        check(c.chordsShown() && !c.modified(), "a saved song brings its row back: " + c.message()); is(kept, "with the same chords");
        c.setChord(400, 4, 0, 0); check(c.songBeats() >= 404, QStringLiteral("the song grows to hold its chords (%1 beats)").arg(c.songBeats())); c.undoTake();
        c.addInstrument("felt"); c.hearChord(0, 0);
        QElapsedTimer t; t.start(); while (t.elapsed() < 1500) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        c.hearChord(7, 2); const bool wrote = c.exportNow(place.filePath("silent.wav"));
        check(!wrote && c.message().contains("silent"), "a chord being heard is not in an export: " + c.message());
        {   // The row as notes on a track.
            auto clips = [&](int track) { QStringList l; for (const auto& v : c.lane(track).toList()) { const auto m = v.toMap(); l << QStringLiteral("%1+%2").arg(m["startBeat"].toDouble()).arg(m["lengthBeats"].toDouble()); } return l.join(' '); };
            const int had = c.tracks().size(); const auto count = [&](int track) { int n = 0; for (const auto& v : c.lane(track).toList()) n += v.toMap()["notes"].toList().size() / 5; return n; };
            c.putChordsOnTrack(0, false); const int t = c.selectedTrack();
            check(c.tracks().size() == had + 1 && t == had && clips(t) == "4+2 10+8 22+2", "the chords go on a new track, a clip for each stretch without a gap: " + clips(t));
            const int longs = count(t); c.putChordsOnTrack(1, true); const int beats = count(t); c.putChordsOnTrack(2, true); const int singles = count(t);
            check(c.tracks().size() == had + 1 && longs > 0 && beats > longs && singles > 0, QStringLiteral("or in place of the selected track's notes (%1, %2, %3 notes)").arg(longs).arg(beats).arg(singles));
            c.undoTake(); check(count(t) == beats, "undo brings back what was there"); c.undoTake(); c.undoTake();
            check(c.tracks().size() == had, "and takes the new track away again");
            c.putChordsOnTrack(3, false); check(c.instrumentSound() == "bass", "bass notes go on a Bass: " + c.message()); c.undoTake();
            is(kept, "the row itself stays as it was");
        }
        // Files from elsewhere may say anything.
        QJsonObject odd = read(project("Chords only")); odd["chords"] = QJsonArray { QJsonObject { { "beat", -4 }, { "kind", "maj" } }, QJsonObject { { "beat", 0 }, { "length", 1e9 }, { "kind", "maj" } }, QJsonObject { { "beat", 0 }, { "kind", "13b9" } }, 7, QJsonObject { { "beat", 8 }, { "length", 4 }, { "root", -3 }, { "kind", "m7" } } };
        write(project("Odd chords"), QJsonDocument(odd).toJson()); c.saveSong("Chords only"); c.openSong(songs + "/Odd chords.musicbrew"); c.finishLoading();
        is("Am7@8+4", "chords that make no sense in a file are left out");
        c.newSong(); c.deleteSong(songs + "/Chords only.musicbrew"); c.deleteSong(songs + "/Odd chords.musicbrew");
    }

    {   // Clips copied, pasted and repeated.
        AppController c(false);
        c.setTempo(120); c.addInstrument("piano"); const int t = c.selectedTrack();
        auto clips = [&](int track) { QStringList l; for (const auto& v : c.lane(track).toList()) { const auto m = v.toMap(); l << QStringLiteral("%1+%2:%3").arg(m["startBeat"].toDouble()).arg(m["lengthBeats"].toDouble()).arg(m["notes"].toList().size() / 5); } return l.join(' '); };
        for (int bar : { 0, 1 }) c.setChord(bar * 4, 4, bar * 5, 0);
        c.putChordsOnTrack(0, true); const QString one = clips(t);
        check(!c.clipCopied() && c.pasteRegion() == -1, "nothing to paste at first: " + c.message());
        const int two = c.repeatRegion(t, 0), three = c.repeatRegion(t, two);
        check(one == "0+8:8" && two == 1 && three == 2 && clips(t) == "0+8:8 8+8:8 16+8:8", "Repeat, twice, puts a copy after each: " + clips(t) + ". " + c.message());
        check(c.repeatRegion(t, 0) == -1 && c.lane(t).toList().size() == 3, "not on top of the next clip: " + c.message());
        c.undoTake(); check(clips(t) == "0+8:8 8+8:8", "each is one step of undo");
        c.trimRegion(t, 1, 8, 13.3); const int odd = c.repeatRegion(t, 1); check(odd == 2 && clips(t).section(' ', 2).startsWith("16+5.3"), "a clip of odd length is repeated from the next bar: " + clips(t));
        c.undoTake(); c.undoTake();
        c.copyRegion(t, 0); check(c.clipCopied(), "copied: " + c.message());
        c.rewind(); check(c.pasteRegion() == -1, "not pasted on top of itself: " + c.message());
        check(c.pasteRegion(t, 32) == 2 && clips(t) == "0+8:8 8+8:8 32+8:8", "pasted where it was tapped: " + clips(t));
        c.addInstrument("felt"); const int other = c.selectedTrack(); c.seek(4); c.pasteRegion(); check(clips(other) == "4+8:8", "or at the playhead, on the selected track: " + clips(other));
        c.addAudioTrack(); const int voice = c.selectedTrack(); check(c.pasteRegion(voice, 0) == -1 && c.lane(voice).toList().isEmpty(), "notes do not go on an audio track: " + c.message());
        c.copyRegion(t, 2, true); check(clips(t) == "0+8:8 8+8:8" && c.pasteRegion(t, 16) == 2, "cut and put elsewhere: " + clips(t));
    }

    {   // Sounds tried one after another on the big keyboard.
        AppController c(false);
        c.addInstrument("piano"); const int t = c.selectedTrack();
        std::string why; int read = 0;
        for (const char* id : { "felt", "vibraphone", "chapel-organ" })
        {
            Shelf::bringSound(id); auto made = musicbrew::Instrument::load(Shelf::path(QStringLiteral("instruments/") + id).toStdString(), 48000, why);
            read += made != nullptr; c.keepSound(id, made); c.trySound(id);
            if (c.instrumentSound() != id) read = -9;
        }
        check(read == 3 && c.tracks()[t].toMap()["name"].toString() != "Piano", "the track takes each sound that is tried: " + c.tracks()[t].toMap()["name"].toString());
        c.undoTake(); check(c.instrumentSound() == "piano" && c.tracks().size() == t + 1, "one undo brings back the one it had");
        c.undoTake(); check(c.tracks().size() == t, "and the next takes the track away");
    }

    // Android closes the app while it is out of sight.
    a.setTempo(133); a.awake(false);
    {
        AppController b(false);
        check(b.recover(), "unsaved work is there at the next start"); b.finishLoading(); for (int i = 0; i < 10; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        check(b.tempo() == 133.0 && b.tracks().size() == 2 && b.modified(), "as it was: " + b.message());
    }
    a.newSong(); a.deleteSong(songs + "/Copy.musicbrew"); check(!QFile::exists(songs + "/Copy.musicbrew"), "a song can be deleted: " + a.message());
    // Every sound a song may use.
    int bad = 0; const auto all = a.instrumentSounds(); a.addInstrument("piano");
    for (const auto& v : all) { a.chooseSound(v.toMap()["id"].toString()); if (a.instrumentSound() != v.toMap()["id"].toString()) { ++bad; std::printf("      %s: %s\n", qPrintable(v.toMap()["id"].toString()), qPrintable(a.message())); } }
    check(bad == 0 && all.size() == 72, QStringLiteral("all %1 sounds load").arg(all.size()));
    // ---- the drummer's notes, changed by hand ----
    a.newSong(); a.setTempo(120); a.addDrummer(0); wait();
    {
        const auto near = [&](int piece, double beat) { const QVariantList h = a.drumHits(0, std::max(0.0, beat - 0.125), beat + 0.125); int n = 0; for (int i = 0; i + 2 < h.size(); i += 3) n += h[i + 1].toInt() == piece; return n; };
        const auto count = [&](double from, double to) { return (int) a.drumHits(0, from, to).size() / 3; };
        const auto own = [&](double beat) { return a.drumPlace(0, beat)["own"].toBool(); };
        int crash = -1;      // a cymbal this drummer never plays
        for (int piece : { musicbrew::Crash2, musicbrew::RideBell, musicbrew::Ride, musicbrew::Crash }) { bool used = false; const QVariantList h = a.drumHits(0, 0, 64); for (int i = 0; i + 2 < h.size(); i += 3) used = used || h[i + 1].toInt() == piece; if (!used) crash = piece; }
        const int kick = musicbrew::Kick;
        check(a.drumRows(0, 0).size() >= 10 && count(0, 64) > 100 && !own(0), QStringLiteral("the drummer's notes can be seen: %1 drums, %2 strokes").arg(a.drumRows(0, 0).size()).arg(count(0, 64)));
        const int before = count(0, 64), was = near(crash, 6.25);
        check(was == 0 && a.tapDrum(0, crash, 6.25, 0.25) && own(0) && near(crash, 6.25) == 1 && count(0, 64) == before + 1, "a tap adds a stroke and leaves the others: " + a.message());
        a.setDrumHard(0, crash, 6.25, 0.25, 0.3); check(std::fabs(a.drumHits(0, 6.2, 6.3).value(2).toDouble() - 0.3) < 1e-3, "it can be made softer");
        check(!a.tapDrum(0, crash, 6.25, 0.25) && count(0, 64) == before, "a second tap takes it away");
        a.undoTake(); check(near(crash, 6.25) == 1, "undo brings it back");
        a.setDrumPad(1.0, 1.0); wait(); check(count(0, 64) == before + 1 && a.message().contains("stay as they are"), "the Feel pad leaves them alone: " + a.message());
        a.seek(32); a.splitSection(); wait();
        check(a.sections().size() == 2 && own(0) && own(40) && count(0, 64) == before + 1 && near(crash, 6.25) == 1 && near(crash, 38.25) == 0, "a split keeps every stroke in its place");
        a.backToDrummer(0, 40); check(own(0) && !own(40) && near(crash, 6.25) == 1, "one section goes back to the drummer: " + a.message());
        a.tapDrum(0, kick, 50.25, 0.25); const int half = count(0, 32), rest = count(32, 64);
        check(a.saveSong("Own drums"), "it saves"); a.newSong(); a.openSong(a.songsFolder() + "/Own drums.musicbrew"); wait();
        check(own(0) && own(40) && count(0, 32) == half && count(32, 64) == rest && near(crash, 6.25) == 1, "and opens again with the same strokes");
        a.seek(40); a.removeSection(); wait(); check(a.sections().size() == 1 && count(0, 32) == half && count(32, 64) == rest && own(40), "joining keeps them too");
        a.seek(0); a.splitSection(); a.switchKitPiece(0, musicbrew::BusCymbals, 0); wait();
        const auto lit = [&] { for (const QVariant& r : a.drumRows(0, 0)) if (r.toMap()["piece"].toInt() == crash) return r.toMap()["on"].toBool(); return false; };
        check(!lit() && near(crash, 6.25) == 1, "a drum that is switched off is shown as off"); a.tapDrum(0, crash, 9.25, 0.25); check(lit(), "writing for it switches it on");
        a.backToDrummer(0, 0); check(!own(0), "back to the drummer");
    }

    // ---- drums from a MIDI file, on channel 1 and only named as drums (as Suno writes them) ----
    {
        QByteArray track; auto ev = [&](int wait, std::initializer_list<int> b) { if (wait > 127) track.append((char) (0x80 | wait >> 7)); track.append((char) (wait & 127)); for (int x : b) track.append((char) x); };
        ev(0, { 0xff, 3, 10 }); track += "Drums MIDI";
        for (int k = 0; k < 100; ++k) { ev(k ? 470 : 0, { 0x90, k % 2 ? 38 : 36, 100 }); ev(10, { 0x80, k % 2 ? 38 : 36, 0 }); }
        ev(0, { 0xff, 0x2f, 0 });
        QByteArray mid("MThd\0\0\0\6\0\0\0\1\1\xe0MTrk", 18); const quint32 n = (quint32) track.size(); for (int k = 3; k >= 0; --k) mid.append((char) (n >> (8 * k))); mid += track;
        write(place.filePath("song drums.mid"), mid);
        a.newSong(); a.addAudioFiles({ QUrl::fromLocalFile(place.filePath("song drums.mid")) }); wait(); wait();
        check(a.tracks().size() == 1 && a.tracks()[0].toMap()["drummer"].toBool() && a.drumHits(0, 0, 200).size() == 300 && a.songBeats() == 100.0, QStringLiteral("a drum MIDI file plays on a drum kit, all %1 beats of it: %2").arg(a.songBeats()).arg(a.message()));
        check(a.saveSong("Midi drums"), "it saves"); a.newSong(); a.openSong(songs + "/Midi drums.musicbrew"); wait();
        check(a.drumHits(0, 0, 200).size() == 300 && a.songBeats() == 100.0, "and opens the same");
        a.seek(48); a.splitSection(); wait(); check(a.drumHits(0, 0, 200).size() == 300 && a.songBeats() == 100.0, "and keeps its length when it is cut into sections");
    }

    // ---- MIDI from Suno Studio: under its audio second for second, whatever the bars, the tempo or the playhead; and its key ----
    {
        // Seven chords' worth of B flat major, a note every half second at 120 BPM, as Suno names its files.
        const int scale[] = { 58, 62, 65, 58, 60, 62, 63, 65, 67, 69, 70, 65, 62, 58 };
        QByteArray track; auto ev = [&](int wait, std::initializer_list<int> b) { if (wait > 127) track.append((char) (0x80 | wait >> 7)); track.append((char) (wait & 127)); for (int x : b) track.append((char) x); };
        ev(0, { 0xff, 0x51, 3, 0x07, 0xa1, 0x20 }); ev(0, { 0xff, 3, 12 }); track += "Synth MIDI 2";
        for (int k = 0; k < 70; ++k) { ev(k ? 80 : 0, { 0x90, scale[k % 14], 90 }); ev(400, { 0x80, scale[k % 14], 0 }); }
        ev(0, { 0xff, 0x2f, 0 });
        QByteArray mid("MThd\0\0\0\6\0\0\0\1\1\xe0MTrk", 18); const quint32 n = (quint32) track.size(); for (int k = 3; k >= 0; --k) mid.append((char) (n >> (8 * k))); mid += track;
        write(place.filePath("My song synth.mid"), mid); write(place.filePath("My song.wav"), tone(40.0, 8000));
        const QUrl synth = QUrl::fromLocalFile(place.filePath("My song synth.mid")), audio = QUrl::fromLocalFile(place.filePath("My song.wav"));
        const auto notes = [&](int t) { a.saveSong("Suno midi"); return read(project("Suno midi"))["tracks"].toArray()[t].toObject()["instrument"].toObject()["clips"].toArray()[0].toObject(); };

        a.newSong(); a.addAudioFiles({ synth }); wait(); wait();
        check(a.tempo() == 120.0 && a.songKey().startsWith(QString::fromUtf8("B\u266d")) && a.offer().isEmpty(), "an empty song takes its tempo and key: " + a.songKey() + ". " + a.message());

        a.newSong(); a.addAudioFiles({ synth, audio }); wait(); wait();
        check(a.tempo() == 120.0 && a.tracks().size() == 2, QStringLiteral("imported with its audio, the file's tempo counts (%1 BPM)").arg(a.tempo()));

        a.newSong(); a.addAudioTrack(); a.setTempo(100); a.addAudioFiles({ audio }); wait(); a.setTempo(100); wait(); a.seek(21); a.addAudioFiles({ synth }); wait(); wait();
        const double at = a.tempo() / 60.0;      // beats in a second
        const QJsonObject c = notes(2);
        check(std::fabs(c["startBeat"].toDouble() + c["notes"].toArray()[20].toArray()[0].toDouble() - 10.0 * at) < 0.01, QStringLiteral("with its audio there, a note 10 s in stays 10 s in (beat %1 at %2 BPM)").arg(c["startBeat"].toDouble() + c["notes"].toArray()[20].toArray()[0].toDouble()).arg(a.tempo()));

        // A song in F sharp major already: the offer, and what it does.
        QJsonObject o = read(project("Suno midi")); o["key"] = 6; o["keyMinor"] = false; write(project("Suno midi"), QJsonDocument(o).toJson());
        a.newSong(); a.openSong(songs + "/Suno midi.musicbrew"); wait(); a.addAudioFiles({ synth }); wait(); wait();
        check(!a.offer().isEmpty(), "notes in another key are pointed out: " + a.message() + " [" + a.offer() + "]");
        const int was = notes(3)["notes"].toArray()[0].toArray()[2].toInt(); a.addAudioFiles({ synth }); wait(); wait(); a.takeOffer();
        check(was == 58 && notes(4)["notes"].toArray()[0].toArray()[2].toInt() == 54 && notes(3)["notes"].toArray()[0].toArray()[2].toInt() == 58 && a.offer().isEmpty(), "and moved when asked, only the new ones: " + a.message());
        a.undoTake(); check(notes(4)["notes"].toArray()[0].toArray()[2].toInt() == 58, "undo puts them back");
    }

    // ---- Share ----
    {
        QDir().mkpath(place.filePath("share")); const QDir out(place.filePath("share"));
        a.newSong(); a.addDrummer(0); wait();
        check(a.exportNow(out.filePath("Mine.wav")) && a.canShare(), "Share is offered after an export: " + a.message());
        const QVariantMap info = a.shareInfo();
        check(info["there"].toBool() && !info["tracks"].toBool() && info["name"] == "Mine" && info["size"] != info["smallSize"], QStringLiteral("it says how big: %1, or %2").arg(info["size"].toString(), info["smallSize"].toString()));
        a.shareExport(false); check(out.entryList(QDir::Files).size() == 1, "the full-quality file goes as it is");
        a.shareExport(true); wait();
        check(out.entryList(QDir::Files) == QStringList({ "Mine.m4a", "Mine.wav" }) && QFileInfo(out.filePath("Mine.m4a")).size() > 100000 && a.justExported(), "the small file is made beside it: " + a.message());
    }
    std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
