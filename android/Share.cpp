#include "Share.hpp"
#include <QtGlobal>
#if defined(Q_OS_ANDROID)
#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>

bool shareFiles(const QStringList& files, const QString& title)
{
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    return QJniObject::callStaticMethod<jboolean>("org/musicbrew/app/SharedFiles", "share", "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)Z",
        context.object(), QJniObject::fromString(files.join(QLatin1Char('\n'))).object<jstring>(), QJniObject::fromString(title).object<jstring>());
}
QString shareLink(const QString& file)
{
    const QJniObject link = QJniObject::callStaticObjectMethod("org/musicbrew/app/SharedFiles", "linkTo", "(Ljava/lang/String;)Ljava/lang/String;", QJniObject::fromString(file).object<jstring>());
    return link.isValid() ? link.toString() : QString();
}
#else
bool shareFiles(const QStringList& files, const QString& title) { qInfo("MusicBrew: sharing “%s”: %s", qPrintable(title), qPrintable(files.join(QStringLiteral(", ")))); return !files.isEmpty(); }
QString shareLink(const QString& file) { return file; }
#endif
