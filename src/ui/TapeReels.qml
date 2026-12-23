// Two tape reels that turn while the song plays. The more tape drive, the warmer the glow.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Item {
    id: root
    property bool running: false
    property real amount: 0.3
    width: 170; height: 86
    property real angle: 0
    NumberAnimation on angle { from: 0; to: 360; duration: 2600; loops: Animation.Infinite; running: root.running && root.visible && !App.tablet }
    Connections { target: App; enabled: App.tablet && root.running && root.visible; function onTick() { root.angle = (root.angle + 4.57) % 7200 } }     // with everything else that moves there, 30 times a second

    Rectangle {
        anchors.fill: parent; radius: 8
        gradient: Gradient {
            GradientStop { position: 0; color: Theme.dark ? "#10201a" : "#2b2d30" }
            GradientStop { position: 1; color: Theme.dark ? "#0a1410" : "#17181a" }
        }
        border.width: 1; border.color: "#000000"
    }
    Repeater {
        model: 2
        Item {
            id: reel
            width: root.height - 16; height: width
            x: index === 0 ? 10 : root.width - width - 10; y: 8
            // the supply reel is fuller than the take-up reel, and they turn at different speeds
            rotation: root.angle * (index === 0 ? 1 : 1.35)
            Canvas {
                anchors.fill: parent
                property bool dark: Theme.dark
                onDarkChanged: requestPaint()
                onPaint: {
                    var c = getContext("2d"), r = width / 2;
                    c.clearRect(0, 0, width, height);
                    c.fillStyle = "#3a2a1c"; c.beginPath(); c.arc(r, r, r * (index === 0 ? 0.86 : 0.62), 0, 2 * Math.PI); c.fill();   // tape pack
                    c.fillStyle = dark ? "#d99a5b" : "#d8d6cf"; c.beginPath(); c.arc(r, r, r, 0, 2 * Math.PI); c.arc(r, r, r * 0.9, 0, 2 * Math.PI, true); c.fill();   // flange rim
                    for (var k = 0; k < 3; ++k) {   // three spokes with windows between
                        var a = k * 2 * Math.PI / 3;
                        c.strokeStyle = dark ? "#d99a5b" : "#d8d6cf"; c.lineWidth = r * 0.2; c.lineCap = "round";
                        c.beginPath(); c.moveTo(r + Math.cos(a) * r * 0.2, r + Math.sin(a) * r * 0.2); c.lineTo(r + Math.cos(a) * r * 0.9, r + Math.sin(a) * r * 0.9); c.stroke();
                    }
                    c.fillStyle = dark ? "#f0c58e" : "#f4f3ef"; c.beginPath(); c.arc(r, r, r * 0.3, 0, 2 * Math.PI); c.fill();
                    c.fillStyle = "#1a1410"; c.beginPath(); c.arc(r, r, r * 0.09, 0, 2 * Math.PI); c.fill();
                    for (var j = 0; j < 3; ++j) { var b = j * 2 * Math.PI / 3 + 0.5; c.beginPath(); c.arc(r + Math.cos(b) * r * 0.19, r + Math.sin(b) * r * 0.19, r * 0.035, 0, 2 * Math.PI); c.fill(); }
                }
            }
        }
    }
    Rectangle {   // the tape running between the reels, over the head
        x: root.width / 2 - 26; y: root.height - 19; width: 52; height: 3; color: "#5a4030"
    }
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter; y: root.height - 24; width: 22; height: 13; radius: 3
        color: Theme.dark ? "#c9773f" : "#bdbbb4"; border.width: 1; border.color: "#000000"
        Rectangle { anchors.centerIn: parent; width: 5; height: 5; radius: 2.5; color: root.running && root.amount > 0.001 ? "#ffb347" : "#3a2a1c"; opacity: 0.5 + 0.5 * root.amount }
    }
}
