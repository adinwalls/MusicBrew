# MusicBrew for Android

Where the Android version of MusicBrew is built. The plan is in the build plan doc: tablet first, then phones.

**Now:** the studio of the Pop!_OS app, from the same files, in its touch layout: open, play, mix, change, save and export
songs. **Play instrument** on an instrument track opens a keyboard for ten fingers with every sound, the arpeggiator and **Hold**.
The red button records the microphone or a USB interface, or the notes of an instrument track. A MIDI keyboard (USB, or Bluetooth joined in
Android's settings) plays the selected instrument. Not yet: plugins, Suno.

Songs get onto the tablet by signing in to Dropbox (⚙), or with the song's name (top left) > **Bring in a .zip** or **Bring in a folder**.
Exports go to the tablet's Music folder; **Share** beside the message sends one on, small (M4A) or in full quality.

What is here is only what Android does differently:
- `main.cpp`, `PlayScreen.qml`, `Keyboard.qml`, `SongPicker.qml`: starting up, the instrument, the file chooser
- `AudioOut`, `AudioIn`, `TabletAudio`: sound out and in (AAudio), in place of PipeWire. `Microphone`: asking for it. `Player`: the instrument
- `Shelf`: sounds, kits and the demo, unpacked from the .apk when first wanted
- `ReadAudio`, `compat/sndfile.h`: reading and writing audio files, in place of libsndfile
- `BringSong`: a .zip or folder into the songs folder. `NoPlugins`: stands in for LV2

Everything else is `src/`, compiled with `MB_TABLET`.

To try it on a computer (without sound): `cmake -S android -B build-tablet && cmake --build build-tablet`, then
`build-tablet/musicbrew --demo`. `player-test` plays every sound; `song-test` opens, saves, brings in and exports songs;
`record-test` records what the stand-in speaker plays and checks the timing.

## How updates work

1. Changing the number in `android/VERSION` on `main` makes GitHub build, sign and publish a release tagged
   `android-v<number>` (`.github/workflows/android.yml`). It is marked as a pre-release, so the Pop!_OS download links
   and the Pop!_OS updater never see it.
2. When MusicBrew starts on Android, it looks at the recent releases for the newest
   `musicbrew_<version>_android-arm64.apk`. If that is newer than itself, it offers **Update**.
3. **Update** downloads the file, checks its size and the SHA-256 fingerprint GitHub lists for it, and hands it to
   Android's own installer. Android asks you to confirm. Songs and settings stay.
4. The first time, Android asks you to allow MusicBrew to install apps. Settings opens for that: switch it on, come
   back and press **Update** again.

Android only installs an update signed with **the same key** as the copy on the tablet. That is why releases are only
ever signed with the one release key below, and why a build signed any other way is never published.

Obtainium works too: add `https://github.com/adinwalls/MusicBrew`, and in its settings for the app switch on
**Include prereleases** and set the release filter to `android-v`.

## One-time setup: the signing key

You make the key once, on your own computer, and keep it. Nobody else needs it, and it must never be lost: without
it, MusicBrew on Android can never be updated again, only removed and installed fresh (which deletes the songs kept
inside the app).

1. Open **Terminal** on Pop!_OS and install Java's key tool (it asks for your password):

   ```bash
   sudo apt install openjdk-17-jre-headless
   ```

2. Make the key. It asks you to make up a password: choose a long one and save it in your password manager.

   ```bash
   keytool -genkeypair -keystore ~/musicbrew-release.jks -storetype PKCS12 -alias musicbrew -keyalg RSA -keysize 4096 -validity 36500 -dname "CN=MusicBrew"
   ```

3. Turn it into text GitHub can store:

   ```bash
   base64 -w0 ~/musicbrew-release.jks > ~/musicbrew-release.txt
   ```

4. In the MusicBrew repository on GitHub: **Settings** > **Secrets and variables** > **Actions** > **New repository
   secret**, twice:
   - Name `ANDROID_KEYSTORE`: paste everything in `musicbrew-release.txt`.
   - Name `ANDROID_KEYSTORE_PASSWORD`: the password from step 2.
5. Keep `musicbrew-release.jks` safe in two places (for example your password manager and a USB stick), then delete
   `musicbrew-release.txt`.

## Making a test release

Change `android/VERSION` on `main` (for example `0.0.1` to `0.0.2`) and commit. A few minutes later the release is
on the **Releases** page, and MusicBrew on the tablet offers it the next time it opens.

## Building it yourself

You need Qt 6.11 for Android (arm64), the Android SDK, the NDK that Qt version was built with, and Java 17. Then:

You also need a checkout of [KDAB's OpenSSL for Android](https://github.com/KDAB/android_openssl), at the commit
`.github/workflows/android.yml` pins: Android has no OpenSSL of its own, and the updater needs it for https.

```bash
qt-cmake -S android -B build-android -DCMAKE_BUILD_TYPE=Release -DANDROID_SDK_ROOT=... -DANDROID_NDK_ROOT=... -DMB_ANDROID_OPENSSL_DIR=...
cmake --build build-android --target apk
```
