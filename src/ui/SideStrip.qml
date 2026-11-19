// A vertical strip at the window edge: ash wood (light theme) or riveted copper (dark theme),
// drawn procedurally so it stays sharp at any size.
import QtQuick
import MusicBrew

Item {
    id: strip
    property bool rightSide: false
    width: Theme.stripWidth

    Canvas {
        id: tex
        anchors.fill: parent
        property bool dark: Theme.dark
        onDarkChanged: requestPaint()
        onHeightChanged: requestPaint()
        // Small repeatable random generator so the grain is the same every time.
        function rng(seed) { var s = seed; return function() { s = (s * 16807) % 2147483647; return s / 2147483647; } }
        onPaint: {
            var c = getContext("2d"), w = width, h = height, r = rng(strip.rightSide ? 977 : 331);
            c.clearRect(0, 0, w, h);
            var g = c.createLinearGradient(0, 0, w, 0);
            if (dark) { g.addColorStop(0, "#7a3f1e"); g.addColorStop(0.35, "#c9773f"); g.addColorStop(0.6, "#b0602f"); g.addColorStop(1, "#6e3518"); }
            else { g.addColorStop(0, "#d2b88a"); g.addColorStop(0.4, "#ead8b4"); g.addColorStop(0.7, "#e0cba2"); g.addColorStop(1, "#c8ad7e"); }
            c.fillStyle = g; c.fillRect(0, 0, w, h);
            if (dark) {
                // Brushed copper: many fine vertical scratches and a soft patina.
                for (var i = 0; i < 90; ++i) {
                    var x = r() * w, a = 0.04 + r() * 0.10;
                    c.strokeStyle = r() > 0.5 ? "rgba(255,220,180," + a + ")" : "rgba(60,20,5," + a + ")";
                    c.lineWidth = 0.6; c.beginPath(); c.moveTo(x, r() * h); c.lineTo(x + (r() - 0.5), Math.min(h, r() * h + 80 + r() * 300)); c.stroke();
                }
                for (var p = 0; p < 6; ++p) {
                    var py = r() * h, pg = c.createRadialGradient(r() * w, py, 0, w / 2, py, 60 + r() * 60);
                    pg.addColorStop(0, "rgba(40,90,70,0.10)"); pg.addColorStop(1, "rgba(40,90,70,0)");
                    c.fillStyle = pg; c.fillRect(0, py - 120, w, 240);
                }
            } else {
                // Ash wood: long wavy grain lines of varying weight, with a few darker growth bands.
                for (var k = 0; k < 26; ++k) {
                    var x0 = r() * w, amp = 0.6 + r() * 1.8, len = 140 + r() * 260, ph = r() * 6.28, al = 0.06 + r() * 0.16;
                    c.strokeStyle = "rgba(120,86,44," + al + ")"; c.lineWidth = 0.5 + r() * 0.9;
                    c.beginPath(); c.moveTo(x0, 0);
                    for (var y = 0; y <= h; y += 12) c.lineTo(x0 + Math.sin(y / len * 6.28 + ph) * amp + Math.sin(y / 37 + ph) * 0.3, y);
                    c.stroke();
                }
                for (var b = 0; b < 3; ++b) {
                    var bx = r() * w, bg = c.createLinearGradient(bx - 4, 0, bx + 4, 0);
                    bg.addColorStop(0, "rgba(120,86,44,0)"); bg.addColorStop(0.5, "rgba(120,86,44,0.13)"); bg.addColorStop(1, "rgba(120,86,44,0)");
                    c.fillStyle = bg; c.fillRect(bx - 4, 0, 8, h);
                }
                for (var f = 0; f < 240; ++f) {   // short pores
                    c.fillStyle = "rgba(100,70,34," + (0.05 + r() * 0.10) + ")";
                    c.fillRect(r() * w, r() * h, 0.7, 3 + r() * 9);
                }
            }
            // Rounded-edge lighting, and a shadow where the strip meets the window.
            var e = c.createLinearGradient(0, 0, w, 0);
            e.addColorStop(0, strip.rightSide ? "rgba(0,0,0,0.38)" : "rgba(255,255,255,0.18)");
            e.addColorStop(0.18, "rgba(0,0,0,0)"); e.addColorStop(0.82, "rgba(0,0,0,0)");
            e.addColorStop(1, strip.rightSide ? "rgba(0,0,0,0.20)" : "rgba(0,0,0,0.38)");
            c.fillStyle = e; c.fillRect(0, 0, w, h);
            if (dark) {
                for (var ry = 30; ry < h; ry += 84) {   // rivets: shadow, dome, highlight
                    c.fillStyle = "rgba(0,0,0,0.35)"; c.beginPath(); c.arc(w / 2 + 0.8, ry + 1.4, 4.6, 0, 6.2832); c.fill();
                    var rg = c.createRadialGradient(w / 2 - 1.4, ry - 1.6, 0.4, w / 2, ry, 4.4);
                    rg.addColorStop(0, "#ffd9b3"); rg.addColorStop(0.5, "#b86a36"); rg.addColorStop(1, "#5e2c12");
                    c.fillStyle = rg; c.beginPath(); c.arc(w / 2, ry, 4.2, 0, 6.2832); c.fill();
                }
            }
        }
    }
}
