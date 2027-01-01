// The keyboard for ten fingers of the selected instrument track: every sound at the top, the arpeggiator under them, the keys
// below. It lies over the timeline, between the bar and the status line of the studio (src/ui/Main.qml), which stay as they are:
// play, record and undo are the song's own. The sound and the arpeggiator are the track's; Player makes the notes at the last
// moment, so the keys answer at once, except while they are recorded, when the track itself plays them.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Rectangle {
    id: win
    property bool shown: false
    signal closed()
    color: Theme.window
    readonly property bool tall: height > width                       // a phone or tablet held upright
    readonly property real u: Math.max(0.72, Math.min(1.25, Math.min(width / 1000, height / (tall ? 1000 : 560))))
    readonly property var sounds: App.instrumentSounds
    property string pending: ""           // tapped, and still being read
    property int pendingTrack: -1
    readonly property string now: pending !== "" ? pending : App.instrumentSound
    readonly property var current: { for (let i = 0; i < sounds.length; ++i) if (sounds[i].id === now) return sounds[i]; return null }
    readonly property bool taking: App.recordState > 0
    property int shift: 0
    property string group: ""             // whose sounds are on show
    readonly property var groups: { const out = []; for (let i = 0; i < sounds.length; ++i) if (out.indexOf(sounds[i].group) < 0) out.push(sounds[i].group); return out }
    // How wide a white key is at least: Narrower and Wider choose, and the tablet remembers.
    readonly property var keyWidths: [54, 70, 86, 110]
    readonly property int whites: Math.max(8, Math.min(36, Math.floor(keysFrame.width / (keyWidths[Player.keySize] * Math.min(u, 1)))))
    readonly property int octaves: Math.ceil((whites - 1) / 7)
    readonly property int lowest: Math.max(12, Math.min(108 - octaves * 12, start + shift * 12))
    // The list says where a five-octave keyboard starts. Fewer keys fit here, so the pianos and pads start in the middle.
    readonly property int start: App.instrumentLow === 36 && octaves < 4 ? 48 : App.instrumentLow
    onCurrentChanged: { shift = 0; if (current) group = current.group }
    onShownChanged: { App.setKeysElsewhere(shown); if (shown) { if (current) group = current.group; follow() } else { Player.letGo(); Player.viaSong = false } }
    Component.onDestruction: App.setKeysElsewhere(false)
    Component.onCompleted: { App.setKeysElsewhere(shown); if (current) group = current.group; if (shown) follow() }

    // Player takes over the sound, arpeggiator and tempo of the track. What it cannot make itself, the song plays.
    function follow() {
        if (!shown || !App.instrumentShown) return;
        if (Player.arpPattern !== App.arpPattern || Player.arpSpeed !== App.arpSpeed || Player.arpOctaves !== App.arpOctaves) Player.setArp(App.arpPattern, App.arpSpeed, App.arpOctaves);
        Player.tempo = Math.round(App.tempo);
        if (pending !== "") return;
        const own = App.instrumentPlugin === "" && Player.has(App.instrumentSound);
        Player.viaSong = !own;
        if (own) Player.chooseSound(App.instrumentSound);
    }
    function choose(id) {
        if (id === now) return;
        if (!Player.has(id)) { pending = ""; App.trySound(id); return }
        pending = id; pendingTrack = App.selectedTrack; Player.viaSong = false; Player.chooseSound(id);
    }
    Connections {
        target: App
        function onEffectChanged() { win.follow() }
        function onTempoChanged() { win.follow() }
        function onSelectedTrackChanged() { win.pending = ""; win.follow() }
    }
    Connections {
        target: Player
        function onReady(id) {           // read: the track takes it, without reading it again
            if (win.pending !== id) return;
            win.pending = "";
            if (App.selectedTrack === win.pendingTrack) App.trySound(id);
        }
        function onSoundChanged() { if (Player.problem !== "") win.pending = "" }
    }
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true }      // nothing reaches the timeline under it

    // ---- sounds ----
    Item {
        id: middle
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 12 * win.u }
        height: sounds2.y + 2 * 56 * win.u + 8 * win.u + 12 * win.u + arp.height       // room for two rows, so the keys stay put from group to group
        PillButton { id: back; anchors { right: parent.right; verticalCenter: groupStrip.verticalCenter } text: "Back to the song"; onClicked: win.closed() }
        Flickable {
            id: groupStrip
            anchors { left: parent.left; right: back.left; rightMargin: 12 }
            height: Math.max(40 * win.u, back.height); contentWidth: groupRow.width; flickableDirection: Flickable.HorizontalFlick; clip: true; boundsBehavior: Flickable.StopAtBounds
            Row {
                id: groupRow
                height: parent.height; spacing: 4 * win.u
                Repeater {
                    model: win.groups
                    Rectangle {
                        readonly property bool on: modelData === win.group
                        anchors.verticalCenter: parent.verticalCenter
                        width: groupName.width + 22 * win.u; height: 38 * win.u; radius: 8; color: on ? Theme.panel : "transparent"; border.width: on ? 1 : 0; border.color: Theme.accent
                        Label { id: groupName; anchors.centerIn: parent; text: modelData; font.pixelSize: 14 * win.u; font.bold: parent.on; color: parent.on ? Theme.accent : Theme.subText }
                        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: win.group = modelData }
                        Accessible.role: Accessible.PageTab; Accessible.name: modelData; Accessible.checked: on
                    }
                }
            }
        }
        Rectangle {      // more groups to the right
            visible: groupStrip.contentX + groupStrip.width < groupStrip.contentWidth - 2
            anchors { right: groupStrip.right; top: groupStrip.top; bottom: groupStrip.bottom } width: 40
            gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: "transparent" } GradientStop { position: 1; color: Theme.window } }
        }
        Grid {
            id: sounds2
            anchors { top: groupStrip.bottom; topMargin: 8 * win.u } width: parent.width
            spacing: 8 * win.u
            columns: Math.max(2, Math.min(6, Math.floor(width / (135 * win.u))))
            Repeater {
                model: win.sounds.filter((s) => s.group === win.group)
                Rectangle {
                    readonly property bool on: modelData.id === win.now
                    width: (sounds2.width - (sounds2.columns - 1) * sounds2.spacing) / sounds2.columns; height: 56 * win.u; radius: 10
                    color: on ? Theme.accent : touchIt.pressed ? Qt.lighter(Theme.panel, 1.5) : Theme.panel
                    border.width: 1; border.color: on ? Qt.darker(Theme.accent, 1.3) : "#28F6EBD0"
                    opacity: on && Player.loading ? 0.6 : 1
                    Column {
                        anchors { left: parent.left; right: parent.right; margins: 10 * win.u; verticalCenter: parent.verticalCenter }
                        Label { width: parent.width; elide: Text.ElideRight; text: modelData.name; font.bold: true; font.pixelSize: 14 * win.u; color: parent.parent.on ? Theme.accentText : Theme.text }
                        Label { width: parent.width; elide: Text.ElideRight; text: modelData.about; font.pixelSize: 10.5 * win.u; color: parent.parent.on ? Theme.accentText : Theme.label }
                    }
                    TapHandler { id: touchIt; enabled: !win.taking; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: win.choose(modelData.id) }
                    Accessible.role: Accessible.RadioButton; Accessible.name: modelData.name; Accessible.checked: on
                }
            }
        }

        // ---- the arpeggiator ----
        Flow {
            id: arp
            anchors.bottom: parent.bottom; width: parent.width
            spacing: 14
            Choice { title: "ARPEGGIATOR"; labels: ["Off", "Up", "Down", "Up, down", "Octaves", "Random", "Strum"]; option: 64; current: App.arpPattern; onPicked: (i) => App.setArp(i, App.arpSpeed, App.arpOctaves) }
            Choice { title: "SPEED"; visible: App.arpPattern !== 6; dim: App.arpPattern === 0; labels: ["1/8", "1/8 trip", "1/16", "1/16 trip"]; option: 60; current: App.arpSpeed; onPicked: (i) => App.setArp(App.arpPattern, i, App.arpOctaves) }
            Choice { title: "OCTAVES"; dim: App.arpPattern === 0; labels: ["1", "2", "3"]; option: 36; current: App.arpOctaves - 1; onPicked: (i) => App.setArp(App.arpPattern, App.arpSpeed, i + 1) }
        }
    }

    // ---- the keys ----
    Item {
        id: keyBar
        anchors { left: parent.left; right: parent.right; top: middle.bottom; margins: 12 * win.u }
        height: lower.height
        Row {
            spacing: 8
            PillButton { id: lower; text: "◄ Lower"; enabled: win.lowest > 12; opacity: enabled ? 1 : 0.5; onClicked: win.shift -= 1 }
            PillButton { text: "Higher ►"; enabled: win.lowest + win.octaves * 12 < 108; opacity: enabled ? 1 : 0.5; onClicked: win.shift += 1 }
            PillButton { text: Player.hold ? "Hold is on" : "Hold"; onClicked: Player.hold = !Player.hold }
            PillButton { text: "Narrower"; Accessible.name: "Narrower keys"; enabled: Player.keySize > 0; opacity: enabled ? 1 : 0.5; onClicked: Player.keySize -= 1 }
            PillButton { text: "Wider"; Accessible.name: "Wider keys"; enabled: Player.keySize < win.keyWidths.length - 1; opacity: enabled ? 1 : 0.5; onClicked: Player.keySize += 1 }
        }
        Label {
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            text: Player.problem !== "" ? Player.problem : Player.loading ? "Loading…" : !Player.audible ? "" : win.taking || Player.viaSong || Player.delayMs <= 0 ? "" : "The keys answer in " + Math.round(Player.delayMs) + " ms"
            color: Theme.subText; font.pixelSize: 12
        }
    }
    Item {
        id: keysFrame
        anchors { left: parent.left; right: parent.right; top: keyBar.bottom; topMargin: 10 * win.u; bottom: parent.bottom }
        Rectangle { anchors.fill: parent; color: "#0a0d0c" }
        Keyboard { anchors { fill: parent; margins: 4; bottomMargin: 8 } lowest: win.lowest; whites: win.whites }
    }

    component Label: Text { color: Theme.text; font.family: Theme.uiFont }
    component Choice: Column {
        id: choice
        property string title
        property alias labels: segment.labels
        property alias option: segment.optionWidth
        property alias current: segment.current
        property bool dim: false
        signal picked(int index)
        spacing: 5; opacity: dim ? 0.5 : 1
        Label { text: choice.title; color: Theme.label; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.3 }
        Segment { id: segment; onPicked: (i) => choice.picked(i) }
    }
}
