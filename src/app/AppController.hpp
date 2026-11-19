// MusicBrew - the bridge between the QML interface and the engine.
#pragma once

#include "../audio/PipeWireOutput.hpp"
#include "../engine/Engine.hpp"
#include <QObject>
#include <QString>
#include <QTimer>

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
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY darkChanged)
    Q_PROPERTY(bool touch READ touch WRITE setTouch NOTIFY touchChanged)

public:
    explicit AppController(bool startAudio, QObject* parent = nullptr);
    ~AppController() override;

    bool playing() const { return engine.isPlaying(); }
    void setPlaying(bool p);
    bool recordArmed() const { return armed; }
    void setRecordArmed(bool a);
    double tempo() const { return engine.getTempo(); }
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

    Q_INVOKABLE void rewind() { engine.rewind(); }
    Q_INVOKABLE void togglePlay() { setPlaying(!playing()); }

signals:
    void playingChanged();
    void recordArmedChanged();
    void tempoChanged();
    void volumeChanged();
    void darkChanged();
    void touchChanged();
    void tick();

private:
    musicbrew::Engine engine;
    musicbrew::PipeWireOutput output { engine };
    QTimer timer;
    double level[2] = { 0.0, 0.0 };
    bool armed = false, isDark = true, isTouch = false;
};
