// Android's own file chooser, for a song that comes as a .zip or as a folder, and for audio and MIDI files. It also reaches Google Drive and other
// places that apps offer there.
import QtQuick
import QtQuick.Dialogs
import MusicBrew.Backend

Item {
    function ask(folder) { if (folder) folders.open(); else zips.open() }
    FileDialog { id: zips; title: "Choose a song's .zip"; nameFilters: ["Songs (*.zip)"]; onAccepted: App.bringSong(selectedFile) }
    function askFiles() { files.open() }
    // Every file is shown: other apps often do not say that a file is audio or MIDI, and it would be greyed out.
    FileDialog { id: files; title: "Import audio or MIDI files"; fileMode: FileDialog.OpenFiles; onAccepted: App.addAudioFiles(selectedFiles) }
    FolderDialog { id: folders; title: "Choose a song's folder"; onAccepted: App.bringSong(selectedFolder) }
}
