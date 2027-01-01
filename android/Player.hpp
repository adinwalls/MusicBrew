// The playable instrument: one sound at a time, the arpeggiator, and the fingers on the keys.
// PlayScreen.qml sees it as Player. Its sound is mixed in with the song's (TabletAudio.hpp).
#pragma once
#include "TabletAudio.hpp"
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
    Q_PROPERTY(QVariantList sounds READ sounds CONSTANT)             // [{ id, group, name, about, low }]
    Q_PROPERTY(QString sound READ sound NOTIFY soundChanged)         // the chosen one, at once, even while it is being loaded
    Q_PROPERTY(bool loading READ loading NOTIFY soundChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY soundChanged)
    Q_PROPERTY(int arpPattern READ arpPattern NOTIFY arpChanged)
    Q_PROPERTY(int arpSpeed READ arpSpeed NOTIFY arpChanged)
    Q_PROPERTY(int arpOctaves READ arpOctaves NOTIFY arpChanged)
    Q_PROPERTY(int tempo READ tempo WRITE setTempo NOTIFY arpChanged)
    Q_PROPERTY(bool hold READ hold WRITE setHold NOTIFY arpChanged)  // the keys go on sounding when the fingers leave them
    Q_PROPERTY(bool viaSong READ viaSong WRITE setViaSong NOTIFY arpChanged)      // the track plays the keys: it has a sound that is not made here
    Q_PROPERTY(int keySize READ keySize WRITE setKeySize NOTIFY keySizeChanged)      // how wide the keys are, 0 to 3
    Q_PROPERTY(QVariantList heldNotes READ heldNotes NOTIFY heldChanged)
    Q_PROPERTY(double delayMs READ delayMs NOTIFY measured)
    Q_PROPERTY(int dropouts READ dropouts NOTIFY measured)
    Q_PROPERTY(int busy READ busy NOTIFY measured)                   // percent of the time there is to make the sound in
    Q_PROPERTY(bool audible READ audible NOTIFY measured)
public:
    explicit Player(bool withOutput, QObject* parent = nullptr);       // the sounds are on the Shelf
    ~Player() override;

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
    int keySize() const { return keys; }
    void setKeySize(int size);
    bool viaSong() const { return bySong; }
    void setViaSong(bool on) { if (on == bySong) return; bySong = on; emit arpChanged(); }
    Q_INVOKABLE bool has(const QString& id) const { for (const auto& v : list) if (v.toMap().value("id") == id) return true; return false; }
    QVariantList heldNotes() const;
    double delayMs() const { return TabletAudio::out() ? TabletAudio::out()->delayMs() : 0.0; }
    int dropouts() const { return TabletAudio::dropouts(); }
    int busy() const { return TabletAudio::busy(); }
    bool audible() const { return TabletAudio::out() && TabletAudio::out()->running(); }

    Q_INVOKABLE void chooseSound(const QString& id);
    Q_INVOKABLE void setArp(int pattern, int speed, int octaves);
    // One finger on the keys: `velocity` 0..1. Two fingers may be on one key; it sounds until both are gone.
    Q_INVOKABLE void press(int note, double velocity);
    Q_INVOKABLE void release(int note);
    void pedal(bool down);                       // a MIDI keyboard's sustain pedal
    Q_INVOKABLE void letGo();                    // every key, also those kept by Hold

    // While its notes are recorded, the keys play the song's track instead: what is heard is what the song will play.
    void setToSong(bool on) { if (on == toSong) return; letGo(); toSong = on; TabletAudio::setKeysInSong(on); }

    void render(float* interleaved, int frames) noexcept;       // the audio thread

signals:
    void keySizeChanged();
    void loaded(const QString& id, std::shared_ptr<const musicbrew::Instrument> sound);      // before ready(): the song can have it too
    void ready(const QString& id);
    void key(int note, int velocity);            // only while the keys play the song's track; velocity 0 lets go
    void soundChanged();
    void arpChanged();
    void heldChanged();
    void measured();

private:
    bool bySong = false;
    int keys = 1;
    // What the audio thread plays: never changed once handed over.
    struct Patch { std::shared_ptr<const musicbrew::Instrument> instrument; std::unique_ptr<musicbrew::SpaceInsert> space; };
    void adopt(std::unique_ptr<Patch> patch);
    void sweep();
    void send(int note, float velocity);

    const bool withOutput;
    QVariantList list;
    QString chosen, wrong;
    bool waiting = false, holding = false, toSong = false, pedalDown = false;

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

    // audio thread only
    Patch* playing = nullptr;
    musicbrew::InstrumentShared voice;
    float gain = 0.0f;
    int64_t quietFor = 0;                // audio thread only: samples since the sound's room was heard
    const std::vector<musicbrew::NoteRT> none;

    QTimer watch;
};
