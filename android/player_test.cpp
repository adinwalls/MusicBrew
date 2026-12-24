// Plays the tablet app's sounds the way fingers would, without a screen or a speaker, and checks what comes out.
#include "Player.hpp"
#include "Shelf.hpp"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <cmath>
#include <cstdio>

static int failed = 0;
static void check(bool ok, const QString& what) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", qPrintable(what)); failed += !ok; }

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("MusicBrewTest"); QCoreApplication::setApplicationName("MusicBrewTest");
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir cache;
    Shelf::setUp(QStringLiteral(MB_LIBRARY), cache.path());
    Player p(false);
    p.setArp(0, 2, 1); p.setTempo(120);
    double last = 0.0;
    float before = 0.0f;
    // `seconds` of sound in the small pieces a tablet asks for: loudness, highest peak, biggest step between two samples.
    struct Heard { double rms, peak, step; };
    auto listen = [&](double seconds) {
        Heard h { 0, 0, 0 }; float b[2 * 192]; long n = 0;
        for (long at = 0; at < (long) (seconds * 48000); at += 192)
        {
            p.render(b, 192);
            for (int i = 0; i < 192; ++i, ++n) { const float x = b[2 * i]; h.rms += x * x; h.peak = std::max(h.peak, (double) std::max(std::fabs(x), std::fabs(b[2 * i + 1]))); h.step = std::max(h.step, (double) std::fabs(x - before)); before = x; if (!std::isfinite(x)) h.peak = 99; }
        }
        h.rms = std::sqrt(h.rms / n); return h;
    };
    auto loaded = [&] { QElapsedTimer t; t.start(); while (p.loading() && t.elapsed() < 20000) app.processEvents(QEventLoop::AllEvents, 10); last = t.elapsed(); };
    loaded();
    check(p.sounds().size() == 71, QStringLiteral("%1 sounds come with the app").arg(p.sounds().size()));
    for (const auto& v : p.sounds())
    {
        const auto s = v.toMap(); const QString id = s["id"].toString(); const int low = s["low"].toInt();
        p.chooseSound(id); loaded(); listen(0.3);
        for (int k : { 12, 16, 19 }) p.press(low + k, 0.8);
        QElapsedTimer t; t.start(); const Heard h = listen(2.0); const double cost = t.elapsed() / 2000.0;
        for (int k : { 12, 16, 19 }) p.release(low + k);
        listen(9.0); const Heard after = listen(0.5);
        std::printf("      %-14s loads in %4.0f ms, loudness %.3f, peak %.2f, %.1f%% of the time\n", qPrintable(id), last, h.rms, h.peak, 100 * cost);
        check(p.problem().isEmpty() && h.rms > 0.03 && h.peak < 1.0 && after.rms < 0.01, id + " plays, does not clip, and falls silent");
    }
    {   // The song takes over a sound that was read here, and plays what cannot be made here.
        QString given, ready; int keys = 0; auto a = QObject::connect(&p, &Player::loaded, [&](const QString& id, std::shared_ptr<const musicbrew::Instrument> s) { if (s && ready.isEmpty()) given = id; });
        auto b = QObject::connect(&p, &Player::ready, [&](const QString& id) { ready = id; }); auto k = QObject::connect(&p, &Player::key, [&](int, int) { ++keys; });
        p.chooseSound("vibraphone"); loaded(); check(given == "vibraphone" && ready == "vibraphone", "a sound that has been read is handed to the song");
        check(p.has("vibraphone") && !p.has("pad") && !p.has(""), "it knows which sounds it can make");
        p.setToSong(true); p.press(60, 0.8); p.release(60); p.setToSong(false); check(keys == 2 && listen(0.3).rms < 0.01, "or the keys go to the song, and are silent here");
        QObject::disconnect(a); QObject::disconnect(b); QObject::disconnect(k);
    }
    p.chooseSound("string-cloud"); loaded(); listen(0.3);
    p.press(60, 0.7); p.press(67, 0.7); listen(1.5); const Heard steady = listen(0.5);
    p.chooseSound("strings"); loaded(); const Heard change = listen(0.05);
    check(change.step < std::max(0.05, 2.0 * steady.step), QStringLiteral("changing the sound while it plays does not click (step %1, usual %2)").arg(change.step).arg(steady.step));
    { QElapsedTimer t; t.start(); while (t.elapsed() < 100) app.processEvents(QEventLoop::AllEvents, 10); }
    listen(1.0); check(listen(0.5).rms > 0.02, "a held chord goes on in the new sound");
    p.press(60, 0.7); p.release(60); listen(3.0); check(p.heldNotes().contains(60), "two fingers on one key: it sounds until both are gone");
    p.letGo(); listen(6.0); check(listen(0.5).rms < 0.01, "letting go of everything is silence");

    p.chooseSound("super-pluck"); loaded(); listen(3.0);
    p.setHold(true); p.setArp(1, 2, 2);
    p.press(60, 0.8); p.press(64, 0.8); p.release(60); p.release(64); listen(4.0);
    check(p.heldNotes().size() == 2 && listen(1.0).rms > 0.02, "with Hold on, the arpeggiator plays on without fingers");
    p.press(65, 0.8); check(p.heldNotes().size() == 1 && p.heldNotes().contains(65), "and a new chord takes over from the last");
    p.setTempo(180); p.release(65); p.setHold(false); listen(8.0);
    check(p.heldNotes().isEmpty() && listen(0.5).rms < 0.01, "switching Hold off stops it");
    std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
