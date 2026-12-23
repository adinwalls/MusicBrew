// About MusicBrew: what it is, and the people whose work is inside it. The credits that licences
// require are here, and so is the one credit that passes on to the user's own releases.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Item {
    id: root
    anchors.fill: parent
    visible: false
    z: 110
    function open() { visible = true }
    function close() { visible = false; if (parent) parent.forceActiveFocus() }
    Rectangle { anchors.fill: parent; color: "#000000"; opacity: 0.45 }
    MouseArea { anchors.fill: parent; onClicked: root.close() }
    Keys.onEscapePressed: close()

    component Heading: Text { color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.8; topPadding: 6 }
    component Credit: Column {
        property string what: ""
        property string who: ""
        width: parent ? parent.width : 0; spacing: 1
        Text { width: parent.width; wrapMode: Text.WordWrap; text: parent.what; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 13 }
        Text { width: parent.width; wrapMode: Text.WordWrap; text: parent.who; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11 }
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(Math.round(560 * Theme.unit), root.width - 40); height: Math.min(root.height - 60, Math.round(620 * Theme.unit))
        radius: Theme.radius; color: Theme.panel; border.width: 1; border.color: Theme.accent; clip: true
        MouseArea { anchors.fill: parent }
        Text {
            anchors { right: parent.right; top: parent.top; rightMargin: 14; topMargin: 8 } z: 2
            text: "×"; color: Theme.subText; font.pixelSize: 22
            Accessible.role: Accessible.Button; Accessible.name: "Close"
            TapHandler { margin: 8; onTapped: root.close() }
        }
        Flickable {
            id: scroll
            anchors { fill: parent; margins: 20 }
            contentHeight: col.implicitHeight; clip: true; boundsBehavior: Flickable.StopAtBounds
            Column {
                id: col
                width: scroll.width - 10; spacing: 8
                Text { text: "MusicBrew"; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 26; font.bold: true }
                Text { text: "Version " + App.version + "  ·  by Adin Walls"; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 12 }

                Rectangle {      // the one credit that is the user's to give
                    width: parent.width; height: note.implicitHeight + 20; radius: Math.min(Theme.radius, 8)
                    color: Theme.dark ? "#2a2413" : "#FFF3D6"; border.width: 1; border.color: Theme.accent
                    Text {
                        id: note
                        x: 10; y: 10; width: parent.width - 20; wrapMode: Text.WordWrap
                        text: "<b>Releasing music made with the Muldjord or DRS kit?</b> Their licence asks you to include this in the credits: <b>“Drum samples provided by DrumGizmo.org”</b>. The other kits ask for nothing."
                        textFormat: Text.StyledText; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 12
                    }
                }

                Heading { text: "DRUM KITS" }
                Credit { what: "Muldjord and DRS kits"; who: "Drum samples provided by DrumGizmo.org. MuldjordKit 3.0 by Lars Muldjord; DRSKit 2.1 by Deva and Lars Muldjord with DRSDrums. Creative Commons Attribution 4.0, adapted (mixed down and trimmed) for MusicBrew." }
                Credit { what: "Big Rusty, Swirly and Unruly kits"; who: "Karoryfer Samples. Public domain (CC0)." }
                Credit { what: "The Piano"; who: "Salamander Grand Piano V3 by Alexander Holm. Creative Commons Attribution 3.0, adapted (fewer samples, shortened) for MusicBrew." }
                Credit { what: "The Bass"; who: "Growlybass by Karoryfer Samples. Public domain (CC0)." }
                Credit { what: "Electric pianos, Lo-fi keys, Electric piano cloud, Everything on tape, FM keys, FM electric piano"; who: "Based on jRhodes3d by Jeffrey Learman, github.com/sfzinstruments/jlearman.jRhodes3d. Creative Commons Attribution 4.0, adapted (fewer samples, shortened, evened out) for MusicBrew." }
                Credit { what: "Upright and Felt pianos, Bright 80s grand, the organs and recorders, mallets, bells, glasses, Tenor sax"; who: "Versilian Community Sample Library, by Versilian Studios and contributors. Public domain (CC0)." }
                Credit { what: "Strings, horns, harp and flute, also in the pads"; who: "VSCO 2 Community Edition by Versilian Studios. Public domain (CC0)." }
                Credit { what: "The synths"; who: "Made for MusicBrew with open-source synth voices by Emilie Gillet (MIT licence), and with the instruments above layered inside." }
                Credit { what: "Upright bass, also in the synth basses"; who: "Meatbass by Karoryfer Samples. Public domain (CC0)." }
                Credit { what: "Virtuosity kit, shaker, cabasa and tambourine"; who: "Versilian Studios, Virtuosity Drums. Public domain (CC0)." }
                Credit { what: "808 kit"; who: "Synthesised for MusicBrew." }

                Heading { text: "THE DRUMMERS" }
                Credit { what: "The drummers' grooves"; who: "Built from the Groove MIDI Dataset by Google LLC (Magenta): Gillick, Roberts, Engel, Eck and Bamman, “Learning to Groove with Inverse Sequence Transformations”, 2019. Creative Commons Attribution 4.0, selected and adapted for MusicBrew." }

                Heading { text: "THE CHORDS" }
                Credit { what: "Ready-made chords"; who: "From free-midi-chords by Ludovic Drolez. MIT licence." }

                Heading { text: "SOUND" }
                Credit { what: "Console, tape, Drive, compressor, and the reverbs in SpaceBrew"; who: "Airwindows by Chris Johnson. MIT licence." }
                Credit { what: "Lining up vocal doubles"; who: "Signalsmith Stretch by Geraint Luff, Signalsmith Audio. MIT licence." }
                Credit { what: "SpaceBrew, VoxBrew, LevelBrew and TuneBrew"; who: "Adin Walls." }

                Heading { text: "LOOK" }
                Credit { what: "Lettering"; who: "Red Hat Display by the Red Hat Project Authors; Share Tech Mono by Carrois Type Design. SIL Open Font License." }
                Credit { what: "Ash and copper"; who: "Photographs from Poly Haven (Ash Veneer) and ambientCG (Metal 058 A). Public domain (CC0)." }

                Heading { text: "UNDERNEATH" }
                Credit { visible: App.tablet; what: "Qt 6, OpenSSL, libsamplerate, stb_vorbis, dr_wav, dr_flac, dr_mp3 and miniz"; who: "The Qt Company (LGPL 3); the OpenSSL Project (Apache 2.0); Erik de Castro Lopo (BSD); Sean Barrett (MIT); David Reid (MIT No Attribution); Rich Geldreich, RAD Game Tools and Valve Software (MIT)." }
                Credit { visible: !App.tablet; what: "Qt 6, PipeWire, libsndfile and libsamplerate"; who: "The Qt Company (LGPL 3), the PipeWire authors (MIT), Erik de Castro Lopo and others (LGPL 2.1 and BSD). Used as separate libraries on your system." }
                Text { width: parent.width; wrapMode: Text.WordWrap; topPadding: 6; text: "The full list, with where each piece lives and its licence text, is in THIRD_PARTY.md."; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11 }
            }
        }
        Rectangle {      // scroll bar
            visible: scroll.contentHeight > scroll.height
            anchors { right: parent.right; rightMargin: 6 } width: 4; radius: 2; color: Theme.accent; opacity: 0.6
            y: 20 + scroll.contentY / scroll.contentHeight * scroll.height; height: Math.max(24, scroll.height * scroll.height / scroll.contentHeight)
        }
    }
}
