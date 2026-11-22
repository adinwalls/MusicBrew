// Settings: how MusicBrew looks and behaves, and Dropbox. One panel, no pages to get lost in.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Item {
    id: root
    anchors.fill: parent
    visible: false
    z: 100
    readonly property var box: App.dropbox
    signal aboutAsked()
    property bool codeAsked: false         // the browser has been sent to Dropbox; waiting for the code
    function open() { visible = true }
    function close() { codeField.focus = false; keyField.focus = false; folderField.focus = false; visible = false; if (parent) parent.forceActiveFocus() }
    MouseArea { anchors.fill: parent; onClicked: root.close() }

    component Heading: Text { color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.8 }
    component Note: Text { width: parent ? parent.width : 0; wrapMode: Text.WordWrap; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11 }
    component Field: Rectangle {
        property alias text: input.text
        property alias input: input
        property string hint: ""
        signal accepted()
        height: Math.round(32 * Theme.unit); radius: Math.min(Theme.radius, 8)
        color: Theme.dark ? "#0f1a17" : "#FFFFFF"; border.width: input.activeFocus ? 2 : 1; border.color: input.activeFocus ? Theme.accent : Theme.border
        TextInput {
            id: input
            anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
            verticalAlignment: TextInput.AlignVCenter; clip: true; selectByMouse: true
            color: Theme.text; selectionColor: Theme.accent; selectedTextColor: Theme.accentText; font.family: Theme.uiFont; font.pixelSize: 13
            Accessible.role: Accessible.EditableText; Accessible.name: parent.hint
            onAccepted: parent.accepted()
            Keys.onEscapePressed: root.close()
            Text { anchors.verticalCenter: parent.verticalCenter; visible: input.text.length === 0; text: parent.parent.hint; color: Theme.subText; opacity: 0.7; font: input.font }
        }
    }
    component Row2: Item {      // a label on the left, a control on the right
        property string label: ""
        default property alias content: slot.data
        width: parent ? parent.width : 0; height: Math.round(36 * Theme.unit)
        Text { anchors.verticalCenter: parent.verticalCenter; text: parent.label; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 13 }
        Item { id: slot; anchors { right: parent.right; verticalCenter: parent.verticalCenter } width: childrenRect.width; height: childrenRect.height }
    }

    Rectangle {
        id: panel
        anchors { right: parent.right; rightMargin: 16 }
        y: Theme.barHeight - 6
        width: Math.round(430 * Theme.unit); height: Math.min(col.implicitHeight + 28, root.height - y - 16)
        radius: Theme.radius; color: Theme.panel; border.width: 1; border.color: Theme.accent; clip: true
        MouseArea { anchors.fill: parent }
        Flickable {
            anchors { fill: parent; margins: 14 }
            contentHeight: col.implicitHeight; clip: true; boundsBehavior: Flickable.StopAtBounds
            Column {
                id: col
                width: parent.width; spacing: 8
                Heading { text: "SETTINGS" }
                Row2 { label: "Look"; Segment { labels: ["Light", "Dark"]; current: App.dark ? 1 : 0; onPicked: (i) => App.dark = (i === 1) } }
                Row2 { label: "Controls sized for"; Segment { labels: ["Mouse", "Touch"]; current: App.touch ? 1 : 0; onPicked: (i) => App.touch = (i === 1) } }
                Row2 { label: "Clips snap to the grid"; Segment { labels: ["Off", "On"]; current: App.snap ? 1 : 0; onPicked: (i) => App.snap = (i === 1) } }
                Rectangle { width: parent.width; height: 1; color: Theme.border }

                Heading { text: "DROPBOX" }
                // 1. No app key yet (only until one is built in).
                Column {
                    width: parent.width; spacing: 8; visible: !root.box.available
                    Note { text: "To sync songs with Dropbox, MusicBrew needs an app key from Dropbox's developer site. The steps are in docs/BUILDING.md under “Dropbox”. Paste the key here." }
                    Row {
                        width: parent.width; spacing: 8
                        Field { id: keyField; width: parent.width - keySave.width - 8; hint: "App key"; onAccepted: root.box.appKey = text }
                        PillButton { id: keySave; text: "Use key"; onClicked: root.box.appKey = keyField.text }
                    }
                }
                // 2. Not signed in.
                Column {
                    width: parent.width; spacing: 8; visible: root.box.available && !root.box.signedIn
                    Note { text: "Keep your songs in a Dropbox folder, so they are on every computer you use MusicBrew on." }
                    PillButton { text: root.codeAsked ? "Open Dropbox again" : "Sign in to Dropbox"; onClicked: { root.box.beginSignIn(); root.codeAsked = true; codeField.input.forceActiveFocus() } }
                    Row {
                        width: parent.width; spacing: 8; visible: root.codeAsked
                        Field { id: codeField; width: parent.width - codeGo.width - 8; hint: "Paste the code from Dropbox"; onAccepted: root.box.finishSignIn(text) }
                        PillButton { id: codeGo; text: "Connect"; onClicked: root.box.finishSignIn(codeField.text) }
                    }
                    Text {
                        visible: !root.box.keyBuiltIn; text: "Use a different app key"; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 10; font.underline: true
                        TapHandler { onTapped: root.box.appKey = "" }
                    }
                }
                // 3. Signed in.
                Column {
                    width: parent.width; spacing: 8; visible: root.box.signedIn
                    Row2 { label: "Signed in as " + root.box.account; PillButton { text: "Sign out"; onClicked: { root.codeAsked = false; codeField.text = ""; root.box.signOut() } } }
                    Row2 {
                        visible: root.box.folderChosen && !root.box.browsing
                        label: "Folder:  " + (root.box.folder === "/" ? "the top of your Dropbox" : root.box.folder)
                        PillButton { text: "Change"; onClicked: root.box.browse(root.box.folder) }
                    }
                    PillButton { visible: !root.box.folderChosen && !root.box.browsing; text: "Choose a folder"; onClicked: root.box.browse("") }
                    // Choosing: one level of folders at a time.
                    Rectangle {
                        visible: root.box.browsing
                        width: parent.width; height: pick.implicitHeight + 16; radius: Math.min(Theme.radius, 8); color: Theme.dark ? "#0f1a17" : "#FFFFFF"; border.width: 1; border.color: Theme.border
                        Column {
                            id: pick
                            x: 8; y: 8; width: parent.width - 16; spacing: 4
                            Text { width: parent.width; elide: Text.ElideMiddle; text: "Dropbox" + root.box.browsePath; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true }
                            Rectangle {
                                visible: root.box.browsePath.length > 0
                                width: parent.width; height: Math.round(28 * Theme.unit); radius: 5; color: upArea.containsMouse ? (Theme.dark ? "#1affffff" : "#12000000") : "transparent"
                                Text { x: 8; anchors.verticalCenter: parent.verticalCenter; text: "↑  Up"; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 12 }
                                MouseArea { id: upArea; anchors.fill: parent; hoverEnabled: true; onClicked: root.box.browseUp() }
                            }
                            Repeater {
                                model: root.box.browseFolders
                                Rectangle {
                                    width: pick.width; height: Math.round(28 * Theme.unit); radius: 5; color: rowArea.containsMouse ? (Theme.dark ? "#1affffff" : "#12000000") : "transparent"
                                    Accessible.role: Accessible.Button; Accessible.name: "Open folder " + modelData
                                    Text { x: 8; width: parent.width - 16; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight; text: "▸  " + modelData; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 12 }
                                    MouseArea { id: rowArea; anchors.fill: parent; hoverEnabled: true; onClicked: root.box.browse(root.box.browsePath + "/" + modelData) }
                                }
                            }
                            Text { visible: root.box.browseFolders.length === 0; x: 8; text: root.box.busy ? "Looking…" : "No folders in here"; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11 }
                            Row {
                                width: parent.width; spacing: 8
                                Field { id: folderField; width: parent.width - folderMake.width - 8; hint: "New folder name"; onAccepted: { root.box.makeFolder(text); text = "" } }
                                PillButton { id: folderMake; text: "Make"; onClicked: { root.box.makeFolder(folderField.text); folderField.text = "" } }
                            }
                            Row {
                                spacing: 8
                                PillButton { text: "Sync with this folder"; enabled: !root.box.busy; opacity: enabled ? 1 : 0.5; onClicked: root.box.chooseFolder() }
                                PillButton { text: "Cancel"; onClicked: root.box.stopBrowsing() }
                            }
                        }
                    }
                    PillButton { visible: root.box.folderChosen && !root.box.browsing; text: root.box.busy ? "Syncing…" : "Sync now"; enabled: !root.box.busy; opacity: enabled ? 1 : 0.6; onClicked: root.box.syncNow() }
                    Note { visible: root.box.folderChosen; text: "Songs go up each time you save, and come down when they have changed on another computer. If a song changed in both places, both are kept. Nothing is ever deleted in Dropbox from here." }
                }
                Text {      // what Dropbox is doing, or what went wrong
                    width: parent.width; wrapMode: Text.WrapAnywhere; visible: text.length > 0
                    text: root.box.status; color: root.box.problem ? "#FF6B5A" : Theme.accent; font.family: Theme.uiFont; font.pixelSize: 11
                }
                Rectangle { width: parent.width; height: 1; color: Theme.border }
                Row2 { label: "MusicBrew " + App.version; PillButton { text: "About and credits"; onClicked: root.aboutAsked() } }
            }
        }
    }
}
