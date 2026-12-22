// The arpeggiator of the selected instrument track, over the song and above the keyboard: held keys become a pattern in time
// with the song. The keyboard stays free below, so a pattern can be tried at once.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Item {
    id: root
    property bool shown: false
    signal closed()
    visible: shown
    z: 90
    readonly property bool strum: App.arpPattern === 6
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onPressed: root.closed(); onWheel: (w) => w.accepted = true }
    Rectangle {
        anchors { left: parent.left; leftMargin: 14; bottom: parent.bottom; bottomMargin: 8 }
        width: body.width + 28; height: body.height + 24
        radius: Math.min(Theme.radius, 8); color: Theme.panel; border.width: 1; border.color: Theme.border
        MouseArea { anchors.fill: parent }
        Column {
            id: body
            x: 14; y: 12; spacing: 8
            component Title: Text { color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.2 }
            Title { text: "ARPEGGIATOR" }
            Segment { labels: ["Off", "Up", "Down", "Up, down", "Octaves", "Random", "Strum"]; optionWidth: 72; current: App.arpPattern; onPicked: (i) => App.setArp(i, App.arpSpeed, App.arpOctaves) }
            Row {
                spacing: 18
                opacity: App.arpPattern > 0 ? 1 : 0.5
                Column {
                    spacing: 4; visible: !root.strum
                    Title { text: "SPEED" }
                    Segment { labels: ["1/8", "1/8 trip", "1/16", "1/16 trip"]; current: App.arpSpeed; onPicked: (i) => App.setArp(App.arpPattern, i, App.arpOctaves) }
                }
                Column {
                    spacing: 4
                    Title { text: "OCTAVES" }
                    Segment { labels: ["1", "2", "3"]; optionWidth: 40; current: App.arpOctaves - 1; onPicked: (i) => App.setArp(App.arpPattern, App.arpSpeed, i + 1) }
                }
            }
            Text { text: "Hold a chord, or draw one long chord in a clip, and the pattern plays it in time with the song."; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11 }
        }
    }
}
