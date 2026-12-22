// The offer of a newer MusicBrew: one line above the status bar, with Update and Later.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Rectangle {
    id: root
    readonly property var up: App.updates
    readonly property string state_: up ? up.state : ""
    signal restartAsked()
    visible: state_ === "available" || state_ === "downloading" || state_ === "installing" || state_ === "done" || (state_ === "failed" && shownFailure)
    property bool shownFailure: false        // a failure is only shown here after Update was pressed (Settings shows the rest)
    height: visible ? Math.round(40 * Theme.unit) : 0
    color: Theme.lcd
    Rectangle { width: parent.width; height: 1; color: Theme.accent }
    Rectangle {     // the download, filling from the left
        visible: root.state_ === "downloading"
        y: 1; height: parent.height - 1; width: parent.width * (root.up ? root.up.progress : 0); color: Theme.accent; opacity: 0.25
    }
    Text {
        anchors { left: parent.left; leftMargin: 20; right: buttons.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
        text: root.up ? root.up.message : ""; elide: Text.ElideRight
        color: Theme.lcdText; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true
        Accessible.role: Accessible.StaticText; Accessible.name: text
    }
    Row {
        id: buttons
        anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
        spacing: 8
        PillButton { visible: root.state_ === "available"; text: "Update"; onClicked: { root.shownFailure = true; root.up.install() } }
        PillButton { visible: root.state_ === "done"; text: "Restart now"; onClicked: { root.up.restart(); root.restartAsked() } }
        PillButton { visible: root.state_ === "available" || root.state_ === "done" || root.state_ === "failed"; text: root.state_ === "failed" ? "Close" : "Later"; onClicked: { root.shownFailure = false; root.up.later() } }
    }
}
