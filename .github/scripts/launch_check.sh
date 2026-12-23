#!/bin/sh
# Installs the .apk on the emulator, opens MusicBrew, and checks it is still running a little later.
# Saves the device log to logcat.txt either way, so a crash can be read on the run's page.
apk="$1"
adb logcat -c
adb install -r -g "$apk" || { adb logcat -d > logcat.txt; echo "::error::The .apk did not install."; exit 1; }
adb shell am start -W -n org.musicbrew.app/org.qtproject.qt.android.bindings.QtActivity --ez check true
sleep 20
# A simulated tablet that is still settling in can be slow: give the first sound up to two minutes, and say how long it took.
waited=20
while [ $waited -lt 120 ]; do
  adb logcat -d > logcat.txt
  grep -q "MusicBrew: sound" logcat.txt && grep -q "MusicBrew: audio running" logcat.txt && break
  sleep 5; waited=$((waited + 5))
done
echo "::notice::looked for $waited seconds"
# "check" above asks the app to open the demo song, save it, open it again, play it and export it (AppController::checkUp).
while [ $waited -lt 420 ]; do
  adb logcat -d > logcat.txt
  grep -qE "MusicBrew: (take (done|failed)|export failed)" logcat.txt && break
  [ -n "$(adb shell pidof org.musicbrew.app)" ] || break
  sleep 5; waited=$((waited + 5))
done
echo "::notice::the song check ended after $waited seconds"
adb exec-out screencap -p > screen.png || true
pid="$(adb shell pidof org.musicbrew.app | tr -d '\r')"
adb logcat -d > logcat.txt
echo "----- MusicBrew, Qt and crash lines from the device log -----"
grep -E "musicbrew|MusicBrew|[Qq]t[A-Z ]|qt\.|AndroidRuntime|FATAL|DEBUG +:|libc +:|linker|dlopen|UnsatisfiedLink|ClassNotFound" logcat.txt | grep -v "^.*ActivityTaskManager: Displayed" | tail -150
echo "----- end -----"
if [ -z "$pid" ]; then echo "::error::MusicBrew was not running 20 seconds after it was opened."; exit 1; fi
# Still running is not enough: Android restarts an app that closed. Look for the screen failing to load or a crash.
# (A process that exits cleanly once while the emulator settles, and starts again, is not counted.)
if grep -E "contains no type named|could not be loaded|ReferenceError|TypeError|module .* is not installed|Fatal signal .*musicbrew" logcat.txt | grep -i -E "musicbrew|default +:" ; then
  echo "::error::MusicBrew reported an error or closed while opening."; exit 1
fi
# Running is still not playing: the first sound must have been unpacked and loaded, and Android must be asking for audio.
sed -n 's/.*MusicBrew: \(sound\|audio\|demo\|song\|export\|take\|screen\) /\1 /p' logcat.txt | sort -u | while read -r line; do echo "::notice::$line"; done
if ! grep -q "MusicBrew: sound ready" logcat.txt || ! grep -q "MusicBrew: audio running" logcat.txt; then
  # What the app and Android said about it, where it can be read without downloading the log.
  adb shell "ps -A -o PID,ETIME,TIME,S,NAME | grep musicbrew" | while read -r line; do echo "::notice::$line"; done
  grep -E " $pid |musicbrew" logcat.txt | grep -vE "chatty|ResourcesManager" | cut -c1-260 | tail -40 | tr '\n' '~' | sed 's/~/%0A/g; s/^/::notice::/'; echo
fi
grep -q "MusicBrew: sound ready" logcat.txt || { echo "::error::The first sound did not load."; exit 1; }
grep -q "MusicBrew: audio running" logcat.txt || { echo "::error::Android never asked MusicBrew for sound."; exit 1; }
for want in "song opened" "song playing" "export done" "take done"; do
  grep -q "MusicBrew: $want" logcat.txt || { echo "::error::The song check did not get as far as: $want."; exit 1; }
done
echo "MusicBrew is running (process $pid)."
