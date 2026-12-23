// Android's own file chooser, for a song that comes as a .zip or as a folder. It also reaches Google Drive and other
// places that apps offer there.
import QtQuick
import QtQuick.Dialogs
import MusicBrew.Backend

Item {
    function ask(folder) { if (folder) folders.open(); else zips.open() }
    FileDialog { id: zips; title: "Choose a song's .zip"; nameFilters: ["Songs (*.zip)"]; onAccepted: App.bringSong(selectedFile) }
    FolderDialog { id: folders; title: "Choose a song's folder"; onAccepted: App.bringSong(selectedFolder) }
}
