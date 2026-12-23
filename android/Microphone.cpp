#include "Microphone.hpp"
#include <QCoreApplication>
#if defined(Q_OS_ANDROID)
#include <QJniArray>
#include <QJniEnvironment>
#include <QJniObject>
#include <QPermissions>

bool Microphone::allowed() { return qApp->checkPermission(QMicrophonePermission {}) == Qt::PermissionStatus::Granted; }
void Microphone::ask(QObject* who, std::function<void(bool)> then)
{
    qApp->requestPermission(QMicrophonePermission {}, who, [then](const QPermission& p) { then(p.status() == Qt::PermissionStatus::Granted); });
}
bool Microphone::headphones()
{
    const QJniObject here = QNativeInterface::QAndroidApplication::context();
    const QJniObject audio = here.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;", QJniObject::fromString("audio").object<jstring>());
    if (!audio.isValid()) return false;
    const QJniObject list = audio.callObjectMethod("getDevices", "(I)[Landroid/media/AudioDeviceInfo;", 2);      // GET_DEVICES_OUTPUTS
    QJniEnvironment env;
    const auto devices = list.object<jobjectArray>();
    for (jsize i = 0, n = devices ? env->GetArrayLength(devices) : 0; i < n; ++i)
    {
        const QJniObject d = QJniObject::fromLocalRef(env->GetObjectArrayElement(devices, i));
        switch (d.callMethod<jint>("getType"))
        {
            case 3: case 4: case 8: case 11: case 22: case 26: return true;      // headset, headphones, Bluetooth, USB interface, USB headset, Bluetooth LE
            default: break;
        }
    }
    return false;
}
#else
bool Microphone::allowed() { return true; }
void Microphone::ask(QObject*, std::function<void(bool)> then) { then(true); }
bool Microphone::headphones() { return true; }
#endif
