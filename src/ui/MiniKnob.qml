// A small knob for tight places (two side by side on a mixer strip). The label sits underneath and
// shows the value while the knob is touched. Drag up and down, scroll, double-click to reset.
import QtQuick
import MusicBrew

Item {
    id: root
    property real value: 0
    property real defaultValue: 0
    property string label: ""
    property string valueText: ""
    property color tint: Theme.accent
    property int labelSize: 10
    signal moved(real newValue)
    readonly property real size: Math.round(22 * Theme.unit)
    readonly property real norm: Math.max(0, Math.min(1, value))
    readonly property bool busy: drag.active || hover.hovered
    width: size + 16; height: size + 24
    Accessible.role: Accessible.Slider; Accessible.name: label + " " + valueText
    activeFocusOnTab: true
    Keys.onUpPressed: moved(Math.min(1, norm + 0.02))
    Keys.onDownPressed: moved(Math.max(0, norm - 0.02))

    Canvas {
        id: face
        width: root.size + 10; height: width; anchors.horizontalCenter: parent.horizontalCenter
        property real n: root.norm
        property color tint: root.tint
        property bool dark: Theme.dark
        onNChanged: requestPaint(); onTintChanged: requestPaint(); onDarkChanged: requestPaint()
        onPaint: {
            var c = getContext("2d"), cx = width / 2, r = root.size / 2;
            var a0 = 0.75 * Math.PI, a1 = a0 + 1.5 * Math.PI * n;
            c.clearRect(0, 0, width, height);
            c.lineCap = "round"; c.lineWidth = 2.5;
            c.strokeStyle = Theme.knobTrack; c.beginPath(); c.arc(cx, cx, r + 3, a0, a0 + 1.5 * Math.PI); c.stroke();
            if (n > 0.005) { c.strokeStyle = tint; c.beginPath(); c.arc(cx, cx, r + 3, a0, a1); c.stroke(); }
            var g = c.createRadialGradient(cx - r * 0.35, cx - r * 0.4, r * 0.1, cx, cx, r);
            g.addColorStop(0, Theme.knobCapLight); g.addColorStop(1, Theme.knobCapDark);
            c.fillStyle = g; c.beginPath(); c.arc(cx, cx, r, 0, 2 * Math.PI); c.fill();
            c.strokeStyle = "#50000000"; c.lineWidth = 1; c.beginPath(); c.arc(cx, cx, r, 0, 2 * Math.PI); c.stroke();
            c.strokeStyle = Theme.knobTick; c.lineWidth = 2.2; c.beginPath();
            c.moveTo(cx + Math.cos(a1) * r * 0.3, cx + Math.sin(a1) * r * 0.3);
            c.lineTo(cx + Math.cos(a1) * r * 0.85, cx + Math.sin(a1) * r * 0.85); c.stroke();
        }
        Rectangle { anchors.centerIn: parent; width: parent.width + 4; height: width; radius: width / 2; color: "transparent"; border.width: 2; border.color: Theme.accent; visible: root.activeFocus }
    }
    Text {
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom }
        text: root.busy && root.valueText.length ? root.valueText : root.label
        color: root.busy ? Theme.accent : Theme.text; font.family: Theme.uiFont; font.pixelSize: root.labelSize; font.bold: true
    }
    HoverHandler { id: hover }
    DragHandler {
        id: drag; target: null
        dragThreshold: Theme.touch ? 4 : 0      // no dead zone: the control moves with the first pixel
        property real start: 0
        onActiveChanged: if (active) start = root.norm
        onTranslationChanged: if (active) root.moved(Math.max(0, Math.min(1, start - translation.y / 160)))
    }
    TapHandler { onDoubleTapped: root.moved(root.defaultValue) }
    WheelHandler { acceptedDevices: PointerDevice.AllDevices; onWheel: (ev) => root.moved(Math.max(0, Math.min(1, root.norm + (ev.angleDelta.y > 0 ? 0.02 : -0.02)))) }
}
