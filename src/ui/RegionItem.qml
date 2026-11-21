// A region on the timeline: audio shows its waveform, a drum pattern shows its hits (percussion and cymbals on top, kick at the bottom).
import QtQuick
import MusicBrew
import MusicBrew.Backend

Rectangle {
    id: root
    property var region: ({})
    property string kind: "audio"
    property real barWidth: 60
    // Audio regions can be moved (also onto another audio track) and trimmed at both ends.
    property int trackIndex: -1
    property int regionIndex: -1
    property bool selected: false
    signal picked()
    readonly property bool editable: !!region.audio
    readonly property real beatW: barWidth / 4
    readonly property real start: region.startBeat || 0
    readonly property real len: region.lengthBeats || 0
    property real moveX: 0
    property real moveY: 0
    property real cutL: 0
    property real cutR: 0
    readonly property bool busy: mover.active || leftCut.active || rightCut.active
    z: busy ? 5 : 0
    opacity: mover.active ? 0.8 : 1
    readonly property color base: kind === "drums" ? Theme.drumRegion : Theme.audioRegion
    x: start * beatW + 1 + moveX + cutL
    width: Math.max(4, len * beatW - 2 - cutL + cutR)
    y: 4 + moveY; height: Theme.trackHeight - 8
    radius: Math.min(Theme.radius, 8); clip: true
    border.width: selected ? 2 : 1; border.color: selected ? Theme.accent : Qt.darker(base, 1.35)
    gradient: Gradient {
        GradientStop { position: 0; color: Qt.lighter(root.base, 1.15) }
        GradientStop { position: 1; color: Qt.darker(root.base, 1.2) }
    }
    Rectangle { width: parent.width; height: 16; color: "#40000000" }
    Rectangle { y: 1; x: 1; width: parent.width - 2; height: 1; color: "#40ffffff" }
    Text { x: 7; y: 2; width: parent.width - 12; elide: Text.ElideRight; text: root.region.name || ""; color: "#ffffff"; font.family: Theme.uiFont; font.pixelSize: 10; font.bold: true }
    Canvas {
        id: wave
        x: 0; y: 17; width: parent.width; height: parent.height - 19
        property var peaks: root.region.peaks || []
        property var hits: root.region.hits || []
        onPeaksChanged: requestPaint()
        onHitsChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            var c = getContext("2d"), n = peaks.length, mid = height / 2;
            c.clearRect(0, 0, width, height);
            if (hits.length > 0) {
                var rowOf = [5, 4, 2, 3, 1, 0], rows = 6, rh = height / rows, len = root.region.lengthBeats || 1;
                for (var k = 0; k + 2 < hits.length; k += 3) {
                    var v = hits[k + 2];
                    c.fillStyle = "rgba(255,255,255," + (0.35 + 0.6 * v).toFixed(2) + ")";
                    var hh = Math.max(2, (rh - 2) * (0.45 + 0.55 * v));
                    c.fillRect(hits[k] / len * width, rowOf[hits[k + 1]] * rh + (rh - hh) / 2, Math.max(2, width / len / 6), hh);
                }
                return;
            }
            if (n === 0) return;
            c.fillStyle = "rgba(255,255,255,0.88)";
            var step = width / n, bar = Math.max(1, step - 1);
            for (var i = 0; i < n; ++i) {
                var a = Math.max(0.5, Math.sqrt(peaks[i]) * (mid - 1));   // square root: quiet parts stay visible
                c.fillRect(i * step, mid - a, bar, a * 2);
            }
        }
    }

    TapHandler { onTapped: root.picked() }
    HoverHandler { enabled: root.editable; cursorShape: mover.active ? Qt.ClosedHandCursor : Qt.OpenHandCursor }
    DragHandler {   // the body: move in time, and up or down onto another track
        id: mover
        enabled: root.editable
        target: null
        onTranslationChanged: if (active) {
            var free = !!(centroid.modifiers & Qt.ShiftModifier);
            root.moveX = (App.snapBeat(Math.max(0, root.start + translation.x / root.beatW), root.beatW, free) - root.start) * root.beatW;
            root.moveY = Math.round(translation.y / Theme.trackHeight) * Theme.trackHeight;
        }
        onActiveChanged: {
            if (active) { root.picked(); return; }
            var beat = root.start + root.moveX / root.beatW, to = root.trackIndex + Math.round(root.moveY / Theme.trackHeight);
            var moved = Math.abs(root.moveX) > 0.5 || root.moveY !== 0;
            root.moveX = 0; root.moveY = 0;
            if (moved) Qt.callLater(App.moveRegion, root.trackIndex, root.regionIndex, beat, to);
        }
    }
    Item {   // left edge: trim the start
        visible: root.editable; width: Math.min(9, root.width / 3); height: parent.height
        HoverHandler { cursorShape: Qt.SizeHorCursor }
        DragHandler {
            id: leftCut
            target: null
            onTranslationChanged: if (active) {
                var x = (App.snapBeat(root.start + translation.x / root.beatW, root.beatW, !!(centroid.modifiers & Qt.ShiftModifier)) - root.start) * root.beatW;
                root.cutL = Math.max(-(root.region.beforeBeats || 0) * root.beatW, -root.start * root.beatW, Math.min(root.len * root.beatW - 8, x));
            }
            onActiveChanged: {
                if (active) { root.picked(); return; }
                var a = root.start + root.cutL / root.beatW, changed = Math.abs(root.cutL) > 0.5;
                root.cutL = 0;
                if (changed) Qt.callLater(App.trimRegion, root.trackIndex, root.regionIndex, a, root.start + root.len);
            }
        }
    }
    Item {   // right edge: trim the end
        visible: root.editable; width: Math.min(9, root.width / 3); height: parent.height; anchors.right: parent.right
        HoverHandler { cursorShape: Qt.SizeHorCursor }
        DragHandler {
            id: rightCut
            target: null
            onTranslationChanged: if (active) {
                var x = (App.snapBeat(root.start + root.len + translation.x / root.beatW, root.beatW, !!(centroid.modifiers & Qt.ShiftModifier)) - root.start - root.len) * root.beatW;
                root.cutR = Math.min((root.region.afterBeats || 0) * root.beatW, Math.max(8 - root.len * root.beatW, x));
            }
            onActiveChanged: {
                if (active) { root.picked(); return; }
                var b = root.start + root.len + root.cutR / root.beatW, changed = Math.abs(root.cutR) > 0.5;
                root.cutR = 0;
                if (changed) Qt.callLater(App.trimRegion, root.trackIndex, root.regionIndex, root.start, b);
            }
        }
    }
}
