// The translucent red "plastic" record button: glows when armed, flashes while recording.
import QtQuick
import MusicBrew

Item {
    id: root
    property bool armed: false
    property bool recording: false
    signal clicked()

    width: Theme.buttonSize; height: Theme.buttonSize
    Accessible.role: Accessible.Button
    Accessible.name: armed ? "Disarm recording" : "Arm recording"
    activeFocusOnTab: true
    Keys.onSpacePressed: clicked()

    Rectangle {   // red glow
        anchors.centerIn: parent; width: parent.width + 14; height: width; radius: width / 2
        color: "#55ff3b2f"; visible: root.armed; opacity: dome.opacity
    }
    Canvas {
        id: dome
        anchors.fill: parent
        property bool lit: root.armed
        onLitChanged: requestPaint()
        onWidthChanged: requestPaint()
        onPaint: {
            var c = getContext("2d"), r = width / 2;
            c.clearRect(0, 0, width, height);
            var body = c.createRadialGradient(r, r * 1.3, r * 0.1, r, r, r);
            body.addColorStop(0, lit ? "#f2ff5c4e" : "#8ca0322c");
            body.addColorStop(1, lit ? "#d9aa1610" : "#cc46100e");
            c.fillStyle = body; c.beginPath(); c.arc(r, r, r - 1, 0, 2 * Math.PI); c.fill();
            var shine = c.createRadialGradient(r * 0.7, r * 0.45, 0, r * 0.7, r * 0.45, r * 0.75);
            shine.addColorStop(0, lit ? "#c0ffffff" : "#73ffffff"); shine.addColorStop(1, "#00ffffff");
            c.fillStyle = shine; c.beginPath(); c.arc(r, r, r - 1, 0, 2 * Math.PI); c.fill();
            c.strokeStyle = "#47ffffff"; c.lineWidth = 1; c.beginPath(); c.arc(r, r, r - 1, 0, 2 * Math.PI); c.stroke();
            c.fillStyle = "#ebffe3df"; c.beginPath(); c.arc(r, r, r * 0.27, 0, 2 * Math.PI); c.fill();
        }
        SequentialAnimation on opacity {
            running: root.recording; loops: Animation.Infinite
            NumberAnimation { to: 0.45; duration: 450; easing.type: Easing.InOutSine }
            NumberAnimation { to: 1.0; duration: 450; easing.type: Easing.InOutSine }
            onRunningChanged: if (!running) dome.opacity = 1.0
        }
    }
    TapHandler { onTapped: root.clicked() }
}
