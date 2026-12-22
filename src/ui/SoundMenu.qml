// The list of MusicBrew's own sounds, over the song and above the keyboard. The keyboard below stays free, so a sound
// can be tried at once: the list stays open until a click beside it, Esc, or the sound's button again.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Item {
    id: root
    property bool shown: false
    signal closed()
    visible: shown
    z: 90
    readonly property var synthGroups: ["Synth basses", "Synth keys and plucks", "Synth pads", "Strum plates", "Leads", "Pads"]
    property bool synths: false        // which half of the list shows: made from recordings, or synths
    onShownChanged: if (shown) { var all = App.instrumentSounds; for (var i = 0; i < all.length; ++i) if (all[i].id === App.instrumentSound) synths = isSynth(all[i]) }
    function isSynth(s) { return s.id === "pad" || (s.group !== "Pads" && synthGroups.indexOf(s.group) >= 0) }
    // [{ name, sounds }], in the order of the list
    readonly property var groups: {
        var out = [], all = App.instrumentSounds;
        for (var i = 0; i < all.length; ++i) {
            if (isSynth(all[i]) !== synths) continue;
            if (out.length === 0 || out[out.length - 1].name !== all[i].group) out.push({ name: all[i].group, sounds: [] });
            out[out.length - 1].sounds.push(all[i]);
        }
        return out;
    }
    readonly property int rowH: Math.round(30 * Theme.unit)
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onPressed: root.closed(); onWheel: (w) => w.accepted = true }
    Rectangle {
        id: panel
        anchors { left: parent.left; leftMargin: 14; bottom: parent.bottom; bottomMargin: 8 }
        readonly property int columns: Math.max(1, Math.min(5, Math.floor((root.width - 44) / 220)))
        width: columns * 220 + 16
        height: Math.min(root.height - 16, body.childrenRect.height + 20 + (corner ? 0 : which.height + 8))
        readonly property bool corner: columns === 5      // room for the switch under the last, short column
        radius: Math.min(Theme.radius, 8); color: Theme.panel; border.width: 1; border.color: Theme.border
        MouseArea { anchors.fill: parent }
        Segment { id: which; z: 1; x: panel.corner ? panel.width - width - 10 : 10; y: panel.corner ? panel.height - height - 11 : 10; labels: ["Recorded", "Synths"]; optionWidth: 92; current: root.synths ? 1 : 0; onPicked: (i) => root.synths = i === 1 }
        Flickable {
            anchors { fill: parent; margins: 10; topMargin: panel.corner ? 10 : which.height + 18 }
            contentHeight: body.childrenRect.height; clip: true; boundsBehavior: Flickable.StopAtBounds
            Item {
                id: body
                width: parent.width
                Row {
                    // Each group goes into the column that is shortest so far.
                    readonly property var split: {
                        var cols = [], tall = [];
                        for (var c = 0; c < panel.columns; ++c) { cols.push([]); tall.push(0) }
                        for (var g = 0; g < root.groups.length; ++g) {
                            var at = 0;
                            for (c = 1; c < cols.length; ++c) if (tall[c] < tall[at]) at = c;
                            cols[at].push(root.groups[g]); tall[at] += root.groups[g].sounds.length + 1;
                        }
                        return cols;
                    }
                    Repeater {
                        model: parent.split
                        Column {
                            width: 220
                            Repeater {
                                model: modelData
                                Column {
                                    width: 212; bottomPadding: 8
                                    Text { text: modelData.name.toUpperCase(); color: Theme.label; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.2; leftPadding: 8; bottomPadding: 3 }
                                    Repeater {
                                        model: modelData.sounds
                                        Rectangle {
                                            readonly property bool now: App.instrumentSound === modelData.id
                                            width: 212; height: root.rowH; radius: 5
                                            color: now ? Theme.accent : hover.hovered ? (Theme.dark ? "#22ffffff" : "#18000000") : "transparent"
                                            Accessible.role: Accessible.Button; Accessible.name: modelData.name + ". " + modelData.about
                                            Column {
                                                x: 8; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 12
                                                Text { width: parent.width; elide: Text.ElideRight; text: modelData.name; color: now ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: true }
                                                Text { width: parent.width; elide: Text.ElideRight; text: modelData.about; color: now ? Theme.accentText : Theme.subText; font.family: Theme.uiFont; font.pixelSize: 10 }
                                            }
                                            HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                                            TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: App.chooseSound(modelData.id) }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
