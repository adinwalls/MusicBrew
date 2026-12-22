// MusicBrew - stems from Suno, brought in with as little fuss as possible.
//
// Suno has no public API (only a partner waitlist), and its terms rule out reaching its private servers, so
// MusicBrew never talks to Suno and never uses the person's Suno login. It works on files downloaded from
// suno.com in the ordinary way, by the person or by Claude in their Chrome:
//  - It keeps an eye on one folder (Downloads unless changed). When a Suno download lands there (Chrome records
//    each file's web address with it, so a file from suno.com is known for what it is), a card offers it:
//    "Over Again: 7 stems from Suno · Add to song".
//  - The stems zip is unpacked beside itself; single stems that arrive one after another are gathered together.
//  - "+ Suno" on the track list looks for the newest Suno download in that folder, and explains the rest if none.
//  - Dropping a Suno zip or Suno stems on the window adds them straight away.
// Adding them is AppController's part (addSunoStems): one track per stem, named, coloured as one song, tempo-matched.
#pragma once

#include <QDateTime>
#include <QFileSystemWatcher>
#include <QMap>
#include <QObject>
#include <QProcess>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>

class SunoInbox : public QObject
{
    Q_OBJECT
    // What the card shows: "" (nothing) | "found" (a download is waiting: Add to song / Not now) | "unpacking"
    // | "added" (Play / Undo) | "help" (how to get stems in) | "failed" (see detail)
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)             // the song: "Over Again"
    Q_PROPERTY(QStringList parts READ parts NOTIFY changed)         // what is waiting or was added: "Vocals", "Drums", ...
    Q_PROPERTY(QString detail READ detail NOTIFY changed)           // one line: "92 BPM · A minor · from bar 1", or what went wrong
    Q_PROPERTY(double addedAt READ addedAt NOTIFY changed)          // where the added stems start, in beats (for Play)
    Q_PROPERTY(bool watching READ watching WRITE setWatching NOTIFY changed)
    Q_PROPERTY(QString folder READ folder NOTIFY changed)           // the folder watched
    Q_PROPERTY(QString folderShown READ folderShown NOTIFY changed) // the same, with ~ for the home folder
public:
    explicit SunoInbox(QObject* parent = nullptr);
    QString state() const { return st; }
    QString title() const { return songTitle; }
    QStringList parts() const { return partList; }
    QString detail() const { return info; }
    double addedAt() const { return startBeat; }
    bool watching() const { return watchOn; }
    void setWatching(bool on);
    QString folder() const { return dir; }
    QString folderShown() const;
    Q_INVOKABLE bool setFolder(const QString& path);

    Q_INVOKABLE void add();          // adds what is waiting to the song
    Q_INVOKABLE void dismiss();      // puts the card away
    Q_INVOKABLE void look();         // the newest Suno download in the folder, or how to get one there

    // Dropped files: true if they are from Suno (a zip, or stems) and were taken; they are added once unpacked.
    bool take(const QStringList& paths);
    // Called by AppController once the stems are on the timeline (or could not be added).
    void showAdded(const QString& title, const QStringList& parts, const QString& detail, double startBeat);
    void showFailed(const QString& why);

    static bool isAudio(const QString& path);
    static bool isZip(const QString& path);
    static QString originOf(const QString& path);         // the web address Chrome recorded for a download ("" if none)
    static bool fromSuno(const QString& path);
    static bool looksLikeSuno(const QStringList& paths);   // Suno's own downloads, or names in Suno's stem form

signals:
    void changed();
    void addWanted(const QStringList& files, const QString& title);   // audio files, unpacked, ready to go on the timeline

private:
    void set(const QString& state, const QString& detail = {});
    void scan();                     // the folder changed: anything new and finished downloading?
    void offer(const QStringList& paths);
    void unpackNext();               // unpacks the waiting zips one after another, then asks for the stems to be added
    void describe();                 // title and parts of what is waiting
    QStringList waitingAudio() const;
    QString st, songTitle, info, dir;
    QStringList partList;
    double startBeat = 0.0;
    bool watchOn = true;
    QFileSystemWatcher watcher;
    QTimer settle;                   // a folder changes many times while a download finishes; look once it is quiet
    QSet<QString> known;             // files that were already there, or already offered
    QMap<QString, qint64> sizes;     // files still arriving: their size at the last look
    QStringList waiting;             // what the card offers (zips and audio files)
    QStringList unpacked;            // audio taken out of the zips so far
    QStringList zips;                // still to unpack
    QProcess unzipper;
    QString unpackingTo;
};
