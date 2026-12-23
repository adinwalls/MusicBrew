// One track's header: name, mute, solo, volume fader, level meter and remove.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Rectangle {
    id: root
    property int index: 0
    property var track: ({})
    property real level: 0
    signal renaming(bool on)
    signal autoAsked()                           // the A button: choose what to automate on this track
    readonly property alias editor: nameEdit      // the box the name is typed in, while it is open
    readonly property bool selected: App.selectedTrack === index
    height: Theme.trackHeight
    gradient: Gradient {
        GradientStop { position: 0; color: Qt.lighter(Theme.header, Theme.dark ? 1.25 : 1.05) }
        GradientStop { position: 1; color: Theme.header }
    }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
    Rectangle { width: parent.width; height: 1; color: Theme.dark ? "#14ffffff" : "#90ffffff" }

    Rectangle { width: 3; height: parent.height - 1; color: Theme.accent; visible: root.selected }
    TapHandler { onTapped: App.selectedTrack = root.index }

    Text {   // a double hangs under its lead
        visible: !!root.track.double
        x: 9; y: 9; text: "↳"; color: Theme.subText; font.pixelSize: 18
    }
    Rectangle {   // colour badge
        id: badge
        x: root.track.double ? 26 : 10; y: 9; width: 26; height: 26; radius: 13
        color: Theme.trackColor(Song.tracks, root.index)
        border.width: 1; border.color: "#30000000"
        Text { anchors.centerIn: parent; text: (root.track.name || "?").substring(0, 2).toUpperCase(); color: "#ffffff"; font.family: Theme.uiFont; font.pixelSize: 10; font.bold: true }
    }
    Text {   // the name: double-click (or double-tap) to rename the track
        id: nameText
        visible: !nameEdit.visible
        anchors { left: badge.right; leftMargin: 8; right: soundTag.visible ? soundTag.left : removeBtn.left; rightMargin: 4; verticalCenter: badge.verticalCenter }
        text: root.track.name || ""; elide: Text.ElideRight
        color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true
        Accessible.name: (root.track.name || "") + ". Double-click to rename."
        TapHandler {
            onTapped: App.selectedTrack = root.index
            onDoubleTapped: { App.selectedTrack = root.index; nameEdit.text = root.track.name || ""; nameEdit.visible = true; nameEdit.forceActiveFocus(); nameEdit.selectAll() }
        }
    }
    Rectangle {
        visible: nameEdit.visible
        anchors { fill: nameEdit; leftMargin: -5; rightMargin: -3; topMargin: -4; bottomMargin: -4 }
        radius: 4; color: Theme.lcd; border.width: 1; border.color: Theme.accent
    }
    TextInput {
        id: nameEdit
        visible: false
        anchors { left: badge.right; leftMargin: 8; right: removeBtn.left; rightMargin: 8; verticalCenter: badge.verticalCenter }
        color: Theme.lcdText; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true
        maximumLength: 40; clip: true; selectByMouse: true
        Accessible.role: Accessible.EditableText; Accessible.name: "Track name"
        function done(keep) {
            if (!visible) return;
            const hadKeys = activeFocus;
            visible = false;
            if (keep) App.setTrackName(root.index, text);
            if (hadKeys) root.forceActiveFocus();      // not when another name box has just taken the keyboard
        }
        onVisibleChanged: root.renaming(visible)      // the single-key shortcuts wait while a name is typed
        onAccepted: done(true)
        Keys.onEscapePressed: done(false)
        onActiveFocusChanged: if (!activeFocus) done(true)
    }
    Text {   // what the sound on the track seems to be; a click steps to the next instrument when the guess is wrong
        id: soundTag
        visible: root.track.kind === "audio" && !root.track.drummer && !nameEdit.visible
        anchors { right: removeBtn.left; rightMargin: 8; verticalCenter: badge.verticalCenter }
        text: root.track.sounds || "?"
        color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 10
        Accessible.role: Accessible.Button; Accessible.name: "Sound on " + (root.track.name || "") + ": " + (root.track.sounds || "not known") + ". Press to change."
        TapHandler { onTapped: App.nextTrackSound(root.index) }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }
    Text {
        id: removeBtn
        anchors { right: parent.right; rightMargin: 10; verticalCenter: badge.verticalCenter }
        text: "×"; color: Theme.subText; font.pixelSize: 18
        Accessible.role: Accessible.Button; Accessible.name: "Remove track " + (root.track.name || "")
        TapHandler { onTapped: App.removeTrack(root.index) }
    }
    Row {
        x: 10; anchors.bottom: parent.bottom; anchors.bottomMargin: 9; spacing: 6
        SmallToggle { text: "M"; name: "Mute " + (root.track.name || ""); on: !!root.track.mute; onColor: "#E0A72E"; onToggled: App.setTrackMute(root.index, !root.track.mute) }
        SmallToggle { text: "S"; name: "Solo " + (root.track.name || ""); on: !!root.track.solo; onColor: "#3FA9D6"; onToggled: App.setTrackSolo(root.index, !root.track.solo) }
        SmallToggle {   // hear the input through this track and its effect
            visible: root.track.kind === "audio"
            text: "IN"; name: "Monitor the input through " + (root.track.name || ""); on: !!root.track.monitor; onColor: "#58D68D"
            onToggled: App.setTrackMonitor(root.index, !root.track.monitor)
        }
        SmallToggle {   // automation: a control of the track drawn as a line over the song
            text: "A"; name: "Automation on " + (root.track.name || ""); on: !!root.track.auto
            onToggled: { App.selectedTrack = root.index; root.autoAsked() }
        }
        Item {   // volume fader with the level shown behind it
            id: fader
            width: root.width - 20 - (root.track.kind === "audio" ? 4 : 3) * (Theme.smallButton + 6); height: Theme.smallButton
            readonly property real v: root.track.volume === undefined ? 0.8 : root.track.volume
            Accessible.role: Accessible.Slider; Accessible.name: "Volume " + (root.track.name || "")
            Rectangle {
                id: groove
                anchors.verticalCenter: parent.verticalCenter; width: parent.width; height: 6; radius: 3
                color: Theme.dark ? "#0b1512" : "#bdb9af"
                Rectangle {   // live level
                    height: parent.height; radius: 3; color: "#58D68D"; opacity: 0.85
                    width: parent.width * Math.max(0, Math.min(1, root.level <= 0.0001 ? 0 : (20 * Math.log(root.level) / Math.LN10 + 48) / 48))
                }
                Rectangle { x: parent.width * 0.8 - 0.5; y: -3; width: 1; height: 12; color: Theme.label }   // unity mark
            }
            Rectangle {   // fader cap
                x: fader.v * (fader.width - width); anchors.verticalCenter: parent.verticalCenter
                width: Math.round(14 * Theme.unit); height: Math.round(18 * Theme.unit); radius: 3
                border.width: 1; border.color: Theme.dark ? "#3a1c0c" : "#8f8b82"
                gradient: Gradient { GradientStop { position: 0; color: Theme.buttonTop } GradientStop { position: 1; color: Theme.buttonBottom } }
                Rectangle { anchors.centerIn: parent; width: 2; height: parent.height - 8; color: Theme.accent }
            }
            DragHandler {
                target: null
                dragThreshold: Theme.touch ? 4 : 0
                onCentroidChanged: if (active) App.setTrackVolume(root.index, Math.max(0, Math.min(1, centroid.position.x / fader.width)))
            }
            TapHandler {
                onDoubleTapped: App.setTrackVolume(root.index, 0.8)
                onTapped: (p) => App.setTrackVolume(root.index, Math.max(0, Math.min(1, p.position.x / fader.width)))
            }
        }
    }
}
