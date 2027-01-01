// Tablet: sends the last export to another app. A mix goes as it is, or as a small file that fits in a message.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Item {
    id: root
    property var info: ({})
    function open() { info = App.shareInfo(); visible = true }
    function send(small) { visible = false; App.shareExport(small) }
    anchors.fill: parent; visible: false; z: 110
    Rectangle { anchors.fill: parent; color: "#000000"; opacity: 0.45 }
    MouseArea { anchors.fill: parent; onClicked: root.visible = false }
    component Choice: Rectangle {
        id: choice
        property string title: ""
        property string note: ""
        signal picked()
        width: parent.width; height: words.height + 24; radius: Theme.radius; color: press.pressed ? Theme.lcd : "transparent"; border.width: 1; border.color: Theme.accent
        Accessible.role: Accessible.Button; Accessible.name: title
        Column {
            id: words; x: 14; y: 12; width: parent.width - 28; spacing: 3
            Text { text: choice.title; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 14; font.bold: true }
            Text { width: parent.width; wrapMode: Text.WordWrap; text: choice.note; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 12 }
        }
        TapHandler { id: press; onTapped: choice.picked() }
    }
    Rectangle {
        anchors.centerIn: parent
        width: Math.min(Math.round(420 * Theme.unit), root.width - 40); height: body.height + 36
        radius: Theme.radius; color: Theme.panel; border.width: 1; border.color: Theme.accent
        MouseArea { anchors.fill: parent }
        Column {
            id: body; x: 18; y: 18; width: parent.width - 36; spacing: 12
            Text { width: parent.width; elide: Text.ElideRight; text: "Share “" + (root.info.name || "") + "”"; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 15; font.bold: true }
            Choice {
                visible: !root.info.tracks; title: "Small file"
                note: "M4A, " + (root.info.smallSize || "") + ". Sounds very close to the full one, and fits in a message or an email."
                onPicked: root.send(true)
            }
            Choice {
                title: root.info.tracks ? "All the tracks" : "Full quality"
                note: root.info.tracks ? (root.info.files || 0) + " WAV files, " + (root.info.size || "") + "." : "WAV, " + (root.info.size || "") + ". For mixing, mastering or uploading."
                onPicked: root.send(false)
            }
            PillButton { text: "Cancel"; onClicked: root.visible = false }
        }
    }
}
