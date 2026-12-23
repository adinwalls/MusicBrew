// The playable instrument: one sound at a time, the arpeggiator, and the fingers on the keys.
// The interface (Main.qml) sees it as App, the name the Pop!_OS app uses, so both can share src/ui.
#pragma once
#include "AudioOut.hpp"
#include "Instrument.hpp"
#include "TrackEffects.hpp"
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <array>
#include <atomic>
#include <memory>
#include <vector>

class Player : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool dark READ dark CONSTANT)
    Q_PROPERTY(bool touch READ touch CONSTANT)
    Q_PROPERTY(QVariantList sounds READ sounds CONSTANT)             // [{ id, group, name, about, low }]
    Q_PROPERTY(QString sound READ sound NOTIFY soundChanged)         // the chosen one, at once, even while it is being loaded
    Q_PROPERTY(bool loading READ loading NOTIFY soundChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY soundChanged)
    Q_PROPERTY(int arpPattern READ arpPattern NOTIFY arpChanged)
    Q_PROPERTY(int arpSpeed READ arpSpeed NOTIFY arpChanged)
    Q_PROPERTY(int arpOctaves READ arpOctaves NOTIFY arpChanged)
    Q_PROPERTY(int tempo READ tempo WRITE setTempo NOTIFY arpChanged)
    Q_PROPERTY(bool hold READ hold WRITE setHold NOTIFY arpChanged)  // the keys go on sounding when the fingers leave them
    Q_PROPERTY(QVariantList heldNotes READ heldNotes NOTIFY heldChanged)
    Q_PROPERTY(double delayMs READ delayMs NOTIFY measured)
    Q_PROPERTY(int dropouts READ dropouts NOTIFY measured)
    Q_PROPERTY(int busy READ busy NOTIFY measured)                   // percent of the time there is to make the sound in
    Q_PROPERTY(bool audible READ audible NOTIFY measured)
public:
    // `library` holds sounds.txt, the instrument folders and samples/ (inside the .apk on Android); `cache` is where they are put to be read.
    Player(const QString& library, const QString& cache, bool withOutput, QObject* parent = nullptr);
    ~Player() override;

    bool dark() const { return true; }
    bool touch() const { return true; }
    QVariantList sounds() const { return list; }
    QString sound() const { return chosen; }
    bool loading() const { return waiting; }
    QString problem() const { return wrong; }
    int arpPattern() const { return pattern; }
    int arpSpeed() const { return speed; }
    int arpOctaves() const { return octaves; }
    int tempo() const { return bpm; }
    void setTempo(int v);
    bool hold() const { return holding; }
    void setHold(bool on);
    QVariantList heldNotes() const;
    double delayMs() const { return out.delayMs(); }
    int dropouts() const { return out.dropouts(); }
    int busy() const { return (int) (100.0f * load.load() + 0.5f); }
    bool audible() const { return out.running(); }

    Q_INVOKABLE void chooseSound(const QString& id);
    Q_INVOKABLE void setArp(int pattern, int speed, int octaves);
    // One finger on the keys: `velocity` 0..1. Two fingers may be on one key; it sounds until both are gone.
    Q_INVOKABLE void press(int note, double velocity);
    Q_INVOKABLE void release(int note);
    Q_INVOKABLE void letGo();                    // every key, also those kept by Hold

    void awake(bool on);                         // the app came to the front, or left it
    void render(float* interleaved, int frames) noexcept;       // the audio thread

signals:
    void soundChanged();
    void arpChanged();
    void heldChanged();
    void measured();

private:
    // What the audio thread plays: never changed once handed over.
    struct Patch { std::shared_ptr<const musicbrew::Instrument> instrument; std::unique_ptr<musicbrew::SpaceInsert> space; };
    void adopt(std::unique_ptr<Patch> patch);
    void sweep();
    void send(int note, float velocity);
    bool fetch(const QString& folder, QString& error) const;     // copies a folder of the library to the cache, if it is not there

    const QString library, cache;
    const bool withOutput;
    QVariantList list;
    QString chosen, wrong;
    bool waiting = false, holding = false, front = true;

    bool said = false;                           // the log has been told that sound is running
    int ticket = 0;                              // the latest choice; an older one that finishes loading later is dropped
    int pattern = 0, speed = 2, octaves = 1, bpm = 100;
    std::array<int, 128> fingers {};             // on each key
    std::array<float, 128> loud {};              // how hard each sounding key was played; 0: it is silent
    std::array<bool, 128> kept {};               // sounding only because of Hold

    std::vector<std::pair<std::unique_ptr<Patch>, uint32_t>> patches;       // the newest last; the others wait until the audio thread has let go
    std::atomic<Patch*> next { nullptr };
    std::atomic<Patch*> heard { nullptr };       // what the audio thread is playing
    std::atomic<uint32_t> blocks { 0 };
    std::atomic<int> arpNow { 2 << 4 | 1 };      // pattern << 8 | speed << 4 | octaves
    std::atomic<int> bpmNow { 100 };
    std::atomic<float> load { 0.0f };

    // audio thread only
    Patch* playing = nullptr;
    musicbrew::InstrumentShared voice;
    float gain = 0.0f;
    const std::vector<musicbrew::NoteRT> none;

    QTimer watch;
    AudioOut out;                                // last, so it stops before anything it plays is gone
};
