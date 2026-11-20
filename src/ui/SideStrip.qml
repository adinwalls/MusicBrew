// A vertical strip at the window edge: a plank of ash (light theme) or aged, riveted copper (dark
// theme). The material is cut from photographs of real ash and real copper (tools/textures/); the
// lighting at the edges and the rivets are drawn on top.
import QtQuick
import MusicBrew

Item {
    id: strip
    property bool rightSide: false
    width: Theme.stripWidth
    clip: true

    Image {
        anchors.fill: parent
        source: "qrc:/MusicBrew/textures/" + (Theme.dark ? "copper" : "ash") + (strip.rightSide ? "-right" : "-left") + ".png"
        sourceSize: Qt.size(strip.width * 2, Math.round(strip.width * 2 * (Theme.dark ? 1024 : 1888) / 96))   // twice the strip's size, so it stays crisp
        fillMode: Image.TileVertically
        smooth: true
    }
    Canvas {
        anchors.fill: parent
        property bool dark: Theme.dark
        onDarkChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            var c = getContext("2d"), w = width, h = height;
            c.clearRect(0, 0, w, h);
            // Rounded-edge lighting, and a shadow where the strip meets the window.
            var e = c.createLinearGradient(0, 0, w, 0);
            e.addColorStop(0, strip.rightSide ? "rgba(0,0,0,0.42)" : "rgba(255,255,255,0.20)");
            e.addColorStop(0.2, "rgba(0,0,0,0)"); e.addColorStop(0.8, "rgba(0,0,0,0)");
            e.addColorStop(1, strip.rightSide ? "rgba(0,0,0,0.22)" : "rgba(0,0,0,0.42)");
            c.fillStyle = e; c.fillRect(0, 0, w, h);
            if (dark) {
                for (var ry = 30; ry < h; ry += 84) {   // rivets: shadow, dome, highlight
                    c.fillStyle = "rgba(0,0,0,0.40)"; c.beginPath(); c.arc(w / 2 + 0.8, ry + 1.6, 4.8, 0, 6.2832); c.fill();
                    var rg = c.createRadialGradient(w / 2 - 1.4, ry - 1.6, 0.4, w / 2, ry, 4.4);
                    rg.addColorStop(0, "#ffd9b3"); rg.addColorStop(0.5, "#b86a36"); rg.addColorStop(1, "#5e2c12");
                    c.fillStyle = rg; c.beginPath(); c.arc(w / 2, ry, 4.2, 0, 6.2832); c.fill();
                }
            }
        }
    }
}
