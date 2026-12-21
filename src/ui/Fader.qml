// A vertical console fader. 0..1, with unity marked at 0.8. Drag, scroll, or double-click for unity.
import QtQuick
import MusicBrew

Item {
    id: root
    property real value: 0.8
    property real defaultValue: 0.8
    property string name: "Level"
    property color capColor: Theme.accent
    signal moved(real newValue)
    width: Math.round(34 * Theme.unit)
    readonly property real capH: Math.round(30 * Theme.unit)
    readonly property real travel: height - capH
    Accessible.role: Accessible.Slider; Accessible.name: name + " " + Math.round(value * 125) + "%"
    activeFocusOnTab: true
    Keys.onUpPressed: moved(Math.min(1, value + 0.02))
    Keys.onDownPressed: moved(Math.max(0, value - 0.02))

    Rectangle {   // the slot
        anchors.horizontalCenter: parent.horizontalCenter; y: root.capH / 2 - 2; width: 6; height: root.travel + 4; radius: 3
        color: "#0a0a0a"; border.width: 1; border.color: Theme.dark ? "#3affffff" : "#60000000"
    }
    Repeater {   // scale marks: unity is the long one
        model: [1.0, 0.9, 0.8, 0.65, 0.5, 0.35, 0.2, 0.0]
        Rectangle {
            readonly property bool unity: modelData === 0.8
            x: unity ? 0 : 4; width: root.width - 2 * x; height: unity ? 2 : 1
            y: root.capH / 2 + (1 - modelData) * root.travel
            color: Theme.label; opacity: unity ? 0.9 : 0.45; z: -1
        }
    }
    Rectangle {   // the cap
        id: cap
        width: parent.width - 4; x: 2; height: root.capH; radius: 4
        y: (1 - root.value) * root.travel
        border.width: 1; border.color: Theme.dark ? "#1a0d05" : "#77736a"
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.dark ? "#f0d8a8" : "#ffffff" }
            GradientStop { position: 0.45; color: Theme.dark ? "#b98a4c" : "#dcdad3" }
            GradientStop { position: 0.55; color: Theme.dark ? "#8a5f2c" : "#bfbdb5" }
            GradientStop { position: 1.0; color: Theme.dark ? "#c79a5c" : "#e9e7e1" }
        }
        Rectangle { anchors.centerIn: parent; width: parent.width - 6; height: 3; radius: 1.5; color: root.capColor }
        Rectangle { y: 4; x: 4; width: parent.width - 8; height: 1; color: "#60ffffff" }
        Rectangle { anchors.fill: parent; anchors.margins: -3; radius: 6; color: "transparent"; border.width: 2; border.color: Theme.accent; visible: root.activeFocus }
    }
    Rectangle { x: 3; y: cap.y + cap.height; width: cap.width - 2; height: 4; radius: 2; color: "#000000"; opacity: 0.3; z: -1 }   // shadow
    DragHandler {
        target: null
        dragThreshold: Theme.touch ? 4 : 0      // no dead zone: the control moves with the first pixel
        property real start: 0
        onActiveChanged: if (active) start = root.value
        onTranslationChanged: if (active) root.moved(Math.max(0, Math.min(1, start - translation.y / root.travel)))
    }
    TapHandler { onDoubleTapped: root.moved(root.defaultValue) }
    WheelHandler { acceptedDevices: PointerDevice.AllDevices; onWheel: (ev) => root.moved(Math.max(0, Math.min(1, root.value + (ev.angleDelta.y > 0 ? 0.02 : -0.02)))) }
}
