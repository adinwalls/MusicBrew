// MusicBrew for Android, Milestone 0: the version, and the update offer in the same words as on Pop!_OS.
import QtQuick
import QtQuick.Window

Window {
    id: win
    visible: true
    color: "#1b1714"
    title: "MusicBrew"
    readonly property string st: updates.state
    readonly property real u: Math.max(1, Math.min(width, height) / 500)

    Column {
        anchors.centerIn: parent
        width: Math.min(parent.width - 48 * win.u, 560 * win.u)
        spacing: 18 * win.u

        Text { text: "MusicBrew"; color: "#f3e7d3"; font.pixelSize: 40 * win.u; font.bold: true; anchors.horizontalCenter: parent.horizontalCenter }
        Text { text: "Android test build " + appVersion; color: "#c9a77c"; font.pixelSize: 18 * win.u; anchors.horizontalCenter: parent.horizontalCenter }
        Text {
            width: parent.width; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter
            color: "#f3e7d3"; font.pixelSize: 16 * win.u
            text: updates.message !== "" ? updates.message : "This build checks that updates arrive. The studio itself comes next."
        }
        Rectangle {     // the download, filling from the left
            visible: win.st === "downloading"
            width: parent.width; height: 6 * win.u; radius: height / 2; color: "#3a2f27"
            Rectangle { width: parent.width * updates.progress; height: parent.height; radius: parent.radius; color: "#e8862e" }
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 14 * win.u
            Pill { label: "Update"; shown: win.st === "available"; onTapped: updates.install() }
            Pill { label: "Look for updates"; shown: win.st !== "available" && win.st !== "downloading" && win.st !== "checking"; onTapped: updates.check(false) }
        }
    }

    component Pill: Rectangle {
        property string label
        property bool shown: true
        signal tapped()
        visible: shown
        width: t.implicitWidth + 44 * win.u; height: 52 * win.u; radius: height / 2
        color: tap.pressed ? "#c46f22" : "#e8862e"
        Text { id: t; anchors.centerIn: parent; text: parent.label; color: "#1b1714"; font.pixelSize: 17 * win.u; font.bold: true }
        TapHandler { id: tap; onTapped: parent.tapped() }
        Accessible.role: Accessible.Button; Accessible.name: label
    }
}
