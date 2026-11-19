// MusicBrew - the main window (M0): side strips, transport bar, an empty timeline and a status bar.
import QtQuick
import QtQuick.Window
import MusicBrew
import MusicBrew.Backend

Window {
    id: win
    width: 1280; height: 760
    minimumWidth: 960; minimumHeight: 560
    visible: true
    title: "MusicBrew"
    color: Theme.window

    readonly property real barWidth: 60   // pixels per bar on the ruler

    Shortcut { sequence: "Space"; onActivated: App.togglePlay() }
    Shortcut { sequence: "Return"; onActivated: App.rewind() }
    Shortcut { sequence: "R"; onActivated: App.recordArmed = !App.recordArmed }
    Shortcut { sequence: "M"; onActivated: App.metronome = !App.metronome }

    SideStrip { id: leftStrip; anchors { left: parent.left; top: parent.top; bottom: parent.bottom } }
    SideStrip { id: rightStrip; rightSide: true; anchors { right: parent.right; top: parent.top; bottom: parent.bottom } }

    Item {
        anchors { left: leftStrip.right; right: rightStrip.left; top: parent.top; bottom: parent.bottom }

        // ---------------- transport bar ----------------
        Rectangle {
            id: bar
            anchors { left: parent.left; right: parent.right; top: parent.top }
            height: Theme.barHeight
            gradient: Gradient {
                GradientStop { position: 0; color: Theme.barTop }
                GradientStop { position: 1; color: Theme.barBottom }
            }
            Rectangle { width: parent.width; height: 1; color: Theme.dark ? "#40ffffff" : "#ffffff" }   // top highlight
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }

            Row {
                anchors { left: parent.left; leftMargin: 20; verticalCenter: parent.verticalCenter }
                spacing: 18
                Column {
                    width: 140; anchors.verticalCenter: parent.verticalCenter
                    Text { text: "MusicBrew"; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 16; font.bold: true }
                    Text { text: "Untitled song"; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11 }
                }
                Row {
                    spacing: 10; anchors.verticalCenter: parent.verticalCenter
                    RoundButton { name: "Go to start"; icon: "M6 5h2v14H6zM20 5v14L9 12z"; onClicked: App.rewind() }
                    RoundButton {
                        name: App.playing ? "Stop" : "Play"; active: App.playing
                        icon: App.playing ? "M6 4h4v16H6zM14 4h4v16h-4z" : "M7 4l13 8-13 8z"
                        onClicked: App.togglePlay()
                    }
                    RecordButton { armed: App.recordArmed; recording: App.recordArmed && App.playing; onClicked: App.recordArmed = !App.recordArmed }
                    RoundButton { name: App.metronome ? "Turn the metronome off" : "Turn the metronome on"; filled: false; lit: App.metronome; icon: "M8 21h8l-2.5-17h-3zM12 17L16 8"; onClicked: App.metronome = !App.metronome }
                }
                Rectangle {
                    width: App.touch ? 232 : 290; height: 48; radius: 8; color: Theme.lcd; anchors.verticalCenter: parent.verticalCenter
                    border.width: 1; border.color: Theme.dark ? "#000000" : "#00000000"
                    Rectangle {   // recessed: shadow along the top edge, light catching the bottom lip
                        anchors { fill: parent; margins: 1 } radius: 7
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: "#99000000" }
                            GradientStop { position: 0.22; color: "#00000000" }
                            GradientStop { position: 1.0; color: "#00000000" }
                        }
                    }
                    Rectangle { anchors { left: parent.left; right: parent.right; top: parent.bottom; leftMargin: 8; rightMargin: 8 } height: 1; color: Theme.dark ? "#30ffffff" : "#ccffffff" }
                    Text {
                        anchors { left: parent.left; leftMargin: 16; verticalCenter: parent.verticalCenter }
                        text: App.positionText; color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: 28; font.letterSpacing: 2
                    }
                    Text {
                        anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                        horizontalAlignment: Text.AlignRight
                        text: Math.round(App.tempo) + " BPM\n4/4"; color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: 13
                    }
                }
            }
            Row {
                anchors { right: parent.right; rightMargin: 20; verticalCenter: parent.verticalCenter }
                spacing: 16
                Row {
                    spacing: 4; anchors.verticalCenter: parent.verticalCenter
                    LevelMeter { level: App.levelLeft }
                    LevelMeter { level: App.levelRight }
                }
                Segment { anchors.verticalCenter: parent.verticalCenter; labels: ["Light", "Dark"]; current: App.dark ? 1 : 0; onPicked: (i) => App.dark = (i === 1) }
                Segment { anchors.verticalCenter: parent.verticalCenter; labels: ["Mouse", "Touch"]; current: App.touch ? 1 : 0; onPicked: (i) => App.touch = (i === 1) }
            }
        }

        // ---------------- tracks and timeline ----------------
        Rectangle {
            id: heads
            anchors { left: parent.left; top: bar.bottom; bottom: editor.top }
            width: 220; color: Theme.header; clip: true
            Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border; z: 2 }
            Item {
                id: headTop; width: parent.width; height: 30
                Text { x: 12; anchors.verticalCenter: parent.verticalCenter; text: "TRACKS"; color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.8 }
                Text { anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter } text: App.tracks.length; color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11 }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
            }
            Column {
                y: 30 - lanes.contentY; width: parent.width - 1
                Repeater {
                    model: App.tracks
                    TrackHeader { width: parent.width; index: model.index; track: modelData; level: App.trackLevels[model.index] || 0 }
                }
            }
            Column {   // empty state and the two ways to get audio in
                visible: App.tracks.length === 0
                x: 12; y: 46; width: parent.width - 24; spacing: 12
                Text {
                    width: parent.width; wrapMode: Text.WordWrap
                    text: "No tracks yet. Add a Drummer to start a song, or drop audio files anywhere on this window."
                    color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 12
                }
                PillButton { text: App.busy ? "Loading…" : "Add a Drummer"; enabled: !App.busy; opacity: App.busy ? 0.6 : 1; onClicked: App.addDrummer(-1) }
            }
        }
        Rectangle {
            id: timeline
            anchors { left: heads.right; right: parent.right; top: bar.bottom; bottom: editor.top }
            color: Theme.timeline; clip: true
            Flickable {
                id: lanes
                anchors { fill: parent; topMargin: 30 }
                contentWidth: width; contentHeight: Math.max(height, App.tracks.length * Theme.trackHeight)
                boundsBehavior: Flickable.StopAtBounds; clip: true
                Repeater {   // bar lines
                    model: Math.max(0, Math.ceil(timeline.width / win.barWidth))
                    Rectangle { x: index * win.barWidth; width: 1; height: lanes.contentHeight; color: Theme.grid }
                }
                Column {
                    width: parent.width
                    Repeater {
                        model: App.tracks
                        Item {
                            id: lane
                            width: lanes.width; height: Theme.trackHeight
                            readonly property string kind: modelData.kind
                            opacity: modelData.mute ? 0.45 : 1.0
                            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                            Repeater {
                                model: modelData.regions
                                RegionItem { region: modelData; kind: lane.kind; barWidth: win.barWidth }
                            }
                        }
                    }
                }
            }
            Rectangle { id: ruler; width: parent.width; height: 30; color: Theme.header }
            Repeater {
                model: Math.max(0, Math.ceil(timeline.width / win.barWidth))
                Item {
                    x: index * win.barWidth; width: win.barWidth; height: 30
                    Rectangle { width: 1; height: parent.height; color: Theme.grid }
                    Text { x: 6; y: 8; text: index + 1; color: index < 16 ? Theme.subText : Theme.label; font.family: Theme.uiFont; font.pixelSize: 11 }
                }
            }
            Rectangle { y: 30; width: parent.width; height: 1; color: Theme.border }
            Rectangle {   // the timeline sits below the bar: shadow under the ruler
                y: 31; width: parent.width; height: 10
                gradient: Gradient { GradientStop { position: 0; color: Theme.dark ? "#66000000" : "#22000000" } GradientStop { position: 1; color: "#00000000" } }
            }
            Rectangle { x: 0; y: 26; width: 16 * win.barWidth; height: 4; color: Theme.accent; opacity: 0.55 }   // the 16-bar cycle
            Rectangle { x: 16 * win.barWidth; y: 30; width: Math.max(0, parent.width - x); height: parent.height; color: Theme.dark ? "#55000000" : "#18000000" }   // beyond the cycle
            Rectangle { x: App.positionBeats / 4 * win.barWidth; width: 2; height: parent.height; color: Theme.accent }   // playhead
        }
        DropArea {
            anchors.fill: parent
            onDropped: (drop) => { if (drop.hasUrls) App.addAudioFiles(drop.urls) }
            Rectangle { anchors.fill: parent; visible: parent.containsDrag; color: "transparent"; border.width: 3; border.color: Theme.accent }
        }

        DrummerEditor {
            id: editor
            anchors { left: parent.left; right: parent.right; bottom: status.top }
            height: App.drummerShown ? Math.round(250 * Theme.unit) : 0
            visible: height > 0
        }

        // ---------------- status bar ----------------
        Rectangle {
            id: status
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: Math.round(96 * Theme.unit)
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.lighter(Theme.panel, Theme.dark ? 1.18 : 1.04) }
                GradientStop { position: 1; color: Qt.darker(Theme.panel, Theme.dark ? 1.15 : 1.06) }
            }
            Rectangle { width: parent.width; height: 1; color: Theme.border }
            Rectangle { y: 1; width: parent.width; height: 1; color: Theme.dark ? "#1affffff" : "#b0ffffff" }
            Row {
                anchors { left: parent.left; leftMargin: 20; verticalCenter: parent.verticalCenter }
                spacing: 12
                Knob {
                    label: "Tempo"; from: 40; to: 240; value: App.tempo; defaultValue: 120
                    valueText: Math.round(App.tempo) + " BPM"; onMoved: (v) => App.tempo = v
                }
                Knob {
                    label: "Volume"; from: 0; to: 1; value: App.volume; defaultValue: 0.8
                    valueText: Math.round(App.volume * 100) + "%"; onMoved: (v) => App.volume = v
                }
            }
            // The kit mixer of the selected drum track: one channel per part of the kit.
            Row {
                id: kitMixer
                readonly property var track: App.selectedTrack >= 0 && App.selectedTrack < App.tracks.length ? App.tracks[App.selectedTrack] : null
                visible: !!track && track.kit.length > 0 && !App.drummerShown   // a Drummer track shows its kit in the editor
                anchors { left: parent.left; leftMargin: 20 + 2 * (Math.round(44 * Theme.unit) + 28) + 12 + 24; verticalCenter: parent.verticalCenter }
                spacing: 6
                Rectangle { width: 1; height: status.height - 28; color: Theme.border; anchors.verticalCenter: parent.verticalCenter }
                Column {
                    anchors.verticalCenter: parent.verticalCenter; width: 92; spacing: 3; leftPadding: 10
                    Text { text: "KIT"; color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.8 }
                    Text { width: 82; wrapMode: Text.WordWrap; text: kitMixer.track ? kitMixer.track.kitName : ""; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: true }
                }
                Repeater {
                    model: kitMixer.track ? kitMixer.track.kit : []
                    Row {
                        spacing: 0; anchors.verticalCenter: parent.verticalCenter
                        opacity: modelData.mute ? 0.5 : 1
                        Knob {
                            label: modelData.name; from: 0; to: 1; value: modelData.volume; defaultValue: 0.8
                            valueText: modelData.mute ? "Muted" : Math.round(modelData.volume * 125) + "%"
                            onMoved: (v) => App.setKitVolume(App.selectedTrack, model.index, v)
                        }
                        Column {
                            spacing: 6; anchors.verticalCenter: parent.verticalCenter; anchors.verticalCenterOffset: -14
                            Rectangle {   // signal light
                                readonly property real lv: App.kitLevels[model.index] || 0
                                width: 8; height: 8; radius: 4; anchors.horizontalCenter: parent.horizontalCenter
                                color: lv > 0.001 ? "#58D68D" : Theme.meterOff; opacity: lv > 0.001 ? Math.min(1, 0.35 + lv * 3) : 1
                            }
                            SmallToggle { text: "M"; name: "Mute " + modelData.name; on: !!modelData.mute; onColor: "#E0A72E"; onToggled: App.setKitMute(App.selectedTrack, model.index, !modelData.mute) }
                        }
                    }
                }
            }
            Column {
                id: statusText
                // whatever room the knobs leave; long lines are cut short with "…" rather than overlapping them
                readonly property real room: Math.max(140, status.width - 20 - (kitMixer.visible ? kitMixer.x + kitMixer.width + 24 : 300))
                anchors { right: parent.right; rightMargin: 20; verticalCenter: parent.verticalCenter }
                spacing: 4
                Row {
                    spacing: 8; anchors.right: parent.right
                    Rectangle { width: 9; height: 9; radius: 4.5; anchors.verticalCenter: parent.verticalCenter; color: App.audioOk ? "#58D68D" : "#FF5A4D" }
                    Text { width: Math.min(implicitWidth, statusText.room - 17); elide: Text.ElideRight; text: App.audioStatus; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 13 }
                }
                Text {
                    anchors.right: parent.right; visible: App.message.length > 0
                    width: Math.min(implicitWidth, statusText.room, 360); wrapMode: Text.WordWrap; maximumLineCount: 3; elide: Text.ElideRight; horizontalAlignment: Text.AlignRight
                    text: App.message; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 12
                }
                Text {
                    anchors.right: parent.right; visible: !App.touch && implicitWidth <= statusText.room
                    text: "Space: play   Enter: start   M: click   R: arm"
                    color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11
                }
            }
        }
    }
}
