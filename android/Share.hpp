#pragma once
#include <QString>
#include <QStringList>
// Android's own "share" list: WhatsApp, mail, Drive and whatever else is on the tablet. The files must be in Music/MusicBrew/Exports.
bool shareFiles(const QStringList& files, const QString& title);
// The link other apps get for an export (package/src/org/musicbrew/app/SharedFiles.java answers it).
QString shareLink(const QString& file);
