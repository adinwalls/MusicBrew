// The Drummer editor, shown under the timeline while a Drummer track is selected. Laid out like the
// first design: the drummers on the left, the Feel pad, then Time / Swing / Fills (left to right simple to busy,
// bottom to top soft to loud), and the kit pieces on the right, each with its volume, with what is
// playing underneath. Adin's moods are a filter in the header; the groove is stepped in the display.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Rectangle {
    id: root
    color: Theme.panel
    clip: true
    readonly property real u: Theme.unit
    readonly property var track: App.selectedTrack >= 0 && App.selectedTrack < Song.tracks.length ? Song.tracks[App.selectedTrack] : null
    readonly property var kit: track && track.kit ? track.kit : []
    // The section picked on the timeline: the kit pieces switch on and off there only (-1: in the whole track).
    property int section: -1
    readonly property bool hasSections: App.sections.length > 0 && !!track && !!track.drummer
    // What the Time switch and the kit pieces apply to, after their headings: the picked section, or the whole track.
    readonly property string scope: !hasSections ? "" : section >= 0 && App.sections[section] ? " · " + App.sections[section].name.toUpperCase() : " · WHOLE TRACK"
    Rectangle { width: parent.width; height: 1; color: Theme.border }
    Rectangle { y: 1; width: parent.width; height: 1; color: Theme.dark ? "#14ffffff" : "#90ffffff" }

    component Heading: Text {
        color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.8
    }

    // ---------------- header: what this is, and the mood filter ----------------
    Item {
        id: header
        x: 16; width: parent.width - 32; height: Math.round(36 * root.u)
        Rectangle { id: dot; anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8; radius: 4; color: Theme.accent }
        Text {
            id: title
            anchors { left: dot.right; leftMargin: 10; verticalCenter: parent.verticalCenter }
            text: "DRUMMER"; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true; font.letterSpacing: 2
        }
        Text {
            id: headerNote
            anchors { left: title.right; leftMargin: 16; verticalCenter: parent.verticalCenter }
        // Sections: the Feel pad belongs to the section the playhead is in.
        Row {
            anchors { left: headerNote.right; leftMargin: 18; verticalCenter: parent.verticalCenter } spacing: 6
            Rectangle {
                id: secBox
                visible: App.sections.length > 0
                width: Math.round(132 * root.u); height: Math.round(24 * root.u); radius: 6; color: Theme.lcd; border.width: 1; border.color: "#000000"
                readonly property var sec: App.sections[App.sectionIndex] || ({ name: "" })
                Accessible.role: Accessible.SpinBox; Accessible.name: "Section: " + sec.name
                Text { anchors.centerIn: parent; text: secBox.sec.name; color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: Math.round(12 * root.u) }
                Text { x: 6; anchors.verticalCenter: parent.verticalCenter; text: "◄"; color: Theme.lcdText; font.pixelSize: 9; TapHandler { margin: 8; onTapped: App.renameSection(-1) } }
                Text { anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } text: "►"; color: Theme.lcdText; font.pixelSize: 9; TapHandler { margin: 8; onTapped: App.renameSection(1) } }
            }
            Repeater {
                model: App.sections.length > 0 ? [{ t: "Split here", n: "Start a new section at the playhead" }, { t: "Join", n: "Join this section to the one before" }] : [{ t: "+ Sections", n: "Divide the song into sections, each with its own feel" }]
                Rectangle {
                    height: Math.round(24 * root.u); width: secText.width + 18; radius: 6; color: "transparent"; border.width: 1; border.color: Theme.border
                    Accessible.role: Accessible.Button; Accessible.name: modelData.n
                    Text { id: secText; anchors.centerIn: parent; text: modelData.t; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true }
                    TapHandler { onTapped: index === 1 ? App.removeSection() : App.splitSection() }
                }
            }
            Rectangle {      // the randomiser: a player, a groove and a kit at random
                height: Math.round(24 * root.u); width: diceRow.width + 20; radius: 6
                border.width: 1; border.color: Theme.dark ? "#3a1c0c" : "#a9a59b"
                gradient: Gradient { GradientStop { position: 0; color: diceTap.pressed ? Theme.buttonBottom : Theme.buttonTop } GradientStop { position: 1; color: Theme.buttonBottom } }
                Accessible.role: Accessible.Button; Accessible.name: "Random: pick a player, a groove and a kit at random"
                Row {
                    id: diceRow; anchors.centerIn: parent; spacing: 6
                    Rectangle {      // a little die showing five
                        anchors.verticalCenter: parent.verticalCenter; width: 13; height: 13; radius: 3; color: "transparent"; border.width: 1.5; border.color: diceText.color
                        Repeater { model: [[3, 3], [8, 3], [5.5, 5.5], [3, 8], [8, 8]]; Rectangle { x: modelData[0]; y: modelData[1]; width: 2; height: 2; radius: 1; color: diceText.color } }
                    }
                    Text { id: diceText; text: "Random"; color: Theme.dark ? "#2A1600" : Theme.text; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true }
                }
                TapHandler { id: diceTap; onTapped: App.randomDrummer() }
            }
        }
            text: "Bars 1–16 · " + App.grooveStyle; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 12
        }
        PluginStrip { target: 0; anchors { right: moodButton.left; rightMargin: 12; verticalCenter: parent.verticalCenter } }   // other people's plugins on the drums
        Rectangle {   // the mood filter: a small dropdown instead of a panel of its own
            id: moodButton
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            height: Math.round(26 * root.u); width: moodText.width + 40; radius: Math.min(Theme.radius, 8)
            color: App.moodFilter.length ? Theme.accent : "transparent"
            border.width: 1; border.color: App.moodFilter.length ? Theme.accent : Theme.border
            Accessible.role: Accessible.ComboBox; Accessible.name: "Mood filter: " + (App.moodFilter || "all moods")
            Text {
                id: moodText; x: 12; anchors.verticalCenter: parent.verticalCenter
                text: "Mood: " + (App.moodFilter || "All")
                color: App.moodFilter.length ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: true
            }
            Text { anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } text: moods.visible ? "▴" : "▾"; color: moodText.color; font.pixelSize: 11 }
            TapHandler { onTapped: moods.visible = !moods.visible }
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border; opacity: 0.6 }
    }

    // ---------------- the three columns ----------------
    Row {
        id: cols
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; leftMargin: 16; rightMargin: 16; topMargin: 10; bottomMargin: 12 }
        spacing: 18

        // drummers
        Column {
            id: drummerCol
            width: Math.round(240 * Math.min(root.u, 1.05)); height: parent.height; spacing: 6
            Heading { text: "DRUMMER" }
            ListView {
                id: drummerList
                width: parent.width; height: parent.height - 23
                clip: true; spacing: 6; boundsBehavior: Flickable.StopAtBounds
                model: App.drummers
                currentIndex: App.drummer
                // Free scrolling (snapping to whole cards made the end of the list spring back). The chosen
                // drummer is brought into view only when the choice changes, never while you scroll.
                function reveal() { if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain) }
                onCurrentIndexChanged: Qt.callLater(reveal)
                Component.onCompleted: Qt.callLater(reveal)
                Rectangle {   // scroll bar: shows there are more drummers above or below
                    visible: drummerList.visibleArea.heightRatio < 1
                    anchors.right: parent.right; width: 4; radius: 2; z: 5
                    y: drummerList.visibleArea.yPosition * drummerList.height
                    height: Math.max(18, drummerList.visibleArea.heightRatio * drummerList.height)
                    color: Theme.accent; opacity: drummerList.moving ? 0.9 : 0.45
                }
                delegate: Rectangle {
                    readonly property bool current: index === App.drummer
                    readonly property bool fits: modelData.count > 0
                    width: drummerList.width - 8; height: Math.round(44 * root.u); radius: Theme.radius
                    color: current ? (Theme.dark ? "#2a3a2a" : "#FFF3EA") : "transparent"
                    opacity: fits || current ? 1 : 0.4
                    border.width: current ? 2 : 1; border.color: current ? Theme.accent : Theme.border
                    Accessible.role: Accessible.RadioButton; Accessible.name: modelData.name + ", " + modelData.about; Accessible.checked: current
                    Rectangle {
                        id: av; x: 10; anchors.verticalCenter: parent.verticalCenter
                        width: Math.round(28 * root.u); height: width; radius: width / 2
                        color: current ? Theme.accent : Theme.knobTrack
                        Text { anchors.centerIn: parent; text: modelData.name.charAt(0); color: current ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true }
                    }
                    Column {
                        anchors { left: av.right; leftMargin: 10; right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                        Text { width: parent.width; elide: Text.ElideRight; text: modelData.name + (App.moodFilter.length && fits ? "  · " + modelData.count : ""); color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true }
                        Text { width: parent.width; elide: Text.ElideRight; text: modelData.about; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11 }
                    }
                    TapHandler { onTapped: App.pickDrummer(index) }
                }
            }
        }

        // the Feel pad
        Column {
            id: feelCol
            width: Math.max(170, cols.width - drummerCol.width - styleCol.width - kitCol.width - 3 * cols.spacing); height: parent.height; spacing: 6
            Item {
                width: parent.width; height: 17
                Heading { text: "FEEL" }
                Text {
                    anchors.right: parent.right
                    text: Math.round(App.drumComplexity * 100) + " · " + Math.round(App.drumLoudness * 100)
                    color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.letterSpacing: 1
                }
            }
            Rectangle {
                id: pad
                width: parent.width; height: parent.height - 23
                radius: Theme.radius; color: Theme.lcd; border.width: 1; border.color: Theme.border; clip: true
                Accessible.role: Accessible.Slider; Accessible.name: "Feel: loudness " + Math.round(App.drumLoudness * 100) + "%, complexity " + Math.round(App.drumComplexity * 100) + "%"
                readonly property real px: 8 + App.drumComplexity * (width - 16)
                readonly property real py: 8 + (1 - App.drumLoudness) * (height - 16)
                Repeater { model: 2; Rectangle { x: pad.width * (index + 1) / 3; width: 1; height: pad.height; color: Theme.lcdText; opacity: 0.10 } }
                Repeater { model: 2; Rectangle { y: pad.height * (index + 1) / 3; height: 1; width: pad.width; color: Theme.lcdText; opacity: 0.10 } }
                Rectangle {   // the glow around the puck
                    width: Math.min(pad.width, pad.height) * 0.9; height: width; radius: width / 2
                    x: pad.px - width / 2; y: pad.py - height / 2
                    color: Theme.accent; opacity: 0.07
                }
                Rectangle { width: 54; height: 54; radius: 27; x: pad.px - 27; y: pad.py - 27; color: Theme.accent; opacity: 0.14 }
                Text { x: 10; y: 8; text: "Loud"; color: Theme.lcdText; opacity: 0.75; font.family: Theme.uiFont; font.pixelSize: 12 }
                Text { x: 10; anchors { bottom: parent.bottom; bottomMargin: 24 } text: "Soft"; color: Theme.lcdText; opacity: 0.75; font.family: Theme.uiFont; font.pixelSize: 12 }
                Text { x: 10; anchors { bottom: parent.bottom; bottomMargin: 7 } text: "Simple"; color: Theme.lcdText; opacity: 0.75; font.family: Theme.uiFont; font.pixelSize: 12 }
                Text { anchors { right: parent.right; rightMargin: 10; bottom: parent.bottom; bottomMargin: 7 } text: "Busy"; color: Theme.lcdText; opacity: 0.75; font.family: Theme.uiFont; font.pixelSize: 12 }
                Rectangle {   // the puck
                    readonly property real d: Math.round(24 * root.u)
                    width: d; height: d; radius: d / 2; x: pad.px - d / 2; y: pad.py - d / 2
                    gradient: Gradient {
                        GradientStop { position: 0; color: Qt.lighter(Theme.accent, 1.45) }
                        GradientStop { position: 1; color: Theme.accent }
                    }
                }
                function set(p) {
                    App.setDrumPad(Math.max(0, Math.min(1, 1 - (p.y - 8) / (pad.height - 16))), Math.max(0, Math.min(1, (p.x - 8) / (pad.width - 16))))
                }
                DragHandler { target: null; dragThreshold: Theme.touch ? 4 : 0; onCentroidChanged: if (active) pad.set(centroid.position) }
                TapHandler { onTapped: (pt) => pad.set(pt.position) }
                activeFocusOnTab: true
                Keys.onUpPressed: App.setDrumPad(App.drumLoudness + 0.05, App.drumComplexity)
                Keys.onDownPressed: App.setDrumPad(App.drumLoudness - 0.05, App.drumComplexity)
                Keys.onRightPressed: App.setDrumPad(App.drumLoudness, App.drumComplexity + 0.05)
                Keys.onLeftPressed: App.setDrumPad(App.drumLoudness, App.drumComplexity - 0.05)
            }
        }

        // how the drummer plays: half, normal or double time, swing and fills
        Column {
            id: styleCol
            width: Math.round(3 * 58 * root.u) + 6; height: parent.height; spacing: 6
            Heading { width: parent.width; elide: Text.ElideRight; text: "TIME" + root.scope }
            Segment {      // with a section picked, its own time; with none, the whole track's (half lit while sections differ)
                readonly property var times: App.drumTimes
                readonly property bool mixed: root.section < 0 && times.some((v) => v !== App.drumTime)
                labels: ["Half", "Normal", "Double"]
                current: (root.section >= 0 && root.section < times.length ? times[root.section] : App.drumTime) + 1
                opacity: mixed ? 0.6 : 1
                onPicked: (i) => App.setDrumTimeIn(i - 1, root.section)
            }
            Item { width: 1; height: 2 }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter; spacing: 4
                Knob {
                    size: Math.round(36 * root.u); label: "Swing"; from: 0; to: 1; value: App.drumSwing; defaultValue: 0
                    valueText: App.drumSwing < 0.005 ? "As played" : Math.round(App.drumSwing * 100) + "%"
                    onMoved: (v) => App.drumSwing = v
                }
                Knob {
                    size: Math.round(36 * root.u); label: "Fills"; from: 0; to: 1; value: App.drumFills; defaultValue: 0.5
                    valueText: App.drumFills < 0.15 ? "None" : App.drumFills < 0.55 ? "Short" : App.drumFills < 0.8 ? "Full bar" : "Every 4 bars"
                    onMoved: (v) => App.drumFills = v
                }
            }
        }

        // kit pieces and what is playing
        Column {
            id: kitCol
            width: Math.round(400 * Math.min(root.u, 1.05)); height: parent.height; spacing: 6
            Item {
                width: parent.width; height: 17
                Heading {
                    width: parent.width - kitChooser.width - 8; elide: Text.ElideRight
                    text: "KIT PIECES" + root.scope
                }
                Rectangle {   // which kit: step between them
                    id: kitChooser
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    width: Math.round(126 * Math.min(root.u, 1.1)); height: Math.round(20 * root.u); radius: 5; color: Theme.lcd; border.width: 1; border.color: Theme.border
                    opacity: App.busy ? 0.5 : 1
                    Accessible.role: Accessible.SpinBox; Accessible.name: "Drum kit: " + App.kitNames[App.drumKit]
                    Text { anchors.centerIn: parent; text: App.busy ? "Loading…" : App.kitNames[App.drumKit]; color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: Math.round(12 * root.u) }
                    Text { x: 6; anchors.verticalCenter: parent.verticalCenter; text: "◄"; color: Theme.lcdText; font.pixelSize: 9; TapHandler { margin: 8; onTapped: App.drumKit = App.drumKit - 1 } }
                    Text { anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } text: "►"; color: Theme.lcdText; font.pixelSize: 9; TapHandler { margin: 8; onTapped: App.drumKit = App.drumKit + 1 } }
                }
            }
            Grid {
                id: pieces
                columns: 3; columnSpacing: 8; rowSpacing: 4
                readonly property real cell: (kitCol.width - 2 * columnSpacing) / 3
                Repeater {
                    model: root.kit.length      // not the list itself, so dragging a slider is not cut short
                    Column {
                        id: piece
                        readonly property var k: root.kit[index] || ({ name: "", volume: 0.8, mute: false })
                        width: pieces.cell; spacing: 2
                        // The last channel is the drummer's own percussion: its button switches it on and off.
                        readonly property bool isPerc: index === 5
                        // With sections, a piece can play in some and not others: the picked section shows its own;
                        // with none picked, a piece left out of some sections is shown half lit.
                        readonly property var offIn: piece.k.offIn || []
                        readonly property bool trackOn: isPerc ? App.drumPercussion : !piece.k.mute
                        readonly property bool on: root.section >= 0 ? trackOn && offIn.indexOf(root.section) < 0 : trackOn && offIn.length === 0
                        readonly property bool partly: root.section < 0 && trackOn && offIn.length > 0
                        readonly property bool lit: on || partly
                        Item {   // volume
                            width: parent.width; height: Math.round(14 * root.u)
                            Accessible.role: Accessible.Slider; Accessible.name: piece.k.name + " volume"
                            Rectangle { x: 6; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 12; height: 3; radius: 1.5; color: Theme.knobTrack
                                Rectangle { width: parent.width * piece.k.volume; height: parent.height; radius: 1.5; color: Theme.accent; opacity: piece.lit ? 1 : 0.4 }
                            }
                            Rectangle {
                                readonly property real d: Math.round(11 * root.u)
                                x: 6 + piece.k.volume * (parent.width - 12) - d / 2; anchors.verticalCenter: parent.verticalCenter
                                width: d; height: d; radius: d / 2; color: Theme.accent; opacity: piece.lit ? 1 : 0.5
                            }
                            function set(x) { App.setKitVolume(App.selectedTrack, index, Math.max(0, Math.min(1, (x - 6) / (width - 12)))) }
                            DragHandler { target: null; dragThreshold: Theme.touch ? 4 : 0; onCentroidChanged: if (active) parent.set(centroid.position.x) }
                            TapHandler { onTapped: (pt) => parent.set(pt.position.x); onDoubleTapped: App.setKitVolume(App.selectedTrack, index, 0.8) }
                        }
                        Rectangle {   // the pad: on or off
                            width: parent.width; height: Math.round(30 * root.u); radius: Theme.radius
                            opacity: piece.partly ? 0.6 : 1
                            border.width: 1; border.color: piece.lit ? Qt.darker(Theme.drumRegion, 1.3) : Theme.border
                            gradient: Gradient {
                                GradientStop { position: 0; color: piece.lit ? Qt.lighter(Theme.drumRegion, 1.15) : (Theme.dark ? "#22332d" : "#ECEAE4") }
                                GradientStop { position: 1; color: piece.lit ? Theme.drumRegion : (Theme.dark ? "#1a2823" : "#DEDBD3") }
                            }
                            Accessible.role: Accessible.CheckBox; Accessible.name: piece.k.name + (piece.partly ? ", in some sections" : ""); Accessible.checked: piece.on
                            Rectangle {   // signal light: lit while it plays
                                readonly property real lv: App.kitLevels[index] || 0
                                x: 12; anchors.verticalCenter: parent.verticalCenter; width: 7; height: 7; radius: 3.5
                                color: !piece.lit ? (Theme.dark ? "#4a5a52" : "#B5B1A8") : lv > 0.001 ? "#FFE08A" : Qt.lighter(Theme.accent, 1.2)
                            }
                            Text { x: 28; anchors.verticalCenter: parent.verticalCenter; text: piece.k.name; color: piece.lit ? "#ffffff" : Theme.text; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: piece.lit }
                            TapHandler { onTapped: App.switchKitPiece(App.selectedTrack, index, root.section) }
                        }
                    }
                }
            }
            Rectangle {   // now playing, and the groove stepper
                width: parent.width; height: parent.height - 23 - pieces.height - 6
                radius: Theme.radius; color: Theme.lcd; border.width: 1; border.color: Theme.border
                Column {
                    anchors { left: parent.left; leftMargin: 12; right: stepper.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                    spacing: 1
                    Text {
                        width: parent.width; elide: Text.ElideRight
                        text: "Now playing"; color: Theme.lcdText; opacity: 0.7; font.family: Theme.uiFont; font.pixelSize: 11
                    }
                    Text {
                        width: parent.width; elide: Text.ElideRight
                        text: (App.drummer >= 0 ? App.drummers[App.drummer].name : "") + " · " + App.grooveTitle + (App.drumPercussion ? " · + " + App.percussionName : "")
                        color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: Math.round(15 * root.u)
                    }
                }
                Row {
                    id: stepper
                    anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                    spacing: 4
                    component Step: Rectangle {
                        property string glyph: ""
                        property int step: 1
                        width: Math.round(26 * root.u); height: width; radius: 6; color: "transparent"; border.width: 1; border.color: Theme.lcdText; opacity: 0.8
                        Accessible.role: Accessible.Button; Accessible.name: step > 0 ? "Next groove" : "Previous groove"
                        Text { anchors.centerIn: parent; text: parent.glyph; color: Theme.lcdText; font.pixelSize: 11 }
                        TapHandler { onTapped: App.stepGroove(parent.step) }
                    }
                    Step { glyph: "◄"; step: -1 }
                    Text { anchors.verticalCenter: parent.verticalCenter; width: Math.round(46 * root.u); horizontalAlignment: Text.AlignHCenter; text: App.grooveNumber + " / " + App.grooveCount; color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: 12 }
                    Step { glyph: "►"; step: 1 }
                }
            }
        }
    }

    // ---------------- the mood dropdown ----------------
    MouseArea {   // while the dropdown is open, a click anywhere else only closes it
        anchors.fill: parent; z: 9; visible: moods.visible
        onClicked: moods.visible = false
    }
    Rectangle {
        id: moods
        visible: false
        anchors { right: parent.right; rightMargin: 16; top: header.bottom; topMargin: 2 }
        width: Math.round(470 * root.u); height: Math.min(moodFlow.height + 20, root.height - header.height - 10)
        radius: Theme.radius; color: Theme.panel; border.width: 1; border.color: Theme.accent
        z: 10
        Rectangle { anchors.fill: parent; anchors.topMargin: 4; z: -1; radius: parent.radius; color: "#000000"; opacity: 0.25 }
        MouseArea { anchors.fill: parent }   // clicks between the chips stop here
        Flickable {
            anchors { fill: parent; margins: 10 }
            contentHeight: moodFlow.height; clip: true; boundsBehavior: Flickable.StopAtBounds
            Flow {
                id: moodFlow; width: parent.width; spacing: 5
                Repeater {
                    model: [""].concat(App.moods)
                    Rectangle {
                        readonly property bool on: App.moodFilter === modelData
                        height: Math.round(24 * root.u); width: chip.width + 16; radius: height / 2
                        color: on ? Theme.accent : "transparent"
                        border.width: 1; border.color: on ? Theme.accent : Theme.border
                        Accessible.role: Accessible.RadioButton; Accessible.name: modelData || "All moods"; Accessible.checked: on
                        Text { id: chip; anchors.centerIn: parent; text: modelData || "All moods"; color: on ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: on }
                        MouseArea { anchors.fill: parent; onClicked: { App.moodFilter = modelData; moods.visible = false } }
                    }
                }
            }
        }
    }
}
