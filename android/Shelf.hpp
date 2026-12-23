// Where the sounds, kits and grooves that come with the tablet app live. Android keeps them inside the .apk, where only
// Qt can read them, so each is copied out once per version, the first time it is wanted. Safe from any thread.
#pragma once
#include <QString>

namespace Shelf
{
void setUp(const QString& library, const QString& unpacked);     // before anything else; `library` holds instruments/, kits/, drummer/, demo/
QString path(const QString& what);                               // "kits/808" -> where it is, or will be, on the disk
bool bring(const QString& folder, QString* error = nullptr);     // makes sure it is there; false: no room, or no such folder
bool bringSound(const QString& id, QString* error = nullptr);    // an instrument, with the recordings it shares with others
bool has(const QString& folder);                                 // it comes with the app
}
