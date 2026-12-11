# Making a release

A release is a pair of `.deb` files, one for Pop!_OS 26.04 and one for 24.04, that testers download from the repository's **Releases** page and
install with a double-click. GitHub builds it; nobody needs a terminal to install it.

## One-time setup: let GitHub read the engines

MusicBrew is built from this repository plus four linked ones (SpaceBrew, VoxBrew, LevelBrew, TuneBrew). Three
of those are private, and GitHub's build machine can only read this one by itself. It needs a key for the others.

1. On GitHub: your picture (top right) > **Settings** > **Developer settings** > **Personal access tokens** >
   **Fine-grained tokens** > **Generate new token**.
2. Name it `MusicBrew release build`. Pick an expiry (a year is fine; GitHub emails you before it runs out).
3. **Repository access** > **Only select repositories**: choose `MusicBrew`, `space-brew`, `vocal-synth`,
   `level-brew` and `tune-brew`.
4. **Permissions** > **Repository permissions** > **Contents**: **Read-only**. Nothing else.
5. **Generate token** and copy it.
6. In the MusicBrew repository: **Settings** > **Secrets and variables** > **Actions** > **New repository
   secret**. Name: `ENGINES_TOKEN`. Paste the token. **Add secret**.

Optional, for Dropbox sync in released builds: on the same page, the **Variables** tab > **New repository
variable**, name `DROPBOX_APP_KEY`, value the app key from Dropbox's developer site.

## Making a release

Releases are numbered like `0.1.0`. The last number goes up for fixes, the middle one for new features.

**Change the number in the `VERSION` file** on the `main` branch (it holds one line, for example `0.1.4`) and
push. That is all: GitHub builds the `.deb` files, makes the release and its tag, and attaches the files.
On the website: open `VERSION`, press the pencil, change the number, **Commit changes**.

About five minutes later the release is out. Progress shows under the **Actions** tab. Nothing happens if the
number is one that was already released.

Each release carries every file twice: once with the version in its name, and once without
(`musicbrew_pop-os-26.04_amd64.deb`). The README's download links point at the second kind through
`releases/latest/download/...`, so they always fetch the newest release and never need editing.

Making a release by hand still works too: a tag like `v0.1.4`, pushed or made on the **Releases** page.

## What the build does

`.github/workflows/release.yml`, once on a fresh Ubuntu 26.04 machine and once on 24.04 (what each Pop!_OS is built on;
a `.deb` only installs on the version it was built for, so each file has the version in its name):

1. fetches the code and the four engines;
2. builds MusicBrew with the tag's version number (it shows under the gear, **About and credits**);
3. runs the engine tests, and stops if any fail;
4. packages the `.deb`, installs it on the build machine, checks the program and its kits are in place and starts it once;
5. attaches the `.deb` to the release.

To try the build without releasing: **Actions** > **Release** > **Run workflow**. The `.deb` is left on that
run's page under **Artifacts**.

## What is in the .deb

| Where | What |
|---|---|
| `/usr/bin/musicbrew` | the program |
| `/usr/share/musicbrew/` | drum kits, grooves and the demo |
| `/usr/share/applications/musicbrew.desktop` | the launcher entry |
| `/usr/share/icons/hicolor/` | the icon |
| `/usr/share/doc/musicbrew/` | copyright and third-party credits |

It depends on Qt 6, PipeWire, libsndfile and libsamplerate from Pop!_OS's own repositories, which `apt`
installs by itself.

## Building the .deb by hand

```bash
cmake -S . -B build -G Ninja -DMB_RELEASE_VERSION=0.1.0
cmake --build build
cd build && cpack
```
