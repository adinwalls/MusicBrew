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
                    width: 170; anchors.verticalCenter: parent.verticalCenter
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
                }
                Rectangle {
                    width: 330; height: 48; radius: 8; color: Theme.lcd; anchors.verticalCenter: parent.verticalCenter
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
            anchors { left: parent.left; top: bar.bottom; bottom: status.top }
            width: 200; color: Theme.header
            Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border }
            Text { x: 12; y: 8; text: "TRACKS"; color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.8 }
            Text {
                x: 12; y: 46; width: parent.width - 24; wrapMode: Text.WordWrap
                text: "No tracks yet. Press play to hear the metronome and check your audio."
                color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 12
            }
        }
        Rectangle {
            id: timeline
            anchors { left: heads.right; right: parent.right; top: bar.bottom; bottom: status.top }
            color: Theme.timeline; clip: true
            Rectangle { id: ruler; width: parent.width; height: 30; color: Theme.header }
            Repeater {
                model: Math.max(0, Math.ceil(timeline.width / win.barWidth))
                Item {
                    x: index * win.barWidth; width: win.barWidth; height: timeline.height
                    Rectangle { width: 1; height: parent.height; color: Theme.grid }
                    Text { x: 6; y: 8; text: index + 1; color: index < 16 ? Theme.subText : Theme.label; font.family: Theme.uiFont; font.pixelSize: 11 }
                }
            }
            Rectangle { y: 30; width: parent.width; height: 1; color: Theme.border }
            Rectangle {   // the timeline sits below the bar: shadow under the ruler
                y: 31; width: parent.width; height: 10
                gradient: Gradient { GradientStop { position: 0; color: Theme.dark ? "#66000000" : "#22000000" } GradientStop { position: 1; color: "#00000000" } }
            }
            Rectangle {   // the 16-bar cycle
                x: 0; y: 26; width: 16 * win.barWidth; height: 4; color: Theme.accent; opacity: 0.55
            }
            Rectangle {   // playhead
                x: App.positionBeats / 4 * win.barWidth; width: 2; height: parent.height; color: Theme.accent
            }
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
            Column {
                anchors { right: parent.right; rightMargin: 20; verticalCenter: parent.verticalCenter }
                spacing: 4
                Row {
                    spacing: 8; anchors.right: parent.right
                    Rectangle { width: 9; height: 9; radius: 4.5; anchors.verticalCenter: parent.verticalCenter; color: App.audioOk ? "#58D68D" : "#FF5A4D" }
                    Text { text: App.audioStatus; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 13 }
                }
                Text {
                    anchors.right: parent.right
                    text: "Space: play or stop   Enter: go to start   R: arm recording"
                    color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11
                }
            }
        }
    }
}
