// A round transport button. `icon` is an SVG path drawn in a 24x24 box.
import QtQuick
import QtQuick.Shapes
import MusicBrew

Item {
    id: root
    property string icon: ""
    property bool filled: true        // fill the icon (true) or stroke it (false)
    property bool lit: false          // accent ring, for switched-on states
    property bool active: false       // solid accent, for Play
    property string name: ""
    signal clicked()

    width: Theme.buttonSize; height: Theme.buttonSize
    Accessible.role: Accessible.Button
    Accessible.name: name
    activeFocusOnTab: true
    Keys.onSpacePressed: clicked()
    Keys.onReturnPressed: clicked()

    Rectangle {   // glow ring
        anchors.centerIn: parent; width: parent.width + 6; height: width; radius: width / 2
        color: "transparent"; border.width: 2; border.color: Theme.accent
        visible: root.lit || root.activeFocus
    }
    Rectangle {
        anchors.fill: parent; radius: width / 2
        border.width: 1; border.color: Theme.border
        gradient: Gradient {
            GradientStop { position: 0; color: root.active ? Theme.accent : Theme.buttonTop }
            GradientStop { position: 1; color: root.active ? Theme.accent : Theme.buttonBottom }
        }
        scale: tap.pressed ? 0.95 : 1.0
        Shape {
            anchors.centerIn: parent; width: 24; height: 24
            scale: Theme.unit
            ShapePath {
                fillColor: root.filled ? (root.active ? Theme.accentText : Theme.buttonText) : "transparent"
                strokeColor: root.filled ? "transparent" : Theme.buttonText
                strokeWidth: root.filled ? 0 : 2.2
                capStyle: ShapePath.RoundCap; joinStyle: ShapePath.RoundJoin
                PathSvg { path: root.icon }
            }
        }
    }
    TapHandler { id: tap; onTapped: root.clicked() }
}
