#include "Player.hpp"
#include "AudioThread.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QSettings>
#include <QThreadPool>
#include <algorithm>
#include <chrono>
#include <cmath>

using namespace musicbrew;

Player::Player(const QString& from, const QString& to, bool sounding, QObject* parent)
    : QObject(parent), library(from), cache(to), withOutput(sounding), out([this](float* x, int n) { render(x, n); })
{
    QFile file(library + QStringLiteral("/sounds.txt"));
    if (file.open(QIODevice::ReadOnly | QIODevice::Text))
        while (!file.atEnd())
        {
            const QStringList c = QString::fromUtf8(file.readLine()).split(QLatin1Char('|'));
            if (c.size() < 5 || c[0].startsWith(QLatin1Char('#'))) continue;
            const QString id = c[0].trimmed();
            if (!QFile::exists(library + QLatin1Char('/') + id + QStringLiteral("/instrument.txt"))) continue;      // not among those that come with the tablet app
            list.append(QVariantMap { { "id", id }, { "group", c[1].trimmed() }, { "name", c[2].trimmed() }, { "about", c[3].trimmed() }, { "low", c[4].trimmed().toInt() } });
        }
    QSettings s;
    speed = std::clamp(s.value("arp/speed", 2).toInt(), 0, Arp::kSpeeds - 1);
    octaves = std::clamp(s.value("arp/octaves", 1).toInt(), 1, 3);
    pattern = std::clamp(s.value("arp/pattern", 0).toInt(), 0, (int) Arp::kPatterns - 1);
    bpm = std::clamp(s.value("tempo", 100).toInt(), 40, 220);
    arpNow = pattern << 8 | speed << 4 | octaves; bpmNow = bpm;

    QString first = s.value("sound").toString();
    auto known = [&](const QString& id) { for (const auto& v : list) if (v.toMap().value("id") == id) return true; return false; };
    if (!known(first)) first = known(QStringLiteral("felt")) ? QStringLiteral("felt") : list.isEmpty() ? QString() : list.first().toMap().value("id").toString();
    if (first.isEmpty()) wrong = QStringLiteral("The sounds are missing from this copy of MusicBrew."); else chooseSound(first);

    connect(&watch, &QTimer::timeout, this, [this] { out.look(); sweep(); emit measured();
        if (!said && blocks.load() > 0) { said = true; qInfo("MusicBrew: audio running, %.0f ms delay, %d%% busy, %d dropouts", delayMs(), busy(), dropouts()); } });
    if (withOutput) { out.start(); watch.start(500); }
}

Player::~Player()
{
    out.stop();
    QThreadPool::globalInstance()->waitForDone();
}

void Player::awake(bool on)
{
    if (on == front || !withOutput) return;
    front = on;
    if (on) { out.start(); watch.start(); } else { letGo(); out.stop(); watch.stop(); }
    emit measured();
}

// ---------------- sounds ----------------

bool Player::fetch(const QString& folder, QString& error) const
{
    const QDir from(library + QLatin1Char('/') + folder);
    const QString to = cache + QLatin1Char('/') + folder;
    if (!QDir().mkpath(to)) { error = QStringLiteral("There is no room to unpack this sound."); return false; }
    for (const QString& name : from.entryList(QDir::Files))
    {
        QFile in(from.filePath(name)), there(to + QLatin1Char('/') + name);
        if (there.exists() && there.size() == in.size()) continue;
        if (!in.open(QIODevice::ReadOnly) || !there.open(QIODevice::WriteOnly)) { error = QStringLiteral("There is no room to unpack this sound."); return false; }
        const QByteArray all = in.readAll();
        if (there.write(all) != all.size()) { there.close(); there.remove(); error = QStringLiteral("There is no room to unpack this sound."); return false; }
    }
    return true;
}

void Player::chooseSound(const QString& id)
{
    if (id == chosen && wrong.isEmpty()) return;
    chosen = id; waiting = true; wrong.clear();
    QSettings().setValue("sound", id);
    emit soundChanged();
    const int mine = ++ticket;
    const double beats = bpm;
    // The destructor waits for this, so `this` outlives it.
    QThreadPool::globalInstance()->start([this, id, mine, beats] {
        QString error;
        auto patch = std::make_shared<std::unique_ptr<Patch>>();
        bool ok = fetch(id, error);
        if (ok)
        {
            QFile f(cache + QLatin1Char('/') + id + QStringLiteral("/instrument.txt"));
            if (f.open(QIODevice::ReadOnly | QIODevice::Text))
                while (ok && !f.atEnd())
                {
                    const QString line = QString::fromUtf8(f.readLine()).trimmed();
                    if (line.startsWith(QLatin1String("samples ")) || line.startsWith(QLatin1String("strum "))) ok = fetch(line.section(QLatin1Char(' '), 1), error);
                }
        }
        if (ok)
        {
            std::string why;
            auto inst = Instrument::load((cache + QLatin1Char('/') + id).toStdString(), AudioOut::kRate, why);
            if (inst)
            {
                auto p = std::make_unique<Patch>();
                p->instrument = inst;
                if (const auto& s = inst->space; s.preset >= 0)       // the room that belongs to the sound, as on the desktop
                {
                    p->space = std::make_unique<SpaceInsert>(AudioOut::kRate);
                    auto& fx = *p->space;
                    fx.setParam(SpaceInsert::pPreset, (float) s.preset); fx.setParam(SpaceInsert::pMix, s.mix);
                    if (s.echo > 0.0f)
                    {
                        fx.setParam(SpaceInsert::pEchoOn, 1.0f); fx.setParam(SpaceInsert::pSync, (float) s.echoSync); fx.setParam(SpaceInsert::pEcho, s.echo);
                        fx.setParam(SpaceInsert::pRepeats, 35.0f); fx.setParam(SpaceInsert::pPingPong, 1.0f);
                    }
                    fx.setTempo(beats);
                }
                *patch = std::move(p);
            }
            else error = QString::fromStdString(why);
        }
        QMetaObject::invokeMethod(this, [this, mine, patch, error] {
            if (mine != ticket) return;
            waiting = false; wrong = error;
            // .github/scripts/launch_check.sh looks for these lines on a simulated tablet.
            if (*patch) qInfo("MusicBrew: sound ready: %s", qPrintable(chosen)); else qWarning("MusicBrew: sound failed: %s", qPrintable(error));
            if (*patch) adopt(std::move(*patch));
            emit soundChanged();
        }, Qt::QueuedConnection);
    });
}

void Player::adopt(std::unique_ptr<Patch> patch)
{
    if (patch->space) patch->space->setTempo(bpm);
    next.store(patch.get(), std::memory_order_release);
    for (auto& p : patches) if (p.second == 0) p.second = std::max(1u, blocks.load());
    patches.emplace_back(std::move(patch), 0u);
    sweep();
    // Fingers that are down (or kept by Hold) go on in the new sound. With the arpeggiator on they do so by themselves.
    if (pattern == 0)
        QTimer::singleShot(60, this, [this] { if (pattern == 0) for (int n = 0; n < 128; ++n) if (loud[(size_t) n] > 0.0f) { voice.push((uint8_t) n, 0); send(n, loud[(size_t) n]); } });
}

// Throws away sounds the audio thread can no longer be playing: 40 blocks is past the short fade out of the old one.
void Player::sweep()
{
    const uint32_t now = blocks.load(std::memory_order_acquire);
    patches.erase(std::remove_if(patches.begin(), patches.end(), [&](const auto& p) { return p.second != 0 && now - p.second > 40 && p.first.get() != heard.load(); }), patches.end());
}

// ---------------- the arpeggiator ----------------

void Player::setArp(int p, int s, int o)
{
    pattern = std::clamp(p, 0, (int) Arp::kPatterns - 1); speed = std::clamp(s, 0, Arp::kSpeeds - 1); octaves = std::clamp(o, 1, 3);
    arpNow = pattern << 8 | speed << 4 | octaves;
    QSettings q; q.setValue("arp/pattern", pattern); q.setValue("arp/speed", speed); q.setValue("arp/octaves", octaves);
    emit arpChanged();
}

void Player::setTempo(int v)
{
    v = std::clamp(v, 40, 220);
    if (v == bpm) return;
    bpm = v; bpmNow = v;
    if (!patches.empty() && patches.back().first->space) patches.back().first->space->setTempo(v);
    QSettings().setValue("tempo", v);
    emit arpChanged();
}

// ---------------- the keys ----------------

void Player::send(int note, float velocity) { voice.push((uint8_t) note, velocity <= 0.0f ? 0 : (uint8_t) std::clamp((int) std::lround(velocity * 127.0f), 1, 127)); }

void Player::press(int note, double velocity)
{
    if (note < 0 || note > 127) return;
    const size_t n = (size_t) note;
    // Hold keeps a chord until the next one: the first finger of a new chord lets the old one go.
    if (holding && std::all_of(fingers.begin(), fingers.end(), [](int f) { return f == 0; }))
        for (size_t k = 0; k < 128; ++k) if (kept[k]) { kept[k] = false; loud[k] = 0.0f; send((int) k, 0.0f); }
    if (fingers[n]++ == 0) { kept[n] = false; loud[n] = (float) std::clamp(velocity, 0.05, 1.0); send(note, loud[n]); }
    emit heldChanged();
}

void Player::release(int note)
{
    if (note < 0 || note > 127) return;
    const size_t n = (size_t) note;
    if (fingers[n] == 0 || --fingers[n] > 0) return;
    if (holding) kept[n] = true; else { loud[n] = 0.0f; send(note, 0.0f); }
    emit heldChanged();
}

void Player::setHold(bool on)
{
    if (on == holding) return;
    holding = on;
    if (!on) for (size_t k = 0; k < 128; ++k) if (kept[k]) { kept[k] = false; loud[k] = 0.0f; send((int) k, 0.0f); }
    emit arpChanged(); emit heldChanged();
}

void Player::letGo()
{
    for (size_t k = 0; k < 128; ++k) { if (loud[k] > 0.0f) send((int) k, 0.0f); fingers[k] = 0; kept[k] = false; loud[k] = 0.0f; }
    emit heldChanged();
}

QVariantList Player::heldNotes() const
{
    QVariantList l;
    for (int n = 0; n < 128; ++n) if (loud[(size_t) n] > 0.0f) l.append(n);
    return l;
}

// ---------------- the audio thread ----------------

void Player::render(float* io, int frames) noexcept
{
    const AudioThread calm;
    const auto began = std::chrono::steady_clock::now();
    const int a = arpNow.load(std::memory_order_relaxed);
    Arp arp; arp.pattern = a >> 8; arp.speed = (a >> 4) & 15; arp.octaves = a & 15;
    const double beat = 60.0 * AudioOut::kRate / bpmNow.load(std::memory_order_relaxed);
    static constexpr int kChunk = 256;
    float l[kChunk], r[kChunk];
    for (int at = 0; at < frames; at += kChunk)
    {
        const int n = std::min(kChunk, frames - at);
        std::fill(l, l + n, 0.0f); std::fill(r, r + n, 0.0f);
        Patch* want = next.load(std::memory_order_acquire);
        if (want != playing && gain <= 0.0f) { playing = want; heard.store(want); }           // the old sound has faded: on to the new one
        if (playing)
        {
            voice.playNotes(*playing->instrument, none, arp, 0, n, false, beat, 0.0);
            voice.render(*playing->instrument, l, r, n, AudioOut::kRate);
            voice.finish.process(playing->instrument->finish, playing->instrument->id, l, r, n, AudioOut::kRate);
            if (playing->space) playing->space->process(l, r, n);
        }
        const float to = playing && playing == want ? 1.0f : 0.0f;
        for (int i = 0; i < n; ++i)
        {
            gain += std::clamp(to - gain, -1.0f / 480.0f, 1.0f / 480.0f);     // ten milliseconds
            // Louder than in a song, where there is room left for the other tracks; what would clip is rounded off.
            auto round = [](float x) { x *= 1.8f; const float m = std::fabs(x); return m < 0.7f ? x : std::copysign(0.7f + 0.28f * std::tanh((m - 0.7f) / 0.28f), x); };
            io[2 * (at + i)] = round(l[i]) * gain; io[2 * (at + i) + 1] = round(r[i]) * gain;
        }
        if (gain < 1e-6f) gain = 0.0f;
    }
    blocks.fetch_add(1, std::memory_order_release);
    const float took = (float) (std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count() * AudioOut::kRate / std::max(1, frames));
    const float was = load.load(std::memory_order_relaxed);
    load.store(took > was ? 0.8f * was + 0.2f * took : was + 0.002f * (took - was), std::memory_order_relaxed);
}
