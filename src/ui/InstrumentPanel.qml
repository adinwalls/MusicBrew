// The strip above the effects of an instrument track: which instrument it plays (one of our own, or an instrument
// plugin added with + Add instrument), and a keyboard to play it with the mouse or a finger.
// Keys played on a MIDI keyboard light up here too.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Rectangle {
    id: root
    color: Theme.header
    signal drawAsked()          // open the piano roll
    signal arpAsked()           // open the arpeggiator
    signal playAsked()          // tablet: open the big keyboard
    signal soundsAsked()        // open the list of sounds
    readonly property var sound: { var all = App.instrumentSounds; for (var i = 0; i < all.length; ++i) if (all[i].id === App.instrumentSound) return all[i]; return null }
    property int shift: 0                                     // octaves up or down from where the instrument sits
    readonly property int lowest: App.instrumentLow + shift * 12     // the C the keyboard starts on
    readonly property int octaves: Math.max(2, Math.min(6, Math.floor((keys.width - 2) / (7 * 22))))
    readonly property var held: App.heldNotes
    function isHeld(p) { return held.indexOf(p) >= 0 }
    Rectangle { width: parent.width; height: 1; color: Theme.border }

    Column {
        id: side
        x: 14; anchors.verticalCenter: parent.verticalCenter; spacing: 6
        Row {
            spacing: 6
            PillButton {
                anchors.verticalCenter: parent.verticalCenter
                text: (root.sound ? root.sound.name : "Sounds") + " ▴"
                Accessible.name: root.sound ? "Sound: " + root.sound.name + ". Choose another" : "Choose one of MusicBrew's own sounds"
                onClicked: root.soundsAsked()
            }
            PillButton { visible: App.tablet; anchors.verticalCenter: parent.verticalCenter; text: "Play instrument"; onClicked: root.playAsked() }
            // An instrument plugin plays the track: its name opens its window (or its knobs); Change picks another.
            readonly property string plugin: App.instrumentPlugin
            PillButton {
                visible: parent.plugin !== ""
                anchors.verticalCenter: parent.verticalCenter
                text: (parent.plugin.length > 18 ? parent.plugin.substring(0, 17) + "…" : parent.plugin) + " ▸"
                Accessible.name: "Open " + parent.plugin
                onClicked: App.showPlugin(2, 0)
            }
            PillButton {
                visible: !App.tablet
                anchors.verticalCenter: parent.verticalCenter
                text: parent.plugin !== "" ? "Change" : "+ Add instrument"
                Accessible.name: parent.plugin !== "" ? "Choose another instrument plugin" : "Add an instrument plugin to play this track"
                onClicked: App.chooseInstrument()
            }
        }
        Row {
            spacing: 6
            PillButton { text: "◄ Lower"; enabled: root.lowest > 12; opacity: enabled ? 1 : 0.5; onClicked: root.shift -= 1 }
            PillButton { text: "Higher ►"; enabled: root.lowest + root.octaves * 12 < 108; opacity: enabled ? 1 : 0.5; onClicked: root.shift += 1 }
            PillButton { text: "✎ Draw notes"; onClicked: root.drawAsked() }
            PillButton {
                visible: App.instrumentPlugin === ""; width: Math.round(82 * Theme.unit)      // the same on or off, so the keys beside it stay put
                text: App.arpPattern > 0 ? "Arp on ▴" : "Arp ▴"
                Accessible.name: "Arpeggiator: turns held keys into a pattern"
                onClicked: root.arpAsked()
            }
        }
    }
    Text {
        id: status
        anchors { left: keys.left; right: keys.right; top: parent.top; topMargin: 5 }
        text: App.midiStatus + (App.tablet ? "   ·   the red button records what you play   ·   double-tap a clip to change its notes" : "   ·   R records what you play   ·   double-click a clip to change its notes")
        elide: Text.ElideRight; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11
    }
    Item {
        id: keys
        anchors { left: side.right; leftMargin: 18; right: parent.right; rightMargin: 14; top: status.bottom; topMargin: 4; bottom: parent.bottom; bottomMargin: 8 }
        readonly property int whites: root.octaves * 7 + 1
        readonly property real keyW: width / whites
        readonly property var whiteSteps: [0, 2, 4, 5, 7, 9, 11]
        readonly property var blackAfter: [0, 1, 3, 4, 5]       // the white keys (within an octave) with a black key to their right
        property int sounding: -1
        // Which key is under a point: the black keys sit on top of the upper part of the white ones.
        function pitchAt(x, y) {
            var w = Math.max(0, Math.min(whites - 1, Math.floor(x / keyW))), oct = Math.floor(w / 7), k = w % 7;
            if (y < height * 0.6) {
                var into = x - w * keyW;
                if (into > keyW * 0.68 && blackAfter.indexOf(k) >= 0 && w < whites - 1) return root.lowest + oct * 12 + whiteSteps[k] + 1;
                if (into < keyW * 0.32 && w > 0) { var p = (w - 1) % 7; if (blackAfter.indexOf(p) >= 0) return root.lowest + Math.floor((w - 1) / 7) * 12 + whiteSteps[p] + 1; }
            }
            return root.lowest + oct * 12 + whiteSteps[k];
        }
        function press(x, y) {
            var p = pitchAt(x, y);
            if (p === sounding) return;
            release();
            sounding = p;
            App.playNote(p, 0.35 + 0.6 * Math.max(0, Math.min(1, y / height)));      // lower on the key is harder
        }
        function release() { if (sounding >= 0) { App.playNote(sounding, 0); sounding = -1 } }
        Repeater {
            model: keys.whites
            Rectangle {
                readonly property int pitch: root.lowest + Math.floor(index / 7) * 12 + keys.whiteSteps[index % 7]
                x: index * keys.keyW; width: keys.keyW - 1; height: keys.height; radius: 3
                color: root.isHeld(pitch) ? Theme.accent : "#f4f1ea"
                border.width: 1; border.color: "#40000000"
                Text {
                    visible: index % 7 === 0; anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 3 }
                    text: "C" + (Math.floor(parent.pitch / 12) - 1); color: "#80000000"; font.family: Theme.uiFont; font.pixelSize: 9
                }
            }
        }
        Repeater {
            model: keys.whites - 1
            Rectangle {
                readonly property int pitch: root.lowest + Math.floor(index / 7) * 12 + keys.whiteSteps[index % 7] + 1
                visible: keys.blackAfter.indexOf(index % 7) >= 0
                x: (index + 1) * keys.keyW - width / 2 - 0.5; width: keys.keyW * 0.62; height: keys.height * 0.6; radius: 2
                color: root.isHeld(pitch) ? Qt.darker(Theme.accent, 1.25) : "#1c1c1e"
            }
        }
        Accessible.role: Accessible.Pane; Accessible.name: "Keyboard: press a key to play it"
        MouseArea {
            anchors.fill: parent
            onPressed: (m) => keys.press(m.x, m.y)
            onPositionChanged: (m) => { if (pressed) keys.press(m.x, m.y) }     // sliding along the keys plays them in turn
            onReleased: keys.release()
            onCanceled: keys.release()
        }
    }
}
