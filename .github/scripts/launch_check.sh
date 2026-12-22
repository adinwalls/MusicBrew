#!/bin/sh
# Installs the .apk on the emulator, opens MusicBrew, and checks it is still running a little later.
# Saves the device log to logcat.txt either way, so a crash can be read on the run's page.
apk="$1"
adb logcat -c
adb install -r -g "$apk" || { adb logcat -d > logcat.txt; echo "::error::The .apk did not install."; exit 1; }
adb shell am start -W -n org.musicbrew.app/org.qtproject.qt.android.bindings.QtActivity
sleep 20
adb exec-out screencap -p > screen.png || true
pid="$(adb shell pidof org.musicbrew.app | tr -d '\r')"
adb logcat -d > logcat.txt
echo "----- MusicBrew, Qt and crash lines from the device log -----"
grep -E "musicbrew|MusicBrew|[Qq]t[A-Z ]|qt\.|AndroidRuntime|FATAL|DEBUG +:|libc +:|linker|dlopen|UnsatisfiedLink|ClassNotFound" logcat.txt | grep -v "^.*ActivityTaskManager: Displayed" | tail -150
echo "----- end -----"
if [ -z "$pid" ]; then echo "::error::MusicBrew was not running 20 seconds after it was opened."; exit 1; fi
# Still running is not enough: Android can restart an app that closed. Look for the screen failing or a crash.
if grep -E "contains no type named|could not be loaded|ReferenceError|TypeError|is not installed|Fatal signal .*musicbrew|has died" logcat.txt | grep -i -E "musicbrew|default +:" ; then
  echo "::error::MusicBrew reported an error or closed while opening."; exit 1
fi
echo "MusicBrew is running (process $pid)."
