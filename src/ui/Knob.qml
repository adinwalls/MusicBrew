// A knob that works with mouse (drag, wheel, double-click to reset) and touch (drag).
import QtQuick
import MusicBrew

Item {
    id: root
    property real from: 0
    property real to: 1
    property real value: 0
    property real defaultValue: 0
    property string label: ""
    property string valueText: ""
    signal moved(real newValue)

    property real size: Math.round(44 * Theme.unit)
    readonly property real norm: Math.max(0, Math.min(1, (value - from) / (to - from)))
    width: size + 28; height: size + 50
    Accessible.role: Accessible.Slider
    Accessible.name: label + " " + valueText
    activeFocusOnTab: true
    Keys.onUpPressed: nudge(0.02)
    Keys.onDownPressed: nudge(-0.02)
    function nudge(d) { moved(from + Math.max(0, Math.min(1, norm + d)) * (to - from)) }

    Canvas {
        id: face
        width: root.size + 16; height: width
        anchors.horizontalCenter: parent.horizontalCenter
        property real n: root.norm
        property color accent: Theme.accent
        onNChanged: requestPaint()
        onAccentChanged: requestPaint()
        onWidthChanged: requestPaint()
        onPaint: {
            var c = getContext("2d"), cx = width / 2, r = root.size / 2;
            var a0 = 0.75 * Math.PI, a1 = a0 + 1.5 * Math.PI * n;
            c.clearRect(0, 0, width, height);
            c.fillStyle = Theme.dark ? "rgba(0,0,0,0.45)" : "rgba(0,0,0,0.20)";   // drop shadow
            c.beginPath(); c.ellipse(cx - r - 1, cx - r + 3, 2 * r + 2, 2 * r + 2); c.fill();
            c.lineCap = "round"; c.lineWidth = 4;
            c.strokeStyle = Theme.knobTrack; c.beginPath(); c.arc(cx, cx, r + 5, a0, a0 + 1.5 * Math.PI); c.stroke();
            c.strokeStyle = Theme.accent; c.beginPath(); c.arc(cx, cx, r + 5, a0, Math.max(a0 + 0.01, a1)); c.stroke();
            var g = c.createRadialGradient(cx - r * 0.35, cx - r * 0.4, r * 0.1, cx, cx, r);
            g.addColorStop(0, Theme.knobCapLight); g.addColorStop(1, Theme.knobCapDark);
            c.fillStyle = g; c.beginPath(); c.arc(cx, cx, r, 0, 2 * Math.PI); c.fill();
            c.strokeStyle = "#40000000"; c.lineWidth = 1; c.beginPath(); c.arc(cx, cx, r, 0, 2 * Math.PI); c.stroke();
            c.strokeStyle = "rgba(255,255,255,0.55)"; c.lineWidth = 1; c.beginPath(); c.arc(cx, cx, r - 1.5, 1.15 * Math.PI, 1.85 * Math.PI); c.stroke();   // rim light
            c.strokeStyle = Theme.knobTick; c.lineWidth = 3; c.beginPath();
            c.moveTo(cx + Math.cos(a1) * r * 0.35, cx + Math.sin(a1) * r * 0.35);
            c.lineTo(cx + Math.cos(a1) * r * 0.82, cx + Math.sin(a1) * r * 0.82); c.stroke();
        }
        Rectangle {
            anchors.centerIn: parent; width: root.size + 22; height: width; radius: width / 2
            color: "transparent"; border.width: 2; border.color: Theme.accent; visible: root.activeFocus
        }
        DragHandler {
            target: null
            dragThreshold: Theme.touch ? 4 : 0      // no dead zone: the control moves with the first pixel
            property real startNorm: 0
            onActiveChanged: if (active) startNorm = root.norm
            onTranslationChanged: if (active) root.moved(root.from + Math.max(0, Math.min(1, startNorm - translation.y / 200)) * (root.to - root.from))
        }
        TapHandler { onDoubleTapped: root.moved(root.defaultValue) }
        WheelHandler { acceptedDevices: PointerDevice.AllDevices; onWheel: (ev) => root.nudge(ev.angleDelta.y > 0 ? 0.02 : -0.02) }
    }
    Text {
        anchors.top: face.bottom; anchors.topMargin: 2; anchors.horizontalCenter: parent.horizontalCenter
        text: root.label; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: true
    }
    Text {
        anchors.top: face.bottom; anchors.topMargin: 18; anchors.horizontalCenter: parent.horizontalCenter
        text: root.valueText; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11
    }
}
