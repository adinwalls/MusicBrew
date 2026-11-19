// The Drummer editor, shown under the timeline while a Drummer track is selected: pick a drummer,
// narrow the grooves by mood, pick a groove, and steer with the pad (left to right: simple to
// complex; bottom to top: soft to loud).
import QtQuick
import MusicBrew
import MusicBrew.Backend

Rectangle {
    id: root
    color: Theme.panel
    clip: true
    readonly property real u: Theme.unit
    Rectangle { width: parent.width; height: 1; color: Theme.border }
    Rectangle { y: 1; width: parent.width; height: 1; color: Theme.dark ? "#14ffffff" : "#90ffffff" }

    component Heading: Text {
        color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.8
    }
    component Well: Rectangle {   // a recessed area holding a list
        radius: Theme.radius; color: Theme.dark ? "#0f1a17" : "#EEEDE8"
        border.width: 1; border.color: Theme.border
    }

    Row {
        id: cols
        anchors { fill: parent; leftMargin: 16; rightMargin: 16; topMargin: 12; bottomMargin: 12 }
        spacing: 16

        // ---------------- drummers ----------------
        Column {
            id: drummerCol
            spacing: 8
            Item {
                width: drummerGrid.width; height: 19
                Heading { anchors.verticalCenter: parent.verticalCenter; text: "DRUMMER" }
                Rectangle {   // the drummer's own shaker, cabasa or tambourine, on or off
                    id: percToggle
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    height: Math.round(22 * root.u); width: percLabel.width + 30; radius: height / 2
                    color: App.drumPercussion ? Theme.accent : "transparent"
                    border.width: 1; border.color: App.drumPercussion ? Theme.accent : Theme.border
                    Accessible.role: Accessible.CheckBox; Accessible.name: "Add " + App.percussionName; Accessible.checked: App.drumPercussion
                    activeFocusOnTab: true
                    Keys.onSpacePressed: App.drumPercussion = !App.drumPercussion
                    Rectangle { x: 9; anchors.verticalCenter: parent.verticalCenter; width: 7; height: 7; radius: 3.5; color: App.drumPercussion ? Theme.accentText : Theme.label }
                    Text { id: percLabel; x: 21; anchors.verticalCenter: parent.verticalCenter; text: App.percussionName; color: App.drumPercussion ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true }
                    TapHandler { onTapped: App.drumPercussion = !App.drumPercussion }
                }
            }
            Grid {
                id: drummerGrid
                columns: 2; spacing: 6
                Repeater {
                    model: App.drummers
                    Rectangle {
                        readonly property bool current: index === App.drummer
                        readonly property bool fits: modelData.count > 0
                        width: Math.round(150 * root.u); height: Math.round(40 * root.u); radius: Theme.radius
                        opacity: fits || current ? 1 : 0.4
                        border.width: current ? 2 : 1; border.color: current ? Theme.accent : Theme.border
                        gradient: Gradient {
                            GradientStop { position: 0; color: Theme.buttonTop }
                            GradientStop { position: 1; color: Theme.buttonBottom }
                        }
                        Accessible.role: Accessible.RadioButton; Accessible.name: modelData.name + ", " + modelData.about; Accessible.checked: current
                        Rectangle {
                            id: av; x: 6; anchors.verticalCenter: parent.verticalCenter
                            width: parent.height - 12; height: width; radius: width / 2
                            color: current ? Theme.accent : Theme.drumRegion
                            Text { anchors.centerIn: parent; text: modelData.name.charAt(0); color: Theme.accentText; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true }
                        }
                        Column {
                            anchors { left: av.right; leftMargin: 7; right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
                            Text { width: parent.width; elide: Text.ElideRight; text: modelData.name + (App.moodFilter.length && fits ? "  · " + modelData.count : ""); color: Theme.buttonText; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: true }
                            Text { width: parent.width; elide: Text.ElideRight; text: modelData.about; color: Theme.buttonText; opacity: 0.75; font.family: Theme.uiFont; font.pixelSize: 10 }
                        }
                        TapHandler { onTapped: App.pickDrummer(index) }
                    }
                }
            }
        }

        // ---------------- moods (a filter across all drummers) ----------------
        Column {
            id: moodCol
            spacing: 8
            width: Math.round((Theme.touch ? 210 : 250) * root.u * (root.width < 1150 ? 0.85 : 1))
            Heading { text: "MOOD" }
            Well {
                width: parent.width; height: root.height - 24 - 27
                Flickable {
                    anchors { fill: parent; margins: 6 }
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
                                TapHandler { onTapped: App.moodFilter = modelData }
                            }
                        }
                    }
                }
            }
        }

        // ---------------- grooves of the chosen drummer ----------------
        Column {
            id: grooveCol
            spacing: 8
            width: Math.round((Theme.touch ? 190 : 220) * root.u)
            Heading { text: "GROOVE" }
            Well {
                width: parent.width; height: root.height - 24 - 27 - (tempoHint.visible ? tempoHint.height + 4 : 0)
                ListView {
                    id: list
                    anchors { fill: parent; margins: 4 }
                    clip: true; boundsBehavior: Flickable.StopAtBounds
                    model: App.grooves
                    // keep the playing groove in view
                    function showCurrent() { for (let i = 0; i < count; ++i) if (model[i].index === App.groove) { positionViewAtIndex(i, ListView.Contain); return } }
                    onCountChanged: Qt.callLater(showCurrent)
                    Connections { target: App; function onDrummerChanged() { Qt.callLater(list.showCurrent) } }
                    Component.onCompleted: Qt.callLater(showCurrent)
                    delegate: Rectangle {
                        readonly property bool current: modelData.index === App.groove
                        width: list.width; height: Math.round(26 * root.u); radius: Math.min(Theme.radius, 6)
                        color: current ? Theme.accent : "transparent"
                        Accessible.role: Accessible.RadioButton; Accessible.name: modelData.title; Accessible.checked: current
                        Text { x: 8; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 70; elide: Text.ElideRight; text: modelData.title; color: current ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: current }
                        Text { anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter } text: modelData.bpm + " BPM"; color: current ? Theme.accentText : Theme.subText; opacity: 0.8; font.family: Theme.uiFont; font.pixelSize: 10 }
                        TapHandler { onTapped: App.pickGroove(modelData.index) }
                    }
                    Text {
                        anchors.centerIn: parent; visible: list.count === 0; width: parent.width - 20; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter
                        text: "This drummer has no grooves in this mood. Pick a brighter drummer, or All moods."
                        color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11
                    }
                }
            }
            Text {
                id: tempoHint
                visible: App.grooveTempo > 0 && Math.round(App.grooveTempo) !== Math.round(App.tempo)
                text: "Played at " + Math.round(App.grooveTempo) + " BPM · <u>use this tempo</u>"
                textFormat: Text.StyledText
                color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11
                TapHandler { onTapped: App.useGrooveTempo() }
            }
        }

        // ---------------- the pad ----------------
        Column {
            spacing: 8
            Heading { text: "LOUD AND BUSY" }
            Rectangle {
                id: pad
                width: Math.max(150, cols.width - drummerCol.width - moodCol.width - grooveCol.width - 3 * cols.spacing); height: root.height - 24 - 27
                radius: Theme.radius; color: Theme.lcd; border.width: 1; border.color: Theme.border
                Accessible.role: Accessible.Slider; Accessible.name: "Drummer pad: loudness " + Math.round(App.drumLoudness * 100) + "%, complexity " + Math.round(App.drumComplexity * 100) + "%"
                Repeater {   // grid
                    model: 3
                    Rectangle { x: pad.width * (index + 1) / 4; y: 6; width: 1; height: pad.height - 12; color: Theme.lcdText; opacity: 0.12 }
                }
                Repeater {
                    model: 3
                    Rectangle { y: pad.height * (index + 1) / 4; x: 6; height: 1; width: pad.width - 12; color: Theme.lcdText; opacity: 0.12 }
                }
                Text { anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 5 } text: "LOUD"; color: Theme.lcdText; opacity: 0.6; font.family: Theme.lcdFont; font.pixelSize: 11 }
                Text { anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 5 } text: "SOFT"; color: Theme.lcdText; opacity: 0.6; font.family: Theme.lcdFont; font.pixelSize: 11 }
                Text { anchors { left: parent.left; leftMargin: 7; verticalCenter: parent.verticalCenter } text: "SIMPLE"; color: Theme.lcdText; opacity: 0.6; font.family: Theme.lcdFont; font.pixelSize: 11 }
                Text { anchors { right: parent.right; rightMargin: 7; verticalCenter: parent.verticalCenter } text: "COMPLEX"; color: Theme.lcdText; opacity: 0.6; font.family: Theme.lcdFont; font.pixelSize: 11 }
                Rectangle {   // the puck
                    readonly property real d: Math.round(22 * root.u)
                    width: d; height: d; radius: d / 2
                    x: 8 + App.drumComplexity * (pad.width - 16) - d / 2
                    y: 8 + (1 - App.drumLoudness) * (pad.height - 16) - d / 2
                    color: Theme.accent; border.width: 2; border.color: Qt.lighter(Theme.accent, 1.4)
                    Rectangle { anchors.centerIn: parent; width: parent.width * 2.2; height: width; radius: width / 2; color: Theme.accent; opacity: 0.18; z: -1 }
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
    }
}
