# MusicBrew for Android

Where the Android version of MusicBrew is built. The plan is in the build plan doc: tablet first, then phones.

**Now (Milestone 1, first part):** an instrument to play. Twelve of the Pop!_OS app's sounds, the arpeggiator, a **Hold**
button that keeps a chord going, and a keyboard for ten fingers (lower down on a key is harder). It shares the sounds, the
sound engine (`src/engine`), the look and the updater with the Pop!_OS app. Songs come next.

The display at the top right is there to judge the tablet by: **sound delay** is how long the tablet takes from MusicBrew to
the speaker (Android's own figure; the touch screen adds a little more), **busy** is how much of the time there is goes into
making the sound, and **dropouts** counts the times it broke up.

To add a sound, add its folder's name to `MB_SOUNDS` in `CMakeLists.txt`. Only sounds stored as `.ogg` can be read here, so
not yet the first Piano and Bass.

To try it on a computer (without sound): `cmake -S android -B build-tablet && cmake --build build-tablet`, then
`build-tablet/musicbrew`. `build-tablet/player-test` plays every sound and checks it.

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
