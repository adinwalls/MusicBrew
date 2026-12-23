// The instrument to play: sounds at the top, the arpeggiator under them, the keys below. It lies over the studio (src/ui/Main.qml).
import QtQuick
import MusicBrew
import MusicBrew.Backend

Rectangle {
    id: win
    signal songsAsked()
    color: Theme.window
    readonly property bool tall: height > width                       // a phone or tablet held upright
    readonly property real u: Math.max(0.72, Math.min(1.25, Math.min(width / 1000, height / (tall ? 1000 : 620))))
    readonly property var current: { const all = Player.sounds; for (let i = 0; i < all.length; ++i) if (all[i].id === Player.sound) return all[i]; return null }
    property int shift: 0
    readonly property bool taking: App.recordState > 0
    property bool told: false             // what became of a take, for a few seconds after it
    onTakingChanged: { told = !taking; if (!taking) tellFor.restart() }
    Timer { id: tellFor; interval: 7000; onTriggered: win.told = false }
    property string group: ""             // whose sounds are on show
    readonly property var groups: { const out = [], all = Player.sounds; for (let i = 0; i < all.length; ++i) if (out.indexOf(all[i].group) < 0) out.push(all[i].group); return out }
    readonly property int octaves: Math.max(1, Math.min(5, Math.floor(keysFrame.width / (7 * 52 * Math.min(u, 1)))))
    readonly property int lowest: Math.max(12, Math.min(108 - octaves * 12, start + shift * 12))
    // The list says where a five-octave keyboard starts. Fewer keys fit here, so the pianos and pads start in the middle.
    readonly property int start: !current ? 48 : current.low === 36 && octaves < 4 ? 48 : current.low
    onCurrentChanged: { shift = 0; if (current) group = current.group }
    Component.onCompleted: if (current) group = current.group

    // ---- the bar ----
    Rectangle {
        id: bar
        width: parent.width; height: 58 * win.u
        gradient: Gradient { GradientStop { position: 0; color: Theme.barTop } GradientStop { position: 1; color: Theme.barBottom } }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 2; color: "#60000000" }
        Column {
            anchors { left: parent.left; leftMargin: side.width + 14 * win.u; verticalCenter: parent.verticalCenter }
            Label { text: "MusicBrew"; font.pixelSize: 20 * win.u; font.bold: true }
            Label { text: Player.problem !== "" ? Player.problem : win.told ? App.message : Player.loading ? "Loading…" : win.current ? win.current.name : ""; font.pixelSize: 13 * win.u; color: Theme.subText }
        }
        Row {
            anchors { right: parent.right; rightMargin: side.width + 14 * win.u; verticalCenter: parent.verticalCenter }
            spacing: 10 * win.u
            Rectangle {       // how the sound is doing, like the song display on the desktop
                width: 218 * win.u; height: 44 * win.u; radius: 8; color: Theme.lcd; border.width: 1; border.color: "#000000"
                visible: win.width > 560
                Column {
                    anchors.centerIn: parent
                    Lcd { visible: win.taking; text: App.recordState === 1 ? "COUNT-IN" : "RECORDING " + App.positionText; font.pixelSize: 15 * win.u }
                    Lcd { visible: !win.taking; text: !Player.audible ? "NO SOUND" : Player.delayMs > 0 ? "SOUND DELAY " + Math.round(Player.delayMs) + " MS" : "MEASURING"; font.pixelSize: 15 * win.u }
                    Lcd { text: "BUSY " + Player.busy + "%   DROPOUTS " + Player.dropouts; font.pixelSize: 12 * win.u; opacity: 0.75 }
                }
            }
            Pill {
                label: win.taking ? "■  Stop" : "●  Record"; lit: win.taking; usable: !Player.loading && !App.busy
                onTapped: {
                    // One tempo for both: a new song takes the one set here, and one that is there already gives its own.
                    if (!win.taking) { if (App.tracks.length === 0) App.tempo = Player.tempo; else Player.tempo = Math.round(App.tempo) }
                    App.recordInstrument(Player.sound, Player.arpPattern, Player.arpSpeed, Player.arpOctaves)
                }
            }
            Pill { label: App.playing ? "❚❚  Stop song" : "▶  Play song"; visible: App.tracks.length > 0 && !win.taking; lit: App.playing; onTapped: App.togglePlay() }
            Pill { label: "Songs"; onTapped: win.songsAsked() }
        }
    }
    SideStrip { id: side; anchors { left: parent.left; top: parent.top; bottom: parent.bottom } width: 18 }
    SideStrip { anchors { right: parent.right; top: parent.top; bottom: parent.bottom } width: 18; rightSide: true }

    // ---- sounds ----
    Item {
        id: middle
        anchors { left: side.right; leftMargin: 12 * win.u; right: parent.right; rightMargin: side.width + 12 * win.u; top: bar.bottom; topMargin: 12 * win.u }
        height: sounds.y + 2 * 56 * win.u + 8 * win.u + 12 * win.u + arp.height       // room for two rows, so the keys stay put from group to group
        Flickable {
            id: groupStrip
            width: parent.width; height: 40 * win.u; contentWidth: groupRow.width; flickableDirection: Flickable.HorizontalFlick; clip: true; boundsBehavior: Flickable.StopAtBounds
            Row {
                id: groupRow
                height: parent.height; spacing: 4 * win.u
                Repeater {
                    model: win.groups
                    Rectangle {
                        readonly property bool on: modelData === win.group
                        width: groupName.width + 24 * win.u; height: 38 * win.u; radius: 8; color: on ? Theme.panel : "transparent"; border.width: on ? 1 : 0; border.color: Theme.accent
                        Label { id: groupName; anchors.centerIn: parent; text: modelData; font.pixelSize: 14 * win.u; font.bold: parent.on; color: parent.on ? Theme.accent : Theme.subText }
                        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: win.group = modelData }
                        Accessible.role: Accessible.PageTab; Accessible.name: modelData; Accessible.checked: on
                    }
                }
            }
        }
        Grid {
            id: sounds
            anchors { top: groupStrip.bottom; topMargin: 8 * win.u } width: parent.width
            spacing: 8 * win.u
            columns: Math.max(2, Math.min(6, Math.floor(width / (135 * win.u))))
            Repeater {
                model: Player.sounds.filter((s) => s.group === win.group)
                Rectangle {
                    readonly property bool on: modelData.id === Player.sound
                    width: (sounds.width - (sounds.columns - 1) * sounds.spacing) / sounds.columns; height: 56 * win.u; radius: 10
                    color: on ? Theme.accent : touchIt.pressed ? Qt.lighter(Theme.panel, 1.5) : Theme.panel
                    border.width: 1; border.color: on ? Qt.darker(Theme.accent, 1.3) : "#28F6EBD0"
                    opacity: on && Player.loading ? 0.6 : 1
                    Column {
                        anchors { left: parent.left; right: parent.right; margins: 10 * win.u; verticalCenter: parent.verticalCenter }
                        Label { width: parent.width; elide: Text.ElideRight; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 10; text: modelData.name; font.bold: true; font.pixelSize: 15 * win.u; color: parent.parent.on ? Theme.accentText : Theme.text }
                        Label { width: parent.width; elide: Text.ElideRight; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 9; text: modelData.about; font.pixelSize: 11.5 * win.u; color: parent.parent.on ? Theme.accentText : Theme.label }
                    }
                    TapHandler { id: touchIt; enabled: !win.taking; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: Player.chooseSound(modelData.id) }
                    Accessible.role: Accessible.RadioButton; Accessible.name: modelData.name; Accessible.checked: on
                }
            }
        }

        // ---- the arpeggiator ----
        Flow {
            id: arp
            anchors.bottom: parent.bottom; width: parent.width
            spacing: 12 * win.u
            Choice { title: "ARPEGGIATOR"; labels: ["Off", "Up", "Down", "Up, down", "Octaves", "Random", "Strum"]; option: 68; current: Player.arpPattern; onPicked: (i) => Player.setArp(i, Player.arpSpeed, Player.arpOctaves) }
            Choice { title: "SPEED"; visible: Player.arpPattern !== 6; dim: Player.arpPattern === 0; labels: ["1/8", "1/8 trip", "1/16", "1/16 trip"]; option: 60; current: Player.arpSpeed; onPicked: (i) => Player.setArp(Player.arpPattern, i, Player.arpOctaves) }
            Choice { title: "OCTAVES"; dim: Player.arpPattern === 0; labels: ["1", "2", "3"]; option: 38; current: Player.arpOctaves - 1; onPicked: (i) => Player.setArp(Player.arpPattern, Player.arpSpeed, i + 1) }
        }
    }

    // ---- the keys ----
    Item {
        id: keyBar
        anchors { left: side.right; right: parent.right; rightMargin: side.width; top: middle.bottom; topMargin: 12 * win.u }
        height: 46 * win.u
        Row {
            anchors { left: parent.left; leftMargin: 12 * win.u } spacing: 8 * win.u
            Pill { label: "◀ Lower"; usable: win.lowest > 12; onTapped: win.shift -= 1 }
            Pill { label: "Higher ▶"; usable: win.lowest + win.octaves * 12 < 108; onTapped: win.shift += 1 }
        }
        Row {
            anchors { right: parent.right; rightMargin: 12 * win.u } spacing: 8 * win.u
            Pill { label: "−"; again: true; onTapped: Player.tempo -= 1 }
            Label { text: Player.tempo + " BPM"; width: 78 * win.u; height: 44 * win.u; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; font.pixelSize: 15 * win.u; font.bold: true }
            Pill { label: "+"; again: true; onTapped: Player.tempo += 1 }
            Pill { label: Player.hold ? "Hold is on" : "Hold"; lit: Player.hold; onTapped: Player.hold = !Player.hold }
        }
    }
    Item {
        id: keysFrame
        anchors { left: side.right; right: parent.right; rightMargin: side.width; top: keyBar.bottom; topMargin: 8 * win.u; bottom: parent.bottom }
        Rectangle { anchors.fill: parent; color: "#0a0d0c" }
        Keyboard { anchors { fill: parent; margins: 4; bottomMargin: 10 } lowest: win.lowest; octaves: win.octaves }
    }

    component Label: Text { color: Theme.text; font.family: Theme.uiFont }
    component Lcd: Text { anchors.horizontalCenter: parent ? parent.horizontalCenter : undefined; color: Theme.lcdText; font.family: Theme.lcdFont }
    component Pill: Rectangle {
        id: pill
        property string label
        property bool lit: false
        property bool usable: true
        property bool again: false            // held down, it repeats
        signal tapped()
        width: Math.max(44 * win.u, name.implicitWidth + 30 * win.u); height: 44 * win.u; radius: 10
        opacity: usable ? 1 : 0.4
        border.width: 1; border.color: lit ? Qt.darker(Theme.accent, 1.3) : "#3a1c0c"
        gradient: Gradient {
            GradientStop { position: 0; color: pill.lit ? Qt.lighter(Theme.accent, 1.15) : Theme.buttonTop }
            GradientStop { position: 1; color: pill.lit ? Theme.accent : Qt.lighter(Theme.buttonBottom, 1.25) }
        }
        scale: area.pressed ? 0.96 : 1
        Text { id: name; anchors.centerIn: parent; text: pill.label; color: Theme.buttonText; font.family: Theme.uiFont; font.pixelSize: 15 * win.u; font.bold: true }
        MouseArea { id: area; anchors.fill: parent; enabled: pill.usable; onClicked: if (!repeat.did) pill.tapped(); onPressed: repeat.did = false }
        Timer { id: repeat; property bool did: false; running: pill.again && area.pressed; interval: did ? 60 : 450; repeat: true; onTriggered: { did = true; pill.tapped() } }
        Accessible.role: Accessible.Button; Accessible.name: label
    }
    component Choice: Column {
        id: choice
        property string title
        property var labels: []
        property int option: 60
        property int current: 0
        property bool dim: false
        signal picked(int index)
        spacing: 5 * win.u; opacity: dim ? 0.5 : 1
        Label { text: choice.title; color: Theme.label; font.pixelSize: 11 * win.u; font.bold: true; font.letterSpacing: 1.3 }
        Rectangle {
            width: row.width + 6; height: 44 * win.u; radius: 10; color: "#59000000"
            Row {
                id: row
                x: 3; y: 3; height: parent.height - 6
                Repeater {
                    model: choice.labels
                    Rectangle {
                        readonly property bool on: index === choice.current
                        width: choice.option * win.u; height: row.height; radius: 8; color: on ? Theme.accent : "transparent"
                        Text { anchors.centerIn: parent; text: modelData; color: parent.on ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: 13 * win.u; font.bold: true }
                        MouseArea { anchors.fill: parent; onClicked: choice.picked(index) }
                        Accessible.role: Accessible.RadioButton; Accessible.name: modelData; Accessible.checked: on
                    }
                }
            }
        }
    }
}
