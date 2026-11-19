// MusicBrew - the bridge between the QML interface and the engine.
#include "AppController.hpp"
#include <QSettings>
#include <algorithm>
#include <cmath>

AppController::AppController(bool startAudio, QObject* parent) : QObject(parent)
{
    QSettings s;
    isDark = s.value("theme/dark", true).toBool();
    isTouch = s.value("input/touch", false).toBool();
    engine.setTempo(s.value("transport/tempo", 120.0).toDouble());
    engine.setVolume((float) s.value("mixer/volume", 0.8).toDouble());
    engine.prepare(48000.0);
    if (startAudio) output.start(48000, 256);

    // The interface polls the engine about 30 times a second; the audio thread never calls into Qt.
    connect(&timer, &QTimer::timeout, this, [this] {
        for (int c = 0; c < 2; ++c)
            level[c] = std::max((double) engine.takePeak(c), level[c] * 0.82);   // fast rise, smooth fall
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
    if (bpm == engine.getTempo()) return;
    engine.setTempo(bpm);
    QSettings().setValue("transport/tempo", bpm);
    emit tempoChanged();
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
