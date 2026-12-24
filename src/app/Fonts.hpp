// The fonts that come with MusicBrew. The symbols stand behind the other two, so that the arrows and signs they lack look the
// same everywhere: Android has no other font to offer for some of them, and shows a solid block.
#pragma once
#include <QFont>
#include <QFontDatabase>

inline void loadFonts()
{
    for (const char* f : { "RedHatDisplay-Regular.ttf", "RedHatDisplay-Bold.ttf", "ShareTechMono-Regular.ttf", "MusicBrewSymbols.ttf" })
        QFontDatabase::addApplicationFont(QStringLiteral(":/MusicBrew/fonts/") + QLatin1String(f));
    for (const char* f : { "Red Hat Display", "Share Tech Mono" }) QFont::insertSubstitution(QLatin1String(f), QStringLiteral("MusicBrew Symbols"));
}
