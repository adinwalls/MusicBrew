// A small square on/off button (mute, solo).
import QtQuick
import MusicBrew

Rectangle {
    id: root
    property string text: ""
    property string name: ""
    property bool on: false
    property color onColor: Theme.accent
    signal toggled()
    width: Theme.smallButton; height: Theme.smallButton; radius: 5
    border.width: 1; border.color: Theme.dark ? "#3a1c0c" : "#a9a59b"
    gradient: Gradient {
        GradientStop { position: 0; color: root.on ? Qt.lighter(root.onColor, 1.2) : Theme.buttonTop }
        GradientStop { position: 1; color: root.on ? root.onColor : Theme.buttonBottom }
    }
    Accessible.role: Accessible.CheckBox; Accessible.name: name; Accessible.checked: on
    activeFocusOnTab: true
    Keys.onSpacePressed: toggled()
    Text { anchors.centerIn: parent; text: root.text; color: root.on ? "#1B1B1B" : Theme.buttonText; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true }
    TapHandler { onTapped: root.toggled() }
}
