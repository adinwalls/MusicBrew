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
    // Each of these is unpacked once here, not again by every knob that reads it.
    readonly property var specs: unpacked(App.effectSpecs)
    readonly property var values: has ? unpacked(fx.values) : []
    function unpacked(list) { const out = []; for (let i = 0; i < list.length; ++i) out.push(list[i]); return out }
    readonly property var track: App.selectedTrack >= 0 && App.selectedTrack < Song.tracks.length ? Song.tracks[App.selectedTrack] : null
    function val(i) { return has ? values[i] : 0 }
    // The rack: which effects the track has, and which one's controls are showing.
    readonly property var rackList: { const out = unpacked(App.rack); for (const e of out) e.knobs = unpacked(e.knobs); return out }
    readonly property var curve: { const c = App.levelCurve; return { seconds: c.seconds || 0, level: unpacked(c.level || []), ride: unpacked(c.ride || []) } }
    readonly property var rackValues: { const from = App.rackValues, out = {}; for (const type in from) out[type] = unpacked(from[type]); return out }
    function now(type, knob, otherwise) { const v = rackValues[type]; return v !== undefined && knob < v.length ? v[knob] : otherwise }
    property string picked: "voxbrew"
    function slot(type) { for (var i = 0; i < rackList.length; ++i) if (rackList[i].type === type) return rackList[i]; return ({ present: false, enabled: false, knobs: [] }) }
    readonly property string open: {
        if (slot(picked).present) return picked;
        for (var i = 0; i < rackList.length; ++i) if (rackList[i].present) return rackList[i].type;
        return "";
    }
    readonly property var slotColours: ({ levelbrew: ["#2f8f6a", "#1c5a43"], tunebrew: ["#8a5fd0", "#5a3a96"], spacebrew: ["#2f9aa8", "#1b616b"], eq: ["#b8a23a", "#7a6a1e"], voxbrew: ["#3F7FD6", "#2c5fa8"], compressor: ["#c9772f", "#8a4a16"], amp: ["#b5483a", "#74261d"] })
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
        Text { x: 6; anchors.verticalCenter: parent.verticalCenter; text: "◄"; color: Theme.lcdText; font.pixelSize: 9; TapHandler { margin: 8; onTapped: st.step(-1) } }
        Text { anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } text: "►"; color: Theme.lcdText; font.pixelSize: 9; TapHandler { margin: 8; onTapped: st.step(1) } }
        WheelHandler { acceptedDevices: PointerDevice.AllDevices; onWheel: (ev) => st.step(ev.angleDelta.y > 0 ? 1 : -1) }
    }
    // A knob of LevelBrew or the compressor.
    component K: MiniKnob {
        property string fxType: ""
        property int k: 0
        readonly property var s: root.slot(fxType).knobs[k] || ({ name: "", min: 0, max: 1, def: 0, unit: "" })
        readonly property real now: root.now(fxType, k, s.def)
        width: Math.round(58 * Math.min(root.u, 1.15)); labelSize: 10
        label: s.name; defaultValue: (s.def - s.min) / (s.max - s.min)
        value: (now - s.min) / (s.max - s.min)
        valueText: s.unit === "Hz" && now <= s.min + 1 ? "Off" : (s.unit === "dB" && now > 0 ? "+" : "") + (s.unit === "s" ? now.toFixed(2) : s.unit === "dB" ? now.toFixed(1) : Math.round(now)) + " " + s.unit
        onMoved: (n) => App.setRackKnob(fxType, k, s.min + n * (s.max - s.min))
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
        Rectangle { id: dot; anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8; radius: 4; color: Theme.trackColor(Song.tracks, App.selectedTrack) }
        Text { id: title; anchors { left: dot.right; leftMargin: 10; verticalCenter: parent.verticalCenter } text: "EFFECTS"; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 13; font.bold: true; font.letterSpacing: 2 }
        Text { id: trackName; anchors { left: title.right; leftMargin: 14; verticalCenter: parent.verticalCenter } text: root.track ? root.track.name : ""; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 12 }
        // Doubles: a vocal gets a button that adds a second take under it; a double shows how tightly it follows its lead.
        Rectangle {
            id: addDoubleButton
            visible: !!root.track && !root.track.double && !root.track.instrument
            anchors { left: trackName.right; leftMargin: 18; verticalCenter: parent.verticalCenter }
            height: Math.round(24 * root.u); width: addDoubleText.width + 22; radius: 6; color: "transparent"; border.width: 1; border.color: Theme.border
            Accessible.role: Accessible.Button; Accessible.name: "Add a double of this track"
            Text { id: addDoubleText; anchors.centerIn: parent; text: "+ Double"; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true }
            TapHandler { onTapped: App.addDouble() }
        }
        // Follow tempo: on, the track's audio keeps its place in the bars when the BPM changes (same pitch, new speed).
        // Recordings made in the song start with it on; files brought in start with it off.
        Rectangle {
            readonly property bool on: !!root.track && !!root.track.followsTempo
            visible: !!root.track && !root.track.double && !!root.track.audio
            anchors { left: addDoubleButton.right; leftMargin: 8; verticalCenter: parent.verticalCenter }
            height: Math.round(24 * root.u); width: followText.width + 22; radius: 6
            color: on ? Theme.accent : "transparent"; border.width: 1; border.color: on ? Qt.darker(Theme.accent, 1.3) : Theme.border
            Accessible.role: Accessible.CheckBox; Accessible.name: "Follow tempo"; Accessible.checked: on
            Text { id: followText; anchors.centerIn: parent; text: "Follow tempo"; color: parent.on ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true }
            TapHandler { onTapped: App.setFollowsTempo(!parent.on) }
        }
        Row {
            visible: !!root.track && !!root.track.double
            anchors { left: trackName.right; leftMargin: 18; verticalCenter: parent.verticalCenter }
            spacing: 8
            Text { anchors.verticalCenter: parent.verticalCenter; text: "follows “" + (root.track ? root.track.lead : "") + "”"; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11 }
            Rectangle {
                height: Math.round(26 * root.u); width: syncRow.width + 4; radius: 7
                color: Theme.dark ? "#59000000" : "#24000000"; border.width: 1; border.color: Theme.dark ? "#30000000" : "#18000000"
                Row {
                    id: syncRow; x: 2; anchors.verticalCenter: parent.verticalCenter
                    Repeater {
                        model: ["Off", "Loose", "Tight", "Locked"]
                        Rectangle {
                            readonly property bool on: !!root.track && root.track.sync === index
                            width: Math.round(54 * root.u); height: Math.round(22 * root.u); radius: 5
                            color: on ? Theme.accent : "transparent"
                            Accessible.role: Accessible.RadioButton; Accessible.name: "Sync " + modelData; Accessible.checked: on
                            Text { anchors.centerIn: parent; text: modelData; color: parent.on ? Theme.accentText : Theme.text; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: parent.on }
                            TapHandler { onTapped: App.setDoubleSync(index) }
                        }
                    }
                }
            }
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                height: Math.round(24 * root.u); width: moreDoubleText.width + 22; radius: 6; color: "transparent"; border.width: 1; border.color: Theme.border
                Accessible.role: Accessible.Button; Accessible.name: "Add another double of the same lead"
                Text { id: moreDoubleText; anchors.centerIn: parent; text: "+ Double"; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 11; font.bold: true }
                TapHandler { onTapped: App.addDouble() }
            }
        }
        PluginStrip {   // other people's plugins on this track, after its own effects
            target: 0
            anchors { right: readout.visible ? readout.left : parent.right; rightMargin: readout.visible ? 12 : 0; verticalCenter: parent.verticalCenter }
        }
        Rectangle {   // what the effect hears and sings
            id: readout
            visible: root.open === "voxbrew" || root.open === "tunebrew"
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            height: Math.round(28 * root.u); width: Math.round(330 * Math.min(root.u, 1.1)); radius: 6; color: Theme.lcd; border.width: 1; border.color: Theme.border
            Text { anchors { fill: parent; leftMargin: 10; rightMargin: 10 } verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight; text: root.open === "tunebrew" ? App.tuneReadout : App.effectReadout; color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: Math.round(13 * root.u) }
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border; opacity: 0.6 }
    }

    Row {
        id: cols
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; leftMargin: 16; rightMargin: 16; topMargin: 10; bottomMargin: 12 }
        spacing: 10

        // ---------------- the rack: this track's effects, top to bottom in the order the sound passes ----------------
        Column {
            id: rack
            width: Math.round(140 * Math.min(root.u, 1.1)); spacing: 2
            Repeater {
                model: 7
                Rectangle {
                    id: slotBox
                    readonly property var e: root.rackList[index] || ({ type: "", name: "", role: "", present: false, enabled: false })
                    readonly property var tint: root.slotColours[e.type] || ["#555555", "#333333"]
                    width: rack.width; height: Math.floor((cols.height - 15) / 7); radius: Math.min(Theme.radius, 8)
                    color: "transparent"
                    border.width: e.present ? (root.open === e.type ? 2 : 1) : 1
                    border.color: e.present && root.open === e.type ? Theme.accent : Theme.border
                    Rectangle {
                        visible: slotBox.e.present; anchors { fill: parent; margins: slotBox.border.width } radius: parent.radius - 1
                        opacity: slotBox.e.enabled ? 1 : 0.5
                        gradient: Gradient { GradientStop { position: 0; color: Theme.dark ? Qt.darker(slotBox.tint[0], 1.5) : slotBox.tint[0] } GradientStop { position: 1; color: Theme.dark ? Qt.darker(slotBox.tint[1], 1.5) : slotBox.tint[1] } }
                    }
                    Accessible.role: Accessible.Button; Accessible.name: e.present ? "Show " + e.name : "Add " + e.name
                    TapHandler { onTapped: slotBox.e.present ? root.picked = slotBox.e.type : (App.addEffect(slotBox.e.type), root.picked = slotBox.e.type) }
                    Text { visible: !slotBox.e.present; anchors.centerIn: parent; text: "+ " + slotBox.e.name; color: Theme.text; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: true }
                    Column {
                        visible: slotBox.e.present; x: 9; anchors.verticalCenter: parent.verticalCenter
                        Text { text: slotBox.e.name; color: "#ffffff"; font.family: Theme.uiFont; font.pixelSize: slotBox.height >= 40 ? 13 : slotBox.height >= 25 ? 12 : 11; font.bold: true }
                        Text { visible: slotBox.height >= 40; text: slotBox.e.role; color: "#e6eef0"; opacity: 0.85; font.family: Theme.uiFont; font.pixelSize: 9 }
                    }
                    Rectangle {   // power lamp
                        visible: slotBox.e.present
                        anchors { right: parent.right; rightMargin: 28; verticalCenter: parent.verticalCenter } width: 13; height: 13; radius: 6.5
                        color: slotBox.e.enabled ? "#58D68D" : "#3a2a1c"; border.width: 1; border.color: "#000000"
                        Accessible.role: Accessible.CheckBox; Accessible.name: slotBox.e.name + " on"; Accessible.checked: !!slotBox.e.enabled
                        TapHandler { margin: 6; onTapped: App.setEffectEnabled(slotBox.e.type, !slotBox.e.enabled) }
                    }
                    Text {
                        visible: slotBox.e.present
                        anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter } text: "×"; color: "#ffffff"; font.pixelSize: 16
                        Accessible.role: Accessible.Button; Accessible.name: "Remove " + slotBox.e.name
                        TapHandler { margin: 6; onTapped: App.removeEffect(slotBox.e.type) }
                    }
                }
            }
        }

        // ---------------- LevelBrew's panel ----------------
        Row {
            visible: root.open === "levelbrew"
            width: cols.width - rack.width - cols.spacing; height: parent.height; spacing: 6
            opacity: root.slot("levelbrew").enabled ? 1 : 0.45
            Module {
                id: rideKnobs
                title: "RIDE"; width: rideRow.width + 20
                Row { id: rideRow; spacing: 2; K { fxType: "levelbrew"; k: 0 } K { fxType: "levelbrew"; k: 1 } K { fxType: "levelbrew"; k: 2 } K { fxType: "levelbrew"; k: 3; tint: "#3FA9D6" } }
            }
            Module {
                title: "THE TAKE  ·  grey: how loud it was sung   ·   line: what LevelBrew does to it"
                width: parent.width - rideKnobs.width - rideNow.width - 12
                Rectangle {
                    anchors.fill: parent; radius: 6; color: Theme.lcd; border.width: 1; border.color: "#000000"; clip: true
                    Canvas {
                        id: rideView
                        anchors { fill: parent; margins: 3 }
                        property var c: root.curve
                        onCChanged: requestPaint()
                        onWidthChanged: requestPaint()
                        onHeightChanged: requestPaint()
                        onPaint: {
                            var g = getContext("2d"); g.clearRect(0, 0, width, height);
                            var lv = c.level || [], rd = c.ride || [], n = lv.length, mid = height / 2;
                            if (n < 2) return;
                            var step = width / n;
                            g.fillStyle = "rgba(255,255,255,0.22)";
                            for (var i = 0; i < n; ++i) { var h = Math.max(0, Math.min(1, (lv[i] + 60) / 60)) * height; g.fillRect(i * step, height - h, Math.max(1, step - 0.5), h); }
                            g.strokeStyle = "rgba(255,255,255,0.25)"; g.lineWidth = 1; g.beginPath(); g.moveTo(0, mid); g.lineTo(width, mid); g.stroke();
                            g.strokeStyle = Theme.accent; g.lineWidth = 2; g.beginPath();
                            for (var j = 0; j < n; ++j) { var y = mid - Math.max(-18, Math.min(18, rd[j])) / 18 * (mid - 3); if (j === 0) g.moveTo(0, y); else g.lineTo((j + 0.5) * step, y); }
                            g.stroke();
                        }
                    }
                    Rectangle {   // playhead
                        visible: (root.curve.seconds || 0) > 0
                        x: 3 + (parent.width - 6) * Math.min(1, App.positionBeats / Math.max(1, App.songBeats)); width: 1; height: parent.height; color: "#ffffff"; opacity: 0.8
                    }
                    Text { visible: (root.curve.level || []).length === 0; anchors.centerIn: parent; text: "Record or drop a take on this track"; color: Theme.lcdText; opacity: 0.7; font.family: Theme.lcdFont; font.pixelSize: 12 }
                }
            }
            Module {
                id: rideNow
                title: "NOW"; width: Math.round(86 * root.u)
                Text {
                    anchors.centerIn: parent
                    text: (App.rideDb >= 0.05 ? "+" : "") + App.rideDb.toFixed(1) + "\ndB"; horizontalAlignment: Text.AlignHCenter
                    color: Math.abs(App.rideDb) < 0.05 ? Theme.subText : App.rideDb > 0 ? "#58D68D" : "#E0A72E"; font.family: Theme.lcdFont; font.pixelSize: Math.round(18 * root.u)
                }
            }
        }

        // ---------------- TuneBrew's panel ----------------
        Row {
            id: tunePanel
            readonly property bool robot: root.now("tunebrew", 6, 1) < 0.5     // TuneBrew's Classic mode
            visible: root.open === "tunebrew"
            width: cols.width - rack.width - cols.spacing; height: parent.height; spacing: 6
            opacity: root.slot("tunebrew").enabled ? 1 : 0.45
            Module {   // the one knob: it turns all the others, gentle to hard
                id: tuneBig
                title: "TUNE"; width: Math.round(96 * root.u)
                readonly property real now: root.now("tunebrew", 10, 50)
                Knob {
                    anchors.centerIn: parent; anchors.verticalCenterOffset: -4
                    size: Math.round(46 * root.u); label: ""; from: 0; to: 100; value: tuneBig.now; defaultValue: 50
                    valueText: tuneBig.now < 20 ? "Gentle" : tuneBig.now < 62 ? "Natural" : tuneBig.now < 88 ? "Firm" : "Hard"
                    Accessible.name: "Tune: how strongly the voice is tuned"
                    onMoved: (v) => App.setRackKnob("tunebrew", 10, v)
                }
            }
            Module {
                title: "HOW HARD"; width: tuneRow.width + 20
                Row { id: tuneRow; spacing: 2; K { fxType: "tunebrew"; k: 0; tint: "#B48CFF" } K { fxType: "tunebrew"; k: 1; tint: "#B48CFF" } K { fxType: "tunebrew"; k: 9; tint: "#FF5A4D" } }
            }
            Module {
                title: "KEEP IT HUMAN"; width: humanRow.width + 20; opacity: tunePanel.robot ? 0.4 : 1
                Row { id: humanRow; spacing: 2; K { fxType: "tunebrew"; k: 2 } K { fxType: "tunebrew"; k: 3 } K { fxType: "tunebrew"; k: 4 } K { fxType: "tunebrew"; k: 5 } }
            }
            Module {
                title: "ROBOT"; width: Math.round(230 * Math.min(root.u, 1.1))
                Column {
                    anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter } spacing: 7
                    Lamp { text: "Robot"; on: tunePanel.robot; onToggled: App.setRackKnob("tunebrew", 6, tunePanel.robot ? 1 : 0) }
                    Text {
                        width: parent.width; wrapMode: Text.WordWrap
                        text: tunePanel.robot ? "On: the voice steps from note to note, the stair-step sound. Tune sets how fast; the Keep it human knobs are bypassed."
                              : (App.songKey.length > 0 ? "Tunes to the song's key: " + App.songKey + ". K tries the next likely key." : "No song key yet: tunes to the nearest semitone.")
                                + " Turn Tune and watch the other knobs move."
                        color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 10
                    }
                }
            }
        }

        // ---------------- SpaceBrew's panel ----------------
        Row {
            id: spacePanel
            visible: root.open === "spacebrew"
            width: cols.width - rack.width - cols.spacing; height: parent.height; spacing: 6
            opacity: root.slot("spacebrew").enabled ? 1 : 0.45
            function v(i) { return root.now("spacebrew", i, 0) }
            readonly property int preset: Math.max(0, Math.min(App.spacePresets.length - 1, Math.round(v(0))))
            Module {
                title: "SPACE"; width: Math.round(330 * Math.min(root.u, 1.1))
                Column {
                    anchors.fill: parent; spacing: 5
                    Rectangle {
                        width: parent.width; height: Math.round(28 * root.u); radius: 6; color: Theme.lcd; border.width: 1; border.color: "#000000"
                        Accessible.role: Accessible.SpinBox; Accessible.name: "Space: " + App.spacePresets[spacePanel.preset].name
                        function go(d) { App.setRackKnob("spacebrew", 0, (spacePanel.preset + d + App.spacePresets.length) % App.spacePresets.length) }
                        Text { anchors.centerIn: parent; width: parent.width - 40; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; text: App.spacePresets[spacePanel.preset].name; color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: Math.round(13 * root.u) }
                        Text { x: 8; anchors.verticalCenter: parent.verticalCenter; text: "◄"; color: Theme.lcdText; font.pixelSize: 11; TapHandler { margin: 8; onTapped: parent.parent.go(-1) } }
                        Text { anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter } text: "►"; color: Theme.lcdText; font.pixelSize: 11; TapHandler { margin: 8; onTapped: parent.parent.go(1) } }
                        WheelHandler { acceptedDevices: PointerDevice.AllDevices; onWheel: (ev) => parent.go(ev.angleDelta.y > 0 ? -1 : 1) }
                    }
                    Text {
                        width: parent.width; wrapMode: Text.WordWrap; maximumLineCount: 3; elide: Text.ElideRight
                        text: App.spacePresets[spacePanel.preset].use
                        color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 11; font.italic: true
                    }
                }
            }
            Module {
                title: "REVERB"; width: Math.round(80 * root.u)
                K { anchors.horizontalCenter: parent.horizontalCenter; fxType: "spacebrew"; k: 1; tint: "#3FA9D6" }
            }
            Module {
                title: "ECHO"; width: echoCol.width + 20
                Column {
                    id: echoCol; spacing: 6
                    readonly property bool on: spacePanel.v(2) > 0.5
                    Row {
                        spacing: 2; opacity: echoCol.on ? 1 : 0.4
                        K { fxType: "spacebrew"; k: 3; opacity: spacePanel.v(7) > 0.5 ? 0.35 : 1 } K { fxType: "spacebrew"; k: 4 } K { fxType: "spacebrew"; k: 5; tint: "#3FA9D6" }
                    }
                    Row {
                        spacing: 6
                        Lamp { text: "Echo"; on: echoCol.on; onToggled: App.setRackKnob("spacebrew", 2, echoCol.on ? 0 : 1) }
                        Rectangle {      // the echo time as a note length that follows the tempo, or Free (the Time knob, in milliseconds)
                            id: syncBox
                            readonly property var names: ["Free", "1/16", "1/8", "1/8 dotted", "1/4", "1/4 dotted", "1/2"]
                            readonly property int at: Math.round(spacePanel.v(7))
                            width: Math.round(96 * root.u); height: Math.round(24 * root.u); radius: 6; color: Theme.lcd; border.width: 1; border.color: "#000000"; opacity: echoCol.on ? 1 : 0.4
                            Accessible.role: Accessible.SpinBox; Accessible.name: "Echo time: " + names[at]
                            function go(d) { App.setRackKnob("spacebrew", 7, (at + d + names.length) % names.length) }
                            Text { anchors.centerIn: parent; text: syncBox.names[syncBox.at]; color: Theme.lcdText; font.family: Theme.lcdFont; font.pixelSize: Math.round(11 * root.u) }
                            Text { x: 6; anchors.verticalCenter: parent.verticalCenter; text: "◄"; color: Theme.lcdText; font.pixelSize: 9; TapHandler { margin: 8; onTapped: syncBox.go(-1) } }
                            Text { anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } text: "►"; color: Theme.lcdText; font.pixelSize: 9; TapHandler { margin: 8; onTapped: syncBox.go(1) } }
                        }
                        Lamp { text: "Ping-pong"; on: spacePanel.v(6) > 0.5; opacity: echoCol.on ? 1 : 0.4; onToggled: App.setRackKnob("spacebrew", 6, spacePanel.v(6) > 0.5 ? 0 : 1) }
                    }
                }
            }
        }

        // ---------------- the EQ's panel ----------------
        Row {
            visible: root.open === "eq"
            width: cols.width - rack.width - cols.spacing; height: parent.height; spacing: 6
            opacity: root.slot("eq").enabled ? 1 : 0.45
            Module {
                title: "CLEAN UP"; width: cleanRow.width + 20
                Row { id: cleanRow; spacing: 2; K { fxType: "eq"; k: 0; tint: "#FF8A3D" } K { fxType: "eq"; k: 5; tint: "#FF8A3D" } }
            }
            Module {
                title: "TONE"; width: toneRow.width + 20
                Row { id: toneRow; spacing: 2; K { fxType: "eq"; k: 1 } K { fxType: "eq"; k: 2 } K { fxType: "eq"; k: 3 } }
            }
            Module {
                title: "LEVEL"; width: Math.round(84 * root.u)
                K { anchors.horizontalCenter: parent.horizontalCenter; fxType: "eq"; k: 4; tint: "#3FA9D6" }
            }
            Module {
                title: "WHAT THEY DO"; width: Math.round(300 * Math.min(root.u, 1.1))
                Text {
                    anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter } wrapMode: Text.WordWrap
                    text: "Low cut rolls off everything below the frequency shown: rumble, mic handling, the thump of a pop. De-ess turns down harsh s and t sounds, and only those. Low is below about 200 Hz (weight), Mid is the body, High is above about 4 kHz (air)."
                    color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 10
                }
            }
        }

        // ---------------- AmpBrew's panel: the knobs in a tweed frame, then the two amps side by side ----------------
        Item {
            visible: root.open === "amp"
            width: cols.width - rack.width - cols.spacing; height: parent.height
            opacity: root.slot("amp").enabled ? 1 : 0.45
            Rectangle {
                id: cabinet
                width: ampRow.width + 54; height: parent.height
                color: "#8a5a26"; border.width: 1; border.color: "#2a1808"; clip: true
                Image { anchors { fill: parent; margins: 1 } source: "qrc:/MusicBrew/textures/tweed.png"; fillMode: Image.Tile }
                // the cabinet's rounded edges catch the light at the top and fall away at the bottom
                Rectangle { anchors { fill: parent; margins: 1 } gradient: Gradient { GradientStop { position: 0; color: "#38fff2cc" } GradientStop { position: 0.12; color: "#00000000" } GradientStop { position: 0.85; color: "#00000000" } GradientStop { position: 1; color: "#66200c00" } } }
                // the nameplate: a chromed badge of the 1950s kind, with our own name in our own lettering
                Rectangle {
                    id: badge
                    anchors.horizontalCenter: parent.horizontalCenter; y: 6
                    width: badgeName.width + 34; height: 26; radius: 7
                    border.width: 1; border.color: "#3a3a3a"
                    gradient: Gradient { GradientStop { position: 0; color: "#f4f4f2" } GradientStop { position: 0.45; color: "#b9bbbd" } GradientStop { position: 0.55; color: "#8c8f93" } GradientStop { position: 1; color: "#dcdcda" } }
                    Accessible.role: Accessible.StaticText; Accessible.name: "AmpBrew"
                    Rectangle {
                        anchors { fill: parent; margins: 3 } radius: 4; color: "#141414"; border.width: 1; border.color: "#55000000"
                        Column {
                            anchors.centerIn: parent; spacing: -2
                            Text { id: badgeName; text: "AMPBREW"; color: "#ecece8"; font.family: Theme.uiFont; font.pixelSize: 12; font.bold: true; font.letterSpacing: 3 }
                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: "TWIN VALVE AMPLIFIER"; color: "#b9bbbd"; font.family: Theme.uiFont; font.pixelSize: 5; font.letterSpacing: 1.2 }
                        }
                    }
                }
                Row {
                    anchors { fill: parent; leftMargin: 16; rightMargin: 16; bottomMargin: 14; topMargin: 38 } spacing: 14
                    Rectangle {      // the control plate
                        width: ampRow.width + 22; height: parent.height; radius: 5
                        border.width: 1; border.color: "#1c1008"
                        gradient: Gradient { GradientStop { position: 0; color: Theme.dark ? "#2e2018" : "#F1EBDA" } GradientStop { position: 1; color: Theme.dark ? "#1c130d" : "#DDD5C0" } }
                        Row {
                            id: ampRow; x: 11; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                            K { fxType: "amp"; k: 0; tint: "#FF6A4D" } K { fxType: "amp"; k: 1 } K { fxType: "amp"; k: 2; tint: "#E0A72E" }
                            K { fxType: "amp"; k: 3 } K { fxType: "amp"; k: 4 } K { fxType: "amp"; k: 5; tint: "#3FA9D6" }
                        }
                    }
                }
            }
            // ---- the two amps, seen from the front, each with a light bar beneath ----
            // The bar's length is how much of that amp Blend lets through; its colour burns hotter as Drive goes up;
            // and it glows with the playing.
            Row {
                id: cabs
                readonly property real drive: root.now("amp", 0, 0) / 100
                readonly property real blend: root.now("amp", 1, 50) / 100
                function burn(d) {      // ember, orange, yellow, white hot
                    const stops = [[0, 0.48, 0.13, 0.07], [0.35, 0.86, 0.27, 0.08], [0.65, 1.0, 0.55, 0.10], [0.85, 1.0, 0.82, 0.30], [1, 1.0, 0.96, 0.84]];
                    for (let i = 1; i < stops.length; ++i) if (d <= stops[i][0]) {
                        const a = stops[i - 1], b = stops[i], t = (d - a[0]) / (b[0] - a[0]);
                        return Qt.rgba(a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t, a[3] + (b[3] - a[3]) * t, 1);
                    }
                    return Qt.rgba(1, 0.96, 0.84, 1);
                }
                x: cabinet.width + 12; height: parent.height; spacing: 12
                readonly property real each: Math.max(120, Math.min(300, (parent.width - x - spacing) / 2))
                visible: parent.width - x >= 2 * 120 + spacing

                component LightBar: Item {
                    property real share: 1      // how much of this amp Blend lets through
                    property real live: 0       // how hard it is being pushed right now
                    property string name: ""
                    height: 12
                    Accessible.role: Accessible.ProgressBar; Accessible.name: name + ": " + Math.round(share * 100) + " percent of the blend, pushed " + Math.round(live * 100) + " percent"
                    Rectangle { anchors.fill: parent; radius: 5; color: "#120b07"; border.width: 1; border.color: "#000000" }
                    Rectangle {      // the glow around the lit part
                        x: 0; y: -2; height: parent.height + 4; radius: 7; width: Math.max(0, (parent.width) * share)
                        color: cabs.burn(cabs.drive); opacity: 0.10 + 0.30 * live * (0.4 + 0.6 * cabs.drive); visible: share > 0.01
                    }
                    Rectangle {      // the lit part
                        x: 2; y: 2; height: parent.height - 4; radius: 3; width: Math.max(0, (parent.width - 4) * share)
                        color: cabs.burn(cabs.drive); opacity: 0.55 + 0.45 * live
                        Behavior on width { NumberAnimation { duration: 90 } }
                        Rectangle { anchors { left: parent.left; right: parent.right; top: parent.top } height: 2; radius: 1; color: "#ffffff"; opacity: 0.18 + 0.5 * cabs.drive * cabs.drive }
                    }
                }

                Column {      // the guitar amp: tweed, with a striped brown cloth
                    width: cabs.each; spacing: 6
                    Rectangle {
                        width: parent.width; height: cabs.height - 18; radius: 7; color: "#8a5a26"; border.width: 1; border.color: "#2a1808"; clip: true
                        opacity: 0.45 + 0.55 * Math.min(1, 2 * (1 - cabs.blend)); layer.enabled: opacity < 1
                        Image { anchors { fill: parent; margins: 1 } source: "qrc:/MusicBrew/textures/tweed.png"; fillMode: Image.Tile }
                        Rectangle { anchors { fill: parent; margins: 1 } radius: 6; gradient: Gradient { GradientStop { position: 0; color: "#40fff2cc" } GradientStop { position: 0.14; color: "#00000000" } GradientStop { position: 0.82; color: "#00000000" } GradientStop { position: 1; color: "#70200c00" } } }
                        Rectangle {      // the cloth
                            anchors { fill: parent; leftMargin: 11; rightMargin: 11; topMargin: 26; bottomMargin: 11 } radius: 2; color: "#3a2416"; border.width: 1; border.color: "#1c1008"; clip: true
                            Image { anchors { fill: parent; margins: 1 } source: "qrc:/MusicBrew/textures/grille-stripe.png"; fillMode: Image.Tile }
                            Rectangle { anchors { fill: parent; margins: 1 } gradient: Gradient { GradientStop { position: 0; color: "#66000000" } GradientStop { position: 0.2; color: "#00000000" } GradientStop { position: 1; color: "#22000000" } } }
                        }
                        Rectangle {      // its badge
                            anchors.horizontalCenter: parent.horizontalCenter; y: 6; width: gName.width + 16; height: 15; radius: 4; border.width: 1; border.color: "#3a3a3a"
                            gradient: Gradient { GradientStop { position: 0; color: "#f4f4f2" } GradientStop { position: 0.5; color: "#9a9da1" } GradientStop { position: 1; color: "#dcdcda" } }
                            Rectangle { anchors { fill: parent; margins: 2 } radius: 2; color: "#141414" }
                            Text { id: gName; anchors.centerIn: parent; text: "GUITAR AMP"; color: "#ecece8"; font.family: Theme.uiFont; font.pixelSize: 7; font.bold: true; font.letterSpacing: 1.4 }
                        }
                    }
                    LightBar { width: parent.width; name: "Guitar amp"; share: Math.min(1, 2 * (1 - cabs.blend)); live: App.ampHeatGuitar }
                }

                Column {      // the bass amp: black vinyl, a control strip, and a silver cloth that narrows towards the floor
                    width: cabs.each; spacing: 6
                    Rectangle {
                        id: bassCab
                        width: parent.width; height: cabs.height - 18; radius: 7; color: "#1a1a1c"; border.width: 1; border.color: "#000000"; clip: true
                        opacity: 0.45 + 0.55 * Math.min(1, 2 * cabs.blend); layer.enabled: opacity < 1
                        Image { anchors { fill: parent; margins: 1 } source: "qrc:/MusicBrew/textures/tolex.png"; fillMode: Image.Tile }
                        Rectangle { anchors { fill: parent; margins: 1 } radius: 6; gradient: Gradient { GradientStop { position: 0; color: "#30ffffff" } GradientStop { position: 0.12; color: "#00000000" } GradientStop { position: 0.85; color: "#00000000" } GradientStop { position: 1; color: "#90000000" } } }
                        Rectangle {      // the control strip
                            id: strip
                            anchors { left: parent.left; right: parent.right; top: parent.top; leftMargin: 10; rightMargin: 10; topMargin: 8 } height: 17; radius: 2; color: "#0a0a0a"; border.width: 1; border.color: "#3a3a3a"
                            Row {
                                x: 7; anchors.verticalCenter: parent.verticalCenter; spacing: 5
                                Repeater { model: 2; Rectangle { width: 6; height: 6; radius: 3; color: "#8c8f93"; border.width: 1; border.color: "#2a2a2a"; anchors.verticalCenter: parent.verticalCenter } }
                                Repeater { model: 2; Rectangle { width: 9; height: 9; radius: 4.5; color: "#eeeeea"; border.width: 1; border.color: "#777777"; anchors.verticalCenter: parent.verticalCenter } }
                            }
                            Rectangle {
                                anchors.centerIn: parent; width: bName.width + 12; height: 11; radius: 2; color: "#c9a04a"; border.width: 1; border.color: "#6a4e16"
                                Text { id: bName; anchors.centerIn: parent; text: "BASS AMP"; color: "#2a1c06"; font.family: Theme.uiFont; font.pixelSize: 7; font.bold: true; font.letterSpacing: 1.2 }
                            }
                            Rectangle {      // the pilot lamp: brighter the harder the amp works
                                anchors { right: parent.right; rightMargin: 7; verticalCenter: parent.verticalCenter } width: 7; height: 7; radius: 3.5
                                color: Qt.rgba(0.25 + 0.75 * App.ampHeatBass, 0.08 + 0.25 * App.ampHeatBass, 0.06, 1); border.width: 1; border.color: "#000000"
                            }
                        }
                        Item {      // the cloth: a wide top narrowing to the bottom
                            id: cloth
                            anchors { left: parent.left; right: parent.right; top: strip.bottom; bottom: parent.bottom; leftMargin: 12; rightMargin: 12; topMargin: 8; bottomMargin: 11 }
                            clip: true
                            Image { anchors.fill: parent; source: "qrc:/MusicBrew/textures/grille-silver.png"; fillMode: Image.Tile }
                            Rectangle { anchors.fill: parent; gradient: Gradient { GradientStop { position: 0; color: "#55000000" } GradientStop { position: 0.25; color: "#00000000" } GradientStop { position: 1; color: "#33000000" } } }
                            // the vinyl cut across the two lower corners
                            Repeater {
                                model: 2
                                Rectangle {
                                    readonly property real cut: Math.min(cloth.width * 0.16, cloth.height * 0.5)
                                    width: cloth.height * 1.5; height: cut * 2; color: "#1b1b1d"; antialiasing: true
                                    x: index === 0 ? -width / 2 : cloth.width - width / 2; y: cloth.height - height / 2 + cut * 0.55
                                    rotation: index === 0 ? 72 : -72
                                }
                            }
                        }
                    }
                    LightBar { width: parent.width; name: "Bass amp"; share: Math.min(1, 2 * cabs.blend); live: App.ampHeatBass }
                }
            }

        }

        // ---------------- the compressor's panel ----------------
        Row {
            visible: root.open === "compressor"
            width: cols.width - rack.width - cols.spacing; height: parent.height; spacing: 6
            opacity: root.slot("compressor").enabled ? 1 : 0.45
            Module {
                title: "COMPRESSOR"; width: compRow.width + 20
                Row { id: compRow; spacing: 2; K { fxType: "compressor"; k: 0; tint: "#FF8A3D" } K { fxType: "compressor"; k: 1 } K { fxType: "compressor"; k: 2; tint: "#3FA9D6" } }
            }
            Module {
                title: "GAIN REDUCTION"; width: Math.round(300 * Math.min(root.u, 1.1))
                Column {
                    anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter } spacing: 6
                    Rectangle {
                        id: grBar
                        width: parent.width; height: Math.round(18 * root.u); radius: 4; color: Theme.lcd; border.width: 1; border.color: "#000000"
                        Accessible.role: Accessible.ProgressBar; Accessible.name: "Gain reduction " + (-App.compDb).toFixed(1) + " decibels"
                        Rectangle {   // grows from the right, like the needle of a compressor swinging back
                            anchors { right: parent.right; rightMargin: 2; verticalCenter: parent.verticalCenter }
                            height: parent.height - 4; radius: 3; width: (parent.width - 4) * Math.max(0, Math.min(1, -App.compDb / 20))
                            color: -App.compDb > 12 ? "#FF5A4D" : -App.compDb > 6 ? "#E0A72E" : "#58D68D"
                        }
                    }
                    Item {
                        width: parent.width; height: 12
                        Repeater { model: 5; Text { x: (grBar.width - 4) * (1 - index / 4) - (index === 0 ? width : index === 4 ? 0 : width / 2); text: index === 0 ? "0" : "-" + (index * 5); color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 9 } }
                    }
                    Text { width: parent.width; wrapMode: Text.WordWrap; text: "A few dB on the loud lines is plenty for a vocal. The loudness is matched, so compare with the lamp on and off."; color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 10 }
                }
            }
        }

        // ---------------- VoxBrew's panel ----------------
        Flickable {
            width: cols.width - rack.width - cols.spacing; height: parent.height
            contentWidth: panel.width; clip: true; boundsBehavior: Flickable.StopAtBounds; flickableDirection: Flickable.HorizontalFlick
            visible: root.open === "voxbrew"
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
                            Text { x: 6; anchors.verticalCenter: parent.verticalCenter; text: "◄"; color: Theme.lcdText; font.pixelSize: 9; TapHandler { margin: 8; onTapped: presetBox.go(-1) } }
                            Text { anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } text: "►"; color: Theme.lcdText; font.pixelSize: 9; TapHandler { margin: 8; onTapped: presetBox.go(1) } }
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
            visible: root.open === ""
            width: cols.width - rack.width - cols.spacing; height: parent.height; verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
            text: "No effects on this track yet. Add one from the rack on the left.\nThe sound passes through them from top to bottom: LevelBrew evens out the take, TuneBrew tunes it, VoxBrew adds harmonies, AmpBrew is the guitar amp, the EQ shapes its tone, the compressor holds it steady, SpaceBrew adds its own reverb and echo."
            color: Theme.subText; font.family: Theme.uiFont; font.pixelSize: 13
        }
    }
}
