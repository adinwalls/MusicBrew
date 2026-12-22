// A small two-or-more-way switch.
import QtQuick
import MusicBrew

Rectangle {
    id: root
    property var labels: []
    property int current: 0
    property int optionWidth: 58
    signal picked(int index)
    height: Math.round(34 * Theme.unit); width: row.width + 6; radius: 9
    color: Theme.dark ? "#59000000" : "#24000000"
    border.width: 1; border.color: Theme.dark ? "#30000000" : "#18000000"
    Rectangle { anchors { left: parent.left; right: parent.right; top: parent.bottom; leftMargin: 6; rightMargin: 6 } height: 1; color: Theme.dark ? "#26ffffff" : "#b0ffffff" }
    Row {
        id: row; x: 3; anchors.verticalCenter: parent.verticalCenter
        Repeater {
            model: root.labels
            Rectangle {
                width: Math.round(root.optionWidth * Theme.unit); height: root.height - 6; radius: 7
                color: "transparent"
                Rectangle {
                    anchors.fill: parent; radius: 7; visible: index === root.current
                    gradient: Gradient {
                        GradientStop { position: 0; color: Qt.lighter(Theme.accent, 1.18) }
                        GradientStop { position: 1; color: Qt.darker(Theme.accent, 1.08) }
                    }
                    border.width: 1; border.color: Qt.darker(Theme.accent, 1.3)
                }
                Accessible.role: Accessible.RadioButton; Accessible.name: modelData; Accessible.checked: index === root.current
                Text {
                    anchors.centerIn: parent; text: modelData
                    color: index === root.current ? Theme.accentText : Theme.text
                    font.family: Theme.uiFont; font.pixelSize: 12; font.bold: true
                }
                TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.picked(index) }      // takes the click: nothing behind it may have it too
            }
        }
    }
}
