// A window over the song that shows every choice there is, each with a line about it: the drum kits, a drummer's moods,
// or what a drummer can play. The panel it was opened from stays free, and it stays open so that several can be tried.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Item {
    id: root
    property bool shown: false
    property string title: ""
    property var items: []             // [{ name, about }]
    property int current: -1
    property int columnWidth: 280
    signal closed()
    signal picked(int index)
    visible: shown
    z: 90
    onShownChanged: if (shown) Qt.callLater(list.reveal)
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onPressed: root.closed(); onWheel: (w) => w.accepted = true }
    Rectangle {
        id: panel
        readonly property int columns: Math.max(1, Math.min(Math.ceil(root.items.length / 4), Math.floor((root.width - 44) / root.columnWidth)))
        anchors { right: parent.right; rightMargin: 14; bottom: parent.bottom; bottomMargin: 8 }
        width: Math.max(columns * root.columnWidth + 16, heading.implicitWidth + 70)
        height: Math.min(root.height - 16, Math.ceil(root.items.length / columns) * list.cellHeight + head.height + 14)
        radius: Math.min(Theme.radius, 8); color: Theme.panel; border.width: 1; border.color: Theme.accent
        MouseArea { anchors.fill: parent }
        Item {
            id: head
            x: 16; width: parent.width - 24; height: Math.round(38 * Theme.unit)
            Text { id: heading; anchors.verticalCenter: parent.verticalCenter; text: root.title; color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.6 }
            Text {
                anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
                text: "✕"; color: Theme.text; font.pixelSize: 14
                Accessible.role: Accessible.Button; Accessible.name: "Close"
                TapHandler { margin: 12; onTapped: root.closed() }
            }
        }
        GridView {
            id: list
            anchors { left: parent.left; right: parent.right; top: head.bottom; bottom: parent.bottom; leftMargin: 8; rightMargin: 8; bottomMargin: 8 }
            clip: true; boundsBehavior: Flickable.StopAtBounds
            cellWidth: Math.floor(width / panel.columns); cellHeight: Math.round(48 * Theme.unit)
            model: root.items
            function reveal() { if (root.current >= 0) positionViewAtIndex(root.current, GridView.Contain) }
            Rectangle {      // there is more above or below
                visible: list.visibleArea.heightRatio < 1
                anchors.right: parent.right; width: 4; radius: 2; z: 5; color: Theme.accent; opacity: 0.6
                y: list.visibleArea.yPosition * list.height; height: Math.max(18, list.visibleArea.heightRatio * list.height)
            }
            delegate: Item {
                id: choice
                required property int index
                required property var modelData
                readonly property bool now: index === root.current
                width: list.cellWidth; height: list.cellHeight
                Rectangle {
                    anchors { fill: parent; margins: 2; rightMargin: 6 }
                    radius: 6; color: choice.now ? Theme.accent : hover.hovered ? (Theme.dark ? "#22ffffff" : "#18000000") : "transparent"
                    border.width: 1; border.color: choice.now ? Theme.accent : Theme.border
                    Accessible.role: Accessible.RadioButton; Accessible.checked: choice.now; Accessible.name: choice.modelData.name + ". " + choice.modelData.about
                    Column {
                        x: 10; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 16
                        Text { width: parent.width; elide: Text.ElideRight; text: choice.modelData.name; color: choice.now ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true }
                        Text { width: parent.width; elide: Text.ElideRight; text: choice.modelData.about; color: choice.now ? Theme.accentText : Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11 }
                    }
                    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.picked(choice.index) }
                }
            }
        }
    }
}
