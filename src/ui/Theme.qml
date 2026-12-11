// MusicBrew - the two themes (Copper Kettle dark, Studio White light) and the input profile.
// Every colour and size in the interface comes from here.
pragma Singleton
import QtQuick
import MusicBrew.Backend

QtObject {
    readonly property bool dark: App.dark
    readonly property bool touch: App.touch

    readonly property string uiFont: "Red Hat Display"
    readonly property string lcdFont: "Share Tech Mono"

    // Sizes: the touch profile enlarges controls, the desktop profile stays compact.
    readonly property real unit: touch ? 1.3 : 1.0
    readonly property int stripWidth: 30
    readonly property int barHeight: Math.round(72 * unit)
    readonly property int buttonSize: Math.round(46 * unit)
    readonly property int radius: dark ? 10 : 6
    readonly property int trackHeight: Math.round(72 * unit)
    readonly property int smallButton: Math.round(24 * unit)

    readonly property color window: dark ? "#13201C" : "#E7E6E1"
    readonly property color barTop: dark ? "#9a552b" : "#F7F6F2"
    readonly property color barBottom: dark ? "#6a3519" : "#DEDCD5"
    readonly property color border: dark ? "#0a1210" : "#B9B6AD"
    readonly property color text: dark ? "#F6EBD0" : "#20242A"
    readonly property color subText: dark ? "#F0E2BF" : "#555B63"
    readonly property color label: dark ? "#C9B88F" : "#5E646B"
    readonly property color accent: dark ? "#FFB22E" : "#FF6A2B"
    readonly property color accentText: dark ? "#2A1600" : "#1B1B1B"
    readonly property color lcd: dark ? "#0e1613" : "#16181A"
    readonly property color lcdText: dark ? "#FFD27A" : "#FF8A4C"
    readonly property color buttonTop: dark ? "#f0c58e" : "#FFFFFF"
    readonly property color buttonBottom: dark ? "#8a5226" : "#DAD8D1"
    readonly property color buttonText: dark ? "#2A1600" : "#20242A"
    readonly property color header: dark ? "#1f302a" : "#D6D3CB"
    readonly property color timeline: dark ? "#0f1a17" : "#F4F3EF"
    readonly property color grid: dark ? "#14F6EBD0" : "#16000000"
    readonly property color panel: dark ? "#1b2a25" : "#DAD7CF"
    readonly property color knobTrack: dark ? "#2b3f36" : "#C9C5BC"
    readonly property color knobCapLight: dark ? "#f3d58e" : "#FFFFFF"
    readonly property color knobCapDark: dark ? "#8a6a2e" : "#D6D4CD"
    readonly property color knobTick: dark ? "#2A1600" : "#FF6A2B"
    readonly property color stripLight: dark ? "#cf7d45" : "#ecdcbf"
    readonly property color stripDark: dark ? "#8f4c26" : "#d9c29b"
    readonly property color stripGrain: dark ? "#305a2c14" : "#308a6a3c"
    readonly property color drumRegion: dark ? "#c9773f" : "#E0582A"
    readonly property color audioRegion: dark ? "#3a9a86" : "#3F7FD6"
    // Audio tracks take these in turn, top to bottom, so neighbours are easy to tell apart. The first is audioRegion.
    readonly property var audioRegions: dark ? ["#3a9a86", "#7f9c3e", "#b88a34", "#4690b4"] : ["#3F7FD6", "#4c9336", "#8f62b8", "#2a8f9c"]
    // The colour of track number "index" in "tracks" (App.tracks): copper for a Drummer, the next audio colour for
    // each audio track, and a double wears its lead's colour.
    function trackColor(tracks, index) {
        const t = tracks ? tracks[index] : undefined
        if (!t) return audioRegion
        if (t.kind === "drums") return drumRegion
        let n = -1
        for (let i = 0; i <= index; ++i) if (tracks[i] && tracks[i].kind !== "drums" && !tracks[i].double) ++n
        return audioRegions[Math.max(0, n) % audioRegions.length]
    }
    readonly property color meterOff: dark ? "#33808080" : "#40808080"
}
