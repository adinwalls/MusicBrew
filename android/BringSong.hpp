// Brings songs into the tablet's songs folder from a .zip (a song folder that was compressed on the computer, or downloaded
// from dropbox.com) or from a folder on the tablet. Never replaces a song that is already there.
#pragma once
#include <QStringList>
// `from` is a file path, or the content:// address Android's file picker gives. Returns the songs' names; empty with `error` if none.
QStringList bringSongs(const QString& from, const QString& songsFolder, QString& error);
