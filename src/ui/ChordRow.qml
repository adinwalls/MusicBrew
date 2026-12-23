// The song's chords, along the top of the tracks: a block a chord, as wide as it lasts, with a "+" in every bar that has none.
// Tap one to choose it; drag along the row to mark a stretch to copy or remove.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Rectangle {
    id: root
    property real barWidth: 60
    property real originX: 0           // where bar 1 starts, in this row
    property real openBeat: -1         // the block whose window is open
    property real songBars: 16
    property real markFrom: 0          // the marked stretch, in beats
    property real markTo: 0
    signal picked(real beat, real length, real x)
    signal marked(real from, real to, real x)
    color: Theme.dark ? "#17251f" : "#E4E1D8"; clip: true
    readonly property var chords: App.chords
    // The bars without a chord, up to one past the last chord or the end of the song.
    readonly property var gaps: {
        const out = [], list = chords;
        const last = list.length > 0 ? list[list.length - 1].beat + list[list.length - 1].length : 0;
        const end = Math.max(Math.floor(songBars - App.gridOffset / 4 + 1e-6) * 4, Math.ceil(last / 4 - 1e-6) * 4 + 4);
        let at = 0;
        const fill = (to) => { while (at < to - 1e-6) { const next = Math.min(to, Math.floor(at / 4 + 1e-6) * 4 + 4); out.push({ beat: at, length: next - at }); at = next } };
        for (let i = 0; i < list.length; ++i) { fill(list[i].beat); at = list[i].beat + list[i].length }
        fill(end);
        return out;
    }
    readonly property int playingNow: {      // one search a tick, not one a block
        if (!App.playing) return -1;
        const at = App.positionBeats - App.gridOffset;
        for (let i = 0; i < chords.length; ++i) if (at >= chords[i].beat && at < chords[i].beat + chords[i].length) return i;
        return -1;
    }
    component Block: Rectangle {
        property real beat: 0
        property real length: 4
        property string label: ""
        property bool lit: false
        x: beat / 4 * root.barWidth + 1.5; width: Math.max(2, length / 4 * root.barWidth - 3); y: 4; height: root.height - 9; radius: Math.min(5, width / 2)
        Accessible.role: Accessible.Button
        Text {
            anchors { fill: parent; leftMargin: 2; rightMargin: 2 }
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
            visible: parent.width > 11; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 7
            text: parent.label; color: parent.lit ? Theme.accentText : Theme.text
            font.family: Theme.uiFont; font.pixelSize: Theme.touch ? 16 : 13; font.bold: true
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        TapHandler { gesturePolicy: TapHandler.DragThreshold; onTapped: root.picked(parent.beat, parent.length, root.originX + parent.x) }
    }
    Item {
        x: root.originX; height: parent.height
        Repeater {
            model: root.gaps
            Block { beat: modelData.beat; length: modelData.length; label: "+"; color: lit ? Theme.accent : "transparent"; lit: Math.abs(beat - root.openBeat) < 1e-6; opacity: lit ? 1 : 0.6; border.width: 1; border.color: Theme.border; Accessible.name: "Add a chord at bar " + (Math.floor(beat / 4 + 1e-6) + 1) }
        }
        Repeater {
            model: root.chords
            Block {
                beat: modelData.beat; length: modelData.length; label: modelData.name
                lit: index === root.playingNow || Math.abs(beat - root.openBeat) < 1e-6
                color: lit ? Theme.accent : (Theme.dark ? "#2f463d" : "#FBFAF6"); border.width: 1; border.color: lit ? Theme.accent : Theme.border
                Accessible.name: "Chord " + modelData.name + ", bar " + (Math.floor(beat / 4 + 1e-6) + 1)
            }
        }
        Rectangle {
            readonly property real a: drag.active ? Math.min(drag.from, drag.to) : root.markFrom
            readonly property real b: drag.active ? Math.max(drag.from, drag.to) : root.markTo
            visible: b > a; x: a / 4 * root.barWidth; width: (b - a) / 4 * root.barWidth; height: root.height - 1
            color: "transparent"; border.width: 2; border.color: Theme.accent; radius: 6
            Rectangle { anchors.fill: parent; color: Theme.accent; opacity: 0.2; radius: 6 }
        }
    }
    DragHandler {
        id: drag
        target: null; yAxis.enabled: false
        property real from: 0
        property real to: 0
        // Whole bars: from the one the drag began in to the one it is over.
        function barAt(x) { return Math.max(0, Math.floor((x - root.originX) / root.barWidth)) }
        function follow() { const a = barAt(centroid.pressPosition.x), b = barAt(centroid.position.x); from = Math.min(a, b) * 4; to = Math.max(a, b) * 4 + 4 }
        onActiveChanged: if (active) follow(); else root.marked(from, to, root.originX + from / 4 * root.barWidth)
        onCentroidChanged: if (active) follow()
    }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
}
