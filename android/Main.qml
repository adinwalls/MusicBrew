// MusicBrew for Android: an instrument to play. Sounds at the top, the arpeggiator under them, the keys below.
import QtQuick
import QtQuick.Window
import MusicBrew
import MusicBrew.Backend

Window {
    id: win
    visible: true
    visibility: Qt.platform.os === "android" ? Window.FullScreen : Window.Windowed
    width: 1100; height: 690
    color: Theme.window
    title: "MusicBrew"
    readonly property bool tall: height > width                       // a phone or tablet held upright
    readonly property real u: Math.max(0.72, Math.min(1.25, Math.min(width / 1000, height / (tall ? 1000 : 620))))
    readonly property var current: { const all = App.sounds; for (let i = 0; i < all.length; ++i) if (all[i].id === App.sound) return all[i]; return null }
    property int shift: 0
    property bool info: false
    readonly property int octaves: Math.max(1, Math.min(5, Math.floor(keysFrame.width / (7 * 52 * Math.min(u, 1)))))
    readonly property int lowest: Math.max(12, Math.min(108 - octaves * 12, start + shift * 12))
    // The list says where a five-octave keyboard starts. Fewer keys fit here, so the pianos and pads start in the middle.
    readonly property int start: !current ? 48 : current.low === 36 && octaves < 4 ? 48 : current.low
    onCurrentChanged: shift = 0

    // ---- the bar ----
    Rectangle {
        id: bar
        width: parent.width; height: 58 * win.u
        gradient: Gradient { GradientStop { position: 0; color: Theme.barTop } GradientStop { position: 1; color: Theme.barBottom } }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 2; color: "#60000000" }
        Column {
            anchors { left: parent.left; leftMargin: side.width + 14 * win.u; verticalCenter: parent.verticalCenter }
            Label { text: "MusicBrew"; font.pixelSize: 20 * win.u; font.bold: true }
            Label { text: App.problem !== "" ? App.problem : App.loading ? "Loading…" : win.current ? win.current.name : ""; font.pixelSize: 13 * win.u; color: Theme.subText }
        }
        Row {
            anchors { right: parent.right; rightMargin: side.width + 14 * win.u; verticalCenter: parent.verticalCenter }
            spacing: 10 * win.u
            Rectangle {       // how the sound is doing, like the song display on the desktop
                width: 218 * win.u; height: 44 * win.u; radius: 8; color: Theme.lcd; border.width: 1; border.color: "#000000"
                visible: win.width > 560
                Column {
                    anchors.centerIn: parent
                    Lcd { text: !App.audible ? "NO SOUND" : App.delayMs > 0 ? "SOUND DELAY " + Math.round(App.delayMs) + " MS" : "MEASURING"; font.pixelSize: 15 * win.u }
                    Lcd { text: "BUSY " + App.busy + "%   DROPOUTS " + App.dropouts; font.pixelSize: 12 * win.u; opacity: 0.75 }
                }
            }
            Pill { label: updates.state === "available" ? "Update" : "About"; lit: updates.state === "available"; onTapped: win.info = true }
        }
    }
    SideStrip { id: side; anchors { left: parent.left; top: parent.top; bottom: parent.bottom } width: 18 }
    SideStrip { anchors { right: parent.right; top: parent.top; bottom: parent.bottom } width: 18; rightSide: true }

    // ---- sounds ----
    Item {
        id: middle
        anchors { left: side.right; leftMargin: 12 * win.u; right: parent.right; rightMargin: side.width + 12 * win.u; top: bar.bottom; topMargin: 12 * win.u }
        height: sounds.height + 12 * win.u + arp.height
        Grid {
            id: sounds
            width: parent.width
            spacing: 8 * win.u
            columns: Math.max(2, Math.min(6, Math.floor(width / (135 * win.u))))
            Repeater {
                model: App.sounds
                Rectangle {
                    readonly property bool on: modelData.id === App.sound
                    width: (sounds.width - (sounds.columns - 1) * sounds.spacing) / sounds.columns; height: 56 * win.u; radius: 10
                    color: on ? Theme.accent : touchIt.pressed ? Qt.lighter(Theme.panel, 1.5) : Theme.panel
                    border.width: 1; border.color: on ? Qt.darker(Theme.accent, 1.3) : "#28F6EBD0"
                    opacity: on && App.loading ? 0.6 : 1
                    Column {
                        anchors { left: parent.left; right: parent.right; margins: 10 * win.u; verticalCenter: parent.verticalCenter }
                        Label { width: parent.width; elide: Text.ElideRight; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 10; text: modelData.name; font.bold: true; font.pixelSize: 15 * win.u; color: parent.parent.on ? Theme.accentText : Theme.text }
                        Label { width: parent.width; elide: Text.ElideRight; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 9; text: modelData.about; font.pixelSize: 11.5 * win.u; color: parent.parent.on ? Theme.accentText : Theme.label }
                    }
                    TapHandler { id: touchIt; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: App.chooseSound(modelData.id) }
                    Accessible.role: Accessible.RadioButton; Accessible.name: modelData.name; Accessible.checked: on
                }
            }
        }

        // ---- the arpeggiator ----
        Flow {
            id: arp
            anchors { top: sounds.bottom; topMargin: 12 * win.u } width: parent.width
            spacing: 12 * win.u
            Choice { title: "ARPEGGIATOR"; labels: ["Off", "Up", "Down", "Up, down", "Octaves", "Random", "Strum"]; option: 68; current: App.arpPattern; onPicked: (i) => App.setArp(i, App.arpSpeed, App.arpOctaves) }
            Choice { title: "SPEED"; visible: App.arpPattern !== 6; dim: App.arpPattern === 0; labels: ["1/8", "1/8 trip", "1/16", "1/16 trip"]; option: 60; current: App.arpSpeed; onPicked: (i) => App.setArp(App.arpPattern, i, App.arpOctaves) }
            Choice { title: "OCTAVES"; dim: App.arpPattern === 0; labels: ["1", "2", "3"]; option: 38; current: App.arpOctaves - 1; onPicked: (i) => App.setArp(App.arpPattern, App.arpSpeed, i + 1) }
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
            Pill { label: "−"; again: true; onTapped: App.tempo -= 1 }
            Label { text: App.tempo + " BPM"; width: 78 * win.u; height: 44 * win.u; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; font.pixelSize: 15 * win.u; font.bold: true }
            Pill { label: "+"; again: true; onTapped: App.tempo += 1 }
            Pill { label: App.hold ? "Hold is on" : "Hold"; lit: App.hold; onTapped: App.hold = !App.hold }
        }
    }
    Item {
        id: keysFrame
        anchors { left: side.right; right: parent.right; rightMargin: side.width; top: keyBar.bottom; topMargin: 8 * win.u; bottom: parent.bottom }
        Rectangle { anchors.fill: parent; color: "#0a0d0c" }
        Keyboard { anchors { fill: parent; margins: 4; bottomMargin: 10 } lowest: win.lowest; octaves: win.octaves }
    }

    // ---- about, updates and credits ----
    Rectangle {
        anchors.fill: parent; visible: win.info; color: "#C0000000"; z: 10
        MouseArea { anchors.fill: parent; onClicked: win.info = false }
        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 40, 640 * win.u); height: Math.min(parent.height - 40, words.height + 44 * win.u)
            radius: 14; color: Theme.panel; border.width: 1; border.color: Theme.accent
            MouseArea { anchors.fill: parent }
            Flickable {
                anchors { fill: parent; margins: 22 * win.u } contentHeight: words.height; clip: true
                Column {
                    id: words
                    width: parent.width; spacing: 12 * win.u
                    Label { text: "MusicBrew for Android, test build " + appVersion; font.pixelSize: 20 * win.u; font.bold: true; width: parent.width; wrapMode: Text.Wrap }
                    Label { text: updates.message !== "" ? updates.message : "This build is an instrument to play. Songs come next."; width: parent.width; wrapMode: Text.Wrap; font.pixelSize: 15 * win.u }
                    Rectangle {
                        visible: updates.state === "downloading"; width: parent.width; height: 6; radius: 3; color: Theme.knobTrack
                        Rectangle { width: parent.width * updates.progress; height: parent.height; radius: 3; color: Theme.accent }
                    }
                    Row {
                        spacing: 10 * win.u
                        Pill { visible: updates.state === "available"; lit: true; label: "Update"; onTapped: updates.install() }
                        Pill { visible: ["available", "downloading", "checking"].indexOf(updates.state) < 0; label: "Look for updates"; onTapped: updates.check(false) }
                        Pill { label: "Close"; onTapped: win.info = false }
                    }
                    Label {
                        width: parent.width; wrapMode: Text.Wrap; font.pixelSize: 12.5 * win.u; color: Theme.subText
                        text: "Sounds: Electric piano is based on jRhodes3d by Jeffrey Learman, github.com/sfzinstruments/jlearman.jRhodes3d, Creative Commons Attribution 4.0 (creativecommons.org/licenses/by/4.0), adapted for MusicBrew. "
                            + "The other recordings are from the Versilian Community Sample Library, VSCO 2 Community Edition and Karoryfer's Meatbass, public domain (CC0). "
                            + "The synths were made with open-source synth voices by Emilie Gillet (MIT licence). "
                            + "Reverbs: Airwindows by Chris Johnson (MIT licence). Ogg Vorbis reading: stb_vorbis by Sean Barrett. "
                            + "Lettering: Red Hat Display and Share Tech Mono (SIL Open Font License). Built with Qt (LGPL 3)."
                    }
                }
            }
        }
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
