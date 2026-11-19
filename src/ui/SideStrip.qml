// A vertical strip at the window edge: riveted copper (dark) or ash wood (light).
import QtQuick
import MusicBrew

Rectangle {
    id: strip
    width: Theme.stripWidth
    gradient: Gradient {
        orientation: Gradient.Horizontal
        GradientStop { position: 0.0; color: Theme.stripDark }
        GradientStop { position: 0.45; color: Theme.stripLight }
        GradientStop { position: 1.0; color: Theme.stripDark }
    }
    Repeater {   // grain / brushed lines
        model: 6
        Rectangle { x: 3 + index * 4.6; width: 1; height: strip.height; color: Theme.stripGrain }
    }
    Repeater {   // rivets on the copper strip only
        model: Theme.dark ? Math.max(0, Math.ceil(strip.height / 84)) : 0
        Rectangle {
            x: strip.width / 2 - 4; y: 30 + index * 84; width: 8; height: 8; radius: 4; color: "#6b3416"
            Rectangle { x: 1.5; y: 1.5; width: 3; height: 3; radius: 1.5; color: "#f6c39a" }
        }
    }
}
