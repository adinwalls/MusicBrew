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
    std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
