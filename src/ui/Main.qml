// MusicBrew - the main window (M0): side strips, transport bar, an empty timeline and a status bar.
import QtQuick
import QtQuick.Shapes
import QtQuick.Window
import MusicBrew
import MusicBrew.Backend

Window {
    id: win
    width: 1280; height: 760
    minimumWidth: App.tablet ? 0 : 960; minimumHeight: App.tablet ? 0 : 560
    visible: true
    visibility: Qt.platform.os === "android" ? Window.FullScreen : Window.Windowed
    title: "MusicBrew"
    color: Theme.window

    readonly property real songBars: App.songBeats / 4
    // Zoom: 1 shows the whole song; turning it up widens the bars and the timeline scrolls sideways.
    property real zoom: 1
    readonly property int chordH: App.chordsShown ? Math.round(30 * Theme.unit) : 0     // the chord row, between the ruler and the tracks
    readonly property real viewBars: songBars + (App.chordsShown ? 1 : 0)                // with room to add a chord after the last bar
    readonly property real fitBarWidth: Math.min(60, Math.max(2, (timeline.width - 6) / viewBars))
    readonly property real maxZoom: Math.max(1, Math.min(12000 / Math.max(1, songBars * fitBarWidth), 256 / fitBarWidth))   // never wider than 12000 pixels, nor 64 to a beat
    readonly property real barWidth: fitBarWidth * Math.max(1, Math.min(maxZoom, zoom))   // pixels per bar
    readonly property real scrollX: lanes.contentX
    // Zooms about a point of the visible timeline (its x in pixels), keeping what is under it where it is.
    function zoomBy(factor, aroundX) {
        var z = Math.max(1, Math.min(maxZoom, zoom * factor));
        if (z === zoom) return;
        var beatUnder = (lanes.contentX + aroundX) / barWidth;
        zoom = z;
        lanes.contentX = Math.max(0, Math.min(Math.max(0, lanes.contentWidth - lanes.width), beatUnder * barWidth - aroundX));
    }
    // Zooms in on the playhead: it stays where it is on screen, or comes to the middle if it was out of view.
    function zoomAtPlayhead(factor) {
        var z = Math.max(1, Math.min(maxZoom, zoom * factor));
        if (z === zoom) return;
        var bar = App.positionBeats / 4, x = bar * barWidth - lanes.contentX;
        if (x < 0 || x > lanes.width) x = lanes.width / 2;
        zoom = z;
        lanes.contentX = Math.max(0, Math.min(Math.max(0, lanes.contentWidth - lanes.width), bar * barWidth - x));
    }
    function showPlayhead() {     // while playing, turn the page when the playhead leaves the view
        var x = App.positionBeats / 4 * barWidth;
        if (zoom > 1 && (x < lanes.contentX || x > lanes.contentX + lanes.width - 30))
            lanes.contentX = Math.max(0, Math.min(Math.max(0, lanes.contentWidth - lanes.width), x - 60));
    }
    Connections { target: App; function onTick() { if (App.playing) win.showPlayhead() } }
    readonly property int barStep: Math.max(1, Math.pow(2, Math.ceil(Math.log(30 / barWidth) / Math.LN2)))   // number every bar, or every 2nd, 4th, 8th…
    property bool mixer: false            // the console instead of the timeline
    function show(what) { if (what === "songs") songMenu.open(); else if (what === "settings") settingsMenu.open(); else if (what === "about") aboutScreen.open(); else if (what === "chord") openChord(20, 4, 0); else if (what === "chords") openChord(0, 4, 16); else if (what === "put") putOpen = true; else if (what === "ready") { App.openReadyMade(-1); readyOpen = true } else drumList = what }      // for screenshots
    property bool playOpen: false         // tablet: the big keyboard of the selected instrument track lies over the timeline
    readonly property bool playShown: playOpen && App.instrumentShown && !mixer && !rollOpen
    onMixerChanged: if (mixer) playOpen = false
    onRollOpenChanged: if (rollOpen) playOpen = false
    Connections { target: App; function onSelectedTrackChanged() { if (!App.instrumentShown) win.playOpen = false } }
    function importFiles() { if (!App.tablet) App.importFiles(); else if (songPicker.item) songPicker.item.askFiles() }
    function newInstrument() { const had = Song.tracks.length; App.addInstrument("piano"); if (App.tablet && Song.tracks.length > had) playOpen = true }

    // The transport keys rest while the song menu is open, so they can be typed into the name.
    Shortcut { sequence: "Space"; enabled: !win.menuOpen; onActivated: App.togglePlay() }
    Shortcut { sequence: "Return"; enabled: !win.menuOpen; onActivated: App.rewind() }
    Shortcut { sequence: "R"; enabled: !win.menuOpen; onActivated: App.record() }
    Shortcut { sequence: "M"; enabled: !win.menuOpen; onActivated: App.metronome = !App.metronome }
    Shortcut { sequence: "X"; enabled: !win.menuOpen; onActivated: win.mixer = !win.mixer }
    Shortcut { sequence: StandardKey.Save; onActivated: App.songName.length > 0 ? App.saveSong() : songMenu.open() }
    property int selRegionTrack: -1
    property int selRegionIndex: -1
    Connections { target: App; function onTracksChanged() { win.selRegionTrack = -1; win.selRegionIndex = -1; win.pasteTrack = -1 } }
    // The row of buttons beside the selected clip (ClipBar.qml), or beside an empty stretch of a track once a clip is copied.
    property bool clipBarOpen: false
    property bool clipBarNext: false      // set by a tap, just before the clip is picked
    property int pasteTrack: -1
    property real pasteBeat: 0
    readonly property var selClip: selRegionTrack >= 0 && selRegionIndex >= 0 ? App.lane(selRegionTrack)[selRegionIndex] || null : null
    function pickClip(track, index) {
        selRegionTrack = track; selRegionIndex = index;
        const c = selClip;
        if (!c || zoom <= 1) return;      // bring it into view
        const a = c.startBeat / 4 * barWidth, b = a + c.lengthBeats / 4 * barWidth;
        if (b > lanes.contentX + lanes.width || a < lanes.contentX) lanes.contentX = Math.max(0, Math.min(lanes.contentWidth - lanes.width, b - a > lanes.width ? a - 40 : b - lanes.width * 0.8));
    }
    function repeatClip() { const t = selRegionTrack, bar = clipBarOpen, n = App.repeatRegion(t, selRegionIndex); if (n >= 0) { pickClip(t, n); clipBarOpen = bar } }
    function pasteClip(track, beat) { const bar = clipBarOpen, n = App.pasteRegion(track, beat); if (n >= 0) { pickClip(App.selectedTrack, n); clipBarOpen = bar } }
    function clipAsked(what) {
        const t = selRegionTrack, i = selRegionIndex;
        if (what === "copy") App.copyRegion(t, i, false); else if (what === "cut") App.copyRegion(t, i, true);
        else if (what === "paste") pasteClip(-1, -1); else if (what === "here") { clipBarOpen = false; pasteClip(pasteTrack, pasteBeat) }      // closed: Delete would come up under the finger
       
        else if (what === "repeat") repeatClip(); else if (what === "split") App.splitAtPlayhead(t, i); else if (what === "delete") App.removeRegion(t, i);
        else { clipBarOpen = false; pasteTrack = -1 }
    }
    function laneTapped(track, x, right) {      // clips see to themselves; this is the empty stretch
        const list = App.lane(track), at = x / barWidth * 4;
        for (let i = 0; i < list.length; ++i) if (!list[i].muted && at >= list[i].startBeat && at <= list[i].startBeat + list[i].lengthBeats) return;
        if (!App.touch && !right) return;
        selRegionTrack = -1; selRegionIndex = -1;
        pasteBeat = App.snapBeat(at, right ? barWidth / 4 : 1, false);      // a finger goes to the nearest bar
        pasteTrack = App.clipCopied ? track : -1;
    }
    // The section of a Drummer track picked on the timeline: its kit pieces switch there only (-1: in the whole track).
    // It stays picked while the pieces change (unlike a clip), until it is tapped again or another clip or track is picked.
    property int drumSection: -1
    property int drumSectionTrack: -1
    function pickDrumSection(track, section) {
        var again = drumSectionTrack === track && drumSection === section;
        drumSectionTrack = again || section === undefined ? -1 : track; drumSection = again || section === undefined ? -1 : section;
        if (again) { selRegionTrack = -1; selRegionIndex = -1 }
    }
    readonly property int sectionCount: App.sections.length
    onSectionCountChanged: { drumSection = -1; drumSectionTrack = -1 }
    Connections { target: App; function onSelectedTrackChanged() { if (App.selectedTrack !== win.drumSectionTrack) { win.drumSection = -1; win.drumSectionTrack = -1 } } }
    // The piano roll: which clip of notes is open in the bottom editor (none: -1).
    property int rollTrack: -1
    property int rollClip: -1
    readonly property bool rollOpen: rollTrack >= 0 && rollTrack === App.selectedTrack && App.instrumentShown
    function openRoll(track, clip) { App.selectedTrack = track; rollTrack = track; rollClip = clip }
    // The drummer's notes, in the same place.
    property bool drumsAsked: false
    readonly property bool drumsOpen: drumsAsked && App.drummerShown && !mixer
    function openDrums(track, beat) { App.selectedTrack = track; drumsAsked = true; drumGrid.show(Math.max(0, beat)) }
    Connections { target: App; function onSelectedTrackChanged() { if (App.selectedTrack !== drumGrid.trackIndex) win.drumsAsked = false } }
    // Opens the clip under the playhead on the selected instrument track, or a new empty one there.
    function drawNotes() {
        var t = App.selectedTrack, list = App.lanes[t] || [], at = App.positionBeats, found = -1;
        if (selRegionTrack === t && selRegionIndex >= 0) found = selRegionIndex;
        for (var i = 0; found < 0 && i < list.length; ++i) if (list[i].midi && at >= list[i].startBeat - 1e-6 && at < list[i].startBeat + list[i].lengthBeats) found = i;
        if (found < 0) found = App.addNoteClip(t, at);
        if (found >= 0) openRoll(t, found);
    }
    Shortcut {
        sequences: ["Delete", "Backspace"]; enabled: !win.menuOpen && (win.selRegionTrack >= 0 || (win.rollOpen && pianoRoll.selectedNote >= 0))
        onActivated: win.rollOpen && pianoRoll.selectedNote >= 0 ? pianoRoll.removeSelected() : App.removeRegion(win.selRegionTrack, win.selRegionIndex)
    }
    readonly property real gridX: App.gridOffset / 4 * barWidth     // where bar 1 starts
    function tempoLabel() { return Math.abs(App.tempo - Math.round(App.tempo)) < 0.005 ? Math.round(App.tempo) : App.tempo.toFixed(2) }
    Shortcut { sequence: "G"; enabled: !win.menuOpen; onActivated: App.snap = !App.snap }
    Shortcut { sequence: "K"; enabled: !win.menuOpen; onActivated: App.nextKey() }
    Shortcut { sequence: "Shift+K"; enabled: !win.menuOpen; onActivated: App.findSongKey(-1) }
    Shortcut { sequence: "T"; enabled: !win.menuOpen; onActivated: App.matchTempo(-1) }
    Shortcut { sequence: "["; enabled: !win.menuOpen; onActivated: App.nudgeGrid(-1, 0) }
    Shortcut { sequence: "]"; enabled: !win.menuOpen; onActivated: App.nudgeGrid(1, 0) }
    Shortcut { sequence: "{"; enabled: !win.menuOpen; onActivated: App.nudgeGrid(0, -5) }
    Shortcut { sequence: "}"; enabled: !win.menuOpen; onActivated: App.nudgeGrid(0, 5) }
    Shortcut { sequences: ["=", "+"]; enabled: !win.menuOpen; onActivated: win.zoomAtPlayhead(1.5) }
    Shortcut { sequence: "-"; enabled: !win.menuOpen; onActivated: win.zoomAtPlayhead(1 / 1.5) }
    Shortcut { sequence: "0"; enabled: !win.menuOpen; onActivated: { win.zoom = 1; lanes.contentX = 0 } }
    Shortcut { sequences: ["S", "Ctrl+T"]; enabled: !win.menuOpen; onActivated: App.splitAtPlayhead(win.selRegionTrack >= 0 ? win.selRegionTrack : -1, win.selRegionIndex) }
    Shortcut { sequences: [StandardKey.Copy]; enabled: !win.menuOpen; onActivated: App.copyRegion(win.selRegionTrack, win.selRegionIndex, false) }
    Shortcut { sequences: [StandardKey.Cut]; enabled: !win.menuOpen; onActivated: App.copyRegion(win.selRegionTrack, win.selRegionIndex, true) }
    Shortcut { sequences: [StandardKey.Paste]; enabled: !win.menuOpen; onActivated: win.pasteClip(-1, -1) }
    Shortcut { sequence: "Ctrl+D"; enabled: !win.menuOpen; onActivated: win.repeatClip() }
    Shortcut { sequence: "Ctrl+,"; onActivated: settingsMenu.visible ? settingsMenu.close() : settingsMenu.open() }
    Shortcut { sequence: "Ctrl+Shift+E"; enabled: !win.menuOpen; onActivated: App.exportStems() }
    Shortcut { sequence: "Ctrl+E"; enabled: !win.menuOpen; onActivated: App.exportMix() }
    Shortcut { sequences: [StandardKey.Redo]; enabled: !win.menuOpen; onActivated: App.redo() }
    Shortcut { sequences: [StandardKey.Undo]; enabled: !win.menuOpen; onActivated: App.undoTake() }
    Shortcut { sequence: StandardKey.Open; onActivated: songMenu.open() }
    Shortcut { sequence: StandardKey.New; onActivated: songMenu.open() }
    ShareSheet { id: shareSheet }
    SongMenu { id: songMenu; onShareAsked: shareSheet.open(); onBringAsked: (folder) => { if (songPicker.item) songPicker.item.ask(folder) } onLeaveAsked: { win.leaving = true; Qt.quit() } }
    SettingsMenu { id: settingsMenu; onAboutAsked: { settingsMenu.close(); aboutScreen.open() } }
    AboutScreen { id: aboutScreen }
    PluginSheet { id: pluginSheet }
    property int autoMenuTrack: -1     // the track whose list of things to automate is open
    AutoMenu {
        track: win.autoMenuTrack
        heads: heads; scrollY: lanes.contentY
        onClosed: win.autoMenuTrack = -1
    }
    property bool soundsOpen: false    // the list of our own sounds, above the keyboard
    SoundMenu {
        x: 0; y: 0; width: win.width; height: parent.height - status.height - editor.height
        shown: win.soundsOpen && App.instrumentShown && editor.visible && !win.rollOpen
        onClosed: win.soundsOpen = false
    }
    // The lists a Drummer is chosen from, over the song: its moods, the kits, and everything it can play.
    property string drumList: ""       // "moods", "kits", "grooves", or "" when none is open
    PickList {
        id: drumPicker
        x: 0; y: 0; width: win.width; height: parent.height - status.height - editor.height
        readonly property var from: shown ? (win.drumList === "moods" ? App.moodList : win.drumList === "kits" ? App.kitList : App.grooves) : []
        shown: win.drumList !== "" && !win.drumsOpen && App.drummerShown && editor.visible && !win.rollOpen
        title: win.drumList === "kits" ? "DRUM KIT" : (App.drummer >= 0 ? App.drummers[App.drummer].name.toUpperCase() : "") + (win.drumList === "moods" ? " · MOODS" : " · " + (App.moodFilter || "All moods").toUpperCase())
        items: {
            const out = [];
            for (let i = 0; i < from.length; ++i) { const e = from[i]; out.push(win.drumList === "moods" ? { name: e.name || "All moods", mood: e.name, about: e.count + (e.count === 1 ? " groove" : " grooves") } : e) }
            return out;
        }
        current: win.drumList === "kits" ? App.drumKit : win.drumList === "grooves" ? App.grooveNumber - 1 : items.findIndex((m) => m.mood === App.moodFilter)
        columnWidth: win.drumList === "moods" ? 200 : win.drumList === "kits" ? 340 : 230
        onClosed: win.drumList = ""
        onPicked: (i) => { if (win.drumList === "kits") App.drumKit = i; else if (win.drumList === "grooves") App.pickGroove(items[i].index); else { App.moodFilter = items[i].mood; win.drumList = "" } }
    }
    Shortcut { sequence: "Escape"; enabled: drumPicker.shown; onActivated: win.drumList = "" }
    // The window of one chord, or of a stretch of the row, and the ready-made ones.
    property bool chordOpen: false
    property bool readyOpen: false
    property bool putOpen: false
    function openChord(beat, length, to) {
        putOpen = false; readyOpen = false;
        chordMenu.beat = beat; chordMenu.length = length; chordMenu.markTo = to; chordOpen = true;
        const x = beat / 4 * barWidth + gridX;       // bring it into view when "Next" has gone past the edge
        if (zoom > 1 && (x < lanes.contentX || x + barWidth > lanes.contentX + lanes.width)) lanes.contentX = Math.max(0, Math.min(Math.max(0, lanes.contentWidth - lanes.width), x - 60));
    }
    function toggleChords() {
        chordOpen = false; readyOpen = false; putOpen = false; App.chordsShown = !App.chordsShown;
        const least = 44 * Theme.unit;      // a long song seen whole has bars too narrow to tap: come closer, at the playhead
        if (App.chordsShown && barWidth < least) zoomAtPlayhead(least / barWidth);
    }
    ChordMenu {
        id: chordMenu
        x: 0; y: 0; width: win.width; height: parent.height - status.height
        shown: win.chordOpen && App.chordsShown && !win.mixer && !win.playShown
        at: leftStrip.width + timeline.x + chordRow.originX + beat / 4 * win.barWidth
        below: timeline.y + 30 + win.chordH + 6
        onClosed: win.chordOpen = false
        onMoved: (beat, length) => win.openChord(beat, length, 0)
    }
    PickList {
        id: readyPicker      // under the row, which fills as they are tried
        x: 0; y: timeline.y + 30 + win.chordH; width: win.width; height: parent.height - status.height - y
        shown: win.readyOpen && App.chordsShown && !win.mixer && !win.playShown
        title: "READY-MADE CHORDS · " + App.readyMadeTitle.toUpperCase()
        items: shown ? App.readyMade : []; current: App.readyMadeNow; columnWidth: 300
        onClosed: win.readyOpen = false
        onPicked: (i) => App.pickReadyMade(i)
    }
    Shortcut { sequence: "Escape"; enabled: chordMenu.shown; onActivated: win.chordOpen = false }
    ChordPut {
        id: chordPut
        x: 0; y: 0; width: win.width; height: parent.height - status.height
        shown: win.putOpen && App.chordsShown && !win.mixer && !win.playShown
        below: timeline.y + 30 + win.chordH + 6
        onClosed: win.putOpen = false
        onPut: (replace) => { win.putOpen = false; win.rollTrack = -1; win.rollClip = -1; win.selRegionIndex = -1; App.putChordsOnTrack(style, replace) }
    }
    Shortcut { sequence: "Escape"; enabled: chordPut.shown; onActivated: win.putOpen = false }
    Shortcut { sequence: "Escape"; enabled: readyPicker.shown; onActivated: win.readyOpen = false }
    property bool arpOpen: false       // the arpeggiator, above the keyboard
    ArpMenu {
        x: 0; y: 0; width: win.width; height: parent.height - status.height - editor.height
        shown: win.arpOpen && App.instrumentShown && editor.visible && !win.rollOpen
        onClosed: win.arpOpen = false
    }
    Shortcut { sequence: "Escape"; enabled: win.arpOpen && !win.soundsOpen; onActivated: win.arpOpen = false }
    Shortcut { sequence: "Escape"; enabled: win.soundsOpen; onActivated: win.soundsOpen = false }
    property var renameBox: null       // the box a track's name is being typed in
    readonly property bool renaming: renameBox !== null
    // Enter and Esc end the typing even if the box has lost the keyboard, and so does a click anywhere else.
    Shortcut { sequences: ["Return", "Enter"]; enabled: win.renaming; onActivated: win.renameBox.done(true) }
    Shortcut { sequence: "Escape"; enabled: win.renaming; onActivated: win.renameBox.done(false) }
    MouseArea {
        anchors.fill: parent; z: 200; visible: win.renaming
        onPressed: (mouse) => {
            const p = win.renameBox.mapFromItem(this, mouse.x, mouse.y);
            if (!win.renameBox.contains(p)) win.renameBox.done(true);
            mouse.accepted = false;      // the click still does what it would have done
        }
    }
    readonly property bool menuOpen: songMenu.visible || settingsMenu.visible || aboutScreen.visible || shareSheet.visible || pluginSheet.visible || renaming     // typing in a menu must not trigger the single-key shortcuts
    // Closing with unsaved changes asks first: save and close, don't save, or cancel. A song that has a name is
    // saved under it in one click.
    // A song with nothing in it, or nothing changed, just closes.
    property bool leaving: false       // "Don't save" was chosen: let the window go
    onClosing: (close) => {
        if (App.modified && (Song.tracks.length > 0 || App.chords.length > 0) && !leaving) {
            close.accepted = false
            settingsMenu.close(); aboutScreen.close()
            songMenu.open(); songMenu.closing = true
        }
    }

    SideStrip { id: leftStrip; anchors { left: parent.left; top: parent.top; bottom: parent.bottom } }
    SideStrip { id: rightStrip; rightSide: true; anchors { right: parent.right; top: parent.top; bottom: parent.bottom } }

    Item {
        anchors { left: leftStrip.right; right: rightStrip.left; top: parent.top; bottom: parent.bottom }

        // ---------------- transport bar ----------------
        Rectangle {
            id: bar
            anchors { left: parent.left; right: parent.right; top: parent.top }
            height: Theme.barHeight
            gradient: Gradient {
                GradientStop { position: 0; color: Theme.barTop }
                GradientStop { position: 1; color: Theme.barBottom }
            }
            Rectangle { width: parent.width; height: 1; color: Theme.dark ? "#40ffffff" : "#ffffff" }   // top highlight
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }

            Row {
                anchors { left: parent.left; leftMargin: 20; verticalCenter: parent.verticalCenter }
                spacing: 18
                Column {
                    width: 128; spacing: App.tablet ? 7 : 0; anchors.verticalCenter: parent.verticalCenter
                    Text { text: "MusicBrew"; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 16; font.bold: true }
                    Text {   // the song: click to save, open or start a new one
                        width: parent.width; elide: Text.ElideRight; leftPadding: App.tablet ? 8 : 0; rightPadding: leftPadding
                        text: (App.songName || "Untitled song") + (App.modified ? " •" : "") + "  ▾"
                        color: songHover.hovered ? Theme.text : Theme.subText; font.family: Theme.uiFont; font.pixelSize: 12
                        Accessible.role: Accessible.Button; Accessible.name: "Song: " + (App.songName || "untitled") + (App.modified ? ", not saved" : "") + ". Save, open or new."
                        HoverHandler { id: songHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { margin: App.tablet ? 12 : 0; onTapped: songMenu.open() }
                        Rectangle { visible: App.tablet; anchors { fill: parent; topMargin: -5; bottomMargin: -5 } z: -1; radius: 7; color: "#22000000"; border.width: 1; border.color: Theme.dark ? "#50F6EBD0" : "#40000000" }      // the way to the songs: it has to look like one
                    }
                }
                Row {
                    spacing: 10; anchors.verticalCenter: parent.verticalCenter
                    RoundButton { name: "Go to start"; icon: "M6 5h2v14H6zM20 5v14L9 12z"; onClicked: App.rewind() }
                    RoundButton {
                        name: App.playing ? "Stop" : "Play"; active: App.playing
                        icon: App.playing ? "M6 4h4v16H6zM14 4h4v16h-4z" : "M7 4l13 8-13 8z"
                        onClicked: App.togglePlay()
                    }
                    RoundButton { visible: App.tablet; name: "Undo"; icon: "M9 5L4 10l5 5v-3.4h5a3.2 3.2 0 0 1 0 6.4H8V20h6a5.2 5.2 0 0 0 0-10.4H9z"; onClicked: App.undoTake() }
                    RecordButton { armed: App.recordState > 0; recording: App.recordState === 2; onClicked: App.record() }
                    RoundButton { name: App.metronome ? "Turn the metronome off" : "Turn the metronome on"; filled: false; lit: App.metronome; icon: "M8 21h8l-2.5-17h-3zM12 17L16 8"; onClicked: App.metronome = !App.metronome }
                    RoundButton { name: win.mixer ? "Back to the song" : "Show the mixer"; lit: win.mixer; icon: "M5 3h2v8H5zM4 12h4v3H4zM5 16h2v5H5zM11 3h2v3h-2zM10 7h4v3h-4zM11 11h2v10h-2zM17 3h2v10h-2zM16 14h4v3h-4zM17 18h2v3h-2z"; onClicked: win.mixer = !win.mixer }
                }
                Rectangle {
                    width: App.touch && !App.tablet ? 232 : 270; height: 48; radius: 8; color: Theme.lcd; anchors.verticalCenter: parent.verticalCenter
                    border.width: 1; border.color: Theme.dark ? "#000000" : "#00000000"
                    Rectangle {   // recessed: shadow along the top edge, light catching the bottom lip
                        anchors { fill: parent; margins: 1 } radius: 7
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: "#99000000" }
                            GradientStop { position: 0.22; color: "#00000000" }
                            GradientStop { position: 1.0; color: "#00000000" }
                        }
                    }
                    Rectangle { anchors { left: parent.left; right: parent.right; top: parent.bottom; leftMargin: 8; rightMargin: 8 } height: 1; color: Theme.dark ? "#30ffffff" : "#ccffffff" }
                    Text {
                        anchors { left: parent.left; leftMargin: 16; verticalCenter: parent.verticalCenter }
                        text: App.positionText; color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: 28; font.letterSpacing: 2
                    }
                    Text {   // the song's key: click to try the next key it might be
                        id: keyText
                        anchors { right: tempoText.left; rightMargin: 18; verticalCenter: parent.verticalCenter }
                        horizontalAlignment: Text.AlignRight
                        text: "KEY\n" + (App.songKeyShort.length > 0 ? App.songKeyShort : "– –"); color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: 13
                        opacity: App.songKeyShort.length > 0 ? 1 : 0.55
                        Accessible.role: Accessible.Button; Accessible.name: "Song key: " + (App.songKey || "not known") + ". Click for the next likely key."
                        Rectangle { anchors { fill: parent; margins: -5 } radius: 5; color: "transparent"; border.width: 1; border.color: Theme.lcdText; opacity: keyHover.hovered ? 0.6 : 0 }
                        HoverHandler { id: keyHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: App.nextKey() }
                    }
                    Text {   // the project tempo: drag up or down, scroll, or double-click for 120
                        id: tempoText
                        anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                        horizontalAlignment: Text.AlignRight
                        text: win.tempoLabel() + " BPM\n4/4"; color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: 13
                        Accessible.role: Accessible.Slider; Accessible.name: "Tempo " + Math.round(App.tempo) + " beats per minute"
                        activeFocusOnTab: true
                        Keys.onUpPressed: App.tempo = Math.round(App.tempo) + 1
                        Keys.onDownPressed: App.tempo = Math.round(App.tempo) - 1
                        Rectangle { anchors { fill: parent; margins: -5 } radius: 5; color: "transparent"; border.width: 1; border.color: Theme.lcdText; opacity: tempoHover.hovered || tempoDrag.active || tempoText.activeFocus ? 0.6 : 0 }
                        HoverHandler { id: tempoHover; cursorShape: Qt.SizeVerCursor }
                        DragHandler {
                            id: tempoDrag; target: null
                            dragThreshold: Theme.touch ? 4 : 0
                            property real start: 120
                            onActiveChanged: if (active) start = App.tempo
                            onTranslationChanged: if (active) App.tempo = Math.round(start - translation.y / 3)
                        }
                        TapHandler { onDoubleTapped: App.tempo = 120 }
                        WheelHandler { acceptedDevices: PointerDevice.AllDevices; onWheel: (ev) => App.tempo = Math.round(App.tempo) + (ev.angleDelta.y > 0 ? 1 : -1) }
                    }
                }
            }
            Row {
                anchors { right: parent.right; rightMargin: 20; verticalCenter: parent.verticalCenter }
                spacing: 16
                Row {
                    spacing: 4; anchors.verticalCenter: parent.verticalCenter
                    visible: !(App.touch && win.width < 1420)      // no room at this size; the mixer has the VU meters
                    LevelMeter { level: App.levelLeft }
                    LevelMeter { level: App.levelRight }
                }
                PillButton { visible: App.tablet; anchors.verticalCenter: parent.verticalCenter; text: App.chordsShown ? "Hide chords" : "Chords"; Accessible.name: App.chordsShown ? "Hide the chord row" : "Show the chord row"; onClicked: { win.playOpen = false; win.mixer = false; win.toggleChords() } }
                Segment { visible: !App.tablet; anchors.verticalCenter: parent.verticalCenter; labels: ["Light", "Dark"]; current: App.dark ? 1 : 0; onPicked: (i) => App.dark = (i === 1) }
                Segment { visible: !App.tablet; anchors.verticalCenter: parent.verticalCenter; labels: ["Mouse", "Touch"]; current: App.touch ? 1 : 0; onPicked: (i) => App.touch = (i === 1) }
                Shape {      // settings: a drawn cog, because Android turns the character for one into a blue picture
                    id: cog
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.round(24 * Theme.unit); height: width; antialiasing: true; layer.enabled: true; layer.samples: 4
                    ShapePath {
                        scale: Qt.size(cog.width / 24, cog.width / 24); strokeWidth: -1; fillRule: ShapePath.OddEvenFill
                        fillColor: gearHover.hovered ? Theme.accent : Theme.dark ? "#F4EFE3" : Theme.text
                        PathSvg { path: "M10.24 4.81L10.24 1.75L13.76 1.75L13.76 4.81L15.84 5.67L18.00 3.51L20.49 6.00L18.33 8.16L19.19 10.24L22.25 10.24L22.25 13.76L19.19 13.76L18.33 15.84L20.49 18.00L18.00 20.49L15.84 18.33L13.76 19.19L13.76 22.25L10.24 22.25L10.24 19.19L8.16 18.33L6.00 20.49L3.51 18.00L5.67 15.84L4.81 13.76L1.75 13.76L1.75 10.24L4.81 10.24L5.67 8.16L3.51 6.00L6.00 3.51L8.16 5.67z M15.4 12A3.4 3.4 0 1 0 8.6 12A3.4 3.4 0 1 0 15.4 12z" }
                    }
                    Accessible.role: Accessible.Button; Accessible.name: "Settings"
                    HoverHandler { id: gearHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { margin: 8; onTapped: settingsMenu.visible ? settingsMenu.close() : settingsMenu.open() }
                }
            }
        }

        // ---------------- tracks and timeline ----------------
        MixerView {
            id: mixerView
            anchors { left: parent.left; right: parent.right; top: bar.bottom; bottom: status.top }
            visible: win.mixer; z: 5
        }
        Rectangle {
            id: heads
            anchors { left: parent.left; top: bar.bottom; bottom: editor.top }
            width: 246; color: Theme.header; clip: true; visible: !win.mixer
            Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border; z: 2 }
            WheelHandler {   // the wheel over the track names scrolls the tracks, as it does over the timeline
                acceptedDevices: PointerDevice.AllDevices      // some desktops report a mouse wheel as a touchpad
                onWheel: (ev) => {
                    const step = ev.pixelDelta.y !== 0 ? ev.pixelDelta.y : ev.angleDelta.y / 120 * Theme.trackHeight * 0.6;
                    lanes.contentY = Math.max(0, Math.min(Math.max(0, lanes.contentHeight - lanes.height), lanes.contentY - step));
                }
            }
            Item {
                id: headTop; width: parent.width; height: 30; z: 1      // stays on top when the tracks scroll under it
                Rectangle { anchors.fill: parent; color: Theme.header }
                Row {   // add a track
                    anchors { left: parent.left; leftMargin: 8; verticalCenter: parent.verticalCenter }
                    spacing: 4
                    Text { text: "+"; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true; anchors.verticalCenter: parent.verticalCenter }
                    Repeater {
                        model: [{ t: "Drums", n: "Add a Drummer track" }, { t: "Audio", n: "Add an audio track to record onto" }, { t: "Instruments", n: "Add an instrument track: pianos, keys, strings, basses and more, or an instrument plugin" }, { t: "Import", n: "Import audio or MIDI files as new tracks" }, { t: "Suno", n: "Add stems downloaded from Suno" }].slice(0, App.tablet ? 4 : 5)
                        Rectangle {
                            height: 20; width: addText.width + 8; radius: 5; color: "transparent"; border.width: 1; border.color: Theme.border
                            opacity: (index === 0 || index === 3) && App.busy ? 0.5 : 1
                            Accessible.role: Accessible.Button; Accessible.name: modelData.n
                            Text { id: addText; anchors.centerIn: parent; text: modelData.t; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 10; font.bold: true }
                            TapHandler { onTapped: index === 0 ? App.addDrummer(-1) : index === 1 ? App.addAudioTrack() : index === 2 ? win.newInstrument() : index === 3 ? win.importFiles() : App.suno.look() }
                        }
                    }
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
            }
            Rectangle {      // beside the chord row
                y: 30; width: parent.width; height: win.chordH; visible: App.chordsShown; z: 1; color: Theme.header
                Text { x: 10; anchors.verticalCenter: parent.verticalCenter; text: "Chords"; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: true }
                Rectangle {
                    id: putButton
                    anchors { right: parent.right; rightMargin: 7; verticalCenter: parent.verticalCenter }
                    height: parent.height - 9; width: putText.width + 14; radius: 5; color: "transparent"; border.width: 1; border.color: Theme.border; opacity: App.chords.length > 0 ? 1 : 0.5
                    Accessible.role: Accessible.Button; Accessible.name: "Put the chords on a track"
                    Text { id: putText; anchors.centerIn: parent; text: "Put on a track"; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: { win.chordOpen = false; win.readyOpen = false; if (App.chords.length > 0) win.putOpen = !win.putOpen; else App.putChordsOnTrack(0, false) } }
                }
                Rectangle {
                    anchors { right: putButton.left; rightMargin: 5; verticalCenter: parent.verticalCenter }
                    height: parent.height - 9; width: readyText.width + 14; radius: 5; color: "transparent"; border.width: 1; border.color: Theme.border
                    Accessible.role: Accessible.Button; Accessible.name: "Ready-made chords"
                    Text { id: readyText; anchors.centerIn: parent; text: "Ready-made…"; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: { win.chordOpen = false; win.putOpen = false; App.openReadyMade(-1); win.readyOpen = true } }
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
            }
            Column {
                y: 30 + win.chordH - lanes.contentY; width: parent.width - 1
                Repeater {
                    model: Song.tracks.length      // not the list itself: a header must survive its own fader being dragged
                    TrackHeader { width: parent.width; index: model.index; track: Song.tracks[model.index] || ({}); level: App.trackLevels[model.index] || 0; onAutoAsked: win.autoMenuTrack = (win.autoMenuTrack === index ? -1 : index); onRenaming: (on) => { if (on) win.renameBox = editor; else if (win.renameBox === editor) win.renameBox = null } }
                }
            }
            Column {   // empty state and the two ways to get audio in
                visible: Song.tracks.length === 0
                x: 12; y: 46 + win.chordH; width: parent.width - 24; spacing: 12
                Text {
                    width: parent.width; wrapMode: Text.WordWrap
                    text: App.tablet ? "Open a song, or start one with a Drummer. Songs come from Dropbox (sign in under the settings cog) or from a file on this tablet. Import brings in audio and MIDI files." : "No tracks yet. Add a Drummer to start a song, use Import (or drop files anywhere on this window), or bring in stems from Suno."
                    color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 12
                }
                PillButton { visible: App.tablet; text: "Open a song"; onClicked: songMenu.open() }
                PillButton { visible: App.tablet; text: "Try the demo"; enabled: !App.busy; onClicked: App.tryDemo() }
                PillButton { text: App.busy ? "Loading…" : "Add a Drummer"; enabled: !App.busy; opacity: App.busy ? 0.6 : 1; onClicked: App.addDrummer(-1) }
                PillButton { visible: !App.tablet; text: "Add from Suno"; onClicked: App.suno.look() }
            }
        }
        Rectangle {
            id: timeline
            anchors { left: heads.right; right: parent.right; top: bar.bottom; bottom: editor.top }
            color: Theme.timeline; clip: true; visible: !win.mixer
            Flickable {
                id: lanes
                anchors { fill: parent; topMargin: 30 + win.chordH }
                contentWidth: Math.max(width, win.zoom > 1 ? win.viewBars * win.barWidth + 40 : width); contentHeight: Math.max(height, Song.tracks.length * Theme.trackHeight)
                boundsBehavior: Flickable.StopAtBounds; clip: true
                DragHandler {   // the middle mouse button drags the whole view, also over a clip, and lets it glide on
                    id: panDrag
                    acceptedButtons: Qt.MiddleButton; acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    target: null; dragThreshold: 2
                    grabPermissions: PointerHandler.CanTakeOverFromAnything
                    cursorShape: active ? Qt.ClosedHandCursor : undefined
                    property real fromX: 0
                    property real fromY: 0
                    property point pressedAt: Qt.point(0, 0)
                    property point last: Qt.point(0, 0)
                    property real lastT: 0
                    property real vx: 0
                    property real vy: 0
                    onActiveChanged: {
                        if (active) { lanes.cancelFlick(); fromX = lanes.contentX; fromY = lanes.contentY; pressedAt = centroid.scenePressPosition; last = pressedAt; lastT = Date.now(); vx = 0; vy = 0 }
                        else if (Date.now() - lastT < 80 && (Math.abs(vx) > 60 || Math.abs(vy) > 60)) lanes.flick(vx, vy);
                    }
                    onCentroidChanged: if (active) {
                        var p = centroid.scenePosition, now = Date.now(), dt = Math.max(1, now - lastT) / 1000;
                        vx = 0.6 * vx + 0.4 * (p.x - last.x) / dt; vy = 0.6 * vy + 0.4 * (p.y - last.y) / dt;
                        last = p; lastT = now;
                        lanes.contentX = Math.max(0, Math.min(Math.max(0, lanes.contentWidth - lanes.width), fromX - (p.x - pressedAt.x)));
                        lanes.contentY = Math.max(0, Math.min(Math.max(0, lanes.contentHeight - lanes.height), fromY - (p.y - pressedAt.y)));
                    }
                }
                WheelHandler {   // Ctrl + wheel zooms about the pointer
                    acceptedDevices: PointerDevice.AllDevices      // some desktops report a mouse wheel as a touchpad
                    acceptedModifiers: Qt.ControlModifier
                    onWheel: (ev) => win.zoomBy(ev.angleDelta.y > 0 ? 1.25 : 0.8, point.position.x - lanes.contentX)
                }
                Repeater {   // bar lines
                    model: Math.max(0, Math.ceil(lanes.contentWidth / win.barWidth / win.barStep))
                    Rectangle { x: win.gridX + index * win.barStep * win.barWidth; width: 1; height: lanes.contentHeight; color: Theme.grid }
                }
                Column {
                    width: lanes.contentWidth
                    Repeater {
                        model: Song.tracks.length      // not the list itself: a lane (and its waveforms) must survive a fader being dragged
                        Item {
                            id: lane
                            width: lanes.contentWidth; height: Theme.trackHeight
                            readonly property var track: Song.tracks[index] || ({})
                            readonly property string kind: track.kind || "audio"
                            readonly property int trackIndex: index
                            z: laneRegions.count > 0 && win.selRegionTrack === index ? 2 : 0   // a region dragged to another track stays on top
                            opacity: lane.track.mute ? 0.45 : 1.0
                            TapHandler {
                                enabled: lane.kind !== "drums" && !lane.track.auto; acceptedButtons: Qt.LeftButton | Qt.RightButton
                                onTapped: (pt, button) => win.laneTapped(lane.trackIndex, pt.position.x, button === Qt.RightButton)
                            }
                            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                            Repeater {
                                id: laneRegions
                                readonly property int stamp: App.laneStamps[lane.trackIndex] || 0      // the clips are only made anew when they are others
                                model: { stamp; return App.lane(lane.trackIndex) }
                                RegionItem {
                                    region: modelData; kind: lane.kind; barWidth: win.barWidth
                                    trackIndex: lane.trackIndex; regionIndex: index
                                    selected: (win.selRegionTrack === lane.trackIndex && win.selRegionIndex === index)
                                              || (modelData.section !== undefined && win.drumSectionTrack === lane.trackIndex && win.drumSection === modelData.section)
                                    onTapped: win.clipBarNext = App.touch && !(win.clipBarOpen && win.selRegionTrack === lane.trackIndex && win.selRegionIndex === index)
                                    onMenuAsked: win.clipBarNext = true
                                    onPicked: { win.clipBarOpen = win.clipBarNext; win.clipBarNext = false; win.pasteTrack = -1; App.selectedTrack = lane.trackIndex; win.selRegionTrack = lane.trackIndex; win.selRegionIndex = index; win.pickDrumSection(lane.trackIndex, modelData.section); if (win.rollOpen && modelData.midi) win.rollClip = index }
                                    onEditAsked: modelData.midi ? win.openRoll(lane.trackIndex, index) : win.openDrums(lane.trackIndex, modelData.startBeat - App.gridOffset)
                                }
                            }
                            AutoLine {    // the track's automation line, over its clips
                                anchors.fill: parent; z: 5
                                visible: !!lane.track.auto
                                trackIndex: lane.trackIndex; line: lane.track.auto || ({}); barWidth: win.barWidth; viewX: lanes.contentX
                            }
                            Rectangle {   // the take being recorded grows with the playhead
                                visible: App.recordState === 2 && App.recordTrack === index
                                x: App.recordStartBeat / 4 * win.barWidth; width: Math.max(2, (App.positionBeats - App.recordStartBeat) / 4 * win.barWidth)
                                y: 4; height: parent.height - 8; radius: Math.min(Theme.radius, 8)
                                color: "#c8321e"; opacity: 0.75; border.width: 1; border.color: "#7a1a10"
                                Text { x: 7; y: 3; text: "Recording"; color: "#ffffff"; font.family: Theme.uiFont; font.pixelSize: 10; font.bold: true; visible: parent.width > 70 }
                            }
                        }
                    }
                }
            }
            Rectangle {   // click the ruler to move the playhead to that beat
                id: ruler; width: parent.width; height: 30; color: Theme.header
                Accessible.role: Accessible.Slider; Accessible.name: "Song position"
                TapHandler {
                    onTapped: (pt) => App.seek(App.snapBeat((pt.position.x + win.scrollX) / win.barWidth * 4, win.barWidth / 4, pt.modifiers & Qt.ShiftModifier))
                    onDoubleTapped: App.clearPunch()
                }
                DragHandler {      // drag along the ruler to mark a stretch to punch in on
                    id: punchDrag
                    target: null
                    property real from: 0
                    property real to: 0
                    function beatAt(x) { return App.snapBeat((x + win.scrollX) / win.barWidth * 4, win.barWidth / 4, false) }
                    onActiveChanged: {
                        if (active) { from = beatAt(centroid.pressPosition.x); to = from; }
                        else App.setPunch(from, to)
                    }
                    onCentroidChanged: if (active) to = beatAt(centroid.position.x)
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
            Repeater {
                model: Math.max(0, Math.ceil(lanes.contentWidth / win.barWidth / win.barStep))
                Item {
                    x: win.gridX + index * win.barStep * win.barWidth - win.scrollX; width: win.barStep * win.barWidth; height: 30
                    visible: x > -width && x < timeline.width
                    Rectangle { width: 1; height: parent.height; color: Theme.grid }
                    Text { x: 6; y: App.sections.length > 0 ? 2 : 8; text: index * win.barStep + 1; color: index * win.barStep < win.songBars ? Theme.subText : Theme.label; font.family: Theme.uiFont; font.pixelSize: 11 }
                }
            }
            Rectangle {      // the punch range: only this stretch is recorded
                readonly property real a: punchDrag.active ? Math.min(punchDrag.from, punchDrag.to) : App.punchStart
                readonly property real b: punchDrag.active ? Math.max(punchDrag.from, punchDrag.to) : App.punchEnd
                visible: b > a && a >= 0
                x: a / 4 * win.barWidth - win.scrollX; width: (b - a) / 4 * win.barWidth; y: 0; height: parent.height
                color: "#c8321e"; opacity: 0.16
                Rectangle { width: parent.width; height: 26; color: "#c8321e"; opacity: 2.2 }
                Rectangle { width: 1; height: parent.height; color: "#c8321e"; opacity: 4 }
                Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: "#c8321e"; opacity: 4 }
            }
            Text {
                visible: App.punchEnd > App.punchStart && App.punchStart >= 0 && !punchDrag.active
                x: App.punchStart / 4 * win.barWidth - win.scrollX + 5; y: 13; text: "PUNCH"; color: "#ffffff"; font.family: Theme.uiFont; font.pixelSize: 8; font.bold: true; font.letterSpacing: 1
            }
            Repeater {      // the song's sections, along the bottom of the ruler; click one to go to its start
                model: App.sections
                Rectangle {
                    readonly property bool here: App.sectionIndex === index
                    x: win.gridX + modelData.startBar * win.barWidth - win.scrollX + 1; width: Math.max(4, modelData.bars * win.barWidth - 2)
                    y: 17; height: 12; radius: 3
                    color: here ? Theme.accent : (Theme.dark ? "#3d5a4f" : "#b9c7bf"); opacity: 0.95
                    Accessible.role: Accessible.Button; Accessible.name: "Section " + modelData.name + ", from bar " + (modelData.startBar + 1)
                    Text { x: 5; width: parent.width - 8; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight; text: modelData.name; color: parent.here ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: 9; font.bold: true }
                    TapHandler { onTapped: App.seek(App.gridOffset + modelData.startBar * 4) }
                }
            }
            ChordRow {
                id: chordRow
                y: 30; width: parent.width; height: win.chordH; visible: App.chordsShown
                barWidth: win.barWidth; originX: win.gridX - win.scrollX; songBars: win.songBars
                openBeat: chordMenu.shown && !chordMenu.stretch ? chordMenu.beat : -1
                markFrom: chordMenu.shown && chordMenu.stretch ? chordMenu.beat : 0; markTo: chordMenu.shown && chordMenu.stretch ? chordMenu.markTo : 0
                onPicked: (beat, length, x) => win.openChord(beat, length, 0)
                onMarked: (from, to, x) => win.openChord(from, 4, to)
            }
            Rectangle { y: 30; width: parent.width; height: 1; color: Theme.border }
            Rectangle {   // the timeline sits below the bar: shadow under the ruler
                y: 31 + win.chordH; width: parent.width; height: 10
                gradient: Gradient { GradientStop { position: 0; color: Theme.dark ? "#66000000" : "#22000000" } GradientStop { position: 1; color: "#00000000" } }
            }
            Rectangle { x: -win.scrollX; y: 26; width: win.songBars * win.barWidth; height: 4; color: Theme.accent; opacity: 0.55 }   // the length of the song
            Rectangle { x: win.songBars * win.barWidth - win.scrollX; y: 30; width: Math.max(0, parent.width - x); height: parent.height; color: Theme.dark ? "#55000000" : "#18000000" }   // beyond the cycle
            Rectangle { x: App.positionBeats / 4 * win.barWidth - win.scrollX; width: 2; height: parent.height; color: Theme.accent; visible: x >= 0 }   // playhead
            Rectangle { visible: clipBar.visible && clipBar.place; x: win.pasteBeat / 4 * win.barWidth - win.scrollX; y: clipBar.laneY + 2; width: 2; height: Theme.trackHeight - 4; color: "#ffffff"; opacity: 0.8 }   // where Paste here goes
            ClipBar {
                id: clipBar
                readonly property int onTrack: place ? win.pasteTrack : win.selRegionTrack
                readonly property real head: 30 + win.chordH
                readonly property real laneY: head + onTrack * Theme.trackHeight - lanes.contentY
                readonly property real from: (place ? win.pasteBeat : win.selClip ? win.selClip.startBeat : 0) / 4 * win.barWidth - win.scrollX
                readonly property real to: from + (win.selClip ? win.selClip.lengthBeats / 4 * win.barWidth : 0)
                readonly property real under: laneY + Theme.trackHeight + 3
                place: win.pasteTrack >= 0
                visible: (place || (win.clipBarOpen && !!win.selClip && (!!win.selClip.audio || !!win.selClip.midi))) && App.recordState === 0
                         && to >= 0 && from <= timeline.width && laneY + Theme.trackHeight > head && laneY < timeline.height
                z: 8
                x: Math.max(8, Math.min(timeline.width - width - 8, from)); y: under + height <= timeline.height - 4 ? under : Math.max(head + 2, laneY - height - 3)
                onAsked: (what) => win.clipAsked(what)
            }
            Row {      // the chord row on or off, and zoom
                anchors { right: parent.right; bottom: parent.bottom; margins: 8 } spacing: 4; z: 5
                Rectangle {
                    visible: !App.tablet       // there it is in the bar
                    width: chordsText.width + 20; height: Math.round(24 * Theme.unit); radius: 6; opacity: 0.95
                    color: App.chordsShown ? Theme.accent : Theme.header; border.width: 1; border.color: App.chordsShown ? Theme.accent : Theme.border
                    Accessible.role: Accessible.CheckBox; Accessible.name: "Chord row"; Accessible.checked: App.chordsShown
                    Text { id: chordsText; anchors.centerIn: parent; text: "Chords"; color: App.chordsShown ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: true }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: win.toggleChords() }
                }
                Repeater {
                    model: [{ t: "−", n: "Zoom out", f: 1 / 1.5 }, { t: "+", n: "Zoom in", f: 1.5 }]
                    Rectangle {
                        width: Math.round(24 * Theme.unit); height: width; radius: 6; color: Theme.header; border.width: 1; border.color: Theme.border
                        opacity: (index === 0 ? win.zoom > 1 : win.zoom < win.maxZoom) ? 0.95 : 0.4
                        Accessible.role: Accessible.Button; Accessible.name: modelData.n
                        Text { anchors.centerIn: parent; text: modelData.t; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 15; font.bold: true }
                        MouseArea { anchors.fill: parent; onClicked: win.zoomAtPlayhead(modelData.f) }      // and not the track under it
                    }
                }
            }
            Rectangle {      // where the view sits in the song, when zoomed in
                visible: win.zoom > 1
                anchors.bottom: parent.bottom; height: 4; radius: 2; color: Theme.accent; opacity: 0.7
                x: lanes.contentX / lanes.contentWidth * parent.width; width: Math.max(24, lanes.width / lanes.contentWidth * parent.width)
            }
        }
        DropArea {
            anchors.fill: parent
            onDropped: (drop) => { if (drop.hasUrls) App.addAudioFiles(drop.urls) }
            Rectangle { anchors.fill: parent; visible: parent.containsDrag; color: "transparent"; border.width: 3; border.color: Theme.accent }
        }

        Item {   // the bottom editor: the Drummer for a Drummer track, the effect rack for an audio track
            id: editor
            anchors { left: parent.left; right: parent.right; bottom: status.top }
            readonly property int keysHeight: App.instrumentShown ? Math.round(104 * Theme.unit) : 0
            height: win.drumsOpen ? Math.round(Math.min(win.height * 0.56, 400 * Theme.unit)) : App.drummerShown ? Math.round(250 * Theme.unit) : App.effectsShown ? Math.round(210 * Theme.unit) + keysHeight : 0
            visible: height > 0 && !win.mixer
            DrumGrid { id: drumGrid; anchors.fill: parent; visible: win.drumsOpen; trackIndex: App.selectedTrack; onDone: win.drumsAsked = false }
            DrummerEditor { anchors.fill: parent; visible: App.drummerShown && !win.drumsOpen; onNotesAsked: win.openDrums(App.selectedTrack, section >= 0 ? App.sections[section].startBar * 4 : App.positionBeats - App.gridOffset); listOpen: drumPicker.shown ? win.drumList : ""; onListAsked: (which) => win.drumList = win.drumList === which ? "" : which; section: win.drumSectionTrack === App.selectedTrack ? win.drumSection : -1 }
            InstrumentPanel { anchors { left: parent.left; right: parent.right; top: parent.top } height: editor.keysHeight; visible: App.instrumentShown && !win.rollOpen; onPlayAsked: win.playOpen = true; onDrawAsked: win.drawNotes(); onSoundsAsked: { win.arpOpen = false; win.soundsOpen = !win.soundsOpen } onArpAsked: { win.soundsOpen = false; win.arpOpen = !win.arpOpen } }
            EffectRack { anchors { fill: parent; topMargin: editor.keysHeight } visible: App.effectsShown && !App.drummerShown && !win.rollOpen }
            PianoRoll { id: pianoRoll; anchors.fill: parent; visible: win.rollOpen; trackIndex: win.rollTrack; clipIndex: win.rollClip; onDone: { win.rollTrack = -1; win.rollClip = -1 } }
        }

        Loader {      // the big keyboard (android/PlayScreen.qml), kept once opened
            anchors { left: parent.left; right: parent.right; top: bar.bottom; bottom: status.top }
            z: 30
            active: App.tablet && (win.playShown || item !== null); visible: win.playShown
            source: App.tablet ? "PlayScreen.qml" : ""
            Binding { target: playScreen.item; property: "shown"; value: win.playShown; when: playScreen.item !== null }
            id: playScreen
            Connections { target: playScreen.item; ignoreUnknownSignals: true; function onClosed() { win.playOpen = false } }
        }

        SunoCard {       // stems downloaded from Suno, offered as they arrive; then Play and Undo
            anchors { right: parent.right; rightMargin: 16; bottom: editor.visible ? editor.top : updateBar.top; bottomMargin: 12 }
            z: 25
        }

        UpdateBar {      // a newer MusicBrew is offered here
            id: updateBar
            anchors { left: parent.left; right: parent.right; bottom: status.top }
            z: 20
            onRestartAsked: win.close()      // the usual questions about unsaved work come first
        }

        // ---------------- status bar ----------------
        Rectangle {
            id: status
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: Math.round(32 * Theme.unit)
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.lighter(Theme.panel, Theme.dark ? 1.18 : 1.04) }
                GradientStop { position: 1; color: Qt.darker(Theme.panel, Theme.dark ? 1.15 : 1.06) }
            }
            Rectangle { width: parent.width; height: 1; color: Theme.border }
            Rectangle { y: 1; width: parent.width; height: 1; color: Theme.dark ? "#1affffff" : "#b0ffffff" }
            // One slim line: what just happened on the left, the audio status on the right.
            Text {
                id: said
                anchors { left: parent.left; leftMargin: 20; right: audioRow.left; rightMargin: shareNow.visible ? shareNow.width + 36 : offerNow.visible ? offerNow.width + 36 : 24; verticalCenter: parent.verticalCenter }
                elide: Text.ElideRight
                text: App.message.length > 0 ? App.message : (App.touch ? "" : "Space: play   Enter: start   R: record   X: mixer   M: click   Ctrl+S: save")
                color: App.message.length > 0 ? Theme.text : Theme.subText; font.family: Theme.uiFont; font.pixelSize: 12
            }
            PillButton {       // tablet: beside the message that the export is done
                id: shareNow
                visible: App.justExported; text: "Share"; height: parent.height - 6
                x: Math.min(20 + said.implicitWidth + 12, audioRow.x - width - 24); anchors.verticalCenter: parent.verticalCenter
                onClicked: shareSheet.open()
            }
            PillButton {       // notes that came in another key than the song's
                id: offerNow
                visible: App.offer.length > 0; text: App.offer; height: parent.height - 6
                x: Math.min(20 + said.implicitWidth + 12, audioRow.x - width - 24); anchors.verticalCenter: parent.verticalCenter
                onClicked: App.takeOffer()
            }
            Row {
                id: audioRow
                anchors { right: parent.right; rightMargin: 20; verticalCenter: parent.verticalCenter }
                spacing: 8
                Rectangle { width: 9; height: 9; radius: 4.5; anchors.verticalCenter: parent.verticalCenter; color: App.audioOk ? "#58D68D" : "#FF5A4D" }
                Text { text: App.audioStatus; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 12 }
            }
        }
    }

    Loader { id: songPicker; active: App.tablet; source: App.tablet ? "SongPicker.qml" : "" }      // Android's own file chooser
}
