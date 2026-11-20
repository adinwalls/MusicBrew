// The effect rack, shown under the timeline while an audio track is selected. On the left, the
// track's effects as rack slots; on the right, the controls of the one that is open. Built-in
// effects (the Brew engines) get a panel drawn here; a hosted plugin would take the same slot.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Rectangle {
    id: root
    color: Theme.panel
    clip: true
    readonly property real u: Theme.unit
    readonly property var fx: App.effect
    readonly property bool has: fx.type !== undefined
    readonly property var specs: App.effectSpecs
    readonly property var track: App.selectedTrack >= 0 && App.selectedTrack < App.tracks.length ? App.tracks[App.selectedTrack] : null
    function val(i) { return has ? fx.values[i] : 0 }
    Rectangle { width: parent.width; height: 1; color: Theme.border }
    Rectangle { y: 1; width: parent.width; height: 1; color: Theme.dark ? "#14ffffff" : "#90ffffff" }

    component Heading: Text { height: 15; color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 10; font.bold: true; font.letterSpacing: 1.6 }
    // A knob bound to one numbered parameter of the effect.
    component P: MiniKnob {
        property int p: 0
        readonly property var s: root.specs[p]
        width: Math.round(46 * Math.min(root.u, 1.15)); labelSize: 9
        label: s.short; defaultValue: (s.def - s.min) / (s.max - s.min)
        value: (root.val(p) - s.min) / (s.max - s.min)
        valueText: App.effectText(p, root.val(p))
        onMoved: (n) => App.setEffectParam(p, s.kind === 1 ? Math.round(s.min + n * (s.max - s.min)) : s.min + n * (s.max - s.min))
    }
    // A choice stepped with arrows, shown in a small display.
    component Stepper: Rectangle {
        id: st
        property int p: 0
        property bool dim: false
        readonly property var s: root.specs[p]
        height: Math.round(24 * root.u); radius: 6; color: Theme.lcd; border.width: 1; border.color: "#000000"; opacity: dim ? 0.4 : 1
        Accessible.role: Accessible.SpinBox; Accessible.name: s.name + ": " + App.effectText(p, root.val(p))
        function step(d) { App.setEffectParam(p, Math.max(s.min, Math.min(s.max, Math.round(root.val(p)) + d))) }
        Text { anchors.centerIn: parent; width: parent.width - 30; horizontalAlignment: Text.AlignHCenter; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 8; text: App.effectText(st.p, root.val(st.p)); color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: Math.round(12 * root.u) }
        Text { x: 6; anchors.verticalCenter: parent.verticalCenter; text: "◀"; color: Theme.lcdText; font.pixelSize: 9; TapHandler { margin: 8; onTapped: st.step(-1) } }
        Text { anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } text: "▶"; color: Theme.lcdText; font.pixelSize: 9; TapHandler { margin: 8; onTapped: st.step(1) } }
        WheelHandler { onWheel: (ev) => st.step(ev.angleDelta.y > 0 ? 1 : -1) }
    }
    component Lamp: Rectangle {   // a small lit push button
        property bool on: false
        property string text: ""
        signal toggled()
        height: Math.round(24 * root.u); width: lampText.width + 30; radius: 6
        border.width: 1; border.color: Theme.dark ? "#3a1c0c" : "#a9a59b"
        gradient: Gradient { GradientStop { position: 0; color: Theme.buttonTop } GradientStop { position: 1; color: Theme.buttonBottom } }
        Accessible.role: Accessible.CheckBox; Accessible.name: text; Accessible.checked: on
        Rectangle { x: 8; anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8; radius: 4; color: parent.on ? "#58D68D" : (Theme.dark ? "#3a2a1c" : "#9a968c"); border.width: 1; border.color: "#55000000" }
        Text { id: lampText; x: 22; anchors.verticalCenter: parent.verticalCenter; text: parent.text; color: Theme.buttonText; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true }
        TapHandler { onTapped: parent.toggled() }
    }
    component Module: Rectangle {   // one section of the effect's faceplate
        default property alias content: inner.data
        property string title: ""
        height: parent.height; radius: Theme.radius
        color: Theme.dark ? "#16241e" : "#E9E7E0"; border.width: 1; border.color: Theme.border
        Heading { x: 10; y: 8; text: parent.title }
        Item { id: inner; anchors { fill: parent; topMargin: 26; leftMargin: 10; rightMargin: 10; bottomMargin: 8 } }
    }

    // ---------------- header ----------------
    Item {
        id: header
        x: 16; width: parent.width - 32; height: Math.round(40 * root.u)
        Rectangle { id: dot; anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8; radius: 4; color: Theme.audioRegion }
        Text { id: title; anchors { left: dot.right; leftMargin: 10; verticalCenter: parent.verticalCenter } text: "EFFECTS"; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true; font.letterSpacing: 2 }
        Text { anchors { left: title.right; leftMargin: 14; verticalCenter: parent.verticalCenter } text: root.track ? root.track.name : ""; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 12 }
        Rectangle {   // what the effect hears and sings
            visible: root.has
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            height: Math.round(28 * root.u); width: Math.round(330 * Math.min(root.u, 1.1)); radius: 6; color: Theme.lcd; border.width: 1; border.color: Theme.border
            Text { anchors { fill: parent; leftMargin: 10; rightMargin: 10 } verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight; text: App.effectReadout; color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: Math.round(13 * root.u) }
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border; opacity: 0.6 }
    }

    Row {
        id: cols
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; leftMargin: 16; rightMargin: 16; topMargin: 10; bottomMargin: 12 }
        spacing: 10

        // ---------------- the rack: this track's effects ----------------
        Column {
            id: rack
            width: Math.round(132 * Math.min(root.u, 1.1)); spacing: 6
            Heading { text: "RACK" }
            Rectangle {   // the VoxBrew slot
                visible: root.has
                width: parent.width; height: Math.round(54 * root.u); radius: Theme.radius
                border.width: 2; border.color: Theme.accent
                gradient: Gradient { GradientStop { position: 0; color: Theme.dark ? "#2a4a6a" : "#3F7FD6" } GradientStop { position: 1; color: Theme.dark ? "#16304a" : "#2c5fa8" } }
                Text { x: 10; y: 7; text: "VoxBrew"; color: "#ffffff"; font.family: Theme.uiFont; font.pixelSize: 14; font.bold: true }
                Text { x: 10; y: 27; text: "Harmonizer"; color: "#d8e6f6"; font.family: Theme.uiFont; font.pixelSize: 10 }
                Rectangle {   // power lamp
                    anchors { right: parent.right; rightMargin: 30; verticalCenter: parent.verticalCenter } width: 14; height: 14; radius: 7
                    color: root.fx.enabled ? "#58D68D" : "#3a2a1c"; border.width: 1; border.color: "#000000"
                    Accessible.role: Accessible.CheckBox; Accessible.name: "VoxBrew on"; Accessible.checked: !!root.fx.enabled
                    TapHandler { margin: 6; onTapped: App.setEffectEnabled(!root.fx.enabled) }
                }
                Text {
                    anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter } text: "×"; color: "#ffffff"; font.pixelSize: 17
                    Accessible.role: Accessible.Button; Accessible.name: "Remove VoxBrew"
                    TapHandler { margin: 6; onTapped: App.removeEffect() }
                }
            }
            Rectangle {   // an empty slot
                visible: !root.has
                width: parent.width; height: Math.round(54 * root.u); radius: Theme.radius; color: "transparent"; border.width: 1; border.color: Theme.border
                Accessible.role: Accessible.Button; Accessible.name: "Add VoxBrew"
                Text { anchors.centerIn: parent; text: "+ VoxBrew"; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true }
                TapHandler { onTapped: App.addEffect("voxbrew") }
            }
            Text { width: parent.width; wrapMode: Text.WordWrap; text: root.has ? "Sits before Drive, the fader and the console." : "VoxBrew turns one voice into a tuned lead and harmonies in key."; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 10 }
        }

        // ---------------- VoxBrew's panel ----------------
        Flickable {
            width: cols.width - rack.width - cols.spacing; height: parent.height
            contentWidth: panel.width; clip: true; boundsBehavior: Flickable.StopAtBounds; flickableDirection: Flickable.HorizontalFlick
            visible: root.has
            Row {
                id: panel
                height: parent.height; spacing: 6; opacity: root.fx.enabled ? 1 : 0.45
                Module {
                    title: "SONG KEY"; width: Math.round(120 * root.u)
                    Column {
                        anchors.fill: parent; spacing: 6
                        Stepper { p: 1; width: parent.width }
                        Stepper { p: 2; width: parent.width }
                        Heading { text: "SOUND" }
                        Rectangle {
                            id: presetBox
                            property int index: 0
                            width: parent.width; height: Math.round(24 * root.u); radius: 6; color: Theme.lcd; border.width: 1; border.color: "#000000"
                            Accessible.role: Accessible.SpinBox; Accessible.name: "Preset: " + App.effectPresets[index]
                            function go(d) { index = (index + d + App.effectPresets.length) % App.effectPresets.length; App.loadEffectPreset(index) }
                            Text { anchors.centerIn: parent; width: parent.width - 34; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; text: App.effectPresets[presetBox.index]; color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: Math.round(11 * root.u) }
                            Text { x: 6; anchors.verticalCenter: parent.verticalCenter; text: "◀"; color: Theme.lcdText; font.pixelSize: 9; TapHandler { margin: 8; onTapped: presetBox.go(-1) } }
                            Text { anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } text: "▶"; color: Theme.lcdText; font.pixelSize: 9; TapHandler { margin: 8; onTapped: presetBox.go(1) } }
                        }
                    }
                }
                Module {
                    title: "HARMONY VOICES"; width: Math.round(246 * root.u)
                    Grid {
                        anchors.fill: parent; columns: 2; columnSpacing: 8; rowSpacing: 6
                        Repeater {
                            model: 4
                            Row {
                                spacing: 5
                                Rectangle {   // voice on: the count of voices in use
                                    readonly property bool on: root.val(3) > index
                                    width: Math.round(20 * root.u); height: Math.round(24 * root.u); radius: 5
                                    color: on ? "#58D68D" : (Theme.dark ? "#0c1512" : "#b9b6ad"); border.width: 1; border.color: "#000000"
                                    Accessible.role: Accessible.CheckBox; Accessible.name: "Voice " + (index + 1); Accessible.checked: on
                                    Text { anchors.centerIn: parent; text: index + 1; color: parent.on ? "#0c1512" : Theme.subText; font.family: Theme.uiFont; font.pixelSize: 10; font.bold: true }
                                    TapHandler { onTapped: App.setEffectParam(3, parent.on ? index : index + 1) }
                                }
                                Stepper { p: 4 + index; width: Math.round(88 * root.u); dim: root.val(3) <= index }
                            }
                        }
                        Lamp { text: "Tonic drone"; on: root.val(8) > 0.5; onToggled: App.setEffectParam(8, root.val(8) > 0.5 ? 0 : 1) }
                        Row { spacing: 5; Text { anchors.verticalCenter: parent.verticalCenter; text: "Oct"; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 10 } Stepper { p: 9; width: Math.round(64 * root.u); dim: root.val(8) < 0.5 } }
                    }
                }
                Module {
                    title: "MIX"; width: mixRow.width + 20
                    Grid { id: mixRow; columns: 3; rowSpacing: 2; P { p: 10 } P { p: 11 } P { p: 12 } P { p: 13 } P { p: 21 } }
                }
                Module {
                    title: "CHARACTER"; width: charGrid.width + 20
                    Grid { id: charGrid; columns: 4; rowSpacing: 2; P { p: 14 } P { p: 15 } P { p: 16 } P { p: 17 } P { p: 18 } P { p: 19 } P { p: 20 } }
                }
                Module {
                    title: "MANGLE"; width: mangleGrid.width + 20
                    Grid { id: mangleGrid; columns: 3; rowSpacing: 2; P { p: 25; tint: "#FF5A4D" } P { p: 26 } P { p: 27 } P { p: 28 } P { p: 29 } P { p: 30 } }
                }
                Module {
                    title: "ECHO"; width: echoGrid.width + 20
                    Grid { id: echoGrid; columns: 2; rowSpacing: 2; P { p: 31; tint: "#3FA9D6" } P { p: 32 } P { p: 33 } P { p: 34 } }
                }
            }
        }
        Text {
            visible: !root.has
            width: cols.width - rack.width - cols.spacing; height: parent.height; verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
            text: "No effects on this track yet.\nAdd VoxBrew from the rack on the left."
            color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 13
        }
    }
}
