// The master Drive indicator: a valve behind a window in an old black panel-meter bezel. It glows
// by how hard the saturator is being pushed: green (clean), yellow (starting to saturate), orange
// (audible), red (strong). `heat` is the estimated distortion in percent.
import QtQuick
import MusicBrew

Item {
    id: root
    property real heat: 0
    property bool on: true
    width: 84; height: 84
    // The same colour steps everywhere a Drive light appears.
    function heatColor(h) { return h < 0.5 ? "#58D68D" : h < 2 ? "#FFD23F" : h < 8 ? "#FF8A2B" : "#FF3B2F" }
    readonly property color glow: on ? heatColor(heat) : "#3a3a3a"
    property real strength: on ? Math.max(0.55, Math.min(1, 0.55 + Math.log(1 + heat) / Math.log(26) * 0.45)) : 0.06
    Behavior on strength { NumberAnimation { duration: 90 } }

    Rectangle {   // bakelite bezel
        anchors.fill: parent; radius: 6
        gradient: Gradient { GradientStop { position: 0; color: "#3a3a3c" } GradientStop { position: 0.5; color: "#161617" } GradientStop { position: 1; color: "#0a0a0b" } }
        border.width: 1; border.color: "#000000"
    }
    Repeater {
        model: [[7, 7], [root.width - 12, 7], [7, root.height - 12], [root.width - 12, root.height - 12]]
        Rectangle { x: modelData[0]; y: modelData[1]; width: 5; height: 5; radius: 2.5; color: "#8a8a8a"; Rectangle { anchors.centerIn: parent; width: 4; height: 1; color: "#2a2a2a"; rotation: 40 } }
    }
    Rectangle {   // the window
        id: win
        anchors { fill: parent; margins: 12 } radius: 4; clip: true
        gradient: Gradient { GradientStop { position: 0; color: "#241a10" } GradientStop { position: 1; color: "#0d0906" } }
        border.width: 1; border.color: "#000000"
        Rectangle {   // light thrown on the back of the window
            anchors.centerIn: parent; width: parent.width * 1.5; height: width; radius: width / 2
            color: root.glow; opacity: 0.45 * root.strength
        }
        Canvas {   // the valve
            anchors.fill: parent
            property color glow: root.glow
            property real k: Math.round(root.strength * 24) / 24      // in steps too small to see, so it is not drawn again for nothing
            onGlowChanged: requestPaint(); onKChanged: requestPaint()
            onPaint: {
                var c = getContext("2d"), w = width, h = height, cx = w / 2;
                c.clearRect(0, 0, w, h);
                // glass envelope: a dome on a short base
                var top = h * 0.10, bot = h * 0.80, half = w * 0.24;
                c.beginPath(); c.moveTo(cx - half, bot); c.lineTo(cx - half, top + half);
                c.arc(cx, top + half, half, Math.PI, 0); c.lineTo(cx + half, bot); c.closePath();
                var g = c.createLinearGradient(cx - half, 0, cx + half, 0);
                g.addColorStop(0, "rgba(255,255,255,0.20)"); g.addColorStop(0.3, "rgba(255,255,255,0.04)"); g.addColorStop(1, "rgba(255,255,255,0.12)");
                c.fillStyle = g; c.fill(); c.strokeStyle = "rgba(255,255,255,0.28)"; c.lineWidth = 1; c.stroke();
                // plate and glowing heater inside
                c.fillStyle = "rgba(90,90,96,0.85)"; c.fillRect(cx - half * 0.55, top + half * 0.9, half * 1.1, bot - top - half * 1.3);
                var hg = c.createRadialGradient(cx, (top + bot) / 2 + 2, 0, cx, (top + bot) / 2 + 2, half * 2.2);
                hg.addColorStop(0, Qt.rgba(glow.r, glow.g, glow.b, 1.0 * k)); hg.addColorStop(0.45, Qt.rgba(glow.r, glow.g, glow.b, 0.7 * k)); hg.addColorStop(1, Qt.rgba(glow.r, glow.g, glow.b, 0));
                c.fillStyle = hg; c.fillRect(0, 0, w, h);
                c.strokeStyle = Qt.rgba(1, 1, 1, 0.5 + 0.5 * k); c.lineWidth = 1.4;
                for (var i = -1; i <= 1; i += 2) { c.beginPath(); c.moveTo(cx + i * half * 0.22, top + half * 1.1); c.lineTo(cx + i * half * 0.22, bot - half * 0.6); c.stroke(); }
                // base and pins
                c.fillStyle = "#2b2b2e"; c.fillRect(cx - half * 1.1, bot, half * 2.2, h * 0.09);
                c.fillStyle = "#9a9aa0"; for (var p = -2; p <= 2; ++p) c.fillRect(cx + p * half * 0.42 - 0.8, bot + h * 0.09, 1.6, h * 0.07);
            }
        }
        Rectangle { width: parent.width; height: parent.height * 0.45; gradient: Gradient { GradientStop { position: 0; color: "#30ffffff" } GradientStop { position: 1; color: "#00ffffff" } } }   // glass
    }
}
