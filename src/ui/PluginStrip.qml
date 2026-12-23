// Other people's plugins on a track or on the master: one chip each, and a button to add another.
// On a chip: the lamp switches the plugin on and off, the name opens it, and × takes it off.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Flow {
    id: root
    property int target: 0                  // 0: the selected track, 1: the master
    readonly property var plugins: target === 1 ? App.masterPlugins : App.trackPlugins
    readonly property real chipHeight: Math.round(24 * Theme.unit)
    spacing: 6

    Repeater {
        model: root.plugins
        Rectangle {
            height: root.chipHeight; width: chip.width + 16; radius: 6
            color: Theme.dark ? "#59000000" : "#24000000"; border.width: 1; border.color: modelData.open ? Theme.accent : Theme.border
            Row {
                id: chip
                anchors.centerIn: parent; spacing: 7
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter; width: 9; height: 9; radius: 4.5
                    color: modelData.enabled ? Theme.accent : "transparent"; border.width: 1; border.color: modelData.enabled ? Theme.accent : Theme.subText
                    Accessible.role: Accessible.CheckBox; Accessible.name: modelData.name + " on"; Accessible.checked: modelData.enabled
                    TapHandler { margin: 7; onTapped: App.setPluginEnabled(root.target, modelData.slot, !modelData.enabled) }
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, Math.round(130 * Theme.unit)); elide: Text.ElideRight
                    text: modelData.name; color: Theme.text; opacity: modelData.enabled ? 1 : 0.55
                    font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true
                    Accessible.role: Accessible.Button; Accessible.name: "Open " + modelData.name
                    TapHandler { onTapped: App.showPlugin(root.target, modelData.slot) }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "×"; color: Theme.subText; font.pixelSize: 14
                    Accessible.role: Accessible.Button; Accessible.name: "Remove " + modelData.name
                    TapHandler { margin: 7; onTapped: App.removePlugin(root.target, modelData.slot) }
                }
            }
        }
    }
    Rectangle {
        visible: root.plugins.length < 4 && !App.tablet
        height: root.chipHeight; width: addText.width + 22; radius: 6; color: "transparent"; border.width: 1; border.color: Theme.border
        Accessible.role: Accessible.Button; Accessible.name: root.target === 1 ? "Add a plugin to the master" : "Add a plugin to this track"
        Text { id: addText; anchors.centerIn: parent; text: "+ Plugin"; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true }
        TapHandler { onTapped: App.choosePlugin(root.target) }
    }
}
