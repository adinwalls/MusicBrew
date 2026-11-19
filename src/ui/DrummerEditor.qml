// The Drummer editor, shown under the timeline while a Drummer track is selected:
//   Drummer (a dropdown) and Mood (a list, Adin's audition names, filtering across all drummers),
//   Groove (the chosen drummer's grooves in that mood), the Feel pad (left to right simple to busy,
//   bottom to top soft to loud), and Kit Pieces: a button for each part of the kit with its volume
//   slider, as in the first design, with what is playing underneath.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Rectangle {
    id: root
    color: Theme.panel
    clip: true
    readonly property real u: Theme.unit
    readonly property real w: Math.min(Theme.unit, 1.1)   // column widths grow less than heights in Touch mode
    readonly property var track: App.selectedTrack >= 0 && App.selectedTrack < App.tracks.length ? App.tracks[App.selectedTrack] : null
    readonly property var kit: track && track.kit ? track.kit : []
    readonly property var current: App.drummer >= 0 && App.drummer < App.drummers.length ? App.drummers[App.drummer] : null
    Rectangle { width: parent.width; height: 1; color: Theme.border }
    Rectangle { y: 1; width: parent.width; height: 1; color: Theme.dark ? "#14ffffff" : "#90ffffff" }

    component Heading: Text {
        height: 17
        color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.8
    }
    component Well: Rectangle {   // a recessed area holding a list
        radius: Theme.radius; color: Theme.dark ? "#0f1a17" : "#EEEDE8"
        border.width: 1; border.color: Theme.border; clip: true
    }
    // One row of a single-column list.
    component Choice: Rectangle {
        id: choice
        property string label: ""
        property string detail: ""
        property bool on: false
        property bool dim: false
        signal picked()
        height: Math.round(26 * root.u); radius: Math.min(Theme.radius, 6)
        color: on ? Theme.accent : hover.hovered ? (Theme.dark ? "#1affffff" : "#12000000") : "transparent"
        opacity: dim && !on ? 0.4 : 1
        Accessible.role: Accessible.RadioButton; Accessible.name: label; Accessible.checked: on
        Text { x: 9; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 18 - detailText.width; elide: Text.ElideRight; text: choice.label; color: choice.on ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: choice.on }
        Text { id: detailText; anchors { right: parent.right; rightMargin: 9; verticalCenter: parent.verticalCenter } text: choice.detail; color: choice.on ? Theme.accentText : Theme.subText; opacity: 0.8; font.family: Theme.uiFont; font.pixelSize: 10 }
        HoverHandler { id: hover }
        TapHandler { onTapped: choice.picked() }
    }

    // ---------------- header ----------------
    Item {
        id: header
        x: 16; width: parent.width - 32; height: Math.round(40 * root.u)
        Rectangle { id: dot; anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8; radius: 4; color: Theme.accent }
        Text {
            id: title
            anchors { left: dot.right; leftMargin: 10; verticalCenter: parent.verticalCenter }
            text: "DRUMMER"; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true; font.letterSpacing: 2
        }
        // the drummer: a dropdown showing just the one playing
        Rectangle {
            id: drummerButton
            anchors { left: title.right; leftMargin: 14; verticalCenter: parent.verticalCenter }
            width: Math.round(320 * root.w); height: Math.round(30 * root.u); radius: Theme.radius
            border.width: 1; border.color: drummerMenu.visible ? Theme.accent : Theme.border
            gradient: Gradient {
                GradientStop { position: 0; color: Theme.buttonTop }
                GradientStop { position: 1; color: Theme.buttonBottom }
            }
            Accessible.role: Accessible.ComboBox; Accessible.name: "Drummer: " + (root.current ? root.current.name + ", " + root.current.about : "")
            Rectangle {
                id: av; x: 7; anchors.verticalCenter: parent.verticalCenter
                width: parent.height - 10; height: width; radius: width / 2; color: Theme.accent
                Text { anchors.centerIn: parent; text: root.current ? root.current.name.charAt(0) : ""; color: Theme.accentText; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true }
            }
            Text {
                id: nameText
                anchors { left: av.right; leftMargin: 8; verticalCenter: parent.verticalCenter }
                text: root.current ? root.current.name : ""; color: Theme.buttonText; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true
            }
            Text {
                anchors { left: nameText.right; leftMargin: 8; right: arrow.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
                elide: Text.ElideRight; text: root.current ? root.current.about : ""; color: Theme.buttonText; opacity: 0.7; font.family: Theme.uiFont; font.pixelSize: 11
            }
            Text { id: arrow; anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } text: drummerMenu.visible ? "▴" : "▾"; color: Theme.buttonText; font.pixelSize: 12 }
            TapHandler { onTapped: drummerMenu.visible = !drummerMenu.visible }
        }
        Text {
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            text: "Bars 1–16 · rock"; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 12
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border; opacity: 0.6 }
    }

    Row {
        id: cols
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; leftMargin: 16; rightMargin: 16; topMargin: 10; bottomMargin: 12 }
        spacing: 16

        // ---------------- mood (list) ----------------
        Column {
            id: whoCol
            width: Math.round(220 * root.w); height: parent.height; spacing: 6
            Heading { text: "MOOD" }
            Well {
                width: parent.width; height: parent.height - y
                ListView {
                    id: moodView
                    anchors { fill: parent; margins: 4 }
                    clip: true; boundsBehavior: Flickable.StopAtBounds
                    model: App.moodList
                    delegate: Choice {
                        width: moodView.width
                        label: modelData.name || "All moods"
                        detail: modelData.count
                        on: App.moodFilter === modelData.name
                        dim: modelData.count === 0
                        onPicked: App.moodFilter = modelData.name
                    }
                }
            }
        }

        // ---------------- groove (list) ----------------
        Column {
            id: grooveCol
            width: Math.round(200 * root.w); height: parent.height; spacing: 6
            Heading { text: "GROOVE" }
            Well {
                width: parent.width; height: parent.height - 23
                ListView {
                    id: grooveView
                    anchors { fill: parent; margins: 4 }
                    clip: true; boundsBehavior: Flickable.StopAtBounds
                    model: App.grooves
                    delegate: Choice {
                        width: grooveView.width
                        label: modelData.title
                        detail: modelData.bpm + " BPM"
                        on: modelData.index === App.groove
                        onPicked: App.pickGroove(modelData.index)
                    }
                    // keep the playing groove in view
                    function showCurrent() { for (let i = 0; i < count; ++i) if (model[i].index === App.groove) { positionViewAtIndex(i, ListView.Contain); return } }
                    onCountChanged: Qt.callLater(showCurrent)
                    Connections { target: App; function onDrummerChanged() { Qt.callLater(grooveView.showCurrent) } }
                    Component.onCompleted: Qt.callLater(showCurrent)
                    Text {
                        anchors.centerIn: parent; visible: grooveView.count === 0; width: parent.width - 20; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter
                        text: "No grooves in this mood for " + (root.current ? root.current.name : "this drummer") + ". The drummer menu shows who has it."
                        color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11
                    }
                }
            }
        }

        // ---------------- the Feel pad ----------------
        Column {
            id: feelCol
            width: Math.max(160, cols.width - whoCol.width - grooveCol.width - kitCol.width - 3 * cols.spacing); height: parent.height; spacing: 6
            Item {
                width: parent.width; height: 17
                Heading { text: "FEEL" }
                Text {
                    anchors.right: parent.right
                    text: "Complexity " + Math.round(App.drumComplexity * 100) + " · Loudness " + Math.round(App.drumLoudness * 100)
                    color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11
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
                Rectangle { width: Math.min(pad.width, pad.height) * 0.9; height: width; radius: width / 2; x: pad.px - width / 2; y: pad.py - height / 2; color: Theme.accent; opacity: 0.07 }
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
                DragHandler { target: null; onCentroidChanged: if (active) pad.set(centroid.position) }
                TapHandler { onTapped: (pt) => pad.set(pt.position) }
                activeFocusOnTab: true
                Keys.onUpPressed: App.setDrumPad(App.drumLoudness + 0.05, App.drumComplexity)
                Keys.onDownPressed: App.setDrumPad(App.drumLoudness - 0.05, App.drumComplexity)
                Keys.onRightPressed: App.setDrumPad(App.drumLoudness, App.drumComplexity + 0.05)
                Keys.onLeftPressed: App.setDrumPad(App.drumLoudness, App.drumComplexity - 0.05)
            }
        }

        // ---------------- kit pieces: a button and a volume slider for each ----------------
        Column {
            id: kitCol
            width: Math.round(380 * root.w); height: parent.height; spacing: 6
            Heading { text: "KIT PIECES" }
            Grid {
                id: pieces
                columns: 3; columnSpacing: 8; rowSpacing: 4
                readonly property real cell: (kitCol.width - 2 * columnSpacing) / 3
                Repeater {
                    model: root.kit
                    Column {
                        id: piece
                        width: pieces.cell; spacing: 2
                        // The last channel is the drummer's own percussion: its button switches it on and off.
                        readonly property bool isPerc: index === 5
                        readonly property bool on: isPerc ? App.drumPercussion : !modelData.mute
                        Item {   // volume
                            width: parent.width; height: Math.round(14 * root.u)
                            Accessible.role: Accessible.Slider; Accessible.name: modelData.name + " volume"
                            Rectangle { x: 6; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 12; height: 3; radius: 1.5; color: Theme.knobTrack
                                Rectangle { width: parent.width * modelData.volume; height: parent.height; radius: 1.5; color: Theme.accent; opacity: piece.on ? 1 : 0.4 }
                            }
                            Rectangle {
                                readonly property real d: Math.round(11 * root.u)
                                x: 6 + modelData.volume * (parent.width - 12) - d / 2; anchors.verticalCenter: parent.verticalCenter
                                width: d; height: d; radius: d / 2; color: Theme.accent; opacity: piece.on ? 1 : 0.5
                            }
                            function set(x) { App.setKitVolume(App.selectedTrack, index, Math.max(0, Math.min(1, (x - 6) / (width - 12)))) }
                            DragHandler { target: null; onCentroidChanged: if (active) parent.set(centroid.position.x) }
                            TapHandler { onTapped: (pt) => parent.set(pt.position.x); onDoubleTapped: App.setKitVolume(App.selectedTrack, index, 0.8) }
                        }
                        Rectangle {   // the button: on or off
                            width: parent.width; height: Math.round(30 * root.u); radius: Theme.radius
                            border.width: 1; border.color: piece.on ? Qt.darker(Theme.drumRegion, 1.3) : Theme.border
                            gradient: Gradient {
                                GradientStop { position: 0; color: piece.on ? Qt.lighter(Theme.drumRegion, 1.15) : (Theme.dark ? "#22332d" : "#ECEAE4") }
                                GradientStop { position: 1; color: piece.on ? Theme.drumRegion : (Theme.dark ? "#1a2823" : "#DEDBD3") }
                            }
                            Accessible.role: Accessible.CheckBox; Accessible.name: modelData.name; Accessible.checked: piece.on
                            Rectangle {   // signal light: lit while it plays
                                readonly property real lv: App.kitLevels[index] || 0
                                x: 12; anchors.verticalCenter: parent.verticalCenter; width: 7; height: 7; radius: 3.5
                                color: !piece.on ? (Theme.dark ? "#4a5a52" : "#B5B1A8") : lv > 0.001 ? "#FFE08A" : Qt.lighter(Theme.accent, 1.2)
                            }
                            Text { x: 28; anchors.verticalCenter: parent.verticalCenter; text: modelData.name; color: piece.on ? "#ffffff" : Theme.text; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: piece.on }
                            TapHandler { onTapped: piece.isPerc ? App.drumPercussion = !App.drumPercussion : App.setKitMute(App.selectedTrack, index, !modelData.mute) }
                        }
                    }
                }
            }
            Rectangle {   // now playing
                width: parent.width; height: parent.height - 23 - pieces.height - 6
                radius: Theme.radius; color: Theme.lcd; border.width: 1; border.color: Theme.border
                Column {
                    anchors { left: parent.left; leftMargin: 12; right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
                    spacing: 2
                    Text {
                        width: parent.width; elide: Text.ElideRight
                        text: "Now playing · played at " + Math.round(App.grooveTempo) + " BPM" + (Math.round(App.grooveTempo) !== Math.round(App.tempo) ? " · <u>use it</u>" : "")
                        textFormat: Text.StyledText; color: Theme.lcdText; opacity: 0.7; font.family: Theme.uiFont; font.pixelSize: 11
                        TapHandler { onTapped: App.useGrooveTempo() }
                    }
                    Text {
                        width: parent.width; elide: Text.ElideRight
                        text: (root.current ? root.current.name : "") + " · " + App.grooveTitle + (App.drumPercussion ? " · + " + App.percussionName : "")
                        color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: Math.round(15 * root.u)
                    }
                }
            }
        }
    }

    // ---------------- the drummer menu ----------------
    MouseArea {   // while the menu is open, a click anywhere else only closes it
        anchors.fill: parent; z: 9; visible: drummerMenu.visible
        onClicked: drummerMenu.visible = false
    }
    Rectangle {
        id: drummerMenu
        visible: false; z: 10
        x: header.x + drummerButton.x; y: header.y + drummerButton.y + drummerButton.height + 3
        width: Math.round(290 * root.w); height: Math.min(menuList.contentHeight + 12, root.height - y - 6)
        radius: Theme.radius; color: Theme.panel; border.width: 1; border.color: Theme.accent
        Rectangle { anchors.fill: parent; anchors.topMargin: 4; z: -1; radius: parent.radius; color: "#000000"; opacity: 0.25 }
        MouseArea { anchors.fill: parent }   // clicks between the rows stop here
        ListView {
            id: menuList
            anchors { fill: parent; margins: 6 }
            clip: true; boundsBehavior: Flickable.StopAtBounds; spacing: 2
            model: App.drummers
            delegate: Rectangle {
                readonly property bool isCurrent: index === App.drummer
                readonly property bool fits: modelData.count > 0
                width: menuList.width; height: Math.round(38 * root.u); radius: Math.min(Theme.radius, 6)
                color: isCurrent ? Theme.accent : rowHover.hovered ? (Theme.dark ? "#1affffff" : "#12000000") : "transparent"
                opacity: fits || isCurrent ? 1 : 0.4
                Accessible.role: Accessible.RadioButton; Accessible.name: modelData.name + ", " + modelData.about; Accessible.checked: isCurrent
                Rectangle {
                    id: mav; x: 6; anchors.verticalCenter: parent.verticalCenter
                    width: parent.height - 12; height: width; radius: width / 2
                    color: isCurrent ? Theme.accentText : Theme.knobTrack
                    Text { anchors.centerIn: parent; text: modelData.name.charAt(0); color: isCurrent ? Theme.accent : Theme.text; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: true }
                }
                Column {
                    anchors { left: mav.right; leftMargin: 8; right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                    Text { width: parent.width; elide: Text.ElideRight; text: modelData.name + (App.moodFilter.length ? "  · " + modelData.count + " in " + App.moodFilter : ""); color: isCurrent ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: true }
                    Text { width: parent.width; elide: Text.ElideRight; text: modelData.about; color: isCurrent ? Theme.accentText : Theme.subText; font.family: Theme.uiFont; font.pixelSize: 10 }
                }
                HoverHandler { id: rowHover }
                MouseArea { anchors.fill: parent; onClicked: { App.pickDrummer(index); drummerMenu.visible = false } }
            }
        }
    }
}
