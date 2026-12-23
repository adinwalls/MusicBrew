// The window of one place in the chord row: which chord, how long, and copying. The row above it stays free, to go from one to the next. A tapped chord is heard at once, and the window
// stays open so several can be tried. With a stretch marked it copies, pastes or removes the whole stretch instead.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Item {
    id: root
    property bool shown: false
    property real beat: 0
    property real length: 4            // for a chord that is not there yet
    property real markTo: 0            // above `beat`: a stretch is marked, not one chord
    property real at: 0                // where the block is, in this item
    property real below: 0             // the row, which the window hangs under
    signal closed()
    signal moved(real beat, real length)
    visible: shown
    z: 90
    readonly property bool stretch: markTo > beat
    readonly property var chord: { const l = App.chords; for (let i = 0; i < l.length; ++i) if (Math.abs(l[i].beat - beat) < 1e-6) return l[i]; return null }
    readonly property int bar: Math.floor(beat / 4 + 1e-6) + 1
    readonly property int bh: Math.round(34 * Theme.unit)
    function put(r, k) { App.setChord(beat, length, r, k) }
    function last(beats) { if (chord) App.setChordLength(beat, beats); else length = beats }
    function next() {      // on to what follows: the next chord, or the next bar without one
        const from = beat + (chord ? chord.length : length), l = App.chords;
        let to = Math.floor(from / 4 + 1e-6) * 4 + 4;
        for (let i = 0; i < l.length; ++i) { if (Math.abs(l[i].beat - from) < 1e-6) { to = from + l[i].length; break } if (l[i].beat > from) { to = Math.min(to, l[i].beat); break } }
        root.moved(from, to - from);
    }
    component Key: Rectangle {
        id: key
        property string t: ""
        property bool on: false
        property int px: 12
        signal tapped()
        height: root.bh; radius: 6; color: on ? Theme.accent : hover.hovered ? (Theme.dark ? "#30ffffff" : "#ece8dc") : (Theme.dark ? "#14ffffff" : "#fbfaf6")
        border.width: 1; border.color: on ? Theme.accent : Theme.border; opacity: enabled ? 1 : 0.4
        Accessible.role: Accessible.Button; Accessible.name: t; Accessible.checked: on
        Text { anchors.centerIn: parent; text: key.t; color: key.on ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: Math.round(key.px * (Theme.touch ? 1.15 : 1)); font.bold: true }
        HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: key.tapped() }
    }
    component Head: Text { color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.4; topPadding: 4 }
    MouseArea { anchors { fill: parent; topMargin: root.below - 6 } acceptedButtons: Qt.AllButtons; onPressed: root.closed(); onWheel: (w) => w.accepted = true }
    Rectangle {
        id: panel
        x: Math.max(8, Math.min(root.width - width - 8, root.at - 40)); y: Math.max(4, Math.min(root.below, root.height - height - 4))
        width: Math.round(420 * (Theme.touch ? 1.2 : 1)); height: col.height + 26; radius: Math.min(Theme.radius, 8)
        color: Theme.panel; border.width: 1; border.color: Theme.accent
        MouseArea { anchors.fill: parent }
        Column {
            id: col
            x: 14; y: 12; width: parent.width - 28; spacing: 6
            Item {
                width: parent.width; height: Math.round(26 * Theme.unit)
                Row {
                    spacing: 12; height: parent.height
                    Text { visible: !root.stretch; anchors.verticalCenter: parent.verticalCenter; text: root.chord ? root.chord.name : "New chord"; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 20; font.bold: true }
                    Text { anchors.verticalCenter: parent.verticalCenter; text: !root.stretch ? "Bar " + root.bar : root.markTo - root.beat <= 4 ? "Bar " + root.bar : "Bars " + root.bar + " to " + Math.round(root.markTo / 4); color: root.stretch ? Theme.text : Theme.subText; font.family: Theme.uiFont; font.pixelSize: root.stretch ? 18 : 12; font.bold: root.stretch }
                }
                Row {
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter } spacing: 14
                    Key { visible: !root.stretch; t: "Next ›"; width: Math.round(66 * Theme.unit); height: Math.round(26 * Theme.unit); onTapped: root.next() }
                    Text { anchors.verticalCenter: parent.verticalCenter; text: "✕"; color: Theme.text; font.pixelSize: 14; Accessible.role: Accessible.Button; Accessible.name: "Close"; TapHandler { margin: 12; onTapped: root.closed() } }
                }
            }
            Column {
                visible: !root.stretch; width: parent.width; spacing: 6
                Head { text: (App.songKey !== "" ? "FITS THIS SONG" : App.chords.length > 0 ? "FITS THESE CHORDS" : "GO WELL TOGETHER") + " · " + App.chordKeyName.toUpperCase() }
                Row {
                    spacing: 5
                    Repeater { model: App.fittingChords; Key { t: modelData.name; px: 15; width: (col.width - 30) / 7; height: Math.round(42 * Theme.unit); on: !!root.chord && root.chord.root === modelData.root && root.chord.kind === modelData.kind; onTapped: root.put(modelData.root, modelData.kind) } }
                }
                Head { text: "ANY CHORD" }
                Row { spacing: 3; Repeater { model: App.chordRoots; Key { t: modelData; width: (col.width - 33) / 12; on: !!root.chord && root.chord.root === index; onTapped: root.put(index, root.chord ? root.chord.kind : 0) } } }
                Row { spacing: 4; Repeater { model: App.chordKinds; Key { t: modelData; width: (col.width - 24) / 7; on: !!root.chord && root.chord.kind === index; onTapped: root.put(root.chord ? root.chord.root : App.fittingChords[0].root, index) } } }
                Head { text: "LASTS" }
                Row {
                    spacing: 5
                    Repeater { model: [{ t: "½ bar", b: 2 }, { t: "1 bar", b: 4 }, { t: "2 bars", b: 8 }, { t: "4 bars", b: 16 }]; Key { t: modelData.t; width: (col.width - 20 - 84 * Theme.unit) / 4; on: Math.abs((root.chord ? root.chord.length : root.length) - modelData.b) < 1e-6; onTapped: root.last(modelData.b) } }
                    Key { t: "Remove"; width: 84 * Theme.unit; enabled: !!root.chord; onTapped: { root.length = root.chord.length; App.removeChords(root.beat, root.beat + root.length) } }
                }
            }
            Head { visible: !root.stretch; text: "COPY FROM HERE" }
            Row {
                visible: !root.stretch; spacing: 5
                Repeater { model: [2, 4, 8, 16]; Key { t: modelData + " bars"; width: (col.width - 20 - 84 * Theme.unit) / 4; onTapped: App.copyChords(root.beat, root.beat + modelData * 4) } }
                Key { t: "Paste"; width: 84 * Theme.unit; enabled: App.copiedChordBeats > 0; onTapped: App.pasteChords(root.beat) }
            }
            Row {
                visible: root.stretch; spacing: 5
                Key { t: "Copy"; width: (col.width - 10) / 3; onTapped: { App.copyChords(root.beat, root.markTo); root.closed() } }
                Key { t: "Paste here"; width: (col.width - 10) / 3; enabled: App.copiedChordBeats > 0; onTapped: { App.pasteChords(root.beat); root.closed() } }
                Key { t: "Remove"; width: (col.width - 10) / 3; onTapped: { App.removeChords(root.beat, root.markTo); root.closed() } }
            }
        }
    }
}
