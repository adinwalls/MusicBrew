// The song's tracks, unpacked once each time they change. Everything on screen that shows a track reads it here: asking
// App.tracks itself unpacks the whole track again for every single label, knob and colour.
pragma Singleton
import QtQuick
import MusicBrew.Backend

QtObject {
    readonly property var tracks: { const from = App.tracks, out = []; for (let i = 0; i < from.length; ++i) out.push(from[i]); return out }
}
