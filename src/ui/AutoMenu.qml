// The list behind a track's A button: which control of the track to draw as a line over the song.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Item {
    id: root
    property int track: -1
    property Item heads: null          // the column of track headers; the list opens beside the track's own header
    property real scrollY: 0
    property real anchorX: 0
    property real anchorY: 0
    function place() { if (!heads || track < 0) return; const p = heads.mapToItem(root, heads.width + 4, 30 + track * Theme.trackHeight - scrollY); anchorX = p.x; anchorY = p.y }
    signal closed()
    anchors.fill: parent
    visible: track >= 0
    z: 90
    property var choices: []
    readonly property var shown: { for (var i = 0; i < choices.length; ++i) if (choices[i].shown) return choices[i]; return null }
    function refresh() { choices = track >= 0 ? App.automationChoices(track) : [] }
    onTrackChanged: { place(); refresh() }
    Connections { target: App; function onTracksChanged() { if (root.visible) root.refresh() } }

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onPressed: root.closed() }
    Rectangle {
        id: panel
        x: root.anchorX
        y: Math.max(8, Math.min(root.height - height - 8, root.anchorY))
        width: 230; height: Math.min(root.height - 16, body.implicitHeight + 16)
        radius: Math.min(Theme.radius, 8); color: Theme.panel; border.width: 1; border.color: Theme.border
        MouseArea { anchors.fill: parent }      // clicks on the panel do not close it
        Flickable {
            anchors { fill: parent; margins: 8 }
            contentHeight: body.implicitHeight; clip: true; boundsBehavior: Flickable.StopAtBounds
            Column {
                id: body
                width: parent.width; spacing: 2
                Text { text: "AUTOMATE"; color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.8; bottomPadding: 4 }
                Repeater {
                    model: root.choices
                    Rectangle {
                        width: body.width; height: Math.round(26 * Theme.unit); radius: 5
                        color: modelData.shown ? Theme.accent : rowHover.hovered ? (Theme.dark ? "#22ffffff" : "#18000000") : "transparent"
                        Accessible.role: Accessible.Button; Accessible.name: "Automate " + modelData.name
                        Text { x: 8; anchors.verticalCenter: parent.verticalCenter; text: modelData.name; color: modelData.shown ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: 12 }
                        Rectangle {     // this control already has a line
                            visible: modelData.used
                            anchors { right: parent.right; rightMargin: 9; verticalCenter: parent.verticalCenter }
                            width: 7; height: 7; radius: 3.5; color: modelData.shown ? Theme.accentText : Theme.accent
                        }
                        HoverHandler { id: rowHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: { const t = root.track, id = modelData.id; root.closed(); App.showAutomation(t, id) } }      // closed first: showing the line rebuilds this list
                    }
                }
                Rectangle { width: body.width; height: 1; color: Theme.border; visible: root.shown !== null }
                Repeater {
                    model: root.shown === null ? [] : (root.shown.used ? ["Hide the line", "Clear the line"] : ["Hide the line"])
                    Rectangle {
                        width: body.width; height: Math.round(26 * Theme.unit); radius: 5
                        color: endHover.hovered ? (Theme.dark ? "#22ffffff" : "#18000000") : "transparent"
                        Accessible.role: Accessible.Button; Accessible.name: modelData
                        Text { x: 8; anchors.verticalCenter: parent.verticalCenter; text: modelData; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 12 }
                        HoverHandler { id: endHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: { const t = root.track, hide = index === 0; root.closed(); if (hide) App.showAutomation(t, ""); else App.clearAutomation(t) } }
                    }
                }
                Text {
                    width: body.width; wrapMode: Text.WordWrap; topPadding: 4
                    text: "Click the track to add a point, drag it to set the level. Double-click a point to remove it."
                    color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 10
                }
            }
        }
    }
}
