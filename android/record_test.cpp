// Recording on the tablet, without one: the stand-in microphone hears what the stand-in speaker plays, and a take of the
// metronome must have its clicks on the beats.
#include "../src/app/AppController.hpp"
#include "ReadAudio.hpp"
#include "Shelf.hpp"
#include "TabletAudio.hpp"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <cmath>
#include <cstdio>

static int failed = 0;
static void check(bool ok, const QString& what) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", qPrintable(what)); std::fflush(stdout); failed += !ok; }
static void run(double seconds) { QElapsedTimer t; t.start(); while (t.elapsed() < seconds * 1000.0) { QCoreApplication::processEvents(QEventLoop::AllEvents, 5); TabletAudio::look(); QThread::msleep(3); } }

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QStandardPaths::setTestModeEnabled(true);
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName("MusicBrewTest"); QCoreApplication::setApplicationName("RecordTest");
    QTemporaryDir unpacked;
    Shelf::setUp(QStringLiteral(MB_LIBRARY), unpacked.path());
    QSettings().remove("record/lineUp");
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).removeRecursively();      // the test's own, from last time
    AppController a(true);
    auto song = [&] { a.saveSong("Take"); QFile in(a.songsFolder() + "/Take.musicbrew/project.json"); in.open(QIODevice::ReadOnly); return QJsonDocument::fromJson(in.readAll()).object(); };
    // Where the clicks of the first take on a track are, against the beats of the song: the farthest off, in milliseconds.
    auto offBeat = [&](int track, int& clicks) {
        const QJsonObject o = song(), r = o["tracks"][track]["regions"][0].toObject();
        musicbrew::AudioData d; std::string why;
        clicks = 0;
        if (!musicbrew::readAudio((a.songsFolder() + "/Take.musicbrew/Audio/" + r["file"].toString()).toStdString(), d, why)) { std::printf("      %s\n", why.c_str()); return 1e9; }
        const double beat = 60.0 / o["tempo"].toDouble(); double worst = 0.0;
        const size_t n = d.samples.size() / (size_t) d.channels;
        for (size_t i = 0, quiet = 4800; i < n; ++i)
        {
            const bool loud = std::fabs(d.samples[i * (size_t) d.channels]) > 0.004f;
            if (loud && quiet >= 4800)
            {
                const double at = r["startBeat"].toDouble() + ((double) i / d.rate - r["offsetSeconds"].toDouble()) / beat;
                if (i > 0) { worst = std::max(worst, std::fabs(at - std::round(at)) * beat * 1000.0); ++clicks; }
            }
            quiet = loud ? 0 : quiet + 1;
        }
        return worst;
    };

    a.setTempo(120); a.setMetronome(true);
    run(0.3);
    a.addAudioTrack();
    a.record(); run(0.3);
    check(a.recordState() == 1, "a bar is counted in: " + a.message());
    run(4.9); check(a.recordState() == 2 && a.inputLevel() > 0.01, "it is recording, and hears something"); a.setPlaying(false); run(0.2);
    check(a.recordState() == 0, a.message());
    int clicks = 0; double off = offBeat(0, clicks);
    check(clicks >= 4 && off < 1.0, QStringLiteral("%1 clicks were recorded, all on the beat (%2 ms off at most)").arg(clicks).arg(off, 0, 'f', 2));

    // From the middle of the song, at an odd tempo.
    a.setTempo(97); a.seek(6.0); run(0.1); a.addAudioTrack(); a.record(); run(6.0); a.setPlaying(false); run(0.2);
    off = offBeat(1, clicks);
    check(clicks >= 3 && off < 1.0, QStringLiteral("from bar 2 at 97 BPM too (%1 clicks, %2 ms off at most)").arg(clicks).arg(off, 0, 'f', 2));

    // The app goes out of sight during a take.
    a.rewind(); a.addAudioTrack(); a.record(); run(4.5); a.awake(false);
    check(a.recordState() == 0 && song()["tracks"][2]["regions"].toArray().size() == 1, "leaving the app keeps what was recorded: " + a.message());
    a.awake(true); run(0.3);

    // The instrument's notes.
    a.setTempo(120); a.rewind(); a.recordInstrument("felt", 1, 2, 2);
    check(a.takingNotes() && a.tracks().size() == 4, "playing the instrument records onto a track of its own: " + a.message());
    run(2.6); a.playNote(60, 0.8); run(0.4); a.playNote(60, 0.0); a.playNote(64, 0.6); run(0.5); a.recordInstrument("felt", 1, 2, 2); run(0.2);
    QJsonObject t = song()["tracks"][3].toObject();
    const QJsonArray notes = t.value("instrument")["clips"][0]["notes"].toArray();
    check(!a.takingNotes() && notes.size() == 2 && notes[0][2] == 60 && notes[1][2] == 64, "both notes are there: " + a.message());
    check(t.value("instrument")["sound"] == "felt" && t.value("instrument")["arp"]["octaves"] == 2, "with the sound and the arpeggiator they were played with");
    a.seek(8.0); a.recordInstrument("felt", 1, 2, 2); run(2.4); a.playNote(67, 0.8); run(0.3); a.record(); run(0.2);
    check(a.tracks().size() == 4 && song()["tracks"][3]["instrument"]["clips"].toArray().size() == 2, "again with the same sound: the same track");

    // A tablet whose sound arrives later than it says, and the button that finds out.
    a.newSong();
    qputenv("MB_TEST_UNSEEN_MS", "11"); a.awake(false); a.awake(true); run(0.2);
    a.setTempo(97); a.seek(4.0); a.setMetronome(true); a.addAudioTrack(); a.record(); run(6.0); a.setPlaying(false); run(0.2);
    off = offBeat(0, clicks); check(clicks >= 3 && off > 10.0 && off < 12.0, QStringLiteral("before: %1 ms off").arg(off, 0, 'f', 2));
    a.setMetronome(false); a.seek(4.0); run(0.1);
    a.lineUp(); run(0.5); check(a.liningUp(), a.lineUpText()); run(5.6);
    check(!a.liningUp() && a.recordState() == 0 && a.lineUpText().contains("11 ms late"), a.lineUpText());
    check(a.tracks().size() == 1 && !a.metronome() && std::fabs(a.positionBeats() - 4.0) < 0.01, "the song is as it was");
    a.newSong(); a.setTempo(97); a.seek(4.0); a.setMetronome(true); a.addAudioTrack(); a.record(); run(6.0); a.setPlaying(false); run(0.2);
    off = offBeat(0, clicks); check(clicks >= 3 && off < 1.0, QStringLiteral("after: %1 ms off").arg(off, 0, 'f', 2));
    std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
