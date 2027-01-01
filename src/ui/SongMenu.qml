// The song menu: name and save the song, start a new one, or open a saved one. Songs live in the
// user's Music/MusicBrew folder, so there is no file dialog to get lost in.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Item {
    id: root
    anchors.fill: parent
    visible: false
    z: 100
    property string armed: ""          // which risky action is waiting for a second click
    signal bringAsked(bool folder)     // tablet: choose a song's .zip, or its folder, to bring in
    signal leaveAsked()                // close the program and drop the unsaved changes
    signal shareAsked()
    property string namingFile: ""     // the version whose name is being typed
    property bool showVersions: false  // the list shows the open song's earlier saves instead of the songs
    property bool closing: false       // opened because the window was asked to close with unsaved work
    // Choosing where songs are kept: `choosing` is the folder being looked at ("" when the chooser is shut).
    property string choosing: ""
    property var insideChoosing: []
    function look(path) { choosing = path; insideChoosing = App.foldersIn(path) }
    function useFolder(path) { if (App.setSongsFolder(path)) choosing = "" }
    function open() { nameField.text = App.songName; armed = ""; showVersions = false; choosing = ""; visible = true; if (!App.tablet) { nameField.forceActiveFocus(); nameField.selectAll() } }      // on a tablet the keyboard would cover the list
    // The name field gives the keyboard back, or Space, X and the other shortcuts would keep typing into it.
    function close() { nameField.focus = false; visible = false; armed = ""; closing = false; namingFile = ""; if (parent) parent.forceActiveFocus() }
    // An action that would lose work asks for a second click instead of a dialog.
    function confirmThen(key, needed, action) { if (!needed || armed === key) { armed = ""; action() } else armed = key }
    function goBack(key, file) { confirmThen(key, true, () => { if (App.restoreVersion(file)) close() }) }
    function save() {
        const n = nameField.text.trim()
        if (n.length === 0) { nameField.forceActiveFocus(); return }
        confirmThen("save", n !== App.songName && App.songExists(n), () => { if (App.saveSong(n)) { const leave = closing; close(); if (leave) Qt.quit() } })
    }

    MouseArea { anchors.fill: parent; onClicked: root.close() }   // a click outside closes it
    Rectangle {
        id: panel
        x: 16; y: Theme.barHeight - 6
        width: Math.round(380 * Theme.unit); height: Math.min(col.implicitHeight + 28, root.height - y - 16)
        radius: Theme.radius; color: Theme.panel; border.width: 1; border.color: Theme.accent
        Rectangle { anchors.fill: parent; anchors.topMargin: 5; z: -1; radius: parent.radius; color: "#000000"; opacity: 0.3 }
        MouseArea { anchors.fill: parent }
        Column {
            id: col
            x: 14; y: 14; width: parent.width - 28; spacing: 10
            Text { text: "SONG"; color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.8 }
            Row {
                spacing: 8; width: parent.width
                Rectangle {
                    width: parent.width - saveButton.width - 8; height: Math.round(34 * Theme.unit); radius: Math.min(Theme.radius, 8)
                    color: Theme.dark ? "#0f1a17" : "#FFFFFF"; border.width: nameField.activeFocus ? 2 : 1; border.color: nameField.activeFocus ? Theme.accent : Theme.border
                    TextInput {
                        id: nameField
                        anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
                        verticalAlignment: TextInput.AlignVCenter; clip: true; maximumLength: 80; selectByMouse: true
                        color: Theme.text; selectionColor: Theme.accent; selectedTextColor: Theme.accentText
                        font.family: Theme.uiFont; font.pixelSize: 14
                        Accessible.role: Accessible.EditableText; Accessible.name: "Song name"
                        onTextEdited: root.armed = ""
                        onAccepted: root.save()
                        Keys.onEscapePressed: root.close()
                        onVisibleChanged: if (!visible) focus = false
                        Text { anchors.verticalCenter: parent.verticalCenter; visible: nameField.text.length === 0; text: "Name this song"; color: Theme.subText; opacity: 0.7; font: nameField.font }
                    }
                }
                PillButton { id: saveButton; text: root.armed === "save" ? "Replace it?" : "Save"; onClicked: root.save() }
            }
            Text {
                width: parent.width; wrapMode: Text.WordWrap
                text: root.armed === "save" ? "A song with this name already exists. Click again to replace it."
                    : root.closing ? (App.songName.length > 0 ? "“" + App.songName + "” has changes that are not saved." : "This song has not been saved. Give it a name to keep it, or choose Don't save.")
                    : root.armed.startsWith("version:") ? "Click again to go back. What you have now is kept as a version too."
                    : root.armed.length > 0 ? "This song has changes that are not saved. Click again to lose them."
                    : root.showVersions ? "Every save is kept as a version. Going back never deletes the later ones."
                    : ""
                visible: text.length > 0
                color: root.armed.length > 0 || root.closing ? Theme.accent : Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11
            }
            Row {      // where songs are saved, and a way to change it
                visible: !App.tablet && root.armed.length === 0 && !root.closing && !root.showVersions && root.choosing.length === 0
                width: parent.width; spacing: 8
                Text {
                    width: parent.width - changeFolder.width - 8; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideMiddle
                    text: (App.songsFolderChosen ? "Saved in " : "Songs are saved in ") + App.songsFolderShown
                    color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11
                }
                Text {
                    id: changeFolder
                    anchors.verticalCenter: parent.verticalCenter
                    text: App.songsFolderChosen ? "Change folder" : "Choose a folder"; color: Theme.accent; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.underline: true
                    Accessible.role: Accessible.Button; Accessible.name: "Change the folder songs are saved in"
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    TapHandler { margin: 6; onTapped: root.look(App.songsFolder) }
                }
            }
            Column {   // the chooser: the usual places, or any folder on the computer
                visible: root.choosing.length > 0
                width: parent.width; spacing: 8
                Text { width: parent.width; wrapMode: Text.WordWrap; text: "Where should your songs be kept? Pick a folder that syncs (such as Dropbox) to have them on every computer."; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 12 }
                Flow {
                    width: parent.width; spacing: 6
                    Repeater {
                        model: root.choosing.length > 0 ? App.folderChoices() : []
                        PillButton { text: modelData.name + " (" + modelData.note + ")"; height: Math.round(28 * Theme.unit); onClicked: root.useFolder(modelData.path) }
                    }
                }
                Rectangle {
                    width: parent.width; height: Math.round(150 * Theme.unit); radius: Math.min(Theme.radius, 8)
                    color: Theme.dark ? "#0f1a17" : "#FFFFFF"; border.width: 1; border.color: Theme.border; clip: true
                    Text {
                        id: lookingAt
                        x: 10; y: 6; width: parent.width - 20; elide: Text.ElideMiddle
                        text: "In: " + App.shownPath(root.choosing); color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true
                    }
                    ListView {
                        anchors { fill: parent; topMargin: 26; margins: 4 }
                        clip: true; boundsBehavior: Flickable.StopAtBounds
                        model: ["↑ Up"].concat(root.insideChoosing)
                        delegate: Rectangle {
                            width: ListView.view.width; height: Math.round(24 * Theme.unit); radius: 4
                            color: rowHover.hovered ? (Theme.dark ? "#22ffffff" : "#14000000") : "transparent"
                            Text { x: 8; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 16; elide: Text.ElideRight; text: index === 0 ? modelData : "📁 " + modelData; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 12 }
                            Accessible.role: Accessible.Button; Accessible.name: index === 0 ? "Up one folder" : "Open folder " + modelData
                            HoverHandler { id: rowHover; cursorShape: Qt.PointingHandCursor }
                            TapHandler { onTapped: root.look(index === 0 ? App.folderAbove(root.choosing) : root.choosing + "/" + modelData) }
                        }
                    }
                }
                Row {
                    width: parent.width; spacing: 8
                    Rectangle {
                        width: parent.width - makeFolder.width - 8; height: Math.round(30 * Theme.unit); radius: Math.min(Theme.radius, 8)
                        color: Theme.dark ? "#0f1a17" : "#FFFFFF"; border.width: newFolder.activeFocus ? 2 : 1; border.color: newFolder.activeFocus ? Theme.accent : Theme.border
                        TextInput {
                            id: newFolder
                            anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
                            verticalAlignment: TextInput.AlignVCenter; clip: true; maximumLength: 60; selectByMouse: true
                            color: Theme.text; selectionColor: Theme.accent; selectedTextColor: Theme.accentText; font.family: Theme.uiFont; font.pixelSize: 13
                            Accessible.role: Accessible.EditableText; Accessible.name: "New folder name"
                            function make() { var made = App.makeFolderIn(root.choosing, text); if (made.length > 0) { text = ""; root.look(made) } }
                            onAccepted: make()
                            onVisibleChanged: if (!visible) focus = false
                            Text { anchors.verticalCenter: parent.verticalCenter; visible: newFolder.text.length === 0; text: "New folder in here"; color: Theme.subText; opacity: 0.7; font: newFolder.font }
                        }
                    }
                    PillButton { id: makeFolder; text: "Make"; height: Math.round(30 * Theme.unit); onClicked: newFolder.make() }
                }
                Row {
                    spacing: 8
                    PillButton { text: "Keep songs in this folder"; onClicked: root.useFolder(root.choosing) }
                    PillButton { text: "Cancel"; onClicked: root.choosing = "" }
                }
            }
            Row {      // the window was asked to close: save, leave without saving, or stay
                visible: root.closing; spacing: 8
                PillButton { text: "Save and close"; onClicked: root.save() }
                PillButton { text: "Don't save"; onClicked: root.leaveAsked() }
                PillButton { text: "Cancel"; onClicked: root.close() }
            }
            Rectangle { width: parent.width; height: 1; color: Theme.border }
            Row {
                width: parent.width; spacing: 10
                Column {
                    id: exportButton; spacing: 6
                    PillButton { text: "Export mix"; onClicked: { App.exportMix(); root.close() } }
                    PillButton { text: "Export tracks"; onClicked: { App.exportStems(); root.close() } }
                    PillButton { visible: App.canShare; text: "Share export"; onClicked: { root.close(); root.shareAsked() } }
                }
                Text {
                    width: parent.width - exportButton.width - 10; anchors.verticalCenter: parent.verticalCenter; wrapMode: Text.WordWrap
                    text: App.tablet ? "Mix: what you hear, as one WAV file. Tracks: every track as its own file. Both go in this tablet's Music folder, under MusicBrew/Exports. Then Share sends it to another app." : "Mix: what you hear, as one WAV file (Ctrl+E). Tracks: every track as its own file, all starting at the song's start, ready to hand to someone else (Ctrl+Shift+E). Both go in Music/MusicBrew/Exports."
                    color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11
                }
            }
            Rectangle { width: parent.width; height: 1; color: Theme.border }
            Column {       // tablet: songs that are not in Dropbox come as a .zip or a folder
                visible: App.tablet && !root.closing; width: parent.width; spacing: 6
                Row {
                    spacing: 8
                    PillButton { text: "Bring in a .zip"; enabled: !App.busy; onClicked: { root.close(); root.bringAsked(false) } }
                    PillButton { text: "Bring in a folder"; enabled: !App.busy; onClicked: { root.close(); root.bringAsked(true) } }
                }
                Text {
                    width: parent.width; wrapMode: Text.WordWrap
                    text: "On your computer, right-click a song's folder in Music/MusicBrew and choose Compress, then get the .zip onto this tablet."
                    color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11
                }
            }
            Item {
                width: parent.width; height: Math.round(26 * Theme.unit)
                Row {      // what the list below shows: the saved songs, or every save of the open song
                    anchors.verticalCenter: parent.verticalCenter; spacing: 14
                    Repeater {
                        model: App.songName.length > 0 ? ["OPEN", "VERSIONS"] : ["OPEN"]
                        Text {
                            readonly property bool on: (index === 1) === root.showVersions
                            text: modelData; color: on ? Theme.label : Theme.subText; opacity: on ? 1 : 0.7
                            font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.8; font.underline: !on
                            Accessible.role: Accessible.Button; Accessible.name: index === 1 ? "Show the versions of this song" : "Show the saved songs"
                            TapHandler { margin: 8; onTapped: { root.showVersions = index === 1; root.armed = "" } }
                        }
                    }
                }
                Rectangle {
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    height: parent.height; width: newText.width + 24; radius: Math.min(Theme.radius, 8); color: "transparent"; border.width: 1; border.color: root.armed === "new" ? Theme.accent : Theme.border
                    Accessible.role: Accessible.Button; Accessible.name: "New song"
                    Text { id: newText; anchors.centerIn: parent; text: root.armed === "new" ? "Lose changes?" : "New song"; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: true }
                    MouseArea { anchors.fill: parent; onClicked: root.confirmThen("new", App.modified, () => { App.newSong(); root.close() }) }
                }
            }
            Rectangle {
                width: parent.width; height: Math.min(Math.max(1, root.showVersions ? versionList.count : list.count) * Math.round(40 * Theme.unit) + 8, Math.round(250 * Theme.unit))
                radius: Theme.radius; color: Theme.dark ? "#0f1a17" : "#EEEDE8"; border.width: 1; border.color: Theme.border; clip: true
                ListView {
                    id: list
                    anchors { fill: parent; margins: 4 }
                    clip: true; boundsBehavior: Flickable.StopAtBounds
                    model: App.songs
                    visible: !root.showVersions
                    delegate: Rectangle {
                        readonly property bool current: modelData.name === App.songName
                        readonly property string key: "open:" + modelData.path
                        readonly property string delKey: "delete:" + modelData.path
                        width: list.width; height: Math.round(40 * Theme.unit); radius: Math.min(Theme.radius, 6)
                        color: current ? Theme.accent : rowArea.containsMouse ? (Theme.dark ? "#1affffff" : "#12000000") : "transparent"
                        Accessible.role: Accessible.Button; Accessible.name: "Open " + modelData.name
                        Column {
                            anchors { left: parent.left; leftMargin: 10; right: parent.right; rightMargin: 40; verticalCenter: parent.verticalCenter }
                            Text { width: parent.width; elide: Text.ElideRight; text: root.armed === delKey ? "Delete “" + modelData.name + "”? " + (App.tablet ? "Tap × again. It can't be undone." : "Click × again.") : root.armed === key ? "Lose changes and open “" + modelData.name + "”?" : modelData.name; color: current ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true }
                            Text { text: modelData.when; color: current ? Theme.accentText : Theme.subText; opacity: 0.8; font.family: Theme.uiFont; font.pixelSize: 10 }
                        }
                        MouseArea { id: rowArea; anchors.fill: parent; hoverEnabled: true; onClicked: root.confirmThen(key, App.modified, () => { App.openSong(modelData.path); root.close() }) }
                        Rectangle {   // delete: asks for a second click, then the song goes to the wastebasket
                            anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
                            width: Math.round(28 * Theme.unit); height: width; radius: 6
                            visible: !current
                            color: root.armed === delKey ? "#c8321e" : delArea.containsMouse ? (Theme.dark ? "#22ffffff" : "#18000000") : "transparent"
                            Accessible.role: Accessible.Button; Accessible.name: "Delete " + modelData.name
                            Text { anchors.centerIn: parent; text: "×"; color: root.armed === delKey ? "#ffffff" : Theme.subText; font.pixelSize: 18 }
                            MouseArea { id: delArea; anchors.fill: parent; hoverEnabled: true; onClicked: root.confirmThen(delKey, true, () => App.deleteSong(modelData.path)) }
                        }
                    }
                    Text {
                        anchors.centerIn: parent; visible: list.count === 0 && !root.showVersions
                        text: "No saved songs yet"; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 12
                    }
                }
                ListView {      // every save of the open song, newest first; a click, then a second, goes back to it
                    id: versionList
                    anchors { fill: parent; margins: 4 }
                    clip: true; boundsBehavior: Flickable.StopAtBounds
                    visible: root.showVersions
                    model: root.visible && root.showVersions ? App.versions : []
                    delegate: Rectangle {
                        readonly property string key: "version:" + modelData.file
                        width: versionList.width; height: Math.round(40 * Theme.unit); radius: Math.min(Theme.radius, 6)
                        color: modelData.current ? Theme.accent : verArea.containsMouse ? (Theme.dark ? "#1affffff" : "#12000000") : "transparent"
                        Accessible.role: Accessible.Button; Accessible.name: "Go back to the version from " + modelData.when
                        readonly property bool naming: root.namingFile === modelData.file
                        readonly property color ink: modelData.current ? Theme.accentText : Theme.text
                        MouseArea { id: verArea; anchors.fill: parent; hoverEnabled: true; onClicked: root.goBack(key, modelData.file) }
                        Column {
                            anchors { left: parent.left; leftMargin: 10; right: noteButton.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
                            Text {
                                width: parent.width; elide: Text.ElideRight; visible: !naming
                                text: root.armed === key ? "Go back to this version? Click again." : (modelData.label.length > 0 ? modelData.label : modelData.when) + (modelData.current ? "  ·  open now" : "")
                                color: ink; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true
                            }
                            TextInput {      // the note being typed
                                id: noteField
                                width: parent.width; visible: naming; clip: true; maximumLength: 60; selectByMouse: true
                                color: ink; selectionColor: Theme.dark ? "#ffffff" : "#000000"; selectedTextColor: Theme.dark ? "#000000" : "#ffffff"
                                font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true
                                Accessible.role: Accessible.EditableText; Accessible.name: "Name for the version from " + modelData.when
                                onVisibleChanged: if (visible) { text = modelData.label; forceActiveFocus(); selectAll() }
                                onAccepted: { const f = modelData.file, t = text; root.namingFile = ""; App.nameVersion(f, t) }
                                Keys.onEscapePressed: root.namingFile = ""
                                Text { visible: noteField.text.length === 0; text: "Name this version, then Enter"; color: ink; opacity: 0.6; font: noteField.font }
                            }
                            Text { text: (modelData.label.length > 0 ? modelData.when + "  ·  " : "") + modelData.detail; color: modelData.current ? Theme.accentText : Theme.subText; opacity: 0.8; font.family: Theme.uiFont; font.pixelSize: 10 }
                        }
                        Rectangle {      // give the version a name
                            id: noteButton
                            anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
                            width: noteText.width + 14; height: Math.round(24 * Theme.unit); radius: 6
                            color: noteArea.containsMouse ? (Theme.dark ? "#22ffffff" : "#18000000") : "transparent"; border.width: 1; border.color: modelData.current ? "#55000000" : Theme.border
                            Accessible.role: Accessible.Button; Accessible.name: "Name the version from " + modelData.when
                            Text { id: noteText; anchors.centerIn: parent; text: naming ? "Done" : modelData.label.length > 0 ? "Rename" : "Name"; color: ink; font.family: Theme.uiFont; font.pixelSize: 10; font.bold: true }
                            MouseArea { id: noteArea; anchors.fill: parent; hoverEnabled: true; onClicked: { if (naming) noteField.accepted(); else { root.armed = ""; root.namingFile = modelData.file } } }
                        }
                    }
                    Text {
                        anchors.centerIn: parent; visible: versionList.count === 0 && root.showVersions
                        text: "No versions yet. Every save adds one."; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 12
                    }
                }
            }
        }
    }
}
