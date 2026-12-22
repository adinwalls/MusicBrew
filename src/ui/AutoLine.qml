// A track's automation line: one control of the track drawn over the song. Click the line (or anywhere on the
// track) to add a point and drag it; drag a point to move it; double-click or right-click a point to remove it.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Item {
    id: root
    property int trackIndex: 0
    property var line: ({})            // {id, name, points: [beat, value, ...], now}
    property real barWidth: 100
    property real viewX: 0             // how far the timeline is scrolled, so the name stays in sight
    readonly property var points: line.points || []
    readonly property int count: points.length / 2
    readonly property real pad: 9      // the line never touches the track's edges
    property int held: -1              // the point being dragged
    property int near: -1              // the point under the pointer
    function xOf(beat) { return beat / 4 * barWidth }
    function yOf(value) { return pad + (1 - value) * (height - 2 * pad) }
    function beatAt(x) { return Math.max(0, x / barWidth * 4) }
    function valueAt(y) { return Math.max(0, Math.min(1, 1 - (y - pad) / (height - 2 * pad))) }
    function pointAt(x, y) {
        var best = -1, bestD = Theme.touch ? 22 : 10;
        for (var i = 0; i < count; ++i) {
            var d = Math.hypot(xOf(points[2 * i]) - x, yOf(points[2 * i + 1]) - y);
            if (d < bestD) { bestD = d; best = i }
        }
        return best;
    }
    onPointsChanged: canvas.requestPaint()
    onBarWidthChanged: canvas.requestPaint()
    onNearChanged: canvas.requestPaint()
    onHeldChanged: canvas.requestPaint()
    onViewXChanged: canvas.requestPaint()

    Rectangle { anchors.fill: parent; color: Theme.dark ? "#8c0f1a17" : "#8cF4F3EF" }     // the clips step back while the line is worked on

    Rectangle {     // which control this is (under the line, so a point up here can still be seen)
        x: root.viewX + 6; y: 3; radius: 4; height: 16; width: tag.implicitWidth + 12
        color: Theme.accent
        Text { id: tag; anchors.centerIn: parent; text: root.line.name || ""; color: Theme.accentText; font.family: Theme.uiFont; font.pixelSize: 10; font.bold: true }
    }
    Canvas {     // only the part in sight is drawn, however long the song
        id: canvas
        x: Math.max(0, root.viewX - 40); width: Math.min(root.width - x, 4000); height: root.height
        onXChanged: requestPaint()
        onPaint: {
            var g = getContext("2d");
            g.clearRect(0, 0, width, height);
            g.lineWidth = 2; g.strokeStyle = Theme.accent; g.fillStyle = Theme.accent;
            var n = root.count, p = root.points, i;
            g.beginPath();
            if (n === 0) {      // no points yet: where the control stands now, dashed
                var y0 = root.yOf(root.line.now === undefined ? 0.5 : root.line.now);
                for (var d = 0; d < width; d += 12) { g.moveTo(d, y0); g.lineTo(d + 6, y0) }
            } else {
                g.moveTo(0, root.yOf(p[1]));
                for (i = 0; i < n; ++i) g.lineTo(root.xOf(p[2 * i]) - x, root.yOf(p[2 * i + 1]));
                g.lineTo(width, root.yOf(p[2 * n - 1]));
            }
            g.stroke();
            for (i = 0; i < n; ++i) {
                var px = root.xOf(p[2 * i]) - x, py = root.yOf(p[2 * i + 1]);
                if (px < -10 || px > width + 10) continue;
                var big = i === root.held || i === root.near;
                g.beginPath(); g.arc(px, py, big ? 6.5 : 4.5, 0, 2 * Math.PI); g.fillStyle = Theme.accent; g.fill();
                g.beginPath(); g.arc(px, py, big ? 3 : 2, 0, 2 * Math.PI); g.fillStyle = Theme.dark ? "#13201C" : "#FFFFFF"; g.fill();
            }
        }
    }

    Rectangle {     // the value of the point in hand, or under the pointer
        readonly property int which: root.held >= 0 ? root.held : root.near
        visible: which >= 0 && which < root.count
        x: visible ? Math.max(root.viewX + 2, root.xOf(root.points[2 * which]) + 10) : 0
        y: visible ? Math.max(2, Math.min(root.height - height - 2, root.yOf(root.points[2 * which + 1]) - height - 6)) : 0
        radius: 4; height: 17; width: value.implicitWidth + 10; color: Theme.lcd
        Text { id: value; anchors.centerIn: parent; color: Theme.lcdText; font.family: Theme.uiFont; font.pixelSize: 10; font.bold: true
               text: parent.visible ? App.autoText(root.trackIndex, root.points[2 * parent.which + 1]) : "" }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton      // the middle button still moves the view
        hoverEnabled: true
        preventStealing: true
        Accessible.name: "Automation line: " + (root.line.name || "")
        onPositionChanged: (m) => {
            if (root.held >= 0 && (pressedButtons & Qt.LeftButton)) {
                var beat = root.beatAt(m.x);
                root.held = App.moveAutoPoint(root.trackIndex, root.held, App.snapBeat(beat, root.barWidth / 4, m.modifiers & Qt.ShiftModifier), root.valueAt(m.y));
            } else root.near = root.pointAt(m.x, m.y);
        }
        onExited: root.near = -1
        onPressed: (m) => {
            App.selectedTrack = root.trackIndex;
            var hit = root.pointAt(m.x, m.y);
            if (m.button === Qt.RightButton) { if (hit >= 0) App.removeAutoPoint(root.trackIndex, hit); root.near = -1; return }
            root.held = hit >= 0 ? hit : App.addAutoPoint(root.trackIndex, App.snapBeat(root.beatAt(m.x), root.barWidth / 4, m.modifiers & Qt.ShiftModifier), root.valueAt(m.y));
        }
        onReleased: { root.held = -1 }
        onDoubleClicked: (m) => { var hit = root.pointAt(m.x, m.y); if (hit >= 0) App.removeAutoPoint(root.trackIndex, hit); root.held = -1; root.near = -1 }
    }
}
