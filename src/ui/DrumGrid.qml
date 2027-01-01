// The drummer's notes: two bars at a time, a row for each drum of the kit. Tap an empty step to add a stroke, tap a stroke to
// take it away, drag it up or down to make it harder or softer. The strokes sit where they are played, a hair before or after
// the step as a real drummer does. The first change makes the section the person's own; "Back to the drummer" hands it back.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Rectangle {
    id: root
    color: Theme.header
    property int trackIndex: -1
    property int bar: 0                    // the first bar that is shown, from 0
    signal done()
    readonly property int stamp: App.laneStamps[trackIndex] || 0
    property int kitStamp: 0               // a drum was switched on or off
    Connections { target: App; enabled: root.visible; function onDrummerChanged() { ++root.kitStamp } function onTracksChanged() { ++root.kitStamp } }
    readonly property var place: { stamp; kitStamp; App.sections; return (visible && App.drumPlace(trackIndex, bar * 4)) || ({}) }
    readonly property int songBars: Math.max(1, Math.ceil((App.songBeats - App.gridOffset) / 4 - 1e-6))
    readonly property real from: bar * 4
    readonly property real to: Math.min(from + 8, place.end || from + 8)      // two bars, or one where the section ends
    readonly property var grids: [0.5, 0.25, 1 / 3]
    property int gridChoice: 1
    readonly property real step: grids[gridChoice]
    readonly property var rows: { kitStamp; return visible ? App.drumRows(trackIndex, from) : [] }
    readonly property var strokes: {
        stamp; kitStamp;
        var out = [], flat = visible ? App.drumHits(trackIndex, Math.max(0, from - step / 2), to - step / 2) : [], row = {};
        for (var r = 0; r < rows.length; ++r) row[rows[r].piece] = r;
        for (var i = 0; i + 2 < flat.length; i += 3) if (row[flat[i + 1]] !== undefined) out.push({ beat: flat[i] - from, row: row[flat[i + 1]], velocity: flat[i + 2] });
        return out;
    }
    readonly property real rowH: Math.round((Theme.touch ? 30 : 23) * Theme.unit)
    readonly property real beatW: view.width / 8
    readonly property real stepW: step * beatW
    function show(beat) { bar = Math.max(0, Math.min(songBars - 1, Math.floor(beat / 4 + 1e-6))) }
    function next() { if (to < songBars * 4 - 1e-6) bar = Math.round(to / 4) }
    function back() { if (bar > 0) { var p = App.drumPlace(trackIndex, bar * 4 - 1); bar = Math.max(bar - 2, Math.round(p.start / 4)) } }
    onSongBarsChanged: if (bar >= songBars) bar = songBars - 1
    Rectangle { width: parent.width; height: 1; color: Theme.border }

    Item {      // ---- the bar above the notes ----
        id: top
        x: 14; width: parent.width - 28; height: Math.round(42 * Theme.unit)
        readonly property real h: Math.round(28 * Theme.unit)
        Row {
            anchors.verticalCenter: parent.verticalCenter; spacing: 10
            Text { anchors.verticalCenter: parent.verticalCenter; text: "DRUM NOTES"; color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.8 }
            PillButton { anchors.verticalCenter: parent.verticalCenter; height: top.h; text: "◄"; Accessible.name: "Earlier bars"; enabled: root.bar > 0; opacity: enabled ? 1 : 0.4; onClicked: root.back() }
            Text {
                anchors.verticalCenter: parent.verticalCenter; width: Math.round(150 * Theme.unit); horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
                text: (App.sections.length > 0 ? root.place.name + " · " : "") + (root.to - root.from > 4.5 ? "Bars " + (root.bar + 1) + "–" + (root.bar + 2) : "Bar " + (root.bar + 1))
                color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: true
            }
            PillButton { anchors.verticalCenter: parent.verticalCenter; height: top.h; text: "►"; Accessible.name: "Later bars"; enabled: root.to < root.songBars * 4 - 0.01; opacity: enabled ? 1 : 0.4; onClicked: root.next() }
            Segment { anchors.verticalCenter: parent.verticalCenter; height: top.h; labels: ["1/8", "1/16", "Triplets"]; current: root.gridChoice; onPicked: (i) => root.gridChoice = i }
            PillButton { anchors.verticalCenter: parent.verticalCenter; height: top.h; visible: root.place.own === true; text: "Back to the drummer"; onClicked: App.backToDrummer(root.trackIndex, root.from) }
        }
        Text {
            anchors { right: doneButton.left; rightMargin: 14; verticalCenter: parent.verticalCenter }
            visible: top.width > (root.place.own ? 1240 : 1060) * Math.max(1, Theme.unit * 0.9)
            text: (Theme.touch ? "Tap" : "Click") + " to add or remove · drag up or down for harder or softer"
            color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11
        }
        PillButton { id: doneButton; anchors { right: parent.right; verticalCenter: parent.verticalCenter } height: top.h; text: "Done"; onClicked: root.done() }
    }

    Item {      // ---- the drums down the left: tap one to hear it ----
        id: names
        x: 14; width: Math.round(104 * Theme.unit); clip: true
        anchors { top: top.bottom; bottom: parent.bottom; bottomMargin: 8 }
        Column {
            y: -view.contentY
            Repeater {
                model: root.rows
                Rectangle {
                    width: names.width - 4; height: root.rowH - 2; radius: 5
                    color: hear.pressed ? Theme.accent : Theme.panel; border.width: 1; border.color: Theme.border
                    opacity: modelData.on ? 1 : 0.45
                    Accessible.role: Accessible.Button; Accessible.name: modelData.name + (modelData.on ? "" : " (switched off)") + ": hear it"
                    Text { x: 8; width: parent.width - 12; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight; text: modelData.name; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 11 }
                    TapHandler { id: hear; onPressedChanged: if (pressed) App.hearDrum(root.trackIndex, modelData.piece, 0.8) }
                }
            }
        }
    }
    Flickable {
        id: view
        anchors { left: names.right; right: parent.right; rightMargin: 14; top: top.bottom; bottom: parent.bottom; bottomMargin: 8 }
        contentWidth: width; contentHeight: root.rows.length * root.rowH
        clip: true; boundsBehavior: Flickable.StopAtBounds; flickableDirection: Flickable.VerticalFlick
        interactive: Theme.touch === true
        Rectangle { width: (root.to - root.from) * root.beatW; height: view.contentHeight; color: Theme.timeline }
        Canvas {        // the steps
            id: paper
            width: view.width; height: Math.max(1, view.contentHeight)
            property var look: [root.stepW, root.rowH, root.rows.length, root.to - root.from, Theme.dark]
            onLookChanged: requestPaint()
            onPaint: {
                var c = getContext("2d"), n = Math.round((root.to - root.from) / root.step), ink = Theme.dark ? "255,255,255" : "0,0,0";
                c.clearRect(0, 0, width, height);
                for (var s = 0; s < n; ++s) {
                    c.fillStyle = "rgba(" + ink + "," + (Math.floor(s * root.step + 1e-6) % 2 === 0 ? 0.085 : 0.045) + ")";
                    for (var r = 0; r < root.rows.length; ++r) c.fillRect(s * root.stepW + 1, r * root.rowH + 1, root.stepW - 2, root.rowH - 3);
                }
                for (var b = 4; b < root.to - root.from; b += 4) { c.fillStyle = "rgba(" + ink + ",0.5)"; c.fillRect(Math.round(b * root.beatW) - 1, 0, 2, height); }
            }
        }
        Repeater {
            model: root.strokes
            Item {
                readonly property bool held: touch.held && touch.row === modelData.row && touch.step === touch.stepOf(modelData.beat)
                readonly property real velocity: held && touch.dragged ? touch.velocity : modelData.velocity
                readonly property bool on: (root.rows[modelData.row] || {}).on !== false
                x: Math.max(0, modelData.beat * root.beatW) + 1; y: modelData.row * root.rowH + 1; width: Math.max(6, Math.min(root.stepW, root.beatW / 3) - 3); height: root.rowH - 3
                opacity: on ? 1 : 0.3
                Rectangle { anchors.fill: parent; radius: 4; color: Theme.drumRegion; opacity: 0.35 }
                Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: Math.max(3, parent.height * parent.velocity); radius: 4; color: Theme.drumRegion; border.width: parent.held ? 2 : 0; border.color: Theme.accent }
            }
        }
        MouseArea {
            id: touch
            width: (root.to - root.from) * root.beatW; height: view.contentHeight
            property int row: -1
            property int step: -1
            property bool held: false          // a stroke is under the finger
            property bool dragged: false
            property real startY: 0
            property real startVelocity: 0.8
            property real velocity: 0.8
            function stepOf(beat) { return Math.round(beat / root.step) }
            preventStealing: held
            onPressed: (m) => {
                row = Math.floor(m.y / root.rowH); step = Math.floor(m.x / root.stepW); held = false; dragged = false; startY = m.y;
                for (var pass = 0; pass < 2 && !held; ++pass)       // first a stroke that is drawn here, then one that belongs to this step
                    for (var i = 0; i < root.strokes.length && !held; ++i) {
                        var s = root.strokes[i], x = Math.max(0, s.beat * root.beatW);
                        if (s.row === row && (pass === 0 ? m.x >= x && m.x < x + Math.min(root.stepW, root.beatW / 3) : stepOf(s.beat) === step)) { held = true; step = stepOf(s.beat); startVelocity = velocity = s.velocity }
                    }
            }
            onPositionChanged: (m) => {
                if (!held || (!dragged && Math.abs(m.y - startY) < 6)) return;
                dragged = true; velocity = Math.max(0.05, Math.min(1, startVelocity + (startY - m.y) / (root.rowH * 3)));
            }
            onReleased: (m) => {
                var r = root.rows[row], beat = root.from + step * root.step, wasHeld = held, wasDragged = dragged;
                held = false; dragged = false;
                if (!r || beat < 0) return;
                if (wasDragged) App.setDrumHard(root.trackIndex, r.piece, beat, root.step, velocity);
                else if (wasHeld || (m.x >= 0 && m.x < width && Math.floor(m.y / root.rowH) === row)) App.tapDrum(root.trackIndex, r.piece, beat, root.step);
            }
            onCanceled: { held = false; dragged = false }
        }
        Rectangle {     // the playhead
            readonly property real at: App.positionBeats - App.gridOffset - root.from
            visible: root.visible && at >= 0 && at <= root.to - root.from
            x: at * root.beatW; width: 1; height: view.contentHeight; color: Theme.accent; z: 3
        }
        WheelHandler {
            acceptedDevices: PointerDevice.AllDevices
            onWheel: (ev) => view.contentY = Math.max(0, Math.min(Math.max(0, view.contentHeight - view.height), view.contentY - ev.angleDelta.y / 120 * root.rowH * 2))
        }
    }
}
