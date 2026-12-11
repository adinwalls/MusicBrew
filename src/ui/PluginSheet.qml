// The sheet for other people's plugins: the list to choose one from, or the knobs of a plugin that has no
// window of its own.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Item {
    id: root
    anchors.fill: parent
    readonly property var sheet: App.pluginSheet
    readonly property string mode: sheet.mode || ""
    visible: mode !== ""
    z: 110
    function close() { App.closePluginSheet(); if (parent) parent.forceActiveFocus() }
    onModeChanged: if (mode === "choose") { filter.text = ""; filter.forceActiveFocus() } else if (mode === "knobs") forceActiveFocus()
    Rectangle { anchors.fill: parent; color: "#000000"; opacity: 0.45 }
    MouseArea { anchors.fill: parent; onClicked: root.close() }
    Keys.onEscapePressed: close()

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(Math.round(560 * Theme.unit), root.width - 40); height: Math.min(root.height - 60, Math.round(560 * Theme.unit))
        radius: Theme.radius; color: Theme.panel; border.width: 1; border.color: Theme.accent; clip: true
        MouseArea { anchors.fill: parent }
        Text {
            anchors { right: parent.right; top: parent.top; rightMargin: 14; topMargin: 8 } z: 2
            text: "×"; color: Theme.subText; font.pixelSize: 22
            Accessible.role: Accessible.Button; Accessible.name: "Close"
            TapHandler { margin: 8; onTapped: root.close() }
        }
        Text {
            id: heading
            x: 20; y: 16; width: parent.width - 70; elide: Text.ElideRight
            text: root.mode === "knobs" ? (root.sheet.name || "") : "Add a plugin to " + (root.sheet.onto || "")
            color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 15; font.bold: true
        }

        // ---------------- choosing a plugin ----------------
        Item {
            visible: root.mode === "choose"
            anchors { fill: parent; topMargin: 48; leftMargin: 20; rightMargin: 20; bottomMargin: 16 }
            readonly property var all: root.sheet.list || []
            readonly property var shown: {
                var want = filter.text.trim().toLowerCase(), out = [];
                for (var i = 0; i < all.length; ++i)
                    if (want === "" || all[i].name.toLowerCase().indexOf(want) >= 0 || all[i].maker.toLowerCase().indexOf(want) >= 0) out.push(all[i]);
                return out;
            }
            id: chooser
            Rectangle {
                id: filterBox
                width: parent.width; height: Math.round(32 * Theme.unit); radius: 6; color: Theme.lcd; border.width: 1; border.color: filter.activeFocus ? Theme.accent : Theme.border
                TextInput {
                    id: filter
                    anchors { fill: parent; leftMargin: 10; rightMargin: 10 } verticalAlignment: TextInput.AlignVCenter; clip: true
                    color: Theme.lcdText; font.family: Theme.uiFont; font.pixelSize: 13; selectByMouse: true
                    Accessible.role: Accessible.EditableText; Accessible.name: "Find a plugin by name"
                    Keys.onEscapePressed: root.close()
                    Keys.onReturnPressed: if (chooser.shown.length === 1) App.addPlugin(root.sheet.target, chooser.shown[0].uri)
                }
                Text {
                    visible: filter.text === ""
                    anchors { fill: parent; leftMargin: 10 } verticalAlignment: Text.AlignVCenter
                    text: "Type to find a plugin"; color: Theme.lcdText; opacity: 0.5; font.family: Theme.uiFont; font.pixelSize: 13
                }
            }
            Text {
                visible: chooser.shown.length === 0
                anchors { top: filterBox.bottom; topMargin: 16 } width: parent.width; wrapMode: Text.WordWrap
                text: chooser.all.length === 0 ? "No LV2 effect plugins were found on this computer. Install one (they live in ~/.lv2 or /usr/lib/lv2) and open this list again."
                                               : "Nothing by that name."
                color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 13
            }
            ListView {
                anchors { top: filterBox.bottom; topMargin: 10; left: parent.left; right: parent.right; bottom: parent.bottom }
                clip: true; boundsBehavior: Flickable.StopAtBounds
                model: chooser.shown
                delegate: Rectangle {
                    width: ListView.view.width; height: Math.round(38 * Theme.unit); radius: 6
                    color: rowHover.hovered ? (Theme.dark ? "#22ffffff" : "#14000000") : "transparent"
                    Accessible.role: Accessible.Button; Accessible.name: "Add " + modelData.name
                    Text {
                        x: 10; anchors.verticalCenter: parent.verticalCenter; width: parent.width * 0.6 - 16; elide: Text.ElideRight
                        text: modelData.name; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 13
                    }
                    Text {
                        anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } width: parent.width * 0.4 - 16
                        horizontalAlignment: Text.AlignRight; elide: Text.ElideRight
                        text: modelData.maker; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11
                    }
                    HoverHandler { id: rowHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: App.addPlugin(root.sheet.target, modelData.uri) }
                }
            }
        }

        // ---------------- the knobs of a plugin without a window ----------------
        Flickable {
            visible: root.mode === "knobs"
            anchors { fill: parent; topMargin: 52; leftMargin: 16; rightMargin: 16; bottomMargin: 16 }
            contentHeight: knobFlow.height; clip: true; boundsBehavior: Flickable.StopAtBounds
            Flow {
                id: knobFlow
                width: parent.width; spacing: 6
                Repeater {
                    model: (root.sheet.knobs || []).length       // the count, not the list: a knob must survive being turned
                    Knob {
                        readonly property var k: root.sheet.knobs[index] || ({ name: "", min: 0, max: 1, def: 0 })
                        readonly property real now: App.pluginValues[index] !== undefined ? App.pluginValues[index] : k.def
                        width: Math.round(96 * Theme.unit)
                        label: k.name.length > 13 ? k.name.substring(0, 12) + "…" : k.name
                        from: k.min; to: k.max; defaultValue: k.def; value: now
                        valueText: k.toggle ? (now > 0.5 ? "On" : "Off") : k.whole ? Math.round(now) : (Math.abs(now) >= 100 ? now.toFixed(0) : now.toFixed(2))
                        onMoved: (v) => App.setPluginKnob(index, v)
                    }
                }
            }
        }
    }
}
