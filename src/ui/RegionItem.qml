// An audio region on the timeline, with its waveform.
import QtQuick
import MusicBrew

Rectangle {
    id: root
    property var region: ({})
    property string kind: "audio"
    property real barWidth: 60
    readonly property color base: kind === "drums" ? Theme.drumRegion : Theme.audioRegion
    x: (region.startBeat || 0) / 4 * barWidth + 1
    width: Math.max(4, (region.lengthBeats || 0) / 4 * barWidth - 2)
    y: 4; height: Theme.trackHeight - 8
    radius: Math.min(Theme.radius, 8); clip: true
    border.width: 1; border.color: Qt.darker(base, 1.35)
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
        onPeaksChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            var c = getContext("2d"), n = peaks.length, mid = height / 2;
            c.clearRect(0, 0, width, height);
            if (n === 0) return;
            c.fillStyle = "rgba(255,255,255,0.88)";
            var step = width / n, bar = Math.max(1, step - 1);
            for (var i = 0; i < n; ++i) {
                var a = Math.max(0.5, Math.sqrt(peaks[i]) * (mid - 1));   // square root: quiet parts stay visible
                c.fillRect(i * step, mid - a, bar, a * 2);
            }
        }
    }
}
