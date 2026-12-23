// An analog VU meter: a cream dial, a red zone, and a needle that swings like a real one.
// `level` is a linear peak (0..1); 0 VU sits at about -10 dBFS.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Item {
    id: root
    property real level: 0
    property string label: "L"
    width: 150; height: width * 0.64
    // -20 VU .. +3 VU across the dial
    readonly property real vu: level <= 0.00001 ? -40 : 20 * Math.log(level) / Math.LN10 + 10
    readonly property real target: Math.max(0, Math.min(1, (vu + 20) / 23))
    property real needle: 0
    // The needle chases the level: quick up, slower back, like the real ballistics.
    // It rests when it has arrived. A tablet moves it 30 times a second, a computer 60.
    Timer {
        interval: App.tablet ? 33 : 16; repeat: true; running: root.visible && Math.abs(root.target - root.needle) > 0.001
        onTriggered: { const up = root.target > root.needle; root.needle += (root.target - root.needle) * (App.tablet ? (up ? 0.48 : 0.17) : (up ? 0.28 : 0.09)) }
    }

    Rectangle {   // bezel
        anchors.fill: parent; radius: 8
        gradient: Gradient {
            GradientStop { position: 0; color: Theme.dark ? "#3a2412" : "#8f8b82" }
            GradientStop { position: 1; color: Theme.dark ? "#1a0f07" : "#5f5c55" }
        }
        border.width: 1; border.color: "#000000"
    }
    Canvas {      // the dial is drawn once; only the needle over it moves
        id: face
        anchors { fill: parent; margins: 5 }
        onWidthChanged: requestPaint()
        onPaint: {
            var c = getContext("2d"), w = width, h = height, cx = w / 2, cy = h * 1.24, r = h * 0.80;
            c.clearRect(0, 0, w, h);
            var g = c.createLinearGradient(0, 0, 0, h);
            g.addColorStop(0, "#f7ecc8"); g.addColorStop(1, "#e2cf9a");
            c.fillStyle = g; c.fillRect(0, 0, w, h);
            var a0 = -Math.PI / 2 - 0.86, a1 = -Math.PI / 2 + 0.86;
            function ang(t) { return a0 + (a1 - a0) * t; }
            var zero = 20 / 23;
            c.lineWidth = 2; c.strokeStyle = "#2a2118";
            c.beginPath(); c.arc(cx, cy, r, ang(0), ang(zero)); c.stroke();
            c.lineWidth = 5; c.strokeStyle = "#c8321e";
            c.beginPath(); c.arc(cx, cy, r - 1.5, ang(zero), ang(1)); c.stroke();
            var marks = [[-20, "20"], [-10, "10"], [-7, "7"], [-5, "5"], [-3, "3"], [-1, ""], [0, "0"], [1, ""], [2, ""], [3, "3"]];
            c.font = "bold " + Math.round(h * 0.11) + "px '" + Theme.uiFont + "'"; c.textAlign = "center";
            for (var i = 0; i < marks.length; ++i) {
                var t = (marks[i][0] + 20) / 23, a = ang(t), red = marks[i][0] > 0;
                c.strokeStyle = red ? "#c8321e" : "#2a2118"; c.lineWidth = 1.5;
                c.beginPath(); c.moveTo(cx + Math.cos(a) * r, cy + Math.sin(a) * r); c.lineTo(cx + Math.cos(a) * (r + h * 0.07), cy + Math.sin(a) * (r + h * 0.07)); c.stroke();
                if (marks[i][1] !== "") { c.fillStyle = red ? "#c8321e" : "#2a2118"; c.fillText(marks[i][1], cx + Math.cos(a) * (r + h * 0.16), cy + Math.sin(a) * (r + h * 0.16) + h * 0.04); }
            }
            c.fillStyle = "#2a2118"; c.font = "bold " + Math.round(h * 0.15) + "px '" + Theme.uiFont + "'";
            c.fillText("VU", cx, h * 0.80);
            c.font = Math.round(h * 0.1) + "px '" + Theme.uiFont + "'"; c.fillText(root.label, w - h * 0.12, h * 0.92);
        }
        Item {
            anchors.fill: parent; clip: true
            component Needle: Rectangle {
                height: face.height * 0.86; y: face.height * 1.24 - height; antialiasing: true
                transformOrigin: Item.Bottom; rotation: (root.needle * 2 - 1) * 0.86 * 180 / Math.PI
            }
            Needle { x: face.width / 2 - width / 2 + 3; width: 2.5; color: "#40000000" }
            Needle { x: face.width / 2 - width / 2; width: 1.6; color: "#1a1410" }
        }
        Rectangle {   // glass highlight
            width: parent.width; height: parent.height / 2
            gradient: Gradient { GradientStop { position: 0; color: "#59ffffff" } GradientStop { position: 1; color: "#00ffffff" } }
        }
    }
    Rectangle {   // the lamp glows as the level rises
        anchors { fill: parent; margins: 5 } color: "#ffb347"; opacity: 0.10 + 0.18 * root.needle
    }
    Rectangle {   // peak light
        anchors { right: parent.right; top: parent.top; margins: 11 } width: 7; height: 7; radius: 3.5
        color: root.vu > 2 ? "#ff3b2f" : "#5a1a14"
    }
}
