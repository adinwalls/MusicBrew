#!/bin/bash
# Dropbox sync, end to end, against the stand-in server: two computers (A and B) and one Dropbox.
# usage: tests/dropbox_test.sh <build folder>
BUILD=${1:-build}; T=$(mktemp -d); PORT=$((20000 + RANDOM % 20000)); FAILS=0
python3 "$(dirname "$0")/mock_dropbox.py" $PORT "$T/dropbox" & MOCK=$!
trap 'kill $MOCK 2>/dev/null; rm -rf "$T"' EXIT
sleep 0.7
export MB_DROPBOX_API=http://127.0.0.1:$PORT MB_DROPBOX_CONTENT=http://127.0.0.1:$PORT MB_DROPBOX_WEB=http://127.0.0.1:$PORT MB_DROPBOX_APP_KEY=testkey
A() { XDG_CONFIG_HOME="$T/cfgA" "$BUILD/dropbox-test" "$T/A" "$@" 2>&1; }
B() { XDG_CONFIG_HOME="$T/cfgB" "$BUILD/dropbox-test" "$T/B" "$@" 2>&1; }
check() { if eval "$2"; then echo "ok    $1"; else echo "FAIL  $1"; FAILS=$((FAILS + 1)); fi; }
song() {   # song <computer> <name> <text>: a song folder with a project file and one audio file
    mkdir -p "$T/$1/$2.musicbrew/Audio"; echo "$3" > "$T/$1/$2.musicbrew/project.json"
    [ -f "$T/$1/$2.musicbrew/Audio/take.wav" ] || head -c 300000 /dev/urandom > "$T/$1/$2.musicbrew/Audio/take.wav"; }
mkdir -p "$T/A" "$T/B"

out=$(A signin wrong-code);  check "a wrong code is refused, with a plain message" '[[ "$out" == *PROBLEM*"did not accept that code"* ]]'
mkdir -p "$T/dropbox/Music" "$T/dropbox/Photos"
out=$(A signin the-code);    check "sign-in with the code works and names the account" '[[ "$out" == *"APPROVAL-PAGE 200"* && "$out" == *"signedIn=1 account=Test Singer"* ]]'
check "the folders already in Dropbox are listed straight after signing in" '[[ "$out" == *"FOLDERS Music,Photos"* ]]'
check "the sign-in is kept in a file only this user can read" '[[ $(stat -c %a "$T/cfgA/MusicBrew/MusicBrew/dropbox-login.json" 2>/dev/null || stat -c %a "$T"/cfgA/*/dropbox-login.json) == 600 ]]'
out=$(A choose "/Music/My Sóngs"); check "a folder is made and chosen (with an accent in its name)" '[[ "$out" == *"folder=/Music/My Sóngs"* && -d "$T/dropbox/Music/My Sóngs" ]]'

song A "First Song" '{"v":1}'
out=$(A sync); check "a new song is uploaded whole" '[[ "$out" == *"2 files uploaded"* ]] && cmp -s "$T/A/First Song.musicbrew/Audio/take.wav" "$T/dropbox/Music/My Sóngs/First Song.musicbrew/Audio/take.wav"'
out=$(A sync); check "nothing is sent again when nothing changed" '[[ "$out" == *"In step"* && "$out" != *uploaded* ]]'
touch "$T/dropbox/.expire-next"
out=$(A sync); check "an expired access token is renewed without bothering the user" '[[ "$out" == *"In step"* ]]'

B signin the-code > /dev/null; B choose "/Music/My Sóngs" > /dev/null
out=$(B cloud); check "the other computer sees the song as in Dropbox, without downloading it" '[[ "$out" == *"CLOUD First Song"* && ! -e "$T/B/First Song.musicbrew" ]]'
out=$(B fetch "First Song"); check "opening it downloads it whole" 'cmp -s "$T/A/First Song.musicbrew/Audio/take.wav" "$T/B/First Song.musicbrew/Audio/take.wav" && cmp -s "$T/A/First Song.musicbrew/project.json" "$T/B/First Song.musicbrew/project.json"'
out=$(B cloud); check "after that it is no longer listed as only in Dropbox" '[[ "$out" == *"CLOUD "$'"'"'\n'"'"'* || "$out" != *"CLOUD First"* ]]'

song B "First Song" '{"v":2,"edited":"on B"}'; head -c 1000 /dev/urandom > "$T/B/First Song.musicbrew/Audio/take2.wav"
B sync > /dev/null
out=$(A sync); check "a change made on B arrives on A, with its new audio" '[[ "$out" == *downloaded* ]] && grep -q "on B" "$T/A/First Song.musicbrew/project.json" && cmp -s "$T/B/First Song.musicbrew/Audio/take2.wav" "$T/A/First Song.musicbrew/Audio/take2.wav"'

song A "First Song" '{"v":3,"edited":"on A"}'; song B "First Song" '{"v":3,"edited":"on B again"}'
A sync > /dev/null
out=$(B sync); copy=$(ls "$T/B" | grep "from Dropbox" | head -1)
check "changed on both: B keeps its own version" 'grep -q "on B again" "$T/B/First Song.musicbrew/project.json"'
check "…and the version from Dropbox is kept beside it as a dated copy" '[[ -n "$copy" && "$out" == *CONFLICT* ]] && grep -q "on A" "$T/B/$copy/project.json" && [ -f "$T/B/$copy/Audio/take.wav" ]'
check "…and the copy is itself uploaded, so nothing exists in only one place" '[ -f "$T/dropbox/Music/My Sóngs/$copy/project.json" ]'
out=$(A sync "First Song" modified); check "a song open with unsaved changes is not replaced under the user" 'grep -q "on A" "$T/A/First Song.musicbrew/project.json"'
out=$(A sync "First Song" saved); check "once saved state is clean, the open song is updated and the app is told" '[[ "$out" == *"UPDATED-OPEN First Song"* ]] && grep -q "on B again" "$T/A/First Song.musicbrew/project.json"'

rm -rf "$T/A/First Song.musicbrew"
out=$(A cloud); check "a song deleted here is not deleted in Dropbox; it is listed as in Dropbox" '[[ "$out" == *"First Song"* && -f "$T/dropbox/Music/My Sóngs/First Song.musicbrew/project.json" ]]'

# Versions: every save leaves a copy in the song's Versions folder, and the notes on them sit beside it. They travel with the song.
song A "Kept" '{"v":2}'; mkdir -p "$T/A/Kept.musicbrew/Versions"
echo '{"v":1}' > "$T/A/Kept.musicbrew/Versions/2026-12-01 10.00.00.json"; echo '{"v":2}' > "$T/A/Kept.musicbrew/Versions/2026-12-02 10.00.00.json"
echo '{"2026-12-01 10.00.00.json":"first try"}' > "$T/A/Kept.musicbrew/version-names.json"
A sync > /dev/null; B fetch "Kept" > /dev/null
check "a song's versions and their names arrive on the other computer" 'cmp -s "$T/A/Kept.musicbrew/Versions/2026-12-01 10.00.00.json" "$T/B/Kept.musicbrew/Versions/2026-12-01 10.00.00.json" && cmp -s "$T/A/Kept.musicbrew/Versions/2026-12-02 10.00.00.json" "$T/B/Kept.musicbrew/Versions/2026-12-02 10.00.00.json" && grep -q "first try" "$T/B/Kept.musicbrew/version-names.json"'
song B "Kept" '{"v":3}'; echo '{"v":3}' > "$T/B/Kept.musicbrew/Versions/2026-12-03 10.00.00.json"
B sync > /dev/null; out=$(A sync)
check "a save on B adds its version on A and keeps the older ones" 'grep -q "\"v\":3" "$T/A/Kept.musicbrew/project.json" && [ -f "$T/A/Kept.musicbrew/Versions/2026-12-03 10.00.00.json" ] && [ -f "$T/A/Kept.musicbrew/Versions/2026-12-01 10.00.00.json" ] && ! ls "$T/A" | grep -q "Kept.*from Dropbox"'

song A "Big" '{"big":1}'; head -c 140000000 /dev/zero > "$T/A/Big.musicbrew/Audio/long.wav"
out=$(A sync); check "a 140 MB file goes up in pieces and arrives intact" 'cmp -s "$T/A/Big.musicbrew/Audio/long.wav" "$T/dropbox/Music/My Sóngs/Big.musicbrew/Audio/long.wav"'

# A folder that holds much more than songs (even the whole Dropbox): only the song folders are read through.
mkdir -p "$T/dropbox/Music/My Sóngs/Photos/2025"; for i in $(seq 1 30); do echo "$i" > "$T/dropbox/Music/My Sóngs/Photos/2025/p$i.jpg"; done
: > "$T/dropbox/.calls"
out=$(A sync); check "only song folders are read through, not everything else in the Dropbox folder" '[[ "$out" == *"In step"* ]] && grep -q "^flat /Music/My Sóngs$" "$T/dropbox/.calls" && ! grep -qi "photos" "$T/dropbox/.calls" && ! grep -q "^recursive /Music/My Sóngs$" "$T/dropbox/.calls"'

# Shaky Wi-Fi: a download that is cut off is asked for again, and the song still arrives whole.
song B "Dropped" '{"d":1}'; B sync > /dev/null
touch "$T/dropbox/.drop-next"
out=$(A fetch "Dropped"); check "a download cut off part of the way is asked for again and arrives whole" '[ ! -e "$T/dropbox/.drop-next" ] && cmp -s "$T/B/Dropped.musicbrew/Audio/take.wav" "$T/A/Dropped.musicbrew/Audio/take.wav" && cmp -s "$T/B/Dropped.musicbrew/project.json" "$T/A/Dropped.musicbrew/project.json"'

# Exports: a copy of the mix, or of a folder of tracks, goes to Exports beside the songs, and does not count as a song.
mkdir -p "$T/out/Mine tracks"; head -c 5000 /dev/urandom > "$T/out/Mine 2026.wav"; for n in 1 2; do head -c 3000 /dev/urandom > "$T/out/Mine tracks/0$n Tráck.wav"; done
out=$(A export "$T/out/Mine 2026.wav"); check "an exported mix is copied to Exports in the synced folder" '[[ "$out" == *"1 file uploaded"* ]] && cmp -s "$T/out/Mine 2026.wav" "$T/dropbox/Music/My Sóngs/Exports/Mine 2026.wav"'
out=$(A export "$T/out/Mine tracks"); check "exported tracks go there in a folder of their own" '[[ "$out" == *"2 files uploaded"* ]] && diff -r "$T/out/Mine tracks" "$T/dropbox/Music/My Sóngs/Exports/Mine tracks"'
out=$(A sync); check "an export is sent once" '[[ "$out" == *"In step"* && "$out" != *uploaded* ]]'

kill $MOCK; sleep 0.3
song A "Offline" '{"x":1}'
out=$(A sync); check "with Dropbox unreachable it says so and leaves everything alone" '[[ "$out" == *PROBLEM*"Could not reach Dropbox"* ]] && [ -f "$T/A/Offline.musicbrew/project.json" ]'
head -c 4000 /dev/urandom > "$T/out/Later.wav"; A export "$T/out/Later.wav" > /dev/null
check "an export made without a connection waits to be sent" 'grep -rq "Later.wav" "$T"/cfgA/ --include=dropbox-exports.json'
[ $FAILS -eq 0 ] && echo "all passed" || echo "$FAILS FAILED"
exit $FAILS
