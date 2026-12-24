// The keyboard, for as many fingers as the screen can feel. Sliding along the keys plays them in turn; lower down on a
// key is harder. It calls Player only when a finger comes to another key, so nothing is slowed by small movements.
import QtQuick
import MusicBrew
import MusicBrew.Backend

Item {
    id: root
    property int lowest: 48               // the C it starts on
    property int whites: 15               // how many white keys fit
    readonly property real keyW: width / whites
    readonly property var whiteSteps: [0, 2, 4, 5, 7, 9, 11]
    readonly property var blackAfter: [0, 1, 3, 4, 5]
    readonly property var held: Player.heldNotes
    property var under: ({})              // finger -> the note it is on
    readonly property real blackH: 0.6

    function pitchAt(x, y) {
        const w = Math.max(0, Math.min(whites - 1, Math.floor(x / keyW))), k = w % 7;
        if (y < height * blackH) {
            const into = x - w * keyW;
            if (into > keyW * 0.68 && w < whites - 1 && blackAfter.indexOf(k) >= 0) return lowest + Math.floor(w / 7) * 12 + whiteSteps[k] + 1;
            if (into < keyW * 0.32 && w > 0 && blackAfter.indexOf((w - 1) % 7) >= 0) return lowest + Math.floor((w - 1) / 7) * 12 + whiteSteps[(w - 1) % 7] + 1;
        }
        return lowest + Math.floor(w / 7) * 12 + whiteSteps[k];
    }
    function put(points) {
        for (let i = 0; i < points.length; ++i) {
            const p = points[i], to = pitchAt(p.x, p.y), was = under[p.pointId];
            if (was === to) continue;
            const black = [1, 3, 6, 8, 10].indexOf(to % 12) >= 0;
            Player.press(to, 0.35 + 0.6 * Math.max(0, Math.min(1, p.y / (black ? height * blackH : height))));
            if (was !== undefined) Player.release(was);          // after the new one, so a lead slides
            under[p.pointId] = to;
        }
    }
    function lift(points) {
        for (let i = 0; i < points.length; ++i) {
            const was = under[points[i].pointId];
            if (was !== undefined) { Player.release(was); delete under[points[i].pointId]; }
        }
    }
    // The keys moved from under the fingers: those notes are let go (Hold keeps them), and a finger that moves plays afresh.
    onLowestChanged: letGo()
    onWhitesChanged: letGo()
    function letGo() { const was = under; under = ({}); for (const finger in was) Player.release(was[finger]) }

    Repeater {
        model: root.whites
        Rectangle {
            readonly property int pitch: root.lowest + Math.floor(index / 7) * 12 + root.whiteSteps[index % 7]
            readonly property bool on: root.held.indexOf(pitch) >= 0
            x: index * root.keyW; width: root.keyW - 2; height: root.height; radius: 6
            gradient: Gradient {
                GradientStop { position: 0; color: on ? Qt.lighter(Theme.accent, 1.1) : "#e4dfd3" }
                GradientStop { position: 0.2; color: on ? Theme.accent : "#f6f3ec" }
                GradientStop { position: 1; color: on ? Theme.accent : "#fbf9f4" }
            }
            Text {
                visible: index % 7 === 0
                anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 8 }
                text: "C" + (Math.floor(parent.pitch / 12) - 1); color: "#90000000"; font.family: Theme.uiFont; font.pixelSize: 13
            }
        }
    }
    Repeater {
        model: root.whites - 1
        Rectangle {
            readonly property int pitch: root.lowest + Math.floor(index / 7) * 12 + root.whiteSteps[index % 7] + 1
            readonly property bool on: root.held.indexOf(pitch) >= 0
            visible: root.blackAfter.indexOf(index % 7) >= 0
            x: (index + 1) * root.keyW - width / 2 - 1; width: root.keyW * 0.6; height: root.height * root.blackH; radius: 5
            gradient: Gradient {
                GradientStop { position: 0; color: on ? Qt.darker(Theme.accent, 1.35) : "#101012" }
                GradientStop { position: 0.9; color: on ? Qt.darker(Theme.accent, 1.15) : "#2c2c30" }
                GradientStop { position: 1; color: on ? Qt.darker(Theme.accent, 1.5) : "#151517" }
            }
        }
    }
    MultiPointTouchArea {
        anchors.fill: parent
        mouseEnabled: true
        minimumTouchPoints: 1; maximumTouchPoints: 10
        onPressed: (points) => root.put(points)
        onUpdated: (points) => root.put(points)
        onReleased: (points) => root.lift(points)
        onCanceled: (points) => root.lift(points)
    }
    Accessible.role: Accessible.Pane; Accessible.name: "Keyboard: press the keys to play"
}
