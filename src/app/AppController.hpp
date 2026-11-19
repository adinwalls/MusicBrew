// MusicBrew - the bridge between the QML interface and the engine.
#pragma once

#include "../audio/PipeWireOutput.hpp"
#include "../engine/Session.hpp"
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <thread>

class AppController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playingChanged)
    Q_PROPERTY(bool recordArmed READ recordArmed WRITE setRecordArmed NOTIFY recordArmedChanged)
    Q_PROPERTY(double tempo READ tempo WRITE setTempo NOTIFY tempoChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(double positionBeats READ positionBeats NOTIFY tick)
    Q_PROPERTY(QString positionText READ positionText NOTIFY tick)
    Q_PROPERTY(double levelLeft READ levelLeft NOTIFY tick)
    Q_PROPERTY(double levelRight READ levelRight NOTIFY tick)
    Q_PROPERTY(QString audioStatus READ audioStatus NOTIFY tick)
    Q_PROPERTY(bool audioOk READ audioOk NOTIFY tick)
    Q_PROPERTY(bool metronome READ metronome WRITE setMetronome NOTIFY metronomeChanged)
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY tracksChanged)
    Q_PROPERTY(QVariantList trackLevels READ trackLevels NOTIFY tick)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    Q_PROPERTY(int selectedTrack READ selectedTrack WRITE setSelectedTrack NOTIFY selectedTrackChanged)
    Q_PROPERTY(QVariantList kitLevels READ kitLevels NOTIFY tick)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY darkChanged)
    Q_PROPERTY(bool touch READ touch WRITE setTouch NOTIFY touchChanged)

public:
    explicit AppController(bool startAudio, QObject* parent = nullptr);
    ~AppController() override;

    bool playing() const { return engine.isPlaying(); }
    void setPlaying(bool p);
    bool recordArmed() const { return armed; }
    void setRecordArmed(bool a);
    double tempo() const { return session.tempo; }
    void setTempo(double bpm);
    double volume() const { return engine.getVolume(); }
    void setVolume(double v);
    double positionBeats() const { return engine.positionBeats(); }
    QString positionText() const;
    double levelLeft() const { return level[0]; }
    double levelRight() const { return level[1]; }
    QString audioStatus() const;
    bool audioOk() const { return output.running(); }
    bool dark() const { return isDark; }
    void setDark(bool d);
    bool touch() const { return isTouch; }
    void setTouch(bool t);

    bool metronome() const { return engine.getMetronome(); }
    void setMetronome(bool on);
    QVariantList tracks() const { return trackList; }
    QVariantList trackLevels() const { return levels; }
    QString message() const { return msg; }
    int selectedTrack() const { return selected; }
    void setSelectedTrack(int index);
    QVariantList kitLevels() const { return kitLevelList; }   // the selected drum track's five kit channels
    bool busy() const { return loading; }

    // Adds one track per audio file (WAV, FLAC, OGG, MP3), starting at bar 1.
    Q_INVOKABLE void addAudioFiles(const QList<QUrl>& files);
    // A Drummer track: Big Rusty Drums playing an 8-bar rock groove, at the groove's own tempo.
    Q_INVOKABLE void loadDemo();
    // The four recorded drum stems as audio tracks (fixed at 110 BPM).
    Q_INVOKABLE void loadStemsDemo();
    Q_INVOKABLE void setKitVolume(int track, int channel, double v);
    Q_INVOKABLE void setKitMute(int track, int channel, bool on);
    Q_INVOKABLE void removeTrack(int index);
    Q_INVOKABLE void setTrackVolume(int index, double v);
    Q_INVOKABLE void setTrackMute(int index, bool on);
    Q_INVOKABLE void setTrackSolo(int index, bool on);
    Q_INVOKABLE void rewind() { engine.rewind(); }
    Q_INVOKABLE void togglePlay() { setPlaying(!playing()); }

signals:
    void playingChanged();
    void recordArmedChanged();
    void tempoChanged();
    void volumeChanged();
    void metronomeChanged();
    void tracksChanged();
    void messageChanged();
    void selectedTrackChanged();
    void busyChanged();
    void darkChanged();
    void touchChanged();
    void tick();

private:
    void sessionChanged();          // rebuilds the engine snapshot and the list the interface shows
    bool addFile(const QString& path, const QString& kind, double startBeat, int repeatEveryBeats);
    void say(const QString& text);

    musicbrew::Engine engine;
    musicbrew::Session session;
    QVariantList trackList, levels, kitLevelList;
    double kitLevel[musicbrew::kBuses] = {};
    int selected = -1;
    bool loading = false;
    std::thread loader;
    std::vector<double> trackLevel;
    QString msg;
    musicbrew::PipeWireOutput output { engine };
    QTimer timer;
    double level[2] = { 0.0, 0.0 };
    bool armed = false, isDark = true, isTouch = false;
};
