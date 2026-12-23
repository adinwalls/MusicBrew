// Android asks the person before an app may listen, and MusicBrew asks only when something is about to be recorded.
#pragma once
#include <QObject>
#include <functional>

namespace Microphone
{
bool allowed();
void ask(QObject* who, std::function<void(bool allowed)> then);      // at once if Android has nothing to ask
bool headphones();                                                   // something other than the tablet's own speaker is plugged in or connected
}
