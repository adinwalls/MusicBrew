// A small two-or-more-way switch.
import QtQuick
import MusicBrew

Rectangle {
    id: root
    property var labels: []
    property int current: 0
    signal picked(int index)
    height: Math.round(34 * Theme.unit); width: row.width + 6; radius: 9
    color: Theme.dark ? "#40000000" : "#20000000"
    Row {
        id: row; x: 3; anchors.verticalCenter: parent.verticalCenter
        Repeater {
            model: root.labels
            Rectangle {
                width: Math.round(58 * Theme.unit); height: root.height - 6; radius: 7
                color: index === root.current ? Theme.accent : "transparent"
                Accessible.role: Accessible.RadioButton; Accessible.name: modelData; Accessible.checked: index === root.current
                Text {
                    anchors.centerIn: parent; text: modelData
                    color: index === root.current ? Theme.accentText : Theme.text
                    font.family: Theme.uiFont; font.pixelSize: 12; font.bold: true
                }
                TapHandler { onTapped: root.picked(index) }
            }
        }
    }
}
