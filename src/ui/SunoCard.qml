// The Suno card: a download from Suno waiting to come in, or the stems that just came in. It is drawn the way the
// assistant's result cards are planned (DESIGN.md 4.5): what it is, one line of detail, and a few buttons, with
// every action undoable. It floats over the bottom right of the timeline and never takes the keyboard.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Rectangle {
    id: root
    readonly property var suno: App.suno
    readonly property string st: suno ? suno.state : ""
    visible: st !== ""
    width: Math.round(380 * Theme.unit)
    height: col.implicitHeight + 26
    radius: Theme.radius; color: Theme.panel; border.width: 1; border.color: Theme.accent
    Accessible.role: Accessible.Dialog; Accessible.name: heading.text

    component Quiet: Rectangle {      // a button that does not shout: Not now, Close
        id: q
        property string text: ""
        signal clicked()
        width: qt.width + 24; height: Math.round(32 * Theme.unit); radius: Theme.radius
        color: qHover.hovered ? (Theme.dark ? "#1affffff" : "#12000000") : "transparent"; border.width: 1; border.color: Theme.border
        Accessible.role: Accessible.Button; Accessible.name: text
        Text { id: qt; anchors.centerIn: parent; text: q.text; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 13 }
        HoverHandler { id: qHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: q.clicked() }
    }

    Rectangle {      // a soft shadow, so the card reads as lifted off the timeline
        anchors { fill: parent; margins: -6 } z: -1; radius: root.radius + 6
        color: "#00000000"; border.width: 6; border.color: Theme.dark ? "#30000000" : "#18000000"
    }
    MouseArea { anchors.fill: parent }      // clicks on the card stay on the card

    Column {
        id: col
        x: 14; y: 13; width: parent.width - 28; spacing: 8
        Row {
            width: parent.width; spacing: 8
            Rectangle {      // the SUNO tag, in the display's lettering
                id: tag
                height: 18; width: tagText.width + 12; radius: 4; color: Theme.lcd; anchors.verticalCenter: parent.verticalCenter
                Text { id: tagText; anchors.centerIn: parent; text: "SUNO"; color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: 11; font.letterSpacing: 1.5 }
            }
            Text {
                id: heading
                width: parent.width - tag.width - 8; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight
                color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 14; font.bold: true
                text: !root.suno ? "" : root.st === "found" ? "“" + root.suno.title + "” is ready to add"
                    : root.st === "unpacking" ? "Unpacking “" + root.suno.title + "”"
                    : root.st === "added" ? (root.suno.parts.length === 1 ? "“" + root.suno.title + "” added" : root.suno.parts.length + " stems of “" + root.suno.title + "” added")
                    : root.st === "help" ? "Bring in stems from Suno"
                    : root.st === "failed" ? "The stems could not be added" : ""
            }
        }
        Text {      // the parts: Vocals · Backing Vocals · Drums · Bass
            width: parent.width; wrapMode: Text.WordWrap
            visible: root.suno && root.suno.parts.length > 0 && (root.st === "found" || root.st === "added")
            text: root.suno ? root.suno.parts.join("  ·  ") : ""
            color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 12
        }
        Text {
            width: parent.width; wrapMode: Text.WordWrap; visible: text.length > 0
            text: root.suno ? root.suno.detail : ""
            color: root.st === "failed" ? "#FF6B5A" : Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11
        }
        Text {
            width: parent.width; wrapMode: Text.WordWrap; visible: root.st === "help"
            text: "Download the stems from suno.com in Chrome (the zip is fine). While MusicBrew is open they show up here by themselves, "
                + "and + Suno finds the newest one. You can also drop them on this window. Each stem gets its own track, "
                + "tempo-matched to the song, and Ctrl+Z takes them off again."
            color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11
        }
        Row {
            spacing: 8; topPadding: 2
            PillButton { visible: root.st === "found"; text: "Add to song"; onClicked: root.suno.add() }
            Quiet { visible: root.st === "found"; text: "Not now"; onClicked: root.suno.dismiss() }
            PillButton { visible: root.st === "added"; text: App.playing ? "Stop" : "Play"; onClicked: { if (App.playing) App.playing = false; else { App.seek(root.suno.addedAt); App.playing = true } } }
            Quiet { visible: root.st === "added"; text: "Undo"; onClicked: { App.playing = false; App.undoTake(); root.suno.dismiss() } }
            Quiet { visible: root.st === "help"; text: root.suno && root.suno.watching ? "Stop watching" : "Watch " + (root.suno ? root.suno.folderShown : ""); onClicked: root.suno.watching = !root.suno.watching }
            Quiet { visible: root.st === "added" || root.st === "help" || root.st === "failed"; text: "Close"; onClicked: root.suno.dismiss() }
        }
    }
}
