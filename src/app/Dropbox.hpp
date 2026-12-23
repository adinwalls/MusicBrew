// MusicBrew - keeps the songs folder in step with a folder in the user's Dropbox.
// Sign-in is OAuth with PKCE (no secret in the app): the browser opens Dropbox's approval page, Dropbox
// shows a code, and the user pastes it here. Songs are whole folders (<name>.musicbrew); a song is
// uploaded when it has changed here, downloaded when it has changed there, and if it has changed in
// both places neither is overwritten: Dropbox's version is kept beside it as a dated copy.
// Nothing is ever deleted in Dropbox. All network work runs on a worker thread.
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <atomic>
#include <functional>
#include <mutex>
#include <thread>

class Dropbox : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)        // an app key is set
    Q_PROPERTY(QString appKey READ appKey WRITE setAppKey NOTIFY changed)
    Q_PROPERTY(bool keyBuiltIn READ keyBuiltIn CONSTANT)
    Q_PROPERTY(bool signedIn READ signedIn NOTIFY changed)
    Q_PROPERTY(QString account READ account NOTIFY changed)         // "Adin Walls"
    Q_PROPERTY(QString folder READ folder NOTIFY changed)           // "" (not chosen), "/" or "/Music/Songs"
    Q_PROPERTY(bool folderChosen READ folderChosen NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)           // one line for the settings page
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool problem READ problem NOTIFY changed)            // the status line is an error
    Q_PROPERTY(QString browsePath READ browsePath NOTIFY browsed)   // the folder being looked at while choosing
    Q_PROPERTY(QStringList browseFolders READ browseFolders NOTIFY browsed)
    Q_PROPERTY(bool browsing READ browsing NOTIFY browsed)
public:
    explicit Dropbox(const QString& songsFolder, QObject* parent = nullptr);
    void setSongsFolder(const QString& folder) { songsDir = folder; }      // the songs were moved to another folder on this computer
    ~Dropbox() override;

    bool available() const { return !appKey().isEmpty(); }
    QString appKey() const;
    void setAppKey(const QString& key);
    bool keyBuiltIn() const;
    bool signedIn() const { return !refreshToken.isEmpty(); }
    QString account() const { return accountName; }
    QString folder() const { return remoteFolder; }
    bool folderChosen() const { return hasFolder; }
    QString status() const { return statusText; }
    bool busy() const { return working.load(); }
    bool problem() const { return isProblem; }
    QString browsePath() const { return lookingAt; }
    QStringList browseFolders() const { return lookingAtFolders; }
    bool browsing() const { return isBrowsing; }
    QStringList cloudSongs() const { return onlyInDropbox; }      // songs in Dropbox that are not on this computer

    Q_INVOKABLE void beginSignIn();                      // opens the browser at Dropbox's approval page
    Q_INVOKABLE void finishSignIn(const QString& code);  // the code Dropbox showed
    Q_INVOKABLE void signOut();
    Q_INVOKABLE void browse(const QString& path);        // list the folders inside `path` ("" is the top)
    Q_INVOKABLE void browseUp();
    Q_INVOKABLE void stopBrowsing();
    Q_INVOKABLE void makeFolder(const QString& name);    // inside the folder being looked at
    Q_INVOKABLE void chooseFolder();                     // sync with the folder being looked at
    Q_INVOKABLE void syncNow();
    void sendExport(const QString& path);                // a copy of an exported file, or folder of files, goes to Exports in the synced folder
    void fetchSong(const QString& name);                 // download a song that is only in Dropbox
    void setOpenSong(const QString& name, bool modified) { std::lock_guard<std::mutex> lock(guard); openSong = name; openModified = modified; }
    QString authorizeUrl();                              // (public for the tests)
    void waitUntilIdle();                                // (for the tests)

signals:
    void changed();
    void browsed();
    void songsChanged();                                 // the list of songs here or in Dropbox changed
    void songFetched(const QString& name, bool ok);
    void songUpdated(const QString& name);               // the open song was replaced by a newer version from Dropbox
    void conflictKept(const QString& name, const QString& copyName);

private:
    struct Client;
    void run(std::function<void(Client&)> job);
    std::function<void(Client&)> waiting;       // interface thread only
    void say(const QString& text, bool error = false);
    void syncPass(Client& c);
    bool sendExports(Client& c, const QString& base, int& sent);
    void saveLogin() const;
    QString songsDir;
    QString verifier, refreshToken, accessToken, accountName, remoteFolder, statusText, lookingAt, openSong;
    QStringList lookingAtFolders, onlyInDropbox;
    bool hasFolder = false, isProblem = false, isBrowsing = false, openModified = false;
    std::atomic<bool> working { false }, again { false };
    std::mutex guard;                                    // the strings above, when read by the worker
    std::thread worker;
};
