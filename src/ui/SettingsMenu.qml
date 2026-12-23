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
    function open() { visible = true; App.inputListening = true }
    // The text boxes must let go of the keyboard, or Space, Delete and the other keys keep typing into a box nobody can see.
    function close() { App.inputListening = false; codeField.input.focus = false; keyField.input.focus = false; folderField.input.focus = false; sunoField.input.focus = false; visible = false; if (parent) parent.forceActiveFocus() }
    MouseArea { anchors.fill: parent; onClicked: root.close() }

    component Heading: Text { color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.8 }
    // A Note may hold a link (<a href="...">words</a>); clicking it opens the page in the web browser.
    component Note: Text {
        width: parent ? parent.width : 0; wrapMode: Text.WordWrap; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11
        linkColor: Theme.accent
        onLinkActivated: (link) => Qt.openUrlExternally(link)
        HoverHandler { cursorShape: parent.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor }
    }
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
            onVisibleChanged: if (!visible) focus = false      // a box that is hidden while being typed in gives the keyboard back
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
                Row2 { visible: !App.tablet; label: "Controls sized for"; Segment { labels: ["Mouse", "Touch"]; current: App.touch ? 1 : 0; onPicked: (i) => App.touch = (i === 1) } }
                Row2 { label: "Clips snap to the grid"; Segment { labels: ["Off", "On"]; current: App.snap ? 1 : 0; onPicked: (i) => App.snap = (i === 1) } }
                Rectangle { width: parent.width; height: 1; color: Theme.border }

                Column {      // not on a tablet
                visible: !App.tablet; width: parent.width; spacing: 8
                Heading { text: "AUDIO" }
                Row2 {
                    label: "Buffer"
                    Segment { labels: ["Small", "Medium", "Large", "Largest"]; current: App.buffer <= 256 ? 0 : App.buffer <= 512 ? 1 : App.buffer <= 1024 ? 2 : 3; onPicked: (i) => App.buffer = [256, 512, 1024, 2048][i] }
                }
                Note { text: "If the sound crackles, choose a larger buffer. A larger one adds a little delay when you hear yourself through a track or play the keys: Small is 5 ms, Medium 11, Large 21, Largest 43." }
                Rectangle { width: parent.width; height: 1; color: Theme.border }
                }
                Heading { text: App.tablet ? "MICROPHONE" : "RECORD FROM" }
                Rectangle {      // step through the inputs the system offers
                    id: inputBox
                    visible: !App.tablet
                    readonly property var names: App.inputNames
                    width: parent.width; height: Math.round(32 * Theme.unit); radius: 6; color: Theme.lcd; border.width: 1; border.color: "#000000"
                    Accessible.role: Accessible.SpinBox; Accessible.name: "Record from: " + names[App.inputIndex]
                    function go(d) { App.inputIndex = (App.inputIndex + d + names.length) % names.length }
                    Text { anchors.centerIn: parent; width: parent.width - 50; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; text: inputBox.names[App.inputIndex] || ""; color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: Math.round(13 * Theme.unit) }
                    Text { x: 10; anchors.verticalCenter: parent.verticalCenter; text: "◄"; color: Theme.lcdText; font.pixelSize: 12; TapHandler { margin: 10; onTapped: inputBox.go(-1) } }
                    Text { anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } text: "►"; color: Theme.lcdText; font.pixelSize: 12; TapHandler { margin: 10; onTapped: inputBox.go(1) } }
                }
                Rectangle {      // its level, live while Settings is open
                    width: parent.width; height: 8; radius: 4; color: Theme.dark ? "#0b1512" : "#bdb9af"
                    Accessible.role: Accessible.ProgressBar; Accessible.name: "Input level"
                    Rectangle {
                        height: parent.height; radius: 4
                        width: parent.width * Math.max(0, Math.min(1, App.inputLevel <= 0.0001 ? 0 : (20 * Math.log(App.inputLevel) / Math.LN10 + 60) / 60))
                        color: App.inputLevel > 0.89 ? "#FF5A4D" : App.inputLevel > 0.5 ? "#E0A72E" : "#58D68D"
                    }
                }
                Note { visible: App.tablet; text: "Sing or play: the bar should move, and stay out of the red. A USB interface or headset is used as soon as it is plugged in. Headphones keep the song out of your recording." }
                PillButton { visible: App.tablet && !App.inputOpen; text: "Allow the microphone"; onClicked: App.allowMicrophone() }
                PillButton { visible: App.tablet && App.inputOpen; text: App.liningUp ? "Listening…" : "Line up recordings"; enabled: !App.liningUp; opacity: enabled ? 1 : 0.6; onClicked: App.lineUp() }
                Note { visible: App.tablet && App.inputOpen; text: App.lineUpText !== "" ? App.lineUpText : "If a recording plays back a little late or early: unplug headphones, turn the volume up, and tap this. It plays clicks for five seconds, listens to them, and moves every recording after that to the beat. Once is enough." }
                Note { visible: !App.tablet; text: App.audioStatus.indexOf("off") >= 0 ? "The audio is off, so there is no input to show." : "Sing or play: the bar should move, and stay out of the red. Set the input's own gain on your interface or in the system's sound settings." }
                Rectangle { width: parent.width; height: 1; color: Theme.border }

                Column {      // not on a tablet
                visible: !App.tablet; width: parent.width; spacing: 8
                Heading { text: "SUNO" }
                Row2 { label: "Offer Suno downloads as they arrive"; Segment { labels: ["Off", "On"]; current: App.suno.watching ? 1 : 0; onPicked: (i) => App.suno.watching = (i === 1) } }
                Row {
                    width: parent.width; spacing: 8
                    Field { id: sunoField; width: parent.width - sunoUse.width - 8; hint: "Folder to watch"; text: App.suno.folder; onAccepted: if (!App.suno.setFolder(text)) text = App.suno.folder }
                    PillButton { id: sunoUse; text: "Use folder"; onClicked: if (!App.suno.setFolder(sunoField.text)) sunoField.text = App.suno.folder }
                }
                Note { text: "Stems you download from suno.com land in this folder (Chrome's Downloads unless you changed it) and are offered on a card, ready to add. MusicBrew never connects to Suno or uses your Suno account." }
                Rectangle { width: parent.width; height: 1; color: Theme.border }

                }
                Heading { text: "DROPBOX" }
                Column {      // on a tablet, once a folder is synced
                visible: !App.tablet || synced; readonly property bool synced: root.box.signedIn && root.box.folderChosen; id: exportCopies; width: parent.width; spacing: 8
                Row2 { label: "Put a copy of exports in Dropbox"; Segment { labels: ["Off", "On"]; current: App.exportsToDropbox ? 1 : 0; onPicked: (i) => App.exportsToDropbox = (i === 1) } }
                Note {
                    visible: App.exportsToDropbox
                    text: exportCopies.synced ? "Export mix and Export tracks also put a copy in Exports, inside the Dropbox folder your songs sync with. The export on this " + (App.tablet ? "tablet" : "computer") + " stays too."
                                                          : App.dropboxExportsShown !== "" ? "Export mix and Export tracks also put a copy in " + App.dropboxExportsShown + ", so it reaches your other computers. The export in Music stays too."
                                                          : "No Dropbox folder on this computer, so exports stay in Music only. Install the Dropbox app to have them copied there."
                }
                }
                // 1. No app key yet (only until one is built in).
                Column {
                    width: parent.width; spacing: 8; visible: !root.box.available
                    Note { textFormat: Text.StyledText; text: "To sync songs with Dropbox, MusicBrew needs an app key from Dropbox's developer site. <a href=\"https://github.com/adinwalls/MusicBrew/blob/main/docs/BUILDING.md#dropbox-one-time-setup-the-app-key\">Follow the setup steps</a>, then paste the key here." }
                    Row {
                        width: parent.width; spacing: 8
                        Field { id: keyField; width: parent.width - keySave.width - 8; hint: "App key"; onAccepted: root.box.appKey = text }
                        PillButton { id: keySave; text: "Use key"; onClicked: root.box.appKey = keyField.text }
                    }
                }
                // 2. Not signed in.
                Column {
                    width: parent.width; spacing: 8; visible: root.box.available && !root.box.signedIn
                    Note { text: App.tablet ? "Sign in, then choose the folder your songs are in. They appear in the song list, and come down when you open them." : "If the Dropbox app is installed on this computer you do not need this: open the song menu, choose Change folder, and pick a folder inside your Dropbox. This sign-in is for computers without the Dropbox app; what it syncs appears in your Dropbox under Apps." }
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
                            Text { visible: root.box.browseFolders.length === 0; x: 8; width: parent.width - 16; wrapMode: Text.WordWrap; text: root.box.busy ? "Looking…" : root.box.problem ? "The folders could not be read: see below." : root.box.browsePath.length > 0 ? "No folders in here" : "No folders in here. If your Dropbox does have folders, this app key was made with “App folder” access, which hides them. Make a new key with “Full Dropbox” access, sign out here, then choose “Use a different app key”."; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11 }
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
                Heading { text: "UPDATES" }
                Row2 { label: "Look for a newer version at start"; Segment { labels: ["Off", "On"]; current: App.updates.enabled ? 1 : 0; onPicked: (i) => App.updates.enabled = (i === 1) } }
                Row2 {
                    label: "MusicBrew " + App.version
                    Row {
                        spacing: 8
                        PillButton { visible: App.updates.state === "available"; text: "Update to " + App.updates.latest; onClicked: { root.close(); App.updates.install() } }
                        PillButton { text: App.updates.state === "checking" ? "Looking…" : "Look now"; enabled: App.updates.state !== "checking"; onClicked: App.updates.check() }
                        PillButton { text: "About and credits"; onClicked: root.aboutAsked() }
                    }
                }
                Note { visible: text.length > 0; text: App.updates.message }
                Note { text: "Looking asks GitHub for the list of MusicBrew releases. Nothing about you or your songs is sent." }
            }
        }
    }
}
