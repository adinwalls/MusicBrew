// The mixer: an old console. A channel strip for every track (Space send, Tape, Pan, fader, mute
// and solo, with its name on a strip of masking tape), and a master section with VU meters, the
// tape machine, the Space reverb and the switch that turns the analog path on and off.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Rectangle {
    id: root
    // While the mixer is out of sight it does not follow the song: the strips stay as they were and catch up when it opens.
    property var tracks: []
    function follow() { if (visible) tracks = Song.tracks }
    onVisibleChanged: follow()
    Component.onCompleted: follow()
    Connections { target: Song; function onTracksChanged() { root.follow() } }
    readonly property real u: Theme.unit
    readonly property real stripW: Math.round(92 * Math.min(u, 1.12))
    readonly property color face: Theme.dark ? "#1b2b25" : "#DEDBD2"
    readonly property color faceAlt: Theme.dark ? "#17251f" : "#D5D2C8"
    readonly property color engraved: Theme.dark ? "#C9B88F" : "#5E646B"
    color: face
    clip: true

    component Engraved: Text {
        color: root.engraved; font.family: Theme.uiFont; font.pixelSize: 10; font.bold: true; font.letterSpacing: 1.6
    }
    component Screw: Rectangle {
        width: 9; height: 9; radius: 4.5
        gradient: Gradient { GradientStop { position: 0; color: "#e8e6e0" } GradientStop { position: 1; color: "#77736a" } }
        Rectangle { anchors.centerIn: parent; width: 7; height: 1.4; color: "#3a3a3a"; rotation: 35 }
    }
    // A 12-light level ladder beside a fader.
    component Ladder: Column {
        id: ladder
        property real level: 0
        readonly property int lit: level <= 0.0001 ? 0 : Math.max(0, Math.min(12, Math.round((20 * Math.log(level) / Math.LN10 + 42) / 3.5)))
        spacing: 2
        Repeater {
            model: 12
            Rectangle {
                readonly property int n: 11 - index
                width: 6; height: (ladder.height - 22) / 12; radius: 1   // 11 gaps of 2 between 12 lights
                color: n < ladder.lit ? (n > 9 ? "#FF5A4D" : n > 7 ? "#FFC247" : "#58D68D") : (Theme.dark ? "#0c1512" : "#b9b6ad")
            }
        }
    }

    // ---------------- the channels ----------------
    Flickable {
        id: channels
        anchors { left: parent.left; right: master.left; top: parent.top; bottom: armrest.top }
        contentWidth: Math.max(width, row.width + 24); clip: true; boundsBehavior: Flickable.StopAtBounds
        Row {
            id: row
            x: 12; height: parent.height
            Repeater {
                // The model is only how many tracks there are, so a strip is not rebuilt (and a drag not cut
                // short) every time one of its values changes; each strip reads its own track.
                model: root.tracks.length
                Rectangle {
                    id: strip
                    readonly property var t: root.tracks[index] || ({ name: "", kind: "audio", effect: "", volume: 0.8, pan: 0, send: 0, tape: 0, drive: 0 })
                    readonly property bool selected: App.selectedTrack === index
                    readonly property color tint: Theme.trackColor(root.tracks, index)
                    width: root.stripW; height: row.height
                    color: index % 2 ? root.faceAlt : root.face
                    Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: "#000000"; opacity: 0.35 }
                    Rectangle { width: 1; height: parent.height; color: "#ffffff"; opacity: Theme.dark ? 0.05 : 0.5 }
                    Rectangle { width: parent.width; height: 3; color: strip.tint; opacity: strip.selected ? 1 : 0.55 }
                    TapHandler { onTapped: App.selectedTrack = index }
                    Screw { x: 5; y: 8 } Screw { x: parent.width - 14; y: 8 }

                    Column {
                        id: knobs
                        y: 22; width: parent.width; spacing: 2
                        Knob {
                            anchors.horizontalCenter: parent.horizontalCenter
                            size: Math.round(30 * root.u); label: "Space"; from: 0; to: 1; value: strip.t.send; defaultValue: 0.3
                            valueText: strip.t.send < 0.005 ? "Off" : Math.round(strip.t.send * 125) + "%"
                            onMoved: (v) => App.setTrackSend(index, v)
                        }
                        Row {   // Tape and Drive side by side; the light beside Drive reads how hard it is pushed
                            anchors.horizontalCenter: parent.horizontalCenter; spacing: 0
                            opacity: App.analog ? 1 : 0.4
                            MiniKnob {
                                label: "Tape"; value: strip.t.tape; defaultValue: 0
                                valueText: strip.t.tape < 0.005 ? "Off" : Math.round(strip.t.tape * 100) + "%"
                                onMoved: (v) => App.setTrackTape(index, v)
                            }
                            MiniKnob {
                                label: "Drive"; value: strip.t.drive; defaultValue: 0
                                valueText: strip.t.drive < 0.005 ? "Off" : Math.round(strip.t.drive * 100) + "%"
                                onMoved: (v) => App.setTrackDrive(index, v)
                                Rectangle {   // green, yellow, orange, red
                                    readonly property real heat: root.visible ? App.trackHeats[index] || 0 : 0
                                    readonly property bool lit: strip.t.drive > 0.005 && App.analog
                                    anchors { right: parent.right; rightMargin: -3; top: parent.top; topMargin: 1 }
                                    width: 7; height: 7; radius: 3.5
                                    color: !lit ? (Theme.dark ? "#0c1512" : "#b9b6ad") : driveTube.heatColor(heat)
                                    border.width: 1; border.color: "#55000000"
                                    Accessible.name: "Drive light"
                                }
                            }
                        }
                        Knob {
                            anchors.horizontalCenter: parent.horizontalCenter
                            size: Math.round(30 * root.u); label: "Pan"; from: -1; to: 1; value: strip.t.pan; defaultValue: 0
                            valueText: Math.abs(strip.t.pan) < 0.02 ? "Centre" : (strip.t.pan < 0 ? "L " : "R ") + Math.round(Math.abs(strip.t.pan) * 100)
                            onMoved: (v) => App.setTrackPan(index, Math.abs(v) < 0.04 ? 0 : v)
                        }
                    }
                    Row {
                        id: buttons
                        anchors { horizontalCenter: parent.horizontalCenter; top: knobs.bottom; topMargin: 2 }
                        spacing: 6
                        SmallToggle { text: "M"; name: "Mute " + strip.t.name; on: !!strip.t.mute; onColor: "#E0A72E"; onToggled: App.setTrackMute(index, !strip.t.mute) }
                        SmallToggle { text: "S"; name: "Solo " + strip.t.name; on: !!strip.t.solo; onColor: "#3FA9D6"; onToggled: App.setTrackSolo(index, !strip.t.solo) }
                    }
                    Row {
                        anchors { horizontalCenter: parent.horizontalCenter; top: buttons.bottom; topMargin: 12; bottom: label.top; bottomMargin: 10 }
                        spacing: 8
                        Fader { height: parent.height; value: strip.t.volume; name: strip.t.name + " level"; capColor: strip.tint; onMoved: (v) => App.setTrackVolume(index, v) }
                        Ladder { height: parent.height - Math.round(30 * Theme.unit); y: Math.round(15 * Theme.unit); level: root.visible ? App.trackLevels[index] || 0 : 0 }
                    }
                    Rectangle {   // an effect on this track shows as a small lit tag above the name
                        visible: (strip.t.effects || "").length > 0
                        anchors { horizontalCenter: parent.horizontalCenter; bottom: label.top; bottomMargin: 1 }
                        width: fxTag.width + 12; height: 13; radius: 3; color: Theme.dark ? "#2a4a6a" : "#3F7FD6"; z: 2
                        Text { id: fxTag; anchors.centerIn: parent; text: (strip.t.effects || "").trim(); color: "#ffffff"; font.family: Theme.uiFont; font.pixelSize: 8; font.bold: true; font.letterSpacing: 1 }
                    }
                    Rectangle {   // the name, written on a strip of masking tape
                        id: label
                        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 10 }
                        width: parent.width - 10; height: Math.round(24 * root.u); radius: 1
                        color: "#efe3c0"; rotation: (index % 3 - 1) * 1.1
                        border.width: 1; border.color: "#c9b98a"
                        Rectangle { width: parent.width; height: parent.height / 2; color: "#ffffff"; opacity: 0.18 }
                        Text {
                            anchors { fill: parent; leftMargin: 4; rightMargin: 4 } elide: Text.ElideRight
                            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                            text: strip.t.name; color: "#2a2118"; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: true; font.italic: true
                        }
                    }
                }
            }
        }
        Column {   // nothing to mix yet
            visible: Song.tracks.length === 0
            anchors.centerIn: parent; spacing: 12
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: "The console is empty."; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 14 }
            PillButton { anchors.horizontalCenter: parent.horizontalCenter; text: App.busy ? "Loading…" : "Add a Drummer"; enabled: !App.busy; onClicked: App.addDrummer(-1) }
        }
    }

    // ---------------- the master section ----------------
    Rectangle {
        id: master
        anchors { right: parent.right; top: parent.top; bottom: armrest.top }
        width: Math.round(372 * Math.min(root.u, 1.1))
        gradient: Gradient {
            GradientStop { position: 0; color: Theme.dark ? "#22352d" : "#ECE9E1" }
            GradientStop { position: 1; color: Theme.dark ? "#16241e" : "#D8D5CB" }
        }
        Rectangle { width: 2; height: parent.height; color: "#000000"; opacity: 0.45 }
        Rectangle { x: 2; width: 1; height: parent.height; color: "#ffffff"; opacity: Theme.dark ? 0.08 : 0.6 }
        Screw { x: 10; y: 8 } Screw { x: parent.width - 19; y: 8 } Screw { x: 10; y: parent.height - 17 } Screw { x: parent.width - 19; y: parent.height - 17 }

        Column {
            id: masterCol
            x: 18; y: 16; width: parent.width - 36 - 76; spacing: 7
            Row {
                spacing: 8
                VuMeter { width: (masterCol.width - 8) / 2; level: root.visible ? App.levelLeft : 0; label: "L" }
                VuMeter { width: (masterCol.width - 8) / 2; level: root.visible ? App.levelRight : 0; label: "R" }
            }
            // The analog switch: the whole console and tape path, in or out, for comparing.
            Row {
                spacing: 12
                Rectangle {
                    width: 64; height: 30; radius: 15
                    color: App.analog ? Theme.accent : (Theme.dark ? "#0c1512" : "#b9b6ad"); border.width: 1; border.color: "#000000"
                    Accessible.role: Accessible.CheckBox; Accessible.name: "Analog console and tape"; Accessible.checked: App.analog
                    activeFocusOnTab: true; Keys.onSpacePressed: App.analog = !App.analog
                    Rectangle {
                        width: 26; height: 26; radius: 13; y: 2; x: App.analog ? parent.width - 28 : 2
                        gradient: Gradient { GradientStop { position: 0; color: "#ffffff" } GradientStop { position: 1; color: "#b5b1a8" } }
                        border.width: 1; border.color: "#55000000"
                        Behavior on x { NumberAnimation { duration: 90 } }
                    }
                    TapHandler { onTapped: App.analog = !App.analog }
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    Engraved { text: "ANALOG"; color: App.analog ? Theme.accent : root.engraved }
                    Text { text: App.analog ? "Console and tape in" : "Clean digital mix"; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11 }
                }
            }
            Rectangle { width: parent.width; height: 1; color: "#000000"; opacity: 0.3 }
            // Drive on the whole mix: the valve glows by how hard the saturator is pushed.
            Row {
                spacing: 10; opacity: App.analog ? 1 : 0.4
                DriveTube { id: driveTube; width: Math.round(74 * Math.min(root.u, 1.1)); height: width; heat: root.visible ? App.masterHeat : 0; on: App.masterDrive > 0.005 && App.analog }
                Knob {
                    anchors.verticalCenter: parent.verticalCenter
                    size: Math.round(34 * root.u); label: "Drive"; from: 0; to: 1; value: App.masterDrive; defaultValue: 0
                    valueText: App.masterDrive < 0.005 ? "Off" : Math.round(App.masterDrive * 100) + "%"
                    onMoved: (v) => App.masterDrive = v
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter; spacing: 3; width: masterCol.width - driveTube.width - Math.round(34 * root.u) - 28 - 20
                    Engraved { text: "TUBE DRIVE" }
                    Text { width: parent.width; wrapMode: Text.WordWrap; text: App.masterDrive < 0.005 ? "Off" : "Warmth and air, at the same level"; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11 }
                }
            }
            Rectangle { width: parent.width; height: 1; color: "#000000"; opacity: 0.3 }
            // The tape machine.
            Row {
                spacing: 10; opacity: App.analog ? 1 : 0.4
                TapeReels { width: masterCol.width - 78; height: Math.round(78 * Math.min(root.u, 1.1)); running: App.playing; amount: App.masterTape }
                Knob {
                    anchors.verticalCenter: parent.verticalCenter
                    size: Math.round(34 * root.u); label: "Tape"; from: 0; to: 1; value: App.masterTape; defaultValue: 0.3
                    valueText: App.masterTape < 0.005 ? "Off" : Math.round(App.masterTape * 100) + "%"
                    onMoved: (v) => App.masterTape = v
                }
            }
            Rectangle { width: parent.width; height: 1; color: "#000000"; opacity: 0.3 }
            // The Space reverb every channel sends to (SpaceBrew).
            Engraved { text: "SPACE" }
            Row {
                spacing: 10
                Column {
                    width: masterCol.width - 78; spacing: 5
                    Rectangle {
                        width: parent.width; height: Math.round(34 * root.u); radius: Math.min(Theme.radius, 8); color: Theme.lcd; border.width: 1; border.color: "#000000"
                        Text {
                            anchors { left: prev.right; right: next.left; verticalCenter: parent.verticalCenter; margins: 4 }
                            horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
                            text: App.spacePresets[App.spacePreset].name
                            color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: Math.round(13 * root.u)
                        }
                        Text { id: prev; x: 8; anchors.verticalCenter: parent.verticalCenter; text: "◄"; color: Theme.lcdText; font.pixelSize: 12
                            Accessible.role: Accessible.Button; Accessible.name: "Previous space"
                            TapHandler { margin: 8; onTapped: App.spacePreset = (App.spacePreset + App.spacePresets.length - 1) % App.spacePresets.length } }
                        Text { id: next; anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter } text: "►"; color: Theme.lcdText; font.pixelSize: 12
                            Accessible.role: Accessible.Button; Accessible.name: "Next space"
                            TapHandler { margin: 8; onTapped: App.spacePreset = (App.spacePreset + 1) % App.spacePresets.length } }
                    }
                    Text {
                        width: parent.width; wrapMode: Text.WordWrap; maximumLineCount: 3; elide: Text.ElideRight
                        text: App.spacePresets[App.spacePreset].use
                        color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11; font.italic: true
                    }
                }
                Knob {
                    size: Math.round(34 * root.u); label: "Return"; from: 0; to: 1; value: App.spaceReturn; defaultValue: 0.8
                    valueText: Math.round(App.spaceReturn * 125) + "%"
                    onMoved: (v) => App.spaceReturn = v
                }
            }
            // Other people's plugins on the whole mix: after the console and tape, before the master fader.
            Engraved { visible: !App.tablet; text: "PLUGINS" }
            PluginStrip { target: 1; width: masterCol.width }
        }
        // master fader
        Item {
            anchors { right: parent.right; rightMargin: 14; top: parent.top; topMargin: 22; bottom: parent.bottom; bottomMargin: 12 }
            width: 62
            Engraved { id: masterTitle; anchors.horizontalCenter: parent.horizontalCenter; text: "MASTER" }
            // Loud: pushes the finished mix into a limiter. The lamp shows when the limiter is holding peaks back.
            MiniKnob {
                id: loudKnob
                anchors { horizontalCenter: parent.horizontalCenter; top: masterTitle.bottom; topMargin: 6 }
                label: "Loud"; value: App.masterLoud; defaultValue: 0; tint: "#FF5A4D"
                valueText: App.masterLoud < 0.005 ? "Off" : "+" + (App.masterLoud * 12).toFixed(1) + " dB"
                onMoved: (v) => App.masterLoud = v
                Rectangle {
                    anchors { left: parent.right; leftMargin: -4; top: parent.top; topMargin: 2 } width: 7; height: 7; radius: 3.5
                    color: App.masterLimited > 3 ? "#FF5A4D" : App.masterLimited > 0.1 ? "#E0A72E" : (Theme.dark ? "#2a1c12" : "#9a968c"); border.width: 1; border.color: "#55000000"
                    Accessible.name: App.masterLimited > 0.1 ? "The limiter is holding peaks back by " + App.masterLimited.toFixed(1) + " decibels" : "The limiter is not working"
                }
            }
            Row {
                anchors { horizontalCenter: parent.horizontalCenter; top: loudKnob.bottom; topMargin: 8; bottom: masterTape.top; bottomMargin: 10 }
                spacing: 6
                Fader { height: parent.height; value: App.volume; name: "Master level"; capColor: "#FF5A4D"; onMoved: (v) => App.volume = v }
                Ladder { height: parent.height - Math.round(30 * Theme.unit); y: Math.round(15 * Theme.unit); level: root.visible ? Math.max(App.levelLeft, App.levelRight) : 0 }
            }
            Rectangle {
                id: masterTape
                anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom }
                width: parent.width; height: Math.round(24 * root.u); radius: 1; color: "#efe3c0"; rotation: -1.2; border.width: 1; border.color: "#c9b98a"
                Text { anchors.centerIn: parent; text: "MIX"; color: "#c8321e"; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: true; font.italic: true }
            }
        }
    }

    // ---------------- the armrest ----------------
    Rectangle {
        id: armrest
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: Math.round(26 * root.u)
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.dark ? "#d99a5b" : "#e9d7b3" }
            GradientStop { position: 0.12; color: Theme.dark ? "#b0602f" : "#dcc69d" }
            GradientStop { position: 1.0; color: Theme.dark ? "#5a2c14" : "#b99f72" }
        }
        Rectangle { width: parent.width; height: 1; color: "#000000"; opacity: 0.5 }
        Item {   // the same material as the side strips, laid on its side
            anchors.fill: parent; clip: true
            Image {
                width: armrest.height; height: armrest.width; anchors.centerIn: parent; rotation: -90
                source: "qrc:/MusicBrew/textures/" + (Theme.dark ? "copper-left.png" : "ash-right.png")
                sourceSize: Qt.size(armrest.height * 2, Math.round(armrest.height * 2 * (Theme.dark ? 1024 : 1888) / 96)); fillMode: Image.TileVertically
            }
            Rectangle { anchors.fill: parent; gradient: Gradient { GradientStop { position: 0; color: "#40ffffff" } GradientStop { position: 0.25; color: "#00000000" } GradientStop { position: 1; color: "#55000000" } } }
        }
        Text {
            anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
            text: "MUSICBREW  ·  MODEL 8 CONSOLE"; color: Theme.dark ? "#3a1c0c" : "#6b5a3c"; opacity: 0.8
            font.family: Theme.uiFont; font.pixelSize: 10; font.bold: true; font.letterSpacing: 3
        }
    }
}
