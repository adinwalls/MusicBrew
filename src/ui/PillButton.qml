// A text button.
import QtQuick
import MusicBrew

Rectangle {
    id: root
    property string text: ""
    signal clicked()
    width: label.width + 28; height: Math.round(32 * Theme.unit); radius: Theme.radius
    border.width: 1; border.color: Qt.darker(Theme.accent, 1.3)
    gradient: Gradient {
        GradientStop { position: 0; color: Qt.lighter(Theme.accent, 1.18) }
        GradientStop { position: 1; color: Qt.darker(Theme.accent, 1.08) }
    }
    scale: tap.pressed ? 0.97 : 1.0
    Accessible.role: Accessible.Button; Accessible.name: text
    activeFocusOnTab: true
    Keys.onSpacePressed: clicked()
    Keys.onReturnPressed: clicked()
    Text { id: label; anchors.centerIn: parent; text: root.text; color: Theme.accentText; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true }
    TapHandler { id: tap; onTapped: root.clicked() }
}
