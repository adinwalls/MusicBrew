// MusicBrew - the bridge between the QML interface and the engine.
#pragma once

#include "../audio/PipeWireOutput.hpp"
#include "../audio/MidiInput.hpp"
#include "../engine/Session.hpp"
#include "../engine/VoxInsert.hpp"
#include "Dropbox.hpp"
#include "SunoInbox.hpp"
#include "../engine/TrackEffects.hpp"
#include "../engine/Amp.hpp"
#include <atomic>
#include <QFileInfo>
#include <QJsonArray>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <functional>
#include <utility>
#include <map>
#include <memory>
#include <map>
#include <algorithm>
#include <thread>
#include <chrono>
#include <mutex>

class AppController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playingChanged)
    // 0: not recording, 1: counting in, 2: recording
    Q_PROPERTY(int recordState READ recordState NOTIFY tick)
    Q_PROPERTY(double inputLevel READ inputLevel NOTIFY tick)
    Q_PROPERTY(int recordTrack READ recordTrack NOTIFY tick)
    Q_PROPERTY(double recordStartBeat READ recordStartBeat NOTIFY tick)
    // The effect rack of the selected audio track. For now one built-in effect: VoxBrew.
    Q_PROPERTY(bool effectsShown READ effectsShown NOTIFY effectChanged)        // an audio track is selected
    Q_PROPERTY(QVariantMap effect READ effect NOTIFY effectChanged)             // {} or {type, name, enabled, values[]}
    Q_PROPERTY(QVariantList effectSpecs READ effectSpecs CONSTANT)              // [{name, min, max, def, unit, kind}] by parameter number
    Q_PROPERTY(QStringList effectPresets READ effectPresets CONSTANT)
    Q_PROPERTY(QString effectReadout READ effectReadout NOTIFY tick)
    // The rack: every effect a track can have, in the order the sound passes through them:
    // [{type, name, role, about, present, enabled, knobs: [{name, min, max, def, unit, value}]}]
    Q_PROPERTY(QVariantList rack READ rack NOTIFY effectChanged)
    Q_PROPERTY(QVariantMap rackValues READ rackValues NOTIFY rackValuesChanged)   // {type: [value of each knob]}: all that changes while one is turned
    // Other people's plugins (LV2): up to four on each track and four on the master. A "target" is 0 for the
    // selected track and 1 for the master; 2 is the instrument plugin that plays the selected instrument track
    // (its one slot is 0), and 3 is the list of MIDI files to import (that sheet only chooses).
    Q_PROPERTY(QVariantList trackPlugins READ trackPlugins NOTIFY pluginsChanged)      // [{slot, name, enabled, hasWindow, open}]
    Q_PROPERTY(QVariantList masterPlugins READ masterPlugins NOTIFY pluginsChanged)
    Q_PROPERTY(QVariantMap pluginSheet READ pluginSheet NOTIFY pluginsChanged)         // {} | {mode: "choose", target, onto, list[]} | {mode: "knobs", target, slot, name, knobs[]}
    Q_PROPERTY(QVariantList pluginValues READ pluginValues NOTIFY pluginValuesChanged) // where the knobs in the sheet stand
    Q_PROPERTY(QVariantMap levelCurve READ levelCurve NOTIFY effectChanged)   // LevelBrew's picture: {seconds, level[], ride[]}
    Q_PROPERTY(QString tuneReadout READ tuneReadout NOTIFY tick)              // the note TuneBrew is pulling to, and how far off it was sung
    Q_PROPERTY(double rideDb READ rideDb NOTIFY tick)                         // what LevelBrew is doing right now
    Q_PROPERTY(double ampHeat READ ampHeat NOTIFY tick)                       // how hard AmpBrew is being pushed, 0 to 1
    Q_PROPERTY(double ampHeatGuitar READ ampHeatGuitar NOTIFY tick)           // the same for AmpBrew's guitar amp alone
    Q_PROPERTY(double ampHeatBass READ ampHeatBass NOTIFY tick)               // and its bass amp
    Q_PROPERTY(double compDb READ compDb NOTIFY tick)                         // the compressor's gain reduction            // what is being sung and what the voices sing
    // The mixer's master section.
    Q_PROPERTY(bool analog READ analog WRITE setAnalog NOTIFY mixerChanged)
    Q_PROPERTY(double masterTape READ masterTape WRITE setMasterTape NOTIFY mixerChanged)
    Q_PROPERTY(double masterDrive READ masterDrive WRITE setMasterDrive NOTIFY mixerChanged)
    Q_PROPERTY(double masterLoud READ masterLoud WRITE setMasterLoud NOTIFY mixerChanged)   // 0..1: up to 12 dB into the limiter
    Q_PROPERTY(double masterLimited READ masterLimited NOTIFY tick)      // dB the limiter is holding the peaks back by
    Q_PROPERTY(double masterHeat READ masterHeat NOTIFY tick)            // estimated distortion, percent
    Q_PROPERTY(QVariantList trackHeats READ trackHeats NOTIFY tick)
    Q_PROPERTY(double spaceReturn READ spaceReturn WRITE setSpaceReturn NOTIFY mixerChanged)
    Q_PROPERTY(int spacePreset READ spacePreset WRITE setSpacePreset NOTIFY mixerChanged)
    Q_PROPERTY(QVariantList spacePresets READ spacePresets CONSTANT)   // [{name, space, setting, use}]
    Q_PROPERTY(double tempo READ tempo WRITE setTempo NOTIFY tempoChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(double positionBeats READ positionBeats NOTIFY tick)
    Q_PROPERTY(QString positionText READ positionText NOTIFY tick)
    Q_PROPERTY(double levelLeft READ levelLeft NOTIFY tick)
    Q_PROPERTY(double levelRight READ levelRight NOTIFY tick)
    Q_PROPERTY(QString audioStatus READ audioStatus NOTIFY tick)
    Q_PROPERTY(bool audioOk READ audioOk NOTIFY tick)
    Q_PROPERTY(bool metronome READ metronome WRITE setMetronome NOTIFY metronomeChanged)
    // "tracks" changes with every move of a fader, so it stays light: the clips (with their waveforms) are in "lanes",
    // which only changes when the song itself does.
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY tracksChanged)
    Q_PROPERTY(QVariantList lanes READ lanes NOTIFY lanesChanged)               // per track, its clips
    Q_PROPERTY(QVariantList laneStamps READ laneStamps NOTIFY laneStampsChanged)
    Q_PROPERTY(bool canShare READ canShare NOTIFY messageChanged)
    Q_PROPERTY(QString offer READ offer NOTIFY messageChanged)                   // a button beside the message on the status line
    Q_PROPERTY(bool justExported READ justExported NOTIFY messageChanged)        // the message on the status line is about an export
    Q_PROPERTY(double songBeats READ songBeats NOTIFY lanesChanged)
    Q_PROPERTY(double punchStart READ punchStart NOTIFY punchChanged)   // beats; -1: no punch range
    Q_PROPERTY(double punchEnd READ punchEnd NOTIFY punchChanged)
    Q_PROPERTY(double gridOffset READ gridOffset NOTIFY lanesChanged)
    Q_PROPERTY(QString songKey READ songKey NOTIFY keyChanged)             // "A minor", or empty if not known
    Q_PROPERTY(QString songKeyShort READ songKeyShort NOTIFY keyChanged)   // "A min"
    // The chord row above the tracks. Beats are counted from the first bar line.
    Q_PROPERTY(bool chordsShown READ chordsShown WRITE setChordsShown NOTIFY chordsShownChanged)
    Q_PROPERTY(QVariantList chords READ chords NOTIFY fittingChordsChanged)              // [{beat, length, root, kind, name}]
    Q_PROPERTY(QVariantList fittingChords READ fittingChords NOTIFY fittingChordsChanged)    // the chords of the song's key: [{root, kind, name}]
    Q_PROPERTY(QString chordKeyName READ chordKeyName NOTIFY fittingChordsChanged)
    Q_PROPERTY(QStringList chordRoots READ chordRoots NOTIFY fittingChordsChanged)
    Q_PROPERTY(QStringList chordKinds READ chordKinds CONSTANT)
    Q_PROPERTY(double copiedChordBeats READ copiedChordBeats NOTIFY chordsChanged)          // how long the copied chords are (0: none)
    Q_PROPERTY(QVariantList readyMade READ readyMade NOTIFY readyMadeChanged)     // progressions in the song's key: [{name, about}]
    Q_PROPERTY(int readyMadeNow READ readyMadeNow NOTIFY readyMadeChanged)
    Q_PROPERTY(QString readyMadeTitle READ readyMadeTitle NOTIFY readyMadeChanged)
    Q_PROPERTY(QStringList keyChoices READ keyChoices NOTIFY keyChanged)   // every key the song might be, most likely first
    Q_PROPERTY(bool snap READ snap WRITE setSnap NOTIFY snapChanged)
    Q_PROPERTY(QVariantList trackLevels READ trackLevels NOTIFY tick)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    Q_PROPERTY(int selectedTrack READ selectedTrack WRITE setSelectedTrack NOTIFY selectedTrackChanged)
    Q_PROPERTY(QVariantList kitLevels READ kitLevels NOTIFY tick)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool tablet READ tablet CONSTANT)                 // the Android app: no plugins, recording or folders to choose there
    // Songs are folders named <name>.musicbrew in the user's Music/MusicBrew folder.
    Q_PROPERTY(QString songName READ songName NOTIFY songChanged)       // empty: not saved yet
    Q_PROPERTY(bool modified READ modified NOTIFY songChanged)
    Q_PROPERTY(QString version READ version CONSTANT)
    // Where recording comes from: the inputs the system offers ("System default" first) and which is chosen.
    Q_PROPERTY(QStringList inputNames READ inputNames NOTIFY inputsChanged)
    Q_PROPERTY(int inputIndex READ inputIndex WRITE setInputIndex NOTIFY inputsChanged)
    Q_PROPERTY(bool inputOpen READ inputOpen NOTIFY inputsChanged)
    Q_PROPERTY(bool liningUp READ liningUp NOTIFY inputsChanged)
    Q_PROPERTY(QString lineUpText READ lineUpText NOTIFY inputsChanged)
    Q_PROPERTY(bool inputListening READ inputListening WRITE setInputListening NOTIFY inputsChanged)   // keep the input open to show its level
    Q_PROPERTY(int buffer READ buffer WRITE setBuffer NOTIFY bufferChanged)   // audio buffer in frames: 256, 512, 1024 or 2048
    Q_PROPERTY(QObject* updates READ updates CONSTANT)                    // looking for a newer MusicBrew and installing it
    Q_PROPERTY(QObject* dropbox READ dropbox CONSTANT)                    // sign-in, folder and sync status, for the settings page
    Q_PROPERTY(QObject* suno READ suno CONSTANT)                          // Suno downloads waiting to come in, and the card that offers them
    Q_PROPERTY(QVariantList songs READ songs NOTIFY songsChanged)       // [{name, path, when}], newest first
    Q_PROPERTY(QString songsFolder READ songsFolder NOTIFY songsFolderChanged)        // where songs are saved and listed from
    Q_PROPERTY(QString songsFolderShown READ songsFolderShown NOTIFY songsFolderChanged)   // the same, with ~ for the home folder
    Q_PROPERTY(bool songsFolderChosen READ songsFolderChosen NOTIFY songsFolderChanged)    // false until the user has picked one
    // Exports also go to the MusicBrew folder in the Dropbox folder on this computer, when there is one.
    Q_PROPERTY(bool exportsToDropbox READ exportsToDropbox WRITE setExportsToDropbox NOTIFY exportsToDropboxChanged)
    Q_PROPERTY(QString dropboxExportsShown READ dropboxExportsShown NOTIFY exportsToDropboxChanged)   // "" when there is no Dropbox folder here
    Q_PROPERTY(QVariantList versions READ versions NOTIFY songChanged)  // every save of the open song: [{file, when, detail, current}], newest first
    // The Drummer editor, for the selected track when it is a Drummer track.
    Q_PROPERTY(bool drummerShown READ drummerShown NOTIFY drummerChanged)
    Q_PROPERTY(QVariantList drummers READ drummers NOTIFY drummerChanged)
    Q_PROPERTY(QVariantList moodList READ moodList NOTIFY drummerChanged)   // [{name, count}]: the moods the chosen drummer has, and how many grooves in each; first "", all of them
    Q_PROPERTY(QString moodFilter READ moodFilter WRITE setMoodFilter NOTIFY drummerChanged)
    Q_PROPERTY(int drummer READ drummer NOTIFY drummerChanged)
    Q_PROPERTY(QVariantList grooves READ grooves NOTIFY drummerChanged)
    Q_PROPERTY(int groove READ groove NOTIFY drummerChanged)
    Q_PROPERTY(QVariantList sections READ sections NOTIFY lanesChanged)
    Q_PROPERTY(int sectionIndex READ sectionIndex NOTIFY drummerChanged)
    Q_PROPERTY(double drumLoudness READ drumLoudness NOTIFY feelChanged)
    Q_PROPERTY(double drumComplexity READ drumComplexity NOTIFY feelChanged)
    Q_PROPERTY(bool drumPercussion READ drumPercussion WRITE setDrumPercussion NOTIFY drummerChanged)
    Q_PROPERTY(QString percussionName READ percussionName NOTIFY drummerChanged)
    Q_PROPERTY(QString grooveTitle READ grooveTitle NOTIFY drummerChanged)
    Q_PROPERTY(QString grooveStyle READ grooveStyle NOTIFY drummerChanged)   // "rock", "hip-hop" or "pop"
    Q_PROPERTY(QStringList kitNames READ kitNames CONSTANT)                 // the kits a Drummer can play
    Q_PROPERTY(QVariantList kitList READ kitList CONSTANT)                  // the same with a line about each: [{name, about}]
    Q_PROPERTY(int drumKit READ drumKit WRITE setDrumKit NOTIFY drummerChanged)
    Q_PROPERTY(double drumFills READ drumFills WRITE setDrumFills NOTIFY feelChanged)
    Q_PROPERTY(double drumSwing READ drumSwing WRITE setDrumSwing NOTIFY feelChanged)
    Q_PROPERTY(int drumTime READ drumTime WRITE setDrumTime NOTIFY drummerChanged)   // -1 half, 0 normal, 1 double
    Q_PROPERTY(QVariantList drumTimes READ drumTimes NOTIFY drummerChanged)          // the same, for each section
    Q_PROPERTY(int grooveNumber READ grooveNumber NOTIFY drummerChanged)   // 1-based place in the filtered list (0: not in it)
    Q_PROPERTY(int grooveCount READ grooveCount NOTIFY drummerChanged)
    Q_PROPERTY(bool instrumentShown READ instrumentShown NOTIFY effectChanged)   // an instrument track is selected
    Q_PROPERTY(QVariantList instrumentSounds READ instrumentSounds CONSTANT)              // our own sounds: id, group, name, about
    Q_PROPERTY(QString instrumentSound READ instrumentSound NOTIFY effectChanged)         // the one the selected track plays ("": a plugin)
    Q_PROPERTY(int arpPattern READ arpPattern NOTIFY effectChanged)      // the arpeggiator of the selected instrument track; 0: off
    Q_PROPERTY(int arpSpeed READ arpSpeed NOTIFY effectChanged)
    Q_PROPERTY(int arpOctaves READ arpOctaves NOTIFY effectChanged)
    Q_PROPERTY(int instrumentLow READ instrumentLow NOTIFY effectChanged)                 // the C its keyboard starts on
    Q_PROPERTY(QString instrumentPlugin READ instrumentPlugin NOTIFY effectChanged)       // the plugin that plays it instead ("": none)
    Q_PROPERTY(QString midiStatus READ midiStatus NOTIFY midiChanged)            // which MIDI keyboards are being listened to
    Q_PROPERTY(QVariantList heldNotes READ heldNotes NOTIFY heldNotesChanged)    // the keys held down right now
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY darkChanged)
    Q_PROPERTY(bool clipCopied READ clipCopied NOTIFY clipCopiedChanged)      // there is something to paste
    Q_PROPERTY(bool touch READ touch WRITE setTouch NOTIFY touchChanged)

public:
    explicit AppController(bool startAudio, QObject* parent = nullptr);
    ~AppController() override;

    bool playing() const { return engine.isPlaying(); }
    void setPlaying(bool p);
    bool effectsShown() const;
    QVariantMap effect() const;
    QVariantList effectSpecs() const;
    QStringList effectPresets() const;
    QString effectReadout() const;
    QVariantList rack() const;
    QVariantMap rackValues() const;
    QVariantMap levelCurve() const;
    QString tuneReadout() const;
    double rideDb() const { return rideNow; }
    double compDb() const { return compNow; }
    double ampHeat() const { return heatNow; }
    double ampHeatGuitar() const { return heatGuitar; }
    double ampHeatBass() const { return heatBass; }
    int recordState() const { return engine.isCountingIn() ? 1 : (engine.isRecording() || (taking && engine.isRecordArmed())) ? 2 : 0; }
    double inputLevel() const { return inLevel; }
    int recordTrack() const { return taking ? takeTrack : -1; }
    double recordStartBeat() const { return engine.recordStart() < 0 ? 0.0 : (double) engine.recordStart() / engine.samplesPerBeat(); }
    bool analog() const { return engine.analog.load(); }
    void setAnalog(bool on);
    double masterTape() const { return engine.masterTape.load(); }
    void setMasterTape(double v);
    double masterDrive() const { return engine.masterDrive.load(); }
    void setMasterDrive(double v);
    double masterHeat() const { return mHeat; }
    double masterLoud() const { return engine.masterLoud.load(); }
    void setMasterLoud(double v);
    double masterLimited() const { return mLimited; }
    QVariantList trackHeats() const { return heats; }
    double spaceReturn() const { return engine.spaceReturn.load(); }
    void setSpaceReturn(double v);
    int spacePreset() const { return engine.spacePreset.load(); }
    void setSpacePreset(int index);
    QVariantList spacePresets() const;
    double tempo() const { return session.tempo; }
    void setTempo(double bpm);
    double volume() const { return engine.getVolume(); }
    void setVolume(double v);
    double positionBeats() const { return output.heardBeats(); }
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
    QVariantList trackPlugins() const { return pluginList(0); }
    QVariantList masterPlugins() const { return pluginList(1); }
    QVariantMap pluginSheet() const { return sheet; }
    QVariantList pluginValues() const;
    QVariantList lanes() const { return laneList; }
    // One track's clips, and a number for each track that changes only when they do: a waveform is only drawn again when it is another one.
    Q_INVOKABLE QVariant lane(int track) const { return track >= 0 && track < laneList.size() ? laneList[track] : QVariant(QVariantList()); }
    QVariantList laneStamps() const { return stampList; }
    QVariantList trackLevels() const { return levels; }
    QString message() const { return msg; }
    int selectedTrack() const { return selected; }
    void setSelectedTrack(int index);
    QVariantList kitLevels() const { return kitLevelList; }   // the selected drum track's five kit channels
    bool busy() const { return loading; }
    static constexpr bool tablet()
    {
#if defined(MB_TABLET)
        return true;
#else
        return false;
#endif
    }
    void checkUp();                              // opens, saves, plays and exports the demo, and says in the log how it went (the Android check)
    void finishLoading();                        // waits for a song or kit that is being loaded (command line and tests)
    bool takingNotes() const { return taking && noteTaking; }
    // Tablet, for the instrument to play (android/PlayScreen.qml).
    void keepSound(const QString& id, std::shared_ptr<const musicbrew::Instrument> sound);
    Q_INVOKABLE void trySound(const QString& id);
    Q_INVOKABLE void allowMicrophone();
    // Tablet: plays a few clicks through the speaker, hears them with the microphone, and remembers how late they arrive on
    // top of what Android says, for every take after it.
    Q_INVOKABLE void lineUp();
    bool liningUp() const { return lining; }
    QString lineUpText() const { return lineUpSaid; }
    Q_INVOKABLE void awake(bool front);                      // tablet: the app came to the front, or left it
    Q_INVOKABLE void bringSong(const QUrl& from);     // tablet: a .zip or folder with a song in it joins the songs, and opens
    Q_INVOKABLE void tryDemo();
    QString songName() const { return name; }
    bool modified() const { return dirty; }
    QVariantList songs() const;
    QString songsFolder() const { return songsDir; }
    QString songsFolderShown() const { return shownPath(songsDir); }
    bool songsFolderChosen() const;
    Q_INVOKABLE bool setSongsFolder(const QString& path);       // from now on songs are saved in, and listed from, this folder
    Q_INVOKABLE QVariantList folderChoices() const;             // the usual places: [{name, path, note}]
    Q_INVOKABLE QStringList foldersIn(const QString& path) const;
    Q_INVOKABLE QString folderAbove(const QString& path) const;
    Q_INVOKABLE QString makeFolderIn(const QString& path, const QString& name);   // returns the new folder, or empty
    Q_INVOKABLE QString shownPath(const QString& path) const;
    QVariantList versions() const;

    bool drummerShown() const { return drummerTrack() != nullptr; }
    QVariantList drummers() const;
    QVariantList moodList() const;
    QString moodFilter() const;
    void setMoodFilter(const QString& m);
    int drummer() const;
    QVariantList grooves() const;
    int groove() const { auto* t = drummerTrack(); return t ? t->groove : -1; }
    double drumLoudness() const { auto* t = drummerTrack(); const int sec = sectionIndex(); return !t ? 0.5 : sec >= 0 && sec < (int) t->sectionFeel.size() ? t->sectionFeel[(size_t) sec].first : t->loudness; }
    double drumComplexity() const { auto* t = drummerTrack(); const int sec = sectionIndex(); return !t ? 0.5 : sec >= 0 && sec < (int) t->sectionFeel.size() ? t->sectionFeel[(size_t) sec].second : t->complexity; }
    // Sections of the song (verse, chorus...): [{name, startBar, bars}], and which one the playhead is in (-1: none).
    QVariantList sections() const;
    int sectionIndex() const;
    Q_INVOKABLE void splitSection();            // a new section from the playhead's bar
    Q_INVOKABLE void renameSection(int step);   // the playhead's section: next or previous name
    Q_INVOKABLE void removeSection();           // join the playhead's section to the one before
    bool drumPercussion() const { auto* t = drummerTrack(); return t && t->percussion; }
    void setDrumPercussion(bool on);
    QString percussionName() const;   // "Shaker", "Cabasa" or "Tambourine" for the selected Drummer track
    QString grooveTitle() const;
    QString grooveStyle() const;
    QStringList kitNames() const;
    QVariantList kitList() const;
    int drumKit() const;
    void setDrumKit(int index);
    Q_INVOKABLE void randomDrummer();      // a player, a groove and a kit picked at random (one step to undo)
    double drumFills() const { auto* t = drummerTrack(); return t ? t->style.fills : 0.5; }
    double drumSwing() const { auto* t = drummerTrack(); return t ? t->style.swing : 0.0; }
    int drumTime() const { auto* t = drummerTrack(); return t ? t->style.time : 0; }
    void setDrumFills(double v);
    void setDrumSwing(double v);
    void setDrumTime(int v);
    QVariantList drumTimes() const;
    // Half (-1), normal (0) or double (1) time in one section of the selected Drummer track (-1: the whole track).
    Q_INVOKABLE void setDrumTimeIn(int v, int section);
    // The drummer's notes, to write in. Beats are counted from bar 1. Changing anything in a section makes the notes there the
    // person's own: the drummer leaves them alone until the section is handed back.
    Q_INVOKABLE QVariantList drumRows(int track, double beat) const;                   // the drums of the kit: piece, name, on (in the section at `beat`)
    Q_INVOKABLE QVariantList drumHits(int track, double from, double to) const;        // flat: beat, piece, velocity, ...
    Q_INVOKABLE bool tapDrum(int track, int piece, double beat, double step);          // takes away what is at this step, or adds a stroke (true)
    Q_INVOKABLE void setDrumHard(int track, int piece, double beat, double step, double velocity);
    Q_INVOKABLE void hearDrum(int track, int piece, double velocity);
    Q_INVOKABLE QVariantMap drumPlace(int track, double beat) const;                   // the section there: name, start, end, own
    Q_INVOKABLE void backToDrummer(int track, double beat);
    int grooveNumber() const;
    int grooveCount() const { return grooves().size(); }

    // Adds one track per audio file (WAV, FLAC, OGG, MP3), starting at bar 1.
    bool instrumentShown() const { return instrumentTrack() != nullptr; }
    QVariantList instrumentSounds() const;
    QString instrumentSound() const;
    int instrumentLow() const;
    int arpPattern() const;
    int arpSpeed() const;
    int arpOctaves() const;
    Q_INVOKABLE void setArp(int pattern, int speed, int octaves);
    Q_INVOKABLE void chooseSound(const QString& id);           // the selected instrument track plays this one from now on
    QString instrumentPlugin() const;
    QString midiStatus() const;
    QVariantList heldNotes() const { return heldList; }
    Q_INVOKABLE void addInstrument(const QString& id = QStringLiteral("piano"));   // a track that plays notes: a sound from instrumentSounds
    void noteIn(int note, int velocity);          // 0..127, or 255 for the pedal; any thread
    Q_INVOKABLE void setKeysElsewhere(bool on);
    bool keyboardPlaying() const;                 // a MIDI keyboard was played on the selected track just now
    Q_INVOKABLE void playNote(int pitch, double velocity);     // a key on the screen pressed (velocity 0: let go)
    Q_INVOKABLE void chooseInstrument();                       // the list of instrument plugins on this computer, to play the selected track
    // Adds the parts of a MIDI file (.mid) as instrument tracks, starting on the playhead's bar. One undo step.
    Q_INVOKABLE bool importMidi(const QString& path);
    // The piano roll: notes of one clip, by their number in the clip's "notes" list (beat, length, pitch, velocity, number).
    Q_INVOKABLE int addNoteClip(int track, double beat);         // an empty four-bar clip at that bar, to draw notes into; returns its number
    Q_INVOKABLE int addNote(int track, int clip, double beat, double length, int pitch, double velocity);
    Q_INVOKABLE void setNote(int track, int clip, int note, double beat, double length, int pitch);
    Q_INVOKABLE void setNoteVelocity(int track, int clip, int note, double velocity);
    Q_INVOKABLE void removeNote(int track, int clip, int note);
    Q_INVOKABLE void fixTiming(int track, int clip, double grid);   // moves every note's start to the nearest grid line
    Q_INVOKABLE void loadKeysDemo();                            // a few bars of piano, bass and pad
    Q_INVOKABLE void importFiles();                             // the system's file chooser, for audio and MIDI files (a tablet has its own: SongPicker.qml)
    // Audio files become audio tracks and MIDI files instrument tracks, once they are read (busy until then).
    Q_INVOKABLE void addAudioFiles(const QList<QUrl>& files);
    // A Drummer track: Big Rusty Drums playing an 8-bar rock groove, at the groove's own tempo.
    Q_INVOKABLE void loadDemo();
    // The four recorded drum stems as audio tracks (fixed at 110 BPM).
    Q_INVOKABLE void loadStemsDemo();
    Q_INVOKABLE void newSong();
    // Saves under `name` in the songs folder (the current name if empty). Returns false, with a message, on failure.
    Q_INVOKABLE bool saveSong(const QString& name = QString());
    Q_INVOKABLE bool songExists(const QString& name) const;
    Q_INVOKABLE bool deleteSong(const QString& path);       // moves a saved song to the wastebasket
    Q_INVOKABLE void openSong(const QString& path);
    // Goes back to an earlier save of the open song. Unsaved work is saved first, so it becomes a version too: nothing is lost.
    Q_INVOKABLE bool restoreVersion(const QString& file);
    Q_INVOKABLE void nameVersion(const QString& file, const QString& label);   // a note on a version; empty removes it
    QObject* dropbox() const { return cloud; }
    QObject* suno() const { return inbox; }
    // Stems downloaded from Suno (or the whole song): one track each, named after the part, sharing one colour,
    // vocals at the top. On an empty song they set its tempo, bar lines and key; otherwise they are stretched to
    // the song's tempo and their first downbeat lands on the bar the playhead is in. One step to undo.
    Q_INVOKABLE void addSunoStems(const QStringList& files, const QString& title);
    QObject* updates() const;
    int buffer() const { return bufferFrames; }
    void setBuffer(int frames);
    int bufferFrames = 256;
    QJsonArray keptTracks;       // tracks of the open song this computer could not load, saved back untouched
    class Updater* updater = nullptr;
    QStringList inputNames() const;
    int inputIndex() const;
    void setInputIndex(int index);
    bool inputOpen() const { return output.inputRunning(); }
    bool inputListening() const { return listening; }
    void setInputListening(bool on);
    QString version() const { return QStringLiteral(MB_VERSION); }
    void keepVersion(const class QDir& song, QByteArray bytes, QDateTime when);
    bool saveTo(const QString& folder, bool recovery = false);    // any folder; used by saveSong(), autosave and the tests
    Q_INVOKABLE bool recover();             // opens what autosave kept, if MusicBrew did not close properly last time
    QString autosaveFolder() const;
    Q_INVOKABLE void setKitVolume(int track, int channel, double v);
    Q_INVOKABLE void setKitMute(int track, int channel, bool on);
    // Switches a kit piece (channel 5: the drummer's percussion) on or off in one section of a Drummer track,
    // or with section -1 (or a song without sections) in the whole track.
    Q_INVOKABLE void switchKitPiece(int track, int channel, int section);
    // Adds a Drummer track (loading the kit the first time), playing `drummer`'s first groove.
    Q_INVOKABLE void addDrummer(int drummer = -1);
    Q_INVOKABLE void pickDrummer(int index);
    Q_INVOKABLE void pickGroove(int index);
    Q_INVOKABLE void setDrumPad(double loudness, double complexity);
    Q_INVOKABLE void stepGroove(int step);   // the next or previous groove in the (mood-filtered) list
    Q_INVOKABLE void removeTrack(int index);
    Q_INVOKABLE void setTrackVolume(int index, double v);
    Q_INVOKABLE void setTrackName(int index, const QString& name);
    Q_INVOKABLE void setTrackMute(int index, bool on);
    Q_INVOKABLE void setTrackSolo(int index, bool on);
    Q_INVOKABLE void addEffect(const QString& type);
    Q_INVOKABLE void choosePlugin(int target);                 // opens the list of plugins on this computer
    Q_INVOKABLE void closePluginSheet();
    Q_INVOKABLE void addPlugin(int target, const QString& uri);
    Q_INVOKABLE void removePlugin(int target, int slot);
    Q_INVOKABLE void setPluginEnabled(int target, int slot, bool on);
    Q_INVOKABLE void showPlugin(int target, int slot);         // its own window, or its knobs if it has none
    Q_INVOKABLE void setPluginKnob(int knob, double value);    // a knob in the open sheet
    Q_INVOKABLE void removeEffect(const QString& type);
    Q_INVOKABLE void setEffectEnabled(const QString& type, bool on);
    Q_INVOKABLE void addDouble();                           // a second take under the selected vocal, kept in time with it
    Q_INVOKABLE void setFollowsTempo(bool on);              // the selected track's audio keeps its place in the bars when the tempo changes
    Q_INVOKABLE void setDoubleSync(int level);              // 0 off, 1 loose, 2 tight, 3 locked
    Q_INVOKABLE void setRackKnob(const QString& type, int knob, double value);   // LevelBrew and the compressor
    Q_INVOKABLE void setEffectParam(int param, double value);
    Q_INVOKABLE void loadEffectPreset(int index);
    Q_INVOKABLE QString effectText(int param, double value) const;   // "3rd up", "-3.0 dB", "A", ...
    // Automation: a control of a track drawn as a line over the song. Values are 0..1 of the control's travel.
    Q_INVOKABLE QVariantList automationChoices(int track) const;      // [{id, name, used, shown}]: what can be automated on this track
    Q_INVOKABLE void showAutomation(int track, const QString& id);    // draws that control's line over the track ("": none)
    Q_INVOKABLE int addAutoPoint(int track, double beat, double value);            // on the shown line; returns the point's number
    Q_INVOKABLE int moveAutoPoint(int track, int point, double beat, double value);   // it cannot pass its neighbours; returns its number
    Q_INVOKABLE void removeAutoPoint(int track, int point);
    Q_INVOKABLE void clearAutomation(int track);                      // takes every point off the shown line
    Q_INVOKABLE QString autoText(int track, double value) const;      // "-3.0 dB", "L 40", "35 %"
    Q_INVOKABLE void setTrackPan(int index, double v);
    Q_INVOKABLE void setTrackSend(int index, double v);
    Q_INVOKABLE void setTrackTape(int index, double v);
    Q_INVOKABLE void setTrackDrive(int index, double v);
    Q_INVOKABLE void addAudioTrack();
    // Starts a take on the selected audio track (or a new one) after a one-bar count-in; again to stop.
    Q_INVOKABLE void record();
    Q_INVOKABLE void seek(double beats) { returnBeat = std::clamp(beats, 0.0, songLength - 0.001); engine.seek(returnBeat); }
    Q_INVOKABLE void nextTrackSound(int index);             // the tag beside a track's name: steps to the next instrument (for when the guess is wrong)
    Q_INVOKABLE void setTrackMonitor(int index, bool on);   // hear the input through this track and its effect
    Q_INVOKABLE void exportMix(const QString& file = QString());   // what you hear, as a WAV file
    Q_INVOKABLE void matchTempo(int track = -1);
    Q_INVOKABLE void findSongKey(int track = -1);          // works out the key from the audio on a track
    bool chordsShown() const { return chordsOn; }
    void setChordsShown(bool on);
    QVariantList chords() const;
    QVariantList fittingChords() const;
    QString chordKeyName() const;
    QStringList chordRoots() const;
    QStringList chordKinds() const;
    double copiedChordBeats() const { return chordClipLength; }
    QVariantList readyMade() const;
    int readyMadeNow() const { return readyNow; }
    QString readyMadeTitle() const;
    Q_INVOKABLE void setChord(double beat, double length, int root, int kind);     // a new chord, or another one in its place; it is heard
    Q_INVOKABLE void setChordLength(double beat, double length);                   // longer covers what follows, shorter leaves a gap
    Q_INVOKABLE void removeChords(double from, double to);
    Q_INVOKABLE void copyChords(double from, double to);
    Q_INVOKABLE void pasteChords(double at);
    Q_INVOKABLE void openReadyMade(double at);                                     // at < 0: the first bar without a chord
    Q_INVOKABLE void pickReadyMade(int index);
    Q_INVOKABLE void putChordsOnTrack(int style, bool replace);                    // as notes, on a new track or in place of the selected one's
    Q_INVOKABLE void hearChord(int root, int kind);
    Q_INVOKABLE void nextKey();                             // switches to the next key the song might be
    QString songKey() const;
    QString songKeyShort() const;
    QStringList keyChoices() const;
    Q_INVOKABLE void nudgeGrid(int beats, double ms);
    Q_INVOKABLE double snapMove(double start, double deltaBeats, double pixelsPerBeat, bool free = false) const;
    Q_INVOKABLE double snapBeat(double beat, double pixelsPerBeat, bool free = false) const;
    bool snap() const { return snapOn; }
    void setSnap(bool on);
    double gridOffset() const { return session.gridOffset; }
    Q_INVOKABLE void moveRegion(int track, int index, double startBeat, int toTrack);
    Q_INVOKABLE void trimRegion(int track, int index, double startBeat, double endBeat);
    Q_INVOKABLE void removeRegion(int track, int index);
    Q_INVOKABLE void nextTake(int track, int index, int step);      // switch to another take recorded over the same stretch
    Q_INVOKABLE void setPunch(double fromBeat, double toBeat);      // record only inside this stretch
    Q_INVOKABLE void clearPunch();
    double punchStart() const { return punchA; }
    double punchEnd() const { return punchB; }
    Q_INVOKABLE void splitAtPlayhead(int track = -1, int index = -1);
    Q_INVOKABLE void setRegionFade(int track, int index, double inBeats, double outBeats);
    Q_INVOKABLE void copyRegion(int track, int index, bool cut = false);
    // At the playhead on the selected track, or at the given place. Gives the new clip's number on the track that is now selected (-1: none).
    Q_INVOKABLE int pasteRegion(int track = -1, double beat = -1.0);
    Q_INVOKABLE int repeatRegion(int track, int index);     // a copy straight after the clip; gives its number
    bool clipCopied() const { return notesCopied || copied.clip; }
    Q_INVOKABLE void redo();
    Q_INVOKABLE void undoTake();                            // removes the last recording
    double songBeats() const { return songLength; }
    // Tablet: the last export, handed to another app. `small`: as an M4A, made when it is asked for (a mix only).
    bool canShare() const { return tablet() && !lastExport.isEmpty(); }
    QString offer() const { return !importOfferSaid.isEmpty() && msg == importOfferSaid ? importOffer : QString(); }
    Q_INVOKABLE void takeOffer();                                        // moves the notes just imported into the song's key
    Q_INVOKABLE void shiftNotes(int track, int clip, int semitones);     // the notes of one clip, higher or lower
    bool justExported() const { return canShare() && !exportSaid.isEmpty() && msg == exportSaid; }
    Q_INVOKABLE QVariantMap shareInfo() const;
    Q_INVOKABLE void shareExport(bool small);
    bool exportNow(const QString& file);
    Q_INVOKABLE void exportStems(const QString& folder = QString());   // every track as its own WAV file
    bool exportStemsNow(const QString& folder);
    bool exportsToDropbox() const;
    void setExportsToDropbox(bool on);
    QString dropboxExportsFolder() const;                   // where exports are copied in Dropbox ("" for nowhere)
    QString dropboxExportsShown() const { return shownPath(dropboxExportsFolder()); }
    bool exportToUsualPlaces(bool stems);                   // Music/MusicBrew/Exports, and a copy in Dropbox
    Q_INVOKABLE void rewind() { returnBeat = 0.0; engine.rewind(); }
    Q_INVOKABLE void togglePlay() { setPlaying(!playing()); }

signals:
    void midiPlayed(int note, int velocity);      // while keysElsewhere; sent from the MIDI thread
    void playingChanged();
    void mixerChanged();
    void effectChanged();
    void rackValuesChanged();     // also comes with every effectChanged
    void bufferChanged();
    void pluginsChanged();
    void pluginValuesChanged();
    void tempoChanged();
    void volumeChanged();
    void metronomeChanged();
    void tracksChanged();
    void lanesChanged();
    void laneStampsChanged();
    void snapChanged();
    void inputsChanged();
    void punchChanged();
    void keyChanged();
    void chordsChanged();
    void chordsShownChanged();
    void fittingChordsChanged();
    void readyMadeChanged();
    void messageChanged();
    void selectedTrackChanged();
    void busyChanged();
    void songChanged();
    void songsChanged();
    void drummerChanged();
    void feelChanged();         // the Feel pad, Swing or Fills moved: also comes with every drummerChanged
    void songsFolderChanged();
    void exportsToDropboxChanged();
    void midiChanged();
    void heldNotesChanged();
    void darkChanged();
    void touchChanged();
    void clipCopiedChanged();
    void tick();

private:
    void sessionChanged();          // rebuilds the engine snapshot and the list the interface shows
    bool addFile(const QString& path, const QString& kind, double startBeat, int repeatEveryBeats);
    void say(const QString& text);

    musicbrew::Engine engine;
    musicbrew::Session session;
    // While a drummer's control moves, the control itself follows the finger at once; what the drummer plays follows about ten
    // times a second, and the timeline when the finger rests.
    void performSoon(musicbrew::Track& t);
    void performNow();                                    // plays what is still waiting; harmless when nothing is
    void catchUp();                                       // before saving, exporting or measuring: whatever still waits is done now
    std::weak_ptr<musicbrew::TrackShared> drumsDue;
    QTimer drumTimer, drumDrawTimer;
    int laneStamp = 0;
    QVariantList stampList;
    QVariantList trackList, laneList, levels, kitLevelList;
    double kitLevel[musicbrew::kBuses] = {};
    int selected = -1;
    bool loading = false;
    std::thread loader;
    struct Imported;                                      // what an import has read
    void addImported(const std::shared_ptr<Imported>& got);
    void listImportFiles();
    void tidyImports();
    class FileChooser* chooser = nullptr;
    std::map<QString, std::shared_ptr<const musicbrew::AudioClip>> readAlready;      // Suno stems that came in with an import
    void addClip(const std::shared_ptr<const musicbrew::AudioClip>& clip, const QString& kind, double startBeat, int repeatEveryBeats);
    bool sameAudio(const QFileInfo& a, const QFileInfo& b);
    QSet<QString> sameFiles;
    std::shared_ptr<const musicbrew::DrummerLibrary> library;
    std::map<QString, std::shared_ptr<const musicbrew::DrumKit>> kits;   // loaded on first use, shared by every Drummer track
    QString mood;
    musicbrew::Track* drummerTrack();
    const musicbrew::Track* drummerTrack() const;
    void perform(musicbrew::Track& t);
    void withKits(QStringList ids, std::function<void()> then);   // runs `then` once those kits are loaded (now, if they are)
    void markChanged();                                 // marks the song as changed since it was last saved
    void setClean(const QString& songName);
    Dropbox* cloud = nullptr;
    SunoInbox* inbox = nullptr;
    QTimer autosaveTimer;
    QTimer followTimer;          // a tempo change settles for a moment before the audio is re-timed to it
    std::map<std::pair<const musicbrew::AudioClip*, long>, std::weak_ptr<const musicbrew::AudioClip>> stretched;   // takes already re-timed, by take and rate
    long changes = 0, changesKept = 0;       // autosave runs when the song has changed since it last ran
    void autosave();
    QString name;
    QString songsDir;
    bool dirty = false;
    std::string keptMaster;      // plugins on the master that this computer does not have (see Track::keptPlugins)
    bool asleep = false;
    QString restored;            // the version last gone back to
    QString percussionOf(const musicbrew::Track& t) const;                  // regenerates the track's region from its groove and pad
    std::vector<double> trackLevel;
    QString msg;
    musicbrew::PipeWireOutput output { engine };
    QTimer timer;
    double level[2] = { 0.0, 0.0 };
    bool isDark = true, isTouch = false;
    // The take being recorded: where it goes and the samples drained from the engine so far.
    bool taking = false, wasPlaying = false;
    double returnBeat = -1.0;       // where the playhead goes back to when the song stops
    int takeTrack = -1, takeNumber = 0;
    std::vector<float> takeL, takeR;
    void finishLineUp();
    bool lining = false, clickBefore = false;
    float volumeBefore = 0.8f;
    QString lineUpSaid;
    double inLevel = 0.0, mHeat = 0.0, mLimited = 0.0;
    QVariantList heats;
    std::vector<double> trackHeat;
    void finishTake();
    void growForTake();
    std::shared_ptr<const musicbrew::DrumPattern> drumsIn(const musicbrew::Track& t, size_t section) const;      // every drum, also those switched off
    std::shared_ptr<musicbrew::DrumPattern> drummerPlays(const musicbrew::Track& t, size_t section, int bars, bool last, bool percussion) const;
    std::shared_ptr<musicbrew::DrumPattern> ownDrums(const musicbrew::Track& t, size_t section) const;
    std::pair<double, double> drumStretch(size_t section) const;                                                 // where a section starts and ends
    size_t drumSectionAt(double beat) const;
    void drumsChanged(musicbrew::Track& t);
    void sayOwnStay(const musicbrew::Track& t, int section = -1);
    // ---- instrument tracks ----
    std::map<QString, std::shared_ptr<const musicbrew::Instrument>> instruments;     // loaded on first use
    std::shared_ptr<const musicbrew::Instrument> instrumentFor(const QString& id);
    struct Sound { QString id, group, name, about; int low = 36; };
    mutable std::vector<Sound> sounds;                         // read on first use
    const std::vector<Sound>& soundList() const;
    const Sound* soundNamed(const QString& id) const;
    bool soundIsBass(const std::string& id) const;
    void spaceForSound(musicbrew::Track& t, const musicbrew::Instrument* was);
    void renameForSound(musicbrew::Track& t, const std::string& to);
    musicbrew::Track* instrumentTrack();
    const musicbrew::Track* instrumentTrack() const { return const_cast<AppController*>(this)->instrumentTrack(); }
    musicbrew::MidiInput midi;
    int midiSeen = -1;
    // Notes arrive on the MIDI thread and from the keys on the screen; everything they touch is behind liveLock.
    struct Played { double beat; int note, velocity; bool countingIn; std::chrono::steady_clock::time_point at; };
    std::mutex liveLock;
    std::shared_ptr<musicbrew::InstrumentShared> liveSynth;     // the selected instrument track's
    std::vector<Played> played;                                 // what was played during the take
    bool noteTaking = false;
    bool heldNow[128] = {};
    bool heldChanged = false;
    QVariantList heldList;
    double takeEndBeat = 0.0;
    bool wasCountingIn = false;
    std::chrono::steady_clock::time_point countInEnded;
    void midiIn(int note, int velocity);          // from a MIDI keyboard, on its thread
    std::atomic<int64_t> lastMidi { 0 };
    std::atomic<bool> keysElsewhere { false };    // tablet: the big keyboard is open, and plays at once what comes from a MIDI keyboard too
    void updateLive();           // points the keyboard at the selected track
    void finishNotes();
    musicbrew::NoteRegion* noteClip(int track, int clip);
    musicbrew::NoteRegion copiedNotes;     // an instrument clip on the clipboard
    bool notesCopied = false;
    void performInto(musicbrew::Track& t);
    static uint8_t kitOn(const musicbrew::Track& t);
    static void setKitOn(musicbrew::Track& t, uint8_t on);
    void settleKits();
    void setKitPieceEverywhere(musicbrew::Track& t, int channel, bool on);
    int sectionAt(double beat) const;
    double editBeat() const;
    void sectionsChangedNow();
    int sectionSeen = -1;
    int placeTake(musicbrew::Track& t, musicbrew::Region take);
    std::vector<int> takesAt(const musicbrew::Track& t, int index) const;
    int takeNumberOf(const musicbrew::Track& t, int index) const { const auto g = takesAt(t, index); for (size_t i = 0; i < g.size(); ++i) if (g[i] == index) return (int) i + 1; return 1; }
    double punchA = -1.0, punchB = -1.0;
    bool listening = false;
    int inputsSeen = -1;
    void updateInput();
    double songLength = 64.0;
    bool exporting = false, snapOn = true, stemsMode = false;
    QString importOffer, importOfferSaid, importKeyNote;      // "Move it to F♯ major", beside the message it belongs to
    std::vector<std::weak_ptr<musicbrew::TrackShared>> importOfferTracks;
    int importOfferShift = 0;
    QString exportSaid;
    QString lastExport;                                     // the file (or folder of tracks) the last export wrote
    QString copyExportToDropbox(const QString& path);       // where the copy went, or "" for nowhere
    QString stemLabel;
    // Undo: the whole song as it was. Tracks are copied (clips and effects are shared, so that is cheap); the
    // settings that live in shared, audio-thread-safe places (faders, effect knobs, kit levels) are copied out by value.
    struct TrackState
    {
        musicbrew::Track track;
        float gain, pan, send, tape, drive; bool mute, solo;
        struct Fx { bool enabled = true; std::vector<float> params; } fx[7];
        std::vector<float> kitGain; std::vector<bool> kitMute;
    };
    struct UndoState
    {
        std::vector<TrackState> tracks;
        std::vector<musicbrew::Section> sections;
        musicbrew::Chords chords;
        double tempo, gridOffset; int keyRoot; bool keyMinor; std::vector<std::pair<int, bool>> keyChoices;
        float volume, masterTape, masterDrive, spaceReturn, masterLoud; int spacePreset; bool analog;
        std::shared_ptr<musicbrew::Insert> masterPlugins[musicbrew::TrackRT::kPlugins];
    };
    std::vector<UndoState> undoStack, redoStack;
    bool trying = false;
    // The chord row (ChordRow.cpp).
    bool chordsOn = false;
    musicbrew::Chords chordClip, readyBase;                // copied chords; the row as it was before a ready-made one was tried
    double chordClipLength = 0.0, readyAt = 0.0;
    musicbrew::SongKey readyKey;
    std::vector<int> readyOrder;
    int readyNow = -1;
    bool readyKept = false, chordLoading = false;
    std::vector<std::pair<int, int>> chordQueue;           // still to be heard
    std::vector<int> chordDown;                            // the keys held for the one heard now
    QTimer chordTimer;
    std::thread chordLoader;
    musicbrew::SongKey chordKey() const;
    static QString barsText(double beats);
    void chordsEdited();
    void bringChordVoice();
    void useChordVoice(const std::shared_ptr<const musicbrew::Instrument>& piano);
    void hushChord();
    void playQueuedChord();
    QJsonArray chordsToJson() const;
    void chordsFromJson(const QJsonObject& root);
    static std::shared_ptr<const musicbrew::Instrument> readSound(const QString& id, double rate, std::string& error);
    const std::shared_ptr<musicbrew::Insert>* pluginSlots(int target) const;
    std::shared_ptr<musicbrew::Insert>* pluginSlots(int target) { return const_cast<std::shared_ptr<musicbrew::Insert>*>(std::as_const(*this).pluginSlots(target)); }
    QVariantList pluginList(int target) const;
    std::shared_ptr<musicbrew::Insert> pluginAt(int target, int slot) const;    // any target, the instrument's included
    void setInstrumentPlugin(const QString& uri);
    void idlePlugins();
    QVariantMap sheet;
    std::vector<std::shared_ptr<musicbrew::Insert>> shownPlugins;      // those with their window open
    UndoState capture() const;
    void restore(const UndoState& u);
    QVariant autoMapOf(const musicbrew::Track& t) const;
    void autoChanged(int track);
    bool automated(const musicbrew::Track& t, const QString& id, bool tell = true);
    int autoTicks = 0;
    QString lastUndoTag;
    qint64 lastUndoAt = 0;
    musicbrew::Region copied;       // the clip on the clipboard (no clip: nothing copied)
    std::weak_ptr<musicbrew::TrackShared> copiedFrom;
    void remember(const QString& tag = QString());      // call before changing the song; changes with the same tag in quick succession are one step
    void applySongKey();
    void tuneToSongKey(int scale);             // every VoxBrew follows the song's key
    QString detectKey(int track);     // sets the key from a track's audio; returns what to tell the user
    std::map<const void*, std::pair<std::weak_ptr<const musicbrew::AudioClip>, QVariantList>> peakCache;
    musicbrew::Track* effectTrack();
    void alignDoubles();
    void followTempo();          // re-times the audio that follows the tempo, once the tempo has settled
    std::shared_ptr<const musicbrew::AudioClip> retimed(const std::shared_ptr<const musicbrew::AudioClip>& take, double rate);
    std::vector<float> trackMono(const musicbrew::Track& t) const;
    QString leadNameOf(const musicbrew::Track& t) const;
    QString alignNote;
    void feedRiders();              // gives each LevelBrew its track's audio when that audio has changed
    double rideNow = 0.0, compNow = 0.0, heatNow = 0.0, heatGuitar = 0.0, heatBass = 0.0;
    const musicbrew::Track* effectTrack() const { return const_cast<AppController*>(this)->effectTrack(); }
    musicbrew::VoxInsert* vox() const;
    void guessSound(musicbrew::Track& t);                    // tags an audio track with what its sound seems to be
    void setTrackValue(int index, const char* key, double v, std::atomic<float> musicbrew::TrackShared::* field, double lo);
};
