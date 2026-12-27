#include "FileChooser.hpp"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

struct FilterRule { uint kind; QString what; };                   // kind 0: a name pattern
struct Filter { QString name; QList<FilterRule> rules; };
Q_DECLARE_METATYPE(FilterRule)
Q_DECLARE_METATYPE(Filter)
static QDBusArgument& operator<<(QDBusArgument& a, const FilterRule& r) { a.beginStructure(); a << r.kind << r.what; a.endStructure(); return a; }
static const QDBusArgument& operator>>(const QDBusArgument& a, FilterRule& r) { a.beginStructure(); a >> r.kind >> r.what; a.endStructure(); return a; }
static QDBusArgument& operator<<(QDBusArgument& a, const Filter& f) { a.beginStructure(); a << f.name << f.rules; a.endStructure(); return a; }
static const QDBusArgument& operator>>(const QDBusArgument& a, Filter& f) { a.beginStructure(); a >> f.name >> f.rules; a.endStructure(); return a; }

static const QString kPortal = QStringLiteral("org.freedesktop.portal.Desktop"), kRequest = QStringLiteral("org.freedesktop.portal.Request");

void FileChooser::listen(const QString& path, bool on)
{
    auto bus = QDBusConnection::sessionBus();
    if (on) bus.connect(kPortal, path, kRequest, QStringLiteral("Response"), this, SLOT(answered(uint, QVariantMap)));
    else bus.disconnect(kPortal, path, kRequest, QStringLiteral("Response"), this, SLOT(answered(uint, QVariantMap)));
}

void FileChooser::open(const QString& title)
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) { emit missing(); return; }
    qDBusRegisterMetaType<FilterRule>(); qDBusRegisterMetaType<QList<FilterRule>>();
    qDBusRegisterMetaType<Filter>(); qDBusRegisterMetaType<QList<Filter>>();
    if (!waiting.isEmpty())        // asked again while one is open, perhaps behind another window: a new one takes its place
    {
        listen(waiting, false);
        bus.call(QDBusMessage::createMethodCall(kPortal, waiting, kRequest, QStringLiteral("Close")), QDBus::NoBlock);
    }
    // Where the answer will come is known beforehand, so it cannot be missed.
    const QString token = QStringLiteral("musicbrew%1").arg(++count);
    waiting = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(bus.baseService().mid(1).replace(QLatin1Char('.'), QLatin1Char('_')), token);
    listen(waiting, true);

    Filter both { QStringLiteral("Audio and MIDI files"), {} };
    for (const char* ext : { "wav", "wave", "flac", "ogg", "oga", "opus", "mp3", "aif", "aiff", "m4a", "aac", "mid", "midi", "smf", "kar" })
    {
        QString any = QStringLiteral("*.");
        for (const char* c = ext; *c; ++c) { const QChar l = QLatin1Char(*c); any += l.isLetter() ? QStringLiteral("[%1%2]").arg(l).arg(l.toUpper()) : QString(l); }
        both.rules << FilterRule { 0, any };
    }
    const QList<Filter> filters { both, { QStringLiteral("All files"), { { 0, QStringLiteral("*") } } } };
    auto ask = QDBusMessage::createMethodCall(kPortal, QStringLiteral("/org/freedesktop/portal/desktop"), QStringLiteral("org.freedesktop.portal.FileChooser"), QStringLiteral("OpenFile"));
    ask << QString() << title << QVariantMap { { "handle_token", token }, { "multiple", true }, { "accept_label", QStringLiteral("Import") }, { "filters", QVariant::fromValue(filters) } };
    auto* reply = new QDBusPendingCallWatcher(bus.asyncCall(ask), this);
    connect(reply, &QDBusPendingCallWatcher::finished, this, [this, mine = waiting](QDBusPendingCallWatcher* w) {
        w->deleteLater();
        QDBusPendingReply<QDBusObjectPath> r = *w;
        if (waiting != mine) return;
        if (r.isError()) { listen(waiting, false); waiting.clear(); emit missing(); }
        else if (r.value().path() != waiting) { listen(waiting, false); waiting = r.value().path(); listen(waiting, true); }      // a very old portal
    });
}

void FileChooser::answered(uint result, const QVariantMap& what)
{
    listen(waiting, false);
    waiting.clear();
    if (result != 0) return;            // closed without choosing
    QList<QUrl> files;
    for (const QString& u : what.value(QStringLiteral("uris")).toStringList()) files << QUrl(u);
    if (!files.isEmpty()) emit chosen(files);
}
