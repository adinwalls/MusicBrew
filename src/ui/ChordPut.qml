// Turns the chord row into ordinary notes: how they are played, then a new track or the selected one.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Item {
    id: root
    property bool shown: false
    property real below: 0             // the row, which the window hangs under
    property int style: 0
    signal closed()
    signal put(bool replace)
    visible: shown
    z: 90
    readonly property var styles: [
        { name: "Long chords", about: "Held for as long as they last. Good for pads, or with Arp" },
        { name: "On the beat", about: "Played again on every beat" },
        { name: "One note at a time", about: "Up and down through each chord, in eighths" },
        { name: "Bass notes", about: "The lowest note of each chord, twice a bar" }]
    readonly property string onto: App.instrumentShown && Song.tracks[App.selectedTrack] ? Song.tracks[App.selectedTrack].name : ""
    component Choice: Rectangle {
        id: choice
        property string name: ""
        property string about: ""
        property bool on: false
        signal tapped()
        width: body.width; height: Math.round(44 * Theme.unit); radius: 6
        color: on ? Theme.accent : hover.hovered ? (Theme.dark ? "#30ffffff" : "#ece8dc") : (Theme.dark ? "#14ffffff" : "#fbfaf6"); border.width: 1; border.color: on ? Theme.accent : Theme.border
        Accessible.role: Accessible.RadioButton; Accessible.name: name + ". " + about; Accessible.checked: on
        Column {
            x: 12; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 24
            Text { text: choice.name; color: choice.on ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true }
            Text { width: parent.width; elide: Text.ElideRight; text: choice.about; color: choice.on ? Theme.accentText : Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11 }
        }
        HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: choice.tapped() }
    }
    MouseArea { anchors { fill: parent; topMargin: root.below - 6 } acceptedButtons: Qt.AllButtons; onPressed: root.closed(); onWheel: (w) => w.accepted = true }
    Rectangle {
        x: 44; y: Math.max(4, Math.min(root.below, root.height - height - 4)); width: Math.round(400 * (Theme.touch ? 1.1 : 1)); height: body.height + 26; radius: Math.min(Theme.radius, 8)
        color: Theme.panel; border.width: 1; border.color: Theme.accent
        MouseArea { anchors.fill: parent }
        Column {
            id: body
            x: 14; y: 12; width: parent.width - 28; spacing: 6
            Item {
                width: parent.width; height: Math.round(22 * Theme.unit)
                Text { anchors.verticalCenter: parent.verticalCenter; text: "PUT THE CHORDS ON A TRACK"; color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.4 }
                Text { anchors { right: parent.right; verticalCenter: parent.verticalCenter } text: "✕"; color: Theme.text; font.pixelSize: 14; Accessible.role: Accessible.Button; Accessible.name: "Close"; TapHandler { margin: 12; onTapped: root.closed() } }
            }
            Repeater { model: root.styles; Choice { name: modelData.name; about: modelData.about; on: root.style === index; onTapped: root.style = index } }
            Item { width: 1; height: 4 }
            PillButton { width: parent.width; text: root.style === 3 ? "New Bass track" : "New Piano track"; onClicked: root.put(false) }
            PillButton { visible: root.onto !== ""; width: parent.width; text: "Replace the notes on “" + (root.onto.length > 24 ? root.onto.slice(0, 23) + "…" : root.onto) + "”"; onClicked: root.put(true) }
            Text { width: parent.width; wrapMode: Text.WordWrap; topPadding: 2; text: "You can change the sound and every note afterwards. The notes stay as they are if the chord row changes later."; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11 }
        }
    }
}
