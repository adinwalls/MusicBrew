#pragma once
#include <QObject>
#include <QList>
#include <QUrl>
#include <QVariantMap>
// The desktop's own file chooser (the one other apps open), asked for through the freedesktop portal that Pop!_OS runs.
// Nothing extra needs installing for it. Says `missing` where there is none.
class FileChooser : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    void open(const QString& title);
signals:
    void chosen(const QList<QUrl>& files);
    void missing();
private slots:
    void answered(uint result, const QVariantMap& what);
private:
    void listen(const QString& path, bool on);
    QString waiting;          // the request that is open now
    int count = 0;
};
