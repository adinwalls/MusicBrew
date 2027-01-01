// The piano roll: the notes of one clip on an instrument track, to draw and change with the mouse or a finger.
// Click an empty spot to add a note; drag a note to move it, its right end to make it longer or shorter.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Rectangle {
    id: root
    color: Theme.header
    property int trackIndex: -1
    property int clipIndex: -1
    signal done()
    readonly property var clip: (App.lanes[trackIndex] || [])[clipIndex] || null
    readonly property bool there: !!clip && !!clip.midi
    readonly property real len: there ? clip.lengthBeats : 4
    readonly property bool bass: (Song.tracks[trackIndex] || {}).bass === true
    readonly property int lowest: bass ? 24 : 36
    readonly property int highest: bass ? 72 : 96
    readonly property int rows: highest - lowest + 1
    readonly property real rowH: Math.round(13 * Theme.unit)
    readonly property real beatW: Math.max((view.width - 2) / len, 26)
    readonly property var grids: [1, 0.5, 0.25]
    property int gridChoice: 2
    readonly property real grid: grids[gridChoice]
    property real drawLength: 1           // new notes are as long as the last one that was set
    property int selectedNote: -1         // its number in the clip
    // Bar and beat lines are counted from the song's first bar line, wherever the clip starts.
    readonly property real origin: there ? clip.startBeat - App.gridOffset : 0
    function snapped(beat, down) {
        var g = grid, v = (origin + beat) / g;
        return (down ? Math.floor(v + 1e-6) : Math.round(v)) * g - origin;
    }
    readonly property var notes: {
        var out = [], flat = there ? clip.notes : [];
        for (var i = 0; i + 4 < flat.length; i += 5) out.push({ beat: flat[i], length: flat[i + 1], pitch: flat[i + 2], velocity: flat[i + 3], number: flat[i + 4] });
        return out;
    }
    function noteNumbered(n) { for (var i = 0; i < notes.length; ++i) if (notes[i].number === n) return notes[i]; return null }
    readonly property var chosen: noteNumbered(selectedNote)
    function isBlack(p) { return [1, 3, 6, 8, 10].indexOf(p % 12) >= 0 }
    function sound(pitch, velocity) { App.playNote(pitch, velocity); hush.pitch = pitch; hush.restart() }
    Timer { id: hush; property int pitch: 60; interval: 260; onTriggered: App.playNote(pitch, 0) }
    function removeSelected() { if (selectedNote >= 0) { App.removeNote(trackIndex, clipIndex, selectedNote); selectedNote = -1 } }
    onThereChanged: if (!there) Qt.callLater(root.done)      // the clip was removed, or its track
    onClipIndexChanged: { selectedNote = -1; centre.restart() }
    onVisibleChanged: if (visible) centre.restart()
    Timer {     // show the clip's notes (or the middle of the keyboard) when the roll opens
        id: centre; interval: 1
        onTriggered: {
            var lo = 127, hi = 0;
            for (var i = 0; i < root.notes.length; ++i) { lo = Math.min(lo, root.notes[i].pitch); hi = Math.max(hi, root.notes[i].pitch) }
            var mid = root.notes.length > 0 ? (lo + hi) / 2 : (root.bass ? 40 : 64);
            view.contentY = Math.max(0, Math.min(view.contentHeight - view.height, (root.highest - mid) * root.rowH - view.height / 2));
        }
    }
    Rectangle { width: parent.width; height: 1; color: Theme.border }

    Item {      // ---- the bar above the notes ----
        id: bar
        x: 14; width: parent.width - 28; height: Math.round(42 * Theme.unit)
        Row {
            anchors.verticalCenter: parent.verticalCenter; spacing: 12
            Text { anchors.verticalCenter: parent.verticalCenter; text: "NOTES"; color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.8 }
            Text { anchors.verticalCenter: parent.verticalCenter; text: root.there ? root.clip.name : ""; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 12 }
            Text { anchors.verticalCenter: parent.verticalCenter; text: "Grid"; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11; leftPadding: 8 }
            Segment { anchors.verticalCenter: parent.verticalCenter; height: Math.round(28 * Theme.unit); labels: ["1/4", "1/8", "1/16"]; current: root.gridChoice; onPicked: (i) => root.gridChoice = i }
            PillButton { anchors.verticalCenter: parent.verticalCenter; height: Math.round(28 * Theme.unit); text: "Fix timing"; onClicked: App.fixTiming(root.trackIndex, root.clipIndex, root.grid) }
            Row {       // the whole clip, a semitone at a time
                anchors.verticalCenter: parent.verticalCenter; spacing: 6; visible: !root.chosen
                Text { anchors.verticalCenter: parent.verticalCenter; text: "Semitone"; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11; leftPadding: 8 }
                PillButton { anchors.verticalCenter: parent.verticalCenter; height: Math.round(28 * Theme.unit); text: "▼"; Accessible.name: "Every note a semitone lower"; onClicked: App.shiftNotes(root.trackIndex, root.clipIndex, -1) }
                PillButton { anchors.verticalCenter: parent.verticalCenter; height: Math.round(28 * Theme.unit); text: "▲"; Accessible.name: "Every note a semitone higher"; onClicked: App.shiftNotes(root.trackIndex, root.clipIndex, 1) }
            }
            Row {       // the selected note: how hard it is played, and a way to remove it
                anchors.verticalCenter: parent.verticalCenter; spacing: 8; visible: !!root.chosen
                Text { anchors.verticalCenter: parent.verticalCenter; text: "Soft"; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11; leftPadding: 8 }
                Rectangle {
                    id: hardness
                    anchors.verticalCenter: parent.verticalCenter; width: 120; height: 8; radius: 4
                    color: Theme.dark ? "#59000000" : "#24000000"
                    readonly property real value: root.chosen ? root.chosen.velocity : 0.8
                    Accessible.role: Accessible.Slider; Accessible.name: "How hard the selected note is played"
                    Rectangle { width: parent.width * hardness.value; height: parent.height; radius: 4; color: Theme.accent }
                    Rectangle { x: parent.width * hardness.value - 7; y: -4; width: 14; height: 16; radius: 4; color: "#f4f1ea"; border.width: 1; border.color: "#60000000" }
                    MouseArea {
                        anchors { fill: parent; margins: -10 }
                        function set(mx) { App.setNoteVelocity(root.trackIndex, root.clipIndex, root.selectedNote, Math.max(0.05, Math.min(1, (mx - 10) / hardness.width))) }
                        onPressed: (m) => set(m.x)
                        onPositionChanged: (m) => { if (pressed) set(m.x) }
                        onReleased: if (root.chosen) root.sound(root.chosen.pitch, root.chosen.velocity)
                    }
                }
                Text { anchors.verticalCenter: parent.verticalCenter; text: "Hard"; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11 }
                PillButton { anchors.verticalCenter: parent.verticalCenter; height: Math.round(28 * Theme.unit); text: "Delete note"; onClicked: root.removeSelected() }
            }
        }
        Text {
            anchors { right: doneButton.left; rightMargin: 14; verticalCenter: parent.verticalCenter }
            visible: !root.chosen && bar.width > 1060
            text: "Click to add a note · drag to move · drag its end to stretch"
            color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11
        }
        PillButton { id: doneButton; anchors { right: parent.right; verticalCenter: parent.verticalCenter } height: Math.round(28 * Theme.unit); text: "Done"; onClicked: root.done() }
    }

    Item {      // ---- the keys down the left: click one to hear it ----
        id: keyColumn
        x: 14; width: Math.round(46 * Theme.unit); clip: true
        anchors { top: bar.bottom; bottom: parent.bottom; bottomMargin: 8 }
        Column {
            y: -view.contentY
            Repeater {
                model: root.rows
                Rectangle {
                    readonly property int pitch: root.highest - index
                    width: keyColumn.width; height: root.rowH
                    color: root.isBlack(pitch) ? "#1c1c1e" : "#f4f1ea"
                    border.width: 1; border.color: "#30000000"
                    Text { visible: parent.pitch % 12 === 0; anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter } text: "C" + (Math.floor(parent.pitch / 12) - 1); color: "#90000000"; font.family: Theme.uiFont; font.pixelSize: 9 }
                    TapHandler { onPressedChanged: if (pressed) root.sound(parent.pitch, 0.75) }
                }
            }
        }
    }
    Flickable {
        id: view
        anchors { left: keyColumn.right; right: parent.right; rightMargin: 14; top: bar.bottom; bottom: parent.bottom; bottomMargin: 8 }
        contentWidth: Math.max(width, root.len * root.beatW); contentHeight: root.rows * root.rowH
        clip: true; boundsBehavior: Flickable.StopAtBounds
        interactive: Theme.touch === true      // with a mouse the wheel scrolls, and a drag draws or moves notes
        Rectangle { width: view.contentWidth; height: view.contentHeight; color: Theme.timeline }
        Canvas {        // rows shaded like the keys, with beat and bar lines
            id: paper
            width: Math.min(view.contentWidth, 8000); height: view.contentHeight
            property real bw: root.beatW
            property real org: root.origin
            property real g: root.grid
            onBwChanged: requestPaint()
            onOrgChanged: requestPaint()
            onGChanged: requestPaint()
            onWidthChanged: requestPaint()
            onPaint: {
                var c = getContext("2d"); c.clearRect(0, 0, width, height);
                for (var r = 0; r < root.rows; ++r) {
                    var p = root.highest - r;
                    if (root.isBlack(p)) { c.fillStyle = "rgba(0,0,0,0.16)"; c.fillRect(0, r * root.rowH, width, root.rowH); }
                    if (p % 12 === 0) { c.fillStyle = "rgba(128,128,128,0.45)"; c.fillRect(0, (r + 1) * root.rowH - 1, width, 1); }
                }
                var first = Math.ceil(org / g - 1e-6) * g - org;
                for (var b = first; b <= root.len + 1e-6; b += g) {
                    var abs = org + b, whole = Math.abs(abs - Math.round(abs)) < 1e-4, barLine = whole && Math.round(abs) % 4 === 0;
                    if (!whole && g * bw < 9) continue;
                    c.fillStyle = barLine ? "rgba(128,128,128,0.75)" : whole ? "rgba(128,128,128,0.38)" : "rgba(128,128,128,0.16)";
                    c.fillRect(Math.round(b * bw), 0, 1, height);
                }
            }
        }
        MouseArea {     // an empty spot: add a note there
            width: view.contentWidth; height: view.contentHeight
            onClicked: (m) => {
                var beat = Math.max(0, root.snapped(m.x / root.beatW, true)), pitch = root.highest - Math.floor(m.y / root.rowH);
                if (beat >= root.len) return;
                root.selectedNote = App.addNote(root.trackIndex, root.clipIndex, beat, root.drawLength, pitch, 0.8);
                root.sound(pitch, 0.8);
            }
        }
        Repeater {
            model: root.notes
            Rectangle {
                id: noteBox
                readonly property var note: modelData
                readonly property bool picked: note.number === root.selectedNote
                property real dx: 0     // while it is being dragged
                property int dp: 0
                property real dl: 0
                x: (note.beat + dx) * root.beatW; y: (root.highest - note.pitch - dp) * root.rowH + 1
                width: Math.max(5, (note.length + dl) * root.beatW - 1); height: root.rowH - 2; radius: 3
                color: Qt.lighter(Theme.trackColor(Song.tracks, root.trackIndex), 0.85 + 0.6 * note.velocity)
                border.width: picked ? 2 : 1; border.color: picked ? (Theme.dark ? "#ffffff" : "#202020") : "#60000000"
                z: picked ? 2 : 1
                MouseArea {     // the body: move in time and up or down
                    anchors.fill: parent
                    cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                    property real sx: 0
                    property real sy: 0
                    property bool moved: false
                    preventStealing: true
                    onPressed: (m) => { var at = mapToItem(view.contentItem, m.x, m.y); sx = at.x; sy = at.y; moved = false; root.selectedNote = noteBox.note.number; root.sound(noteBox.note.pitch, noteBox.note.velocity) }
                    onPositionChanged: (m) => {
                        var at = mapToItem(view.contentItem, m.x, m.y);
                        var free = !!(m.modifiers & Qt.ShiftModifier), to = noteBox.note.beat + (at.x - sx) / root.beatW;
                        if (!free) to = root.snapped(to, false);
                        noteBox.dx = Math.max(0, Math.min(root.len - 0.05, to)) - noteBox.note.beat;
                        var dp = Math.max(root.lowest - noteBox.note.pitch, Math.min(root.highest - noteBox.note.pitch, -Math.round((at.y - sy) / root.rowH)));
                        if (dp !== noteBox.dp) { noteBox.dp = dp; root.sound(noteBox.note.pitch + dp, noteBox.note.velocity) }
                        if (Math.abs(at.x - sx) > 3 || dp !== 0) moved = true;
                    }
                    onReleased: {
                        var beat = noteBox.note.beat + noteBox.dx, pitch = noteBox.note.pitch + noteBox.dp, did = moved && (Math.abs(noteBox.dx) > 1e-6 || noteBox.dp !== 0);
                        if (did) App.setNote(root.trackIndex, root.clipIndex, noteBox.note.number, beat, noteBox.note.length, pitch);
                        else { noteBox.dx = 0; noteBox.dp = 0 }
                    }
                    onDoubleClicked: { root.selectedNote = noteBox.note.number; root.removeSelected() }
                }
                MouseArea {     // the right end: longer or shorter
                    anchors { right: parent.right; top: parent.top; bottom: parent.bottom } width: Math.min(8, parent.width / 2)
                    cursorShape: Qt.SizeHorCursor
                    property real sx: 0
                    preventStealing: true
                    onPressed: (m) => { sx = mapToItem(view.contentItem, m.x, m.y).x; root.selectedNote = noteBox.note.number }
                    onPositionChanged: (m) => {
                        var end = noteBox.note.beat + noteBox.note.length + (mapToItem(view.contentItem, m.x, m.y).x - sx) / root.beatW;
                        if (!(m.modifiers & Qt.ShiftModifier)) end = root.snapped(end, false);
                        noteBox.dl = Math.max(Math.min(root.grid, noteBox.note.length), Math.min(root.len - noteBox.note.beat, end - noteBox.note.beat)) - noteBox.note.length;
                    }
                    onReleased: {
                        var length = noteBox.note.length + noteBox.dl;
                        if (Math.abs(noteBox.dl) > 1e-6) { root.drawLength = length; App.setNote(root.trackIndex, root.clipIndex, noteBox.note.number, noteBox.note.beat, length, noteBox.note.pitch) }
                        else noteBox.dl = 0;
                    }
                }
            }
        }
        Rectangle {     // the playhead
            visible: root.there && x >= 0 && x <= root.len * root.beatW
            x: root.there ? (App.positionBeats - root.clip.startBeat) * root.beatW : 0
            width: 1; height: view.contentHeight; color: Theme.accent; z: 3
        }
        WheelHandler {
            acceptedDevices: PointerDevice.AllDevices      // some desktops report a mouse wheel as a touchpad
            onWheel: (ev) => {
                if (ev.modifiers & Qt.ShiftModifier || ev.angleDelta.x !== 0)
                    view.contentX = Math.max(0, Math.min(view.contentWidth - view.width, view.contentX - (ev.angleDelta.x !== 0 ? ev.angleDelta.x : ev.angleDelta.y) / 120 * 80));
                else view.contentY = Math.max(0, Math.min(view.contentHeight - view.height, view.contentY - ev.angleDelta.y / 120 * root.rowH * 3));
            }
        }
    }
}
