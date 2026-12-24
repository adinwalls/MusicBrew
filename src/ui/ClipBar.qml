// What can be done with a clip, in a row beside it: on a touch screen after a tap, with a mouse after a right click. Beside
// an empty stretch, once something is copied, it is only Paste here.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Rectangle {
    id: root
    property bool place: false      // an empty stretch, not a clip
    signal asked(string what)       // copy, cut, paste, repeat, split, delete, here, close
    width: row.width + 12; height: row.height + 12; radius: 9
    color: Theme.panel; border.width: 1; border.color: Theme.accent
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true }      // what is under it is not touched
    Row {
        id: row
        x: 6; y: 6; spacing: 5
        Repeater {
            model: root.place ? [{ w: "here", t: "Paste here" }, { w: "close", t: "✕" }]
                              : [{ w: "copy", t: "Copy" }, { w: "cut", t: "Cut" }, { w: "paste", t: "Paste" }, { w: "repeat", t: "Repeat" }, { w: "split", t: "Split" }, { w: "delete", t: "Delete" }, { w: "close", t: "✕" }]
            Rectangle {
                enabled: modelData.w !== "paste" || App.clipCopied; opacity: enabled ? 1 : 0.4
                width: Math.max(height, word.width + 22); height: Math.round(32 * Theme.unit); radius: 6
                color: tap.pressed ? Theme.accent : hover.hovered ? (Theme.dark ? "#30ffffff" : "#ece8dc") : (Theme.dark ? "#14ffffff" : "#fbfaf6")
                border.width: 1; border.color: Theme.border
                Accessible.role: Accessible.Button; Accessible.name: modelData.w === "close" ? "Close" : modelData.w === "paste" ? "Paste at the playhead" : modelData.t
                Text { id: word; anchors.centerIn: parent; text: modelData.t; color: tap.pressed ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true }
                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                TapHandler { id: tap; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.asked(modelData.w) }
            }
        }
    }
}
