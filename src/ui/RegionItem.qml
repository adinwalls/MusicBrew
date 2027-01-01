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
    signal tapped()           // before picked(), when it was a tap and not a drag
    signal menuAsked()        // right click, before picked()
    signal picked()
    signal editAsked()        // a clip of notes double-clicked: open the piano roll
    readonly property bool editable: !!region.audio || !!region.midi
    readonly property bool fades: !!region.audio
    // In touch mode a drag over a clip moves the view, as it does everywhere else; a clip moves or trims only once it has been tapped.
    readonly property bool grabbable: editable && (!Theme.touch || selected)
    readonly property real beatW: barWidth / 4
    readonly property real start: region.startBeat || 0
    readonly property real len: region.lengthBeats || 0
    property real moveX: 0
    property real moveY: 0
    property real cutL: 0
    property real cutR: 0
    readonly property bool busy: mover.active || leftCut.active || rightCut.active || fadeInDrag.active || fadeOutDrag.active
    z: busy ? 5 : 0
    opacity: mover.active ? 0.8 : 1
    readonly property color base: kind === "drums" ? Theme.drumRegion : Theme.trackColor(Song.tracks, trackIndex)
    x: start * beatW + 1 + moveX + cutL
    width: Math.max(4, len * beatW - 2 - cutL + cutR)
    y: 4 + moveY; height: Theme.trackHeight - 8
    radius: Math.min(Theme.radius, 8); clip: true
    visible: !region.muted          // a take that another take covers is kept, but only the one playing is shown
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
        // While an edge is being dragged the picture keeps its place and scale, and the region's edge crops it:
        // you see exactly what the trim keeps. (Audio brought back by dragging outwards is drawn on letting go.)
        x: -root.cutL; y: 17; width: 4; height: parent.height - 19
        // While the timeline is being zoomed the picture is stretched to fit; it is drawn again when that comes to rest.
        readonly property real fit: Math.max(4, root.len * root.beatW - 2)
        transform: Scale { xScale: wave.fit / wave.width }
        onFitChanged: zoomed.restart()
        Component.onCompleted: { width = fit; zoomed.stop() }
        Timer { id: zoomed; interval: 120; onTriggered: wave.width = wave.fit }
        property var peaks: root.region.peaks || []
        property var hits: root.region.hits || []
        property var notes: root.region.notes || []
        onNotesChanged: requestPaint()
        onPeaksChanged: requestPaint()
        onHitsChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            var c = getContext("2d"), n = peaks.length, mid = height / 2;
            c.clearRect(0, 0, width, height);
            if (root.region.midi) {      // each note a bar: higher notes higher up, harder ones brighter
                var low = root.region.low, high = Math.max(root.region.high, low + 11), span = high - low + 1, beats = root.region.lengthBeats || 1;
                var nh = Math.max(2, Math.min(6, height / span));
                for (var q = 0; q + 4 < notes.length; q += 5) {
                    c.fillStyle = "rgba(255,255,255," + (0.45 + 0.5 * notes[q + 3]).toFixed(2) + ")";
                    c.fillRect(notes[q] / beats * width, (high - notes[q + 2]) / span * (height - nh), Math.max(2, notes[q + 1] / beats * width - 1), nh);
                }
                return;
            }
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
            // One bar per two pixels at most: when there are more peaks than that, each bar shows the loudest of its share.
            var cols = Math.max(1, Math.min(n, Math.floor(width / 2))), step = width / cols, bar = Math.max(1, step - 1);
            for (var i = 0; i < cols; ++i) {
                var from = Math.floor(i * n / cols), to = Math.max(from + 1, Math.floor((i + 1) * n / cols)), pk = 0;
                for (var k = from; k < to; ++k) if (peaks[k] > pk) pk = peaks[k];
                var a = Math.max(0.5, Math.sqrt(pk) * (mid - 1));   // square root: quiet parts stay visible
                c.fillRect(i * step, mid - a, bar, a * 2);
            }
        }
    }

    TapHandler { acceptedButtons: Qt.RightButton; onTapped: { root.menuAsked(); root.picked() } }
    TapHandler { onTapped: { root.tapped(); root.picked() } onDoubleTapped: if (root.region.midi || root.region.drummer) root.editAsked() }
    HoverHandler { enabled: root.grabbable; cursorShape: mover.active ? Qt.ClosedHandCursor : Qt.OpenHandCursor }
    DragHandler {   // the body: move in time, and up or down onto another track
        id: mover
        grabPermissions: PointerHandler.CanTakeOverFromAnything
        enabled: root.grabbable
        target: null
        onTranslationChanged: if (active) {
            var free = !!(centroid.modifiers & Qt.ShiftModifier);
            root.moveX = App.snapMove(root.start, translation.x / root.beatW, root.beatW, free) * root.beatW;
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
        visible: root.grabbable; width: Math.min(9, root.width / 3); y: 32; height: parent.height - 32      /* below the fade handle */
        HoverHandler { cursorShape: Qt.SizeHorCursor }
        DragHandler {
            id: leftCut
            grabPermissions: PointerHandler.CanTakeOverFromAnything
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
        visible: root.grabbable; width: Math.min(9, root.width / 3); y: 32; height: parent.height - 32      /* below the fade handle */; anchors.right: parent.right
        HoverHandler { cursorShape: Qt.SizeHorCursor }
        DragHandler {
            id: rightCut
            grabPermissions: PointerHandler.CanTakeOverFromAnything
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

    // ---- fades: drag a top corner inwards ----
    readonly property real fadeInW: fadeInDrag.active ? fadeInDrag.live : (region.fadeInBeats || 0) * beatW
    readonly property real fadeOutW: fadeOutDrag.active ? fadeOutDrag.live : (region.fadeOutBeats || 0) * beatW
    Canvas {      // the fades drawn as shaded corners
        id: fadeView
        visible: root.fades && (root.fadeInW > 0.5 || root.fadeOutW > 0.5)
        y: 17; width: parent.width; height: parent.height - 19
        property real a: root.fadeInW
        property real b: root.fadeOutW
        onAChanged: requestPaint()
        onBChanged: requestPaint()
        onWidthChanged: requestPaint()
        onPaint: {
            var c = getContext("2d"); c.clearRect(0, 0, width, height);
            c.fillStyle = "rgba(0,0,0,0.45)"; c.strokeStyle = "rgba(255,255,255,0.8)"; c.lineWidth = 1;
            if (a > 0.5) { c.beginPath(); c.moveTo(0, 0); c.lineTo(a, 0); c.lineTo(0, height); c.closePath(); c.fill(); c.beginPath(); c.moveTo(0, height); c.lineTo(a, 0); c.stroke(); }
            if (b > 0.5) { c.beginPath(); c.moveTo(width, 0); c.lineTo(width - b, 0); c.lineTo(width, height); c.closePath(); c.fill(); c.beginPath(); c.moveTo(width, height); c.lineTo(width - b, 0); c.stroke(); }
        }
    }
    component FadeHandle: Rectangle {
        width: 11; height: 11; radius: 2; y: 18
        color: "#ffffff"; opacity: handleHover.hovered || parent.busy ? 0.95 : 0.55; border.width: 1; border.color: "#60000000"
        visible: root.fades && root.grabbable && root.width > 40
        HoverHandler { id: handleHover; cursorShape: Qt.SizeHorCursor }
    }
    FadeHandle {
        x: Math.min(root.width - 24, root.fadeInW)
        Accessible.role: Accessible.Slider; Accessible.name: "Fade in"
        DragHandler {
            id: fadeInDrag
            target: null; dragThreshold: 0
            grabPermissions: PointerHandler.CanTakeOverFromAnything      // the clip's own drag must not take this over
            property real start: 0
            property real live: 0
            onActiveChanged: {
                if (active) { start = (root.region.fadeInBeats || 0) * root.beatW; live = start; root.picked(); return; }
                Qt.callLater(App.setRegionFade, root.trackIndex, root.regionIndex, live / root.beatW, root.region.fadeOutBeats || 0);
            }
            onTranslationChanged: if (active) live = Math.max(0, Math.min(root.width - root.fadeOutW - 4, start + translation.x))
        }
        TapHandler { onDoubleTapped: App.setRegionFade(root.trackIndex, root.regionIndex, 0, root.region.fadeOutBeats || 0) }
    }
    FadeHandle {
        x: Math.max(13, root.width - 11 - root.fadeOutW)
        Accessible.role: Accessible.Slider; Accessible.name: "Fade out"
        DragHandler {
            id: fadeOutDrag
            target: null; dragThreshold: 0
            grabPermissions: PointerHandler.CanTakeOverFromAnything      // the clip's own drag must not take this over
            property real start: 0
            property real live: 0
            onActiveChanged: {
                if (active) { start = (root.region.fadeOutBeats || 0) * root.beatW; live = start; root.picked(); return; }
                Qt.callLater(App.setRegionFade, root.trackIndex, root.regionIndex, root.region.fadeInBeats || 0, live / root.beatW);
            }
            onTranslationChanged: if (active) live = Math.max(0, Math.min(root.width - root.fadeInW - 4, start - translation.x))
        }
        TapHandler { onDoubleTapped: App.setRegionFade(root.trackIndex, root.regionIndex, root.region.fadeInBeats || 0, 0) }
    }

    // ---- takes: when more than one take was recorded over this stretch, step through them ----
    Rectangle {
        visible: root.fades && (root.region.takes || 1) > 1 && root.width > 70
        anchors { right: parent.right; rightMargin: 16 } y: 1; height: 14; width: takeRow.width + 8; radius: 4; color: "#55000000"
        Row {
            id: takeRow; anchors.centerIn: parent; spacing: 4
            Text { text: "◄"; color: "#ffffff"; font.pixelSize: 8; anchors.verticalCenter: parent.verticalCenter
                Accessible.role: Accessible.Button; Accessible.name: "Previous take"
                TapHandler { margin: 6; onTapped: App.nextTake(root.trackIndex, root.regionIndex, -1) } }
            Text { text: "take " + (root.region.take || 1) + "/" + (root.region.takes || 1); color: "#ffffff"; font.family: Theme.uiFont; font.pixelSize: 9; font.bold: true }
            Text { text: "►"; color: "#ffffff"; font.pixelSize: 8; anchors.verticalCenter: parent.verticalCenter
                Accessible.role: Accessible.Button; Accessible.name: "Next take"
                TapHandler { margin: 6; onTapped: App.nextTake(root.trackIndex, root.regionIndex, 1) } }
        }
    }
}
