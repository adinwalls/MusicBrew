// A 12-segment LED level meter. `level` is a linear peak (0..1).
import QtQuick
import MusicBrew

Row {
    id: root
    property real level: 0
    readonly property int lit: level <= 0.0001 ? 0 : Math.max(0, Math.min(12, Math.round((20 * Math.log(level) / Math.LN10 + 42) / 3.5)))
    spacing: 2
    Repeater {
        model: 12
        Rectangle {
            width: 5; height: 8 + index * 2.2; radius: 1
            anchors.bottom: parent.bottom
            color: index < root.lit ? (index > 9 ? "#FF5A4D" : index > 7 ? "#FFC247" : "#58D68D") : Theme.meterOff
            border.width: index < root.lit ? 0 : 1; border.color: Theme.dark ? "#22000000" : "#14000000"
        }
    }
}
