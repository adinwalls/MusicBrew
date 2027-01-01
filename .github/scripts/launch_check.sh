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
  grep -qE "MusicBrew: (share (done|failed)|export failed)" logcat.txt && break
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
sed -n 's/.*MusicBrew: \(sound\|audio\|demo\|song\|export\|import\|small\|take\|share\|screen\|keyboards\) /\1 /p' logcat.txt | sort -u | while read -r line; do echo "::notice::$line"; done
if ! grep -q "MusicBrew: sound ready" logcat.txt || ! grep -q "MusicBrew: audio running" logcat.txt; then
  # What the app and Android said about it, where it can be read without downloading the log.
  adb shell "ps -A -o PID,ETIME,TIME,S,NAME | grep musicbrew" | while read -r line; do echo "::notice::$line"; done
  grep -E " $pid |musicbrew" logcat.txt | grep -vE "chatty|ResourcesManager" | cut -c1-260 | tail -40 | tr '\n' '~' | sed 's/~/%0A/g; s/^/::notice::/'; echo
fi
grep -q "MusicBrew: sound ready" logcat.txt || { echo "::error::The first sound did not load."; exit 1; }
grep -q "MusicBrew: audio running" logcat.txt || { echo "::error::Android never asked MusicBrew for sound."; exit 1; }
if grep -q "MusicBrew: keyboards failed" logcat.txt; then echo "::error::The part that listens to MIDI keyboards could not start."; exit 1; fi
for want in "song opened" "song playing" "export done" "import done" "small done" "take done" "share done"; do
  grep -q "MusicBrew: $want" logcat.txt || { echo "::error::The song check did not get as far as: $want."; exit 1; }
done
# Android may remake an app's window while it is still starting, which once froze it for good. Changing the navigation bar
# does that to every app: do it at several moments of the start, and once while MusicBrew is up. It must come up every time.
bar=threebutton
flip() {
  if [ $bar = threebutton ]; then bar=gestural; else bar=threebutton; fi
  adb shell cmd overlay enable-exclusive --category com.android.internal.systemui.navbar.$bar
}
up() {      # is there a MusicBrew process that has its sound and is still there?
  n=0
  while [ $n -lt 60 ]; do
    p="$(adb shell pidof org.musicbrew.app | tr -d '\r')"
    adb logcat -d > again.txt
    [ -n "$p" ] && grep -E " $p .*MusicBrew: audio running" again.txt > /dev/null && return 0
    sleep 3; n=$((n + 3))
  done
  return 1
}
for wait in 0.3 0.8 1.4 2.2; do
  adb shell am force-stop org.musicbrew.app; adb logcat -c
  adb shell am start -n org.musicbrew.app/org.qtproject.qt.android.bindings.QtActivity
  sleep $wait; flip
  if up; then echo "::notice::window remade after $wait s: came up ($(grep -c 'beginning again' again.txt) new starts)"
  else cp again.txt logcat.txt; echo "::error::MusicBrew did not come up when its window was remade $wait s into the start."; exit 1; fi
done
adb logcat -c; flip; sleep 12
p="$(adb shell pidof org.musicbrew.app | tr -d '\r')"
[ -n "$p" ] || { adb logcat -d > logcat.txt; echo "::error::MusicBrew closed when its window was remade while it was running."; exit 1; }
adb logcat -d > again.txt
echo "::notice::window remade while running: still there ($(grep -c 'relaunch' again.txt) remade)"
adb exec-out screencap -p > screen.png || true
echo "MusicBrew is running (process $pid)."
