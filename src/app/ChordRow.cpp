// MusicBrew - the chord row: choosing, stretching, copying and hearing the song's chords. The rules are in engine/Chords.hpp.
#include "AppController.hpp"
#include <QJsonObject>

using musicbrew::Chord;

// Chords are spelt the way their key is written: G♯m in B major, A♭ in E♭ major.
static QString named(int root, int kind, musicbrew::SongKey key)
{
    static const char* const plain[12] = { "C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B" };
    static const char* const sharp[12] = { "C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B" };
    static const char* const flat[12] = { "C", "D♭", "D", "E♭", "E", "F", "G♭", "G", "A♭", "A", "B♭", "B" };
    const int home = key.minor ? (key.root + 3) % 12 : key.root;                       // the major key with the same notes
    const bool sharps = home == 7 || home == 2 || home == 9 || home == 4 || home == 11 || home == 6;
    return QString::fromUtf8((home == 0 ? plain : sharps ? sharp : flat)[((root % 12) + 12) % 12]) + QString::fromUtf8(musicbrew::chordKind(kind).suffix);
}
static QString namedKey(musicbrew::SongKey k) { return named(k.root, 0, k) + (k.minor ? QStringLiteral(" minor") : QStringLiteral(" major")); }

QVariantList AppController::chords() const
{
    QVariantList out;
    const auto key = chordKey();
    for (const auto& c : session.chords) out << QVariantMap { { "beat", c.beat }, { "length", c.length }, { "root", c.root }, { "kind", c.kind }, { "name", named(c.root, c.kind, key) } };
    return out;
}

musicbrew::SongKey AppController::chordKey() const
{
    return session.keyRoot >= 0 ? musicbrew::SongKey { session.keyRoot, session.keyMinor } : musicbrew::keyOfChords(session.chords);
}

QString AppController::chordKeyName() const { return namedKey(chordKey()); }

QVariantList AppController::fittingChords() const
{
    QVariantList out;
    const auto key = chordKey();
    for (const auto& [root, kind] : musicbrew::chordsOfKey(key)) out << QVariantMap { { "root", root }, { "kind", kind }, { "name", named(root, kind, key) } };
    return out;
}

QStringList AppController::chordRoots() const { QStringList out; const auto key = chordKey(); for (int r = 0; r < 12; ++r) out << named(r, 0, key); return out; }
QStringList AppController::chordKinds() const { QStringList out; for (int k = 0; k < musicbrew::kChordKinds; ++k) out << QString::fromUtf8(musicbrew::chordKind(k).label); return out; }

void AppController::setChordsShown(bool on)
{
    if (on == chordsOn) return;
    chordsOn = on;
    markChanged();
    if (on) bringChordVoice();
    emit chordsShownChanged();
}

// After any change to the row. The engine only hears of it when the song has become longer or shorter.
void AppController::chordsEdited()
{
    if (std::fabs(session.lengthBeats(engine.sampleRate()) - songLength) > 1e-6) sessionChanged(); else markChanged();
    emit chordsChanged();
}

void AppController::setChord(double beat, double length, int root, int kind)
{
    if (taking || exporting || beat < 0.0) return;
    const int at = musicbrew::chordAt(session.chords, beat);
    if (at >= 0 && std::fabs(session.chords[(size_t) at].beat - beat) < 1e-6) length = session.chords[(size_t) at].length;      // changed, not moved
    hearChord(root, kind);
    Chord c { beat, length, root, kind };
    if (at >= 0 && session.chords[(size_t) at] == c) return;
    remember(QStringLiteral("chord %1").arg(beat));
    musicbrew::putChord(session.chords, c);
    chordsEdited();
}

void AppController::setChordLength(double beat, double length)
{
    if (taking || exporting) return;
    const int at = musicbrew::chordAt(session.chords, beat);
    if (at < 0 || std::fabs(session.chords[(size_t) at].length - length) < 1e-6) return;
    remember();
    Chord c = session.chords[(size_t) at];
    session.chords.erase(session.chords.begin() + at);
    c.length = length;
    musicbrew::putChord(session.chords, c);
    chordsEdited();
}

void AppController::removeChords(double from, double to)
{
    if (taking || exporting || musicbrew::cutOut(session.chords, from, to).empty()) return;
    remember();
    musicbrew::clearChords(session.chords, from, to);
    chordsEdited();
}

void AppController::copyChords(double from, double to)
{
    if (to - from < 0.25) return;
    chordClip = musicbrew::cutOut(session.chords, from, to);
    chordClipLength = to - from;
    if (chordClip.empty()) { chordClipLength = 0.0; say(QStringLiteral("There are no chords in those bars.")); }
    else say(QStringLiteral("Copied the chords of %1. Tap the bar where they should go, then Paste.").arg(barsText(chordClipLength)));
    emit chordsChanged();
}

QString AppController::barsText(double beats) { return std::fabs(beats - 4.0) < 1e-6 ? QStringLiteral("1 bar") : QStringLiteral("%1 bars").arg(beats / 4.0); }

void AppController::pasteChords(double at)
{
    if (taking || exporting || chordClip.empty() || at < 0.0) return;
    remember();
    musicbrew::layChords(session.chords, chordClip, at, chordClipLength);
    chordsEdited();
    say(QStringLiteral("Pasted %1 of chords from bar %2.").arg(barsText(chordClipLength)).arg((int) std::floor(at / 4.0 + 1e-6) + 1));
}

// ---- ready-made chords ----

// Opens the list for a place in the song. What the row holds now is kept, so each one tried replaces the one before.
void AppController::openReadyMade(double at)
{
    if (at < 0.0)        // the first bar without a chord
        for (at = 0.0; !musicbrew::cutOut(session.chords, at, at + 4.0).empty();) at += 4.0;
    readyAt = at; readyBase = session.chords; readyKey = chordKey(); readyNow = -1; readyKept = false;
    readyOrder.clear();
    const auto& all = musicbrew::progressions();
    for (int same = 1; same >= 0; --same) for (int i = 0; i < (int) all.size(); ++i) if ((all[(size_t) i].minor == readyKey.minor) == (same == 1)) readyOrder.push_back(i);
    emit readyMadeChanged();
}

QVariantList AppController::readyMade() const
{
    QVariantList out;
    for (int i : readyOrder)
    {
        const auto& p = musicbrew::progressions()[(size_t) i];
        QStringList names;
        for (const auto& c : musicbrew::inKey(p, readyKey)) for (double b = 0.0; b < c.length - 1e-6; b += 4.0) names << named(c.root, c.kind, readyKey);
        out << QVariantMap { { "name", names.join(QStringLiteral("   ")) }, { "about", QString::fromUtf8(p.mood) } };
    }
    return out;
}

QString AppController::readyMadeTitle() const { return QStringLiteral("%1, from bar %2").arg(namedKey(readyKey)).arg((int) std::floor(readyAt / 4.0 + 1e-6) + 1); }

void AppController::pickReadyMade(int index)
{
    if (taking || exporting || index < 0 || index >= (int) readyOrder.size()) return;
    const auto& p = musicbrew::progressions()[(size_t) readyOrder[(size_t) index]];
    const auto part = musicbrew::inKey(p, readyKey);
    if (!readyKept) { remember(); readyKept = true; }
    session.chords = readyBase;
    musicbrew::layChords(session.chords, part, readyAt, 4.0 * (double) p.bars.size());
    readyNow = index;
    chordsEdited();
    emit readyMadeChanged();
    chordQueue.clear();
    for (const auto& c : part) chordQueue.push_back({ c.root, c.kind });
    playQueuedChord();
}

// ---- as notes ----

// A new track, or the selected instrument track with these notes in place of its own. A clip for each stretch without
// a gap, cut where a section starts, so a verse can be moved or copied by itself.
void AppController::putChordsOnTrack(int style, bool replace)
{
    if (taking || exporting) return;
    if (session.chords.empty()) { say(QStringLiteral("Choose some chords first: tap a + in the chord row.")); return; }
    musicbrew::Track* onto = replace ? instrumentTrack() : nullptr;
    if (replace && !onto) return;
    if (!replace && session.tracks.size() >= 32) { say(QStringLiteral("A song holds 32 tracks at most. Select an instrument track to put the chords on.")); return; }
    if (replace) remember();
    else
    {
        const size_t before = session.tracks.size();
        addInstrument(style == musicbrew::kBassNotes ? QStringLiteral("bass") : QStringLiteral("piano"));       // remembers the song for Undo
        if (session.tracks.size() == before) return;
        onto = &session.tracks.back();
    }
    std::vector<double> cuts;
    for (size_t i = 0; i < session.chords.size(); ++i) if (i == 0 || session.chords[i].beat > session.chords[i - 1].end() + 1e-6) cuts.push_back(session.chords[i].beat);
    for (const auto& s : session.sections) if (s.startBar > 0) cuts.push_back(4.0 * s.startBar);
    cuts.push_back(session.chords.back().end());
    std::sort(cuts.begin(), cuts.end());
    onto->noteRegions.clear();
    if (style != musicbrew::kLong) onto->arp.pattern = musicbrew::Arp::Off;       // these have their own rhythm
    std::vector<musicbrew::NoteRegion> clips;
    musicbrew::Chords whole;                                                      // the chords, cut where the clips are, so no note runs out of one
    for (size_t i = 0; i + 1 < cuts.size(); ++i)
    {
        const auto part = musicbrew::cutOut(session.chords, cuts[i], cuts[i + 1]);
        if (part.empty()) continue;
        for (Chord c : part) { c.beat += cuts[i]; whole.push_back(c); }
        musicbrew::NoteRegion r;
        r.name = onto->name; r.startBeat = session.gridOffset + cuts[i]; r.lengthBeats = part.back().end();
        clips.push_back(std::move(r));
    }
    size_t at = 0;
    for (const auto& n : musicbrew::chordsAsNotes(whole, style))
    {
        while (at + 1 < clips.size() && session.gridOffset + n.beat >= clips[at + 1].startBeat - 1e-6) ++at;
        clips[at].notes.push_back({ session.gridOffset + n.beat - clips[at].startBeat, n.length, n.pitch, n.velocity });
    }
    onto->noteRegions = std::move(clips);
    const QString name = QString::fromStdString(onto->name);
    sessionChanged();
    emit effectChanged();
    say(QStringLiteral("The chords are on “%1”. Click its name below for another sound, or double-click a clip to change the notes.").arg(name));
}

// ---- hearing a chord ----

// The piano is read in the background the first time the row is shown, so the first tap does not hold the screen up.
void AppController::bringChordVoice()
{
    if (session.chordVoice || chordLoading) return;
    if (loading) { QTimer::singleShot(500, this, &AppController::bringChordVoice); return; }      // the song's own sounds first
    if (auto it = instruments.find(QStringLiteral("piano")); it != instruments.end()) { useChordVoice(it->second); return; }
    chordLoading = true;
    if (chordLoader.joinable()) chordLoader.join();
    chordLoader = std::thread([this, rate = engine.sampleRate()] {
        std::string error;
        auto piano = readSound(QStringLiteral("piano"), rate, error);
        QMetaObject::invokeMethod(this, [this, piano] {
            chordLoading = false;
            if (!piano) return;
            instruments.try_emplace(QStringLiteral("piano"), piano);
            useChordVoice(piano);
        }, Qt::QueuedConnection);
    });
}

void AppController::useChordVoice(const std::shared_ptr<const musicbrew::Instrument>& piano)
{
    session.chordVoice = piano;
    session.chordKeys = std::make_shared<musicbrew::InstrumentShared>();
    if (!exporting) engine.publish(session.makeSnapshot(engine.sampleRate()));
    playQueuedChord();       // one tapped while the piano was on its way
}

void AppController::hearChord(int root, int kind)
{
    chordQueue.assign(1, { root, kind });
    bringChordVoice();
    playQueuedChord();
}

void AppController::hushChord()
{
    if (session.chordKeys) for (int n : chordDown) session.chordKeys->push((uint8_t) n, 0);
    chordDown.clear();
}

void AppController::playQueuedChord()
{
    if (!session.chordKeys || exporting || taking) return;
    hushChord();
    chordTimer.stop();
    if (chordQueue.empty()) return;
    const auto [root, kind] = chordQueue.front();
    chordQueue.erase(chordQueue.begin());
    chordDown = musicbrew::chordNotes(root, kind);
    for (int n : chordDown) session.chordKeys->push((uint8_t) n, 78);
    chordTimer.start(chordQueue.empty() ? 1100 : 600);       // then the next one, or silence
}

// ---- in the song file ----

QJsonArray AppController::chordsToJson() const
{
    QJsonArray out;
    for (const auto& c : session.chords) out.append(QJsonObject { { "beat", c.beat }, { "length", c.length }, { "root", c.root }, { "kind", QString::fromUtf8(musicbrew::chordKind(c.kind).id) } });
    return out;
}

void AppController::chordsFromJson(const QJsonObject& root)
{
    session.chords.clear();
    for (const auto& v : root.value("chords").toArray())
    {
        const QJsonObject o = v.toObject();
        const int kind = musicbrew::chordKindFromId(o.value("kind").toString().toStdString());
        const double beat = o.value("beat").toDouble(-1.0), length = o.value("length").toDouble(4.0);
        if (kind < 0 || !(beat >= 0.0 && beat < 40000.0) || !(length > 0.0 && length <= 4000.0)) continue;
        musicbrew::putChord(session.chords, { beat, length, o.value("root").toInt(0), kind });
    }
    chordsOn = root.value("chordsShown").toBool(!session.chords.empty());
    if (chordsOn) bringChordVoice();
    emit chordsChanged(); emit chordsShownChanged();
}
