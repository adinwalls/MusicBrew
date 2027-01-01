// MIDI keyboards on the tablet: plugged in with a USB cable, or joined over Bluetooth in Android's own settings. Every one that
// is there is listened to, as on the desktop. Keyboards.java finds and opens them; the bytes come here.
#include "../src/audio/MidiInput.hpp"
#include "MidiBytes.hpp"
#include <QtGlobal>
#include <map>
#if defined(Q_OS_ANDROID)
#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#endif

namespace musicbrew
{
static std::mutex guard;
static MidiInput::Handler handlerNow;
static std::map<int, MidiBytes> streams;              // one for each keyboard: they may all play at once
static std::vector<std::string> namesNow;
static std::atomic<int> changesNow { 0 };

static void arrived(int keyboard, const uint8_t* b, size_t n)
{
    std::lock_guard<std::mutex> hold(guard);
    if (handlerNow) streams[keyboard].take(b, n, handlerNow);
}

static void named(const std::string& lines)
{
    std::lock_guard<std::mutex> hold(guard);
    std::vector<std::string> list;
    for (size_t at = 0; at < lines.size(); )
    {
        const size_t end = std::min(lines.find('\n', at), lines.size());
        if (end > at) list.push_back(lines.substr(at, end - at));
        at = end + 1;
    }
    if (list == namesNow) return;
    namesNow = std::move(list);
    changesNow.fetch_add(1);
}

#if defined(Q_OS_ANDROID)
static void JNICALL fromJava(JNIEnv* env, jclass, jint keyboard, jbyteArray data, jint offset, jint count)
{
    jbyte b[256];
    for (jint at = 0; at < count; at += (jint) sizeof b)
    {
        const jint n = std::min<jint>(count - at, (jint) sizeof b);
        env->GetByteArrayRegion(data, offset + at, n, b);
        if (env->ExceptionCheck()) { env->ExceptionClear(); return; }
        arrived(keyboard, reinterpret_cast<const uint8_t*>(b), (size_t) n);
    }
}
static void JNICALL namesFromJava(JNIEnv* env, jclass, jstring names)
{
    const char* s = env->GetStringUTFChars(names, nullptr);
    if (s) { named(s); env->ReleaseStringUTFChars(names, s); }
}

bool MidiInput::start(Handler h)
{
    { std::lock_guard<std::mutex> hold(guard); handlerNow = std::move(h); }
    QJniEnvironment env;
    const JNINativeMethod ours[] = { { const_cast<char*>("played"), const_cast<char*>("(I[BII)V"), reinterpret_cast<void*>(fromJava) },
                                     { const_cast<char*>("listening"), const_cast<char*>("(Ljava/lang/String;)V"), reinterpret_cast<void*>(namesFromJava) } };
    if (!env.registerNativeMethods("org/musicbrew/app/Keyboards", ours, 2)) { qWarning("MusicBrew: keyboards failed: no way in"); return false; }
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    const bool ok = QJniObject::callStaticMethod<jboolean>("org/musicbrew/app/Keyboards", "start", "(Landroid/content/Context;)Z", context.object());
    qInfo("MusicBrew: keyboards %s", ok ? "listening" : "not possible on this device");
    return ok;
}
void MidiInput::stop()
{
    QJniObject::callStaticMethod<void>("org/musicbrew/app/Keyboards", "stop", "()V");
    std::lock_guard<std::mutex> hold(guard);
    handlerNow = nullptr;
}
#else
bool MidiInput::start(Handler h) { std::lock_guard<std::mutex> hold(guard); handlerNow = std::move(h); return true; }
void MidiInput::stop() { std::lock_guard<std::mutex> hold(guard); handlerNow = nullptr; }
// For the tests: what a keyboard would send.
void testKeyboard(int keyboard, const std::vector<uint8_t>& bytes) { arrived(keyboard, bytes.data(), bytes.size()); }
void testKeyboards(const std::string& names) { named(names); }
#endif
std::vector<std::string> MidiInput::keyboards() const { std::lock_guard<std::mutex> hold(guard); return namesNow; }
int MidiInput::changes() const { return changesNow.load(); }
}
