// MusicBrew - updating itself. At start it asks GitHub which release is the newest; if that is newer than this
// one and has a package for this Pop!_OS, the person is offered it. Update downloads the package, checks it
// arrived whole, and installs it through the system's own password prompt.
// The only thing sent anywhere is the request for the list of releases.
// On Android the same steps fetch an .apk and hand it to Android's own installer, which asks the person to confirm.
#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#if !defined(Q_OS_ANDROID)
#include <QProcess>
#endif
#include <QString>
#include <QUrl>

class Updater : public QObject
{
    Q_OBJECT
    // "" nothing to say | "checking" | "none" (checked: this is the newest) | "available" | "downloading" | "installing"
    // | "done" (installed: restart to use it) | "failed" (see message)
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString latest READ latest NOTIFY changed)       // the newer version, e.g. "0.5.1"
    Q_PROPERTY(QString message READ message NOTIFY changed)     // one line for the person
    Q_PROPERTY(double progress READ progress NOTIFY changed)    // 0..1 while downloading
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)   // look for a newer version at start
    Q_PROPERTY(bool possible READ possible CONSTANT)            // this copy was installed from a package, so it can update itself
public:
    explicit Updater(QObject* parent = nullptr);
    QString state() const { return st; }
    QString latest() const { return newest; }
    QString message() const { return msg; }
    double progress() const { return done; }
    bool enabled() const;
    void setEnabled(bool on);
    bool possible() const;
    bool restartAsked = false;       // set by restart(): main() starts MusicBrew again after this copy has closed

    Q_INVOKABLE void check(bool quietly = false);   // quietly: say nothing unless there is a newer version
    Q_INVOKABLE void install();                     // download and install the newer version
    Q_INVOKABLE void later();                       // put the offer away until the next start
    Q_INVOKABLE void restart() { restartAsked = true; }

    // True when version `a` is newer than `b` ("0.10.0" is newer than "0.9.2").
    static bool newer(const QString& a, const QString& b);
    // The Pop!_OS (or Ubuntu) version this computer runs, as packages are named: "24.04". "" if not known.
    static QString systemVersion();

signals:
    void changed();

private:
    void set(const QString& state, const QString& message = {});
    void fetch(const QString& file);
    void run(const QString& file);
    QNetworkAccessManager net;
#if !defined(Q_OS_ANDROID)
    QProcess installer;
#endif
    QString st, newest, msg, sha256;
    QUrl package;
    qint64 size = 0;
    double done = 0.0;
    int tries = 0;           // in a row that brought nothing
};
